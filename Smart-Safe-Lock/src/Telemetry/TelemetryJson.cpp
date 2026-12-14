#include "Telemetry.hpp"
#include "../App/Types.hpp"
#include "../CFG.h"
#include <stdio.h>

namespace
{
constexpr uint16_t bit(Fault fault) { return static_cast<uint16_t>(fault); }

constexpr struct { uint16_t bits; const char *name; } activeNames[] = {
    {bit(Fault::Shock), "SHOCK"},
    {bit(Fault::Oled) | bit(Fault::OledDriver), "I2C_OLED"},
    {bit(Fault::Imu) | bit(Fault::ImuData) | bit(Fault::Bus), "I2C_MPU"},
    {bit(Fault::Adc), "LDR_WIRE"},
    {bit(Fault::Servo), "SERVO"},
    {bit(Fault::Storage), "STORAGE"},
    {bit(Fault::Startup), "STARTUP"}
};

const char *reasonName(TamperReason reason)
{
    switch (reason)
    {
        case TamperReason::FAILED_ATTEMPTS: return "FAILED_ATTEMPTS";
        case TamperReason::SHOCK: return "SHOCK";
        case TamperReason::I2C_OLED: return "I2C_OLED";
        case TamperReason::I2C_MPU: return "I2C_MPU";
        case TamperReason::LDR_WIRE: return "LDR_WIRE";
        case TamperReason::NONE: return "NONE";
    }
    return "NONE";
}

const char *restoredState(StoredState state)
{
    switch (state)
    {
        case StoredState::Unlocked: return "UNLOCKED";
        case StoredState::Alarm: return "TAMPER_ALARM";
        case StoredState::Locked: return "LOCKED";
    }
    return "LOCKED";
}
}

bool Telemetry_FormatJson(char *out, size_t capacity, const Snapshot &snapshot, const char *topic, bool recovery)
{
    char activeFaults[96] = {};
    size_t used = 0;
    for (const auto &fault : activeNames)
    {
        if (!(snapshot.safety.active & fault.bits))
            continue;
        const int count = snprintf(activeFaults + used, sizeof(activeFaults) - used,
                                   "%s\"%s\"", used ? "," : "", fault.name);
        if (count < 0 || static_cast<size_t>(count) >= sizeof(activeFaults) - used)
            return false;
        used += count;
    }

    const bool alarm = snapshot.safety.latched || snapshot.safe.state == SafeState::TAMPER_ALARM;
    const bool unlocked = snapshot.safe.state == SafeState::UNLOCKED &&
                          snapshot.angle == Cfg::ServoUnlockAngle && snapshot.safety.unlock;
    const char *state = alarm ? "TAMPER_ALARM" : unlocked ? "UNLOCKED" : "LOCKED";
    const int ambient = snapshot.sensors.ldr.average < 0 ? 0 : snapshot.sensors.ldr.average;
    const int written = snprintf(out, capacity,
        "{\"safe_state\":\"%s\",\"tamper_alert\":%s,\"failed_attempts\":%u,"
        "\"ambient_sensor_value\":%d,\"servo_angle\":%d,"
        "\"last_unlock_method\":\"%s\",\"topic\":\"%s\","
        "\"tamper_reason\":\"%s\",\"active_faults\":[%s]%s%s%s}",
        state, alarm ? "true" : "false", static_cast<unsigned>(snapshot.safe.attempts), ambient, snapshot.angle,
        snapshot.safe.lastUnlockMethod == UnlockMethod::PinAndLdr ? "pin+ldr" : "none", topic,
        reasonName(alarm ? snapshot.tamperReason() : TamperReason::NONE), activeFaults,
        recovery ? ",\"event\":\"power_restore\",\"restored_state\":\"" : "",
        recovery ? restoredState(snapshot.safe.restoredState) : "", recovery ? "\"" : "");
    return written >= 0 && static_cast<size_t>(written) < capacity;
}
