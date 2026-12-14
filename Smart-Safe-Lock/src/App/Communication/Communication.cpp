#include "Communication.hpp"
#include "../../CFG.h"
#include <Arduino.h>
#include <freertos/queue.h>

namespace
{
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
Snapshot shared;
TaskHandle_t workers[static_cast<unsigned>(Worker::Count)];
QueueHandle_t inputs;
uint32_t dropped, ldrSession;
Sound pendingSound;

class Guard
{
public:
    Guard() { portENTER_CRITICAL(&mux); }
    ~Guard() { portEXIT_CRITICAL(&mux); }
};

void notifySafety()
{
    Comm_Wake(Worker::Servo);
    Comm_Wake(Worker::Fsm);
    Comm_Wake(Worker::Buzzer);
    Comm_Wake(Worker::Oled);
    Comm_Wake(Worker::Telemetry);
}
}

bool Comm_Begin()
{
    inputs = xQueueCreate(24, sizeof(InputEvent));
    return inputs != nullptr;
}
void Comm_Listen(Worker listener)
{
    Guard lock;
    workers[static_cast<unsigned>(listener)] = xTaskGetCurrentTaskHandle();
}
void Comm_Wake(Worker listener)
{
    TaskHandle_t task;
    {
        Guard lock;
        task = workers[static_cast<unsigned>(listener)];
    }
    if (task)
        xTaskNotifyGive(task);
}
Snapshot Comm_Read()
{
    Guard lock;
    return shared;
}
void Comm_Fault(Fault fault, bool active)
{
    const auto bit = static_cast<uint16_t>(fault);
    {
        Guard lock;
        auto &safety = shared.safety;
        if (active == bool(safety.active & bit))
            return;
        if (active)
        {
            safety.active |= bit;
            safety.latch(fault, tamperReasonFor(fault));
        }
        else
            safety.active &= ~bit;
        ++safety.revision;
    }
    notifySafety();
}
void Comm_Latch(Fault fault, TamperReason reason)
{
    {
        Guard lock;
        shared.safety.latch(fault, reason == TamperReason::NONE ? tamperReasonFor(fault) : reason);
        ++shared.safety.revision;
    }
    notifySafety();
}
bool Comm_AlarmHealthy(const Snapshot &snapshot)
{
    const auto &sensors = snapshot.sensors;
    return !snapshot.safety.active &&
           (!Cfg::LdrEnabled || sensors.ldr.healthy) &&
           (!Cfg::ImuEnabled || (sensors.imuReady && sensors.imuAck)) &&
           (!Cfg::OledEnabled || (sensors.oledReady && sensors.oledAck)) &&
           (!Cfg::ServoEnabled || snapshot.angle == Cfg::ServoLockAngle);
}
bool Comm_ClearAlarm(uint32_t revision)
{
    Guard lock;
    if (revision != shared.safety.revision || !Comm_AlarmHealthy(shared))
        return false;
    shared.safety.clearLatch();
    ++shared.safety.revision;
    return true;
}
void Comm_Authorize(bool unlock, uint32_t revision)
{
    {
        Guard lock;
        const bool allowed = unlock && !shared.safety.latched &&
                             shared.safety.revision == revision;
        if (shared.safety.unlock == allowed)
            return;
        shared.safety.unlock = allowed;
    }
    Comm_Wake(Worker::Servo);
}
void Comm_Servo(int16_t angle, uint32_t now)
{
    {
        Guard lock;
        if (shared.angle == angle)
            return;
        shared.angle = angle;
        shared.servoMoved = now;
        shared.moved = angle >= 0;
    }
    Comm_Wake(Worker::Fsm);
    Comm_Wake(Worker::Imu);
    Comm_Wake(Worker::Oled);
    Comm_Wake(Worker::Telemetry);
}
void Comm_View(const SafeView &view)
{
    bool securityChange;
    bool screenChange;
    {
        Guard lock;
        const auto &old = shared.safe;
        securityChange = old.state != view.state || old.attempts != view.attempts ||
                         old.tamperReason != view.tamperReason ||
                         old.lastUnlockMethod != view.lastUnlockMethod;
        screenChange = securityChange || old.mask != view.mask || old.cursor != view.cursor ||
                       old.selected != view.selected || old.alarmSeconds() != view.alarmSeconds() ||
                       old.denied != view.denied || old.booting != view.booting;
        shared.safe = view;
    }
    if (screenChange)
        Comm_Wake(Worker::Oled);
    if (securityChange)
    {
        Comm_Wake(Worker::Buzzer);
        Comm_Wake(Worker::Telemetry);
        Comm_Wake(Worker::Imu);
    }
}
void Comm_ArmLdr(uint32_t session)
{
    Guard lock;
    ldrSession = session;
}
uint32_t Comm_LdrSession()
{
    Guard lock;
    return ldrSession;
}
void Comm_Ldr(const LdrView &view)
{
    bool changed, screen;
    {
        Guard lock;
        auto &old = shared.sensors.ldr;
        const bool sourceChanged = old.source != view.source;
        screen = sourceChanged || old.showFallbackNotice != view.showFallbackNotice;
        changed = sourceChanged || old.healthy != view.healthy || old.qualified != view.qualified ||
                  old.fault != view.fault;
        old = view;
    }
    if (changed)
        Comm_Wake(Worker::Fsm);
    if (screen)
        Comm_Wake(Worker::Oled);
}
void Comm_Pir(bool presence, bool warming)
{
    {
        Guard lock;
        if (presence == shared.sensors.presence && warming == shared.sensors.warming)
            return;
        shared.sensors.presence = presence;
        shared.sensors.warming = warming;
    }
    Comm_Wake(Worker::Fsm);
    Comm_Wake(Worker::Oled);
}
void Comm_Imu(bool ready, bool motion, bool quiet)
{
    {
        Guard lock;
        if (ready == shared.sensors.imuReady && motion == shared.sensors.motion &&
            quiet == shared.sensors.imuQuiet)
            return;
        shared.sensors.imuReady = ready;
        shared.sensors.motion = motion;
        shared.sensors.imuQuiet = quiet;
    }
    Comm_Wake(Worker::Fsm);
}
void Comm_Oled(bool ready)
{
    {
        Guard lock;
        if (shared.sensors.oledReady == ready)
            return;
        shared.sensors.oledReady = ready;
    }
    Comm_Wake(Worker::Fsm);
}
void Comm_Checks(bool oled, bool imu)
{
    {
        Guard lock;
        if (oled == shared.sensors.oledAck && imu == shared.sensors.imuAck)
            return;
        shared.sensors.oledAck = oled;
        shared.sensors.imuAck = imu;
    }
    Comm_Wake(Worker::Fsm);
    Comm_Wake(Worker::Oled);
    Comm_Wake(Worker::Imu);
}
void Comm_Wifi(bool connected)
{
    Guard lock;
    shared.wifiConnected = connected;
}

void Comm_Input(InputEvent event)
{
    {
        Guard lock;
        if (shared.safety.latched || shared.safe.state == SafeState::TAMPER_ALARM)
            return;
    }
    if (xQueueSend(inputs, &event, 0) != pdTRUE)
    {
        Guard lock;
        ++dropped;
    }
    else
    {
        Comm_InputActivity(millis());
        Comm_Wake(Worker::Fsm);
    }
}
void Comm_InputActivity(uint32_t now)
{
    Guard lock;
    if (!shared.safety.latched && shared.safe.state != SafeState::TAMPER_ALARM)
    {
        shared.lastInput = now;
        shared.hasInput = true;
    }
}
void Comm_DiscardInputs() { xQueueReset(inputs); }
bool Comm_InputNext(InputEvent &event) { return xQueueReceive(inputs, &event, 0) == pdTRUE; }
uint32_t Comm_DroppedInputs()
{
    Guard lock;
    return dropped;
}
void Comm_Sound(Sound sound)
{
    if (sound == Sound::None)
        return;
    {
        Guard lock;
        if (sound > pendingSound)
            pendingSound = sound;
    }
    Comm_Wake(Worker::Buzzer);
}
Sound Comm_TakeSound()
{
    Guard lock;
    const Sound sound = pendingSound;
    pendingSound = Sound::None;
    return sound;
}
