#pragma once
#include <stdint.h>

enum class SafeState : uint8_t { IDLE, PIN_ENTRY, AMBIENT_CHECK, UNLOCKED, TAMPER_ALARM };
enum class StoredState : uint8_t { Locked = 0, Unlocked = 1, Alarm = 2 };
enum class Input : uint8_t { None, Left, LeftHold, Right, Ok, Encoder };
struct InputEvent
{
    Input type = Input::None;
    int8_t detents = 0;
    uint32_t at = 0, began = 0;
};
enum class Fault : uint16_t
{
    Adc = 1, Oled = 2, Imu = 4, Bus = 8, Shock = 16, Servo = 32, Storage = 64,
    Startup = 128, ImuData = 256, OledDriver = 512, Attempts = 1024, Restored = 2048
};
enum class TamperReason : uint8_t { NONE, FAILED_ATTEMPTS, SHOCK, I2C_OLED, I2C_MPU, LDR_WIRE };

constexpr TamperReason tamperReasonFor(Fault fault)
{
    switch (fault)
    {
        case Fault::Attempts: return TamperReason::FAILED_ATTEMPTS;
        case Fault::Shock: return TamperReason::SHOCK;
        case Fault::Oled:
        case Fault::OledDriver: return TamperReason::I2C_OLED;
        case Fault::Imu:
        case Fault::ImuData:
        case Fault::Bus: return TamperReason::I2C_MPU;
        case Fault::Adc: return TamperReason::LDR_WIRE;
        default: return TamperReason::NONE;
    }
}
enum class BaselineSource : uint8_t { Calibrating, Live, Stored, Default, Missing };
enum class Sound : uint8_t { None, Click, Digit, Success, Error, Alarm };
enum class UnlockMethod : uint8_t { None, PinAndLdr };

struct Security
{
    uint8_t attempts = 0;
    StoredState state = StoredState::Locked;
    bool tamper = false;
    int16_t baseline = -1;
    TamperReason tamperReason = TamperReason::NONE;
    bool operator==(const Security &other) const
    {
        return attempts == other.attempts && state == other.state &&
               tamper == other.tamper && baseline == other.baseline &&
               tamperReason == other.tamperReason;
    }
};
struct SafeView
{
    static constexpr uint8_t EmptyDigit = 0xff;
    SafeState state = SafeState::IDLE;
    uint8_t mask = 0, cursor = 0, attempts = 0;
    uint8_t selected = EmptyDigit;
    bool denied = false, booting = true;
    uint32_t alarmRemainingMs = 0;
    StoredState restoredState = StoredState::Locked;
    UnlockMethod lastUnlockMethod = UnlockMethod::None;
    TamperReason tamperReason = TamperReason::NONE;

    uint32_t alarmSeconds() const
    {
        return alarmRemainingMs / 1000 + (alarmRemainingMs % 1000 != 0);
    }
};
struct LdrView
{
    BaselineSource source = BaselineSource::Calibrating;
    int16_t average = -1, baseline = -1;
    uint32_t session = 0;
    bool qualified = false, healthy = false, fault = false;
    bool showFallbackNotice = false;
};
struct SensorsView
{
    LdrView ldr;
    bool presence = false, warming = true, imuReady = false, oledReady = false;
    bool oledAck = false, imuAck = false, motion = false, imuQuiet = false;
};
struct Safety
{
    uint16_t active = 0, latched = 0;
    uint32_t revision = 0;
    bool unlock = false;
    TamperReason tamperReason = TamperReason::NONE;

    void latch(Fault fault, TamperReason reason)
    {
        if (!latched)
            tamperReason = reason;
        latched |= static_cast<uint16_t>(fault);
        unlock = false;
    }

    void clearLatch()
    {
        latched = 0;
        tamperReason = TamperReason::NONE;
    }
};
struct Snapshot
{
    SafeView safe;
    SensorsView sensors;
    Safety safety;
    int16_t angle = -1;
    uint32_t servoMoved = 0;
    bool moved = false;
    uint32_t lastInput = 0;
    bool hasInput = false;
    bool wifiConnected = false;

    TamperReason tamperReason() const
    {
        return safety.latched ? safety.tamperReason : safe.tamperReason;
    }
};
