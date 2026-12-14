#include "Buzzer.hpp"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>

namespace
{
constexpr uint8_t Channel = 2; // LEDC timer 1, independent of servo PWM.
struct Note { uint16_t hz, ms; };
constexpr Note click[] = {{2000, 20}};
constexpr Note digit[] = {{2500, 40}};
constexpr Note success[] = {{1000, 100}, {1500, 100}, {2000, 100}};
constexpr Note error[] = {{400, 300}, {0, 100}, {400, 300}};
constexpr Note alarmNotes[] = {{1000, 250}, {2000, 250}};
const Note *notes;
uint8_t count, noteIndex;
uint32_t started;
bool ready;
Sound current, mode;

template <size_t N>
void start(Sound sound, const Note (&sequence)[N], uint32_t now)
{
    current = sound;
    notes = sequence;
    count = N;
    noteIndex = 0;
    started = now;
    ledcWriteTone(BuzzerPins::Signal, notes[0].hz);
}
}

void Buzzer_Begin()
{
    ready = ledcAttachChannel(BuzzerPins::Signal, 2000, 10, Channel);
}

void Buzzer_Play(Sound event, uint32_t now)
{
    if (!ready || event < current)
        return;
    switch (event)
    {
        case Sound::Click: start(event, click, now); break;
        case Sound::Digit: start(event, digit, now); break;
        case Sound::Success: start(event, success, now); break;
        case Sound::Error: start(event, error, now); break;
        case Sound::Alarm: start(event, alarmNotes, now); break;
        case Sound::None: break;
    }
}

void Buzzer_SetMode(Sound next, uint32_t now)
{
    if (!ready || next == mode)
        return;
    if (current == Sound::Alarm)
    {
        current = Sound::None;
        ledcWriteTone(BuzzerPins::Signal, 0);
    }
    mode = next;
    Buzzer_Play(mode, now);
}

void Buzzer_Update(uint32_t now)
{
    if (current == Sound::None || now - started < notes[noteIndex].ms)
        return;

    started = now;
    if (++noteIndex == count)
    {
        if (current != mode)
        {
            current = Sound::None;
            ledcWriteTone(BuzzerPins::Signal, 0);
            return;
        }
        noteIndex = 0;
    }
    ledcWriteTone(BuzzerPins::Signal, notes[noteIndex].hz);
}

namespace
{
void task(void *)
{
    Comm_Listen(Worker::Buzzer);
    for (;;)
    {
        const auto snap = Comm_Read();
        const uint32_t now = millis();
        const Sound mode = snap.safety.latched || snap.safe.state == SafeState::TAMPER_ALARM ?
                           Sound::Alarm : Sound::None;
        Buzzer_SetMode(mode, now);
        Buzzer_Play(Comm_TakeSound(), now);
        Buzzer_Update(now);
        const TickType_t wait = current == Sound::None ? portMAX_DELAY :
                               pdMS_TO_TICKS(notes[noteIndex].ms - (now - started));
        ulTaskNotifyTake(pdTRUE, wait ? wait : 1);
    }
}
}
bool Buzzer_Start() { return ready && Sch_Start("Buzzer", task, 2304, 3, 1); }
