#include "Microphone.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>
#include <atomic>

namespace
{
std::atomic<uint32_t> sample{0};
void task(void *)
{
    Microphone_Begin();
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        sample.store(analogRead(MicrophonePins::Analog) |
                     ((digitalRead(MicrophonePins::Digital) == HIGH) ? 0x1000U : 0U));
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(50));
    }
}
}

void Microphone_Begin()
{
    pinMode(MicrophonePins::Analog, INPUT);
    pinMode(MicrophonePins::Digital, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(MicrophonePins::Analog, ADC_11db);
}

MicrophoneReading Microphone_Read()
{
    const auto value = sample.load();
    return {static_cast<uint16_t>(value & 0xfff), bool(value & 0x1000)};
}
bool Microphone_Start() { return Sch_Start("Microphone", task, 2304, 1, 0); }
