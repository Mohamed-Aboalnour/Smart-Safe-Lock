// Host tests. This test PIN is never compiled into the firmware.
#include "../src/App/FSM/FSM.hpp"
#include "../src/Actuators/RGB/RGB.hpp"
#include "../src/Sensors/LDR/LDR.hpp"
#include "../src/CFG.h"
#include "../src/Telemetry/Telemetry.hpp"
#include "../src/eepromMgr/Storage/StorageRecord.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace
{
constexpr char FixturePin[] = "0429";
static_assert(Cfg::decimal(FixturePin, 4) && !Cfg::decimal("12x4", 4) &&
              !Cfg::decimal("123", 4));
constexpr FsmConditions ready = {true, true, true, true, false};

Sound drive(SafeFsm &fsm, uint32_t &now, Input input, int8_t detents = 0)
{
    ++now;
    return fsm.step(now, ready, {input, detents, now, now}, FixturePin);
}
void type(SafeFsm &fsm, uint32_t &now, const char *pin)
{
    for (unsigned i = 0; i < 4; ++i)
    {
        drive(fsm, now, Input::Encoder, 1 + pin[i] - '0');
        if (i != 3)
            drive(fsm, now, Input::Right);
    }
}
void pinAndRelock()
{
    SafeFsm fsm;
    uint32_t now = 10;
    fsm.begin(now, {});
    auto conditions = ready;
    conditions.present = false;
    fsm.step(now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::IDLE);
    assert(fsm.view().lastUnlockMethod == UnlockMethod::None);
    drive(fsm, now, Input::None);
    assert(fsm.view().state == SafeState::PIN_ENTRY);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    assert(drive(fsm, now, Input::Ok) == Sound::Error && fsm.record().attempts == 1);
    assert(fsm.view().denied && fsm.view().mask == 0);
    drive(fsm, now, Input::Left);
    assert(fsm.view().cursor == 0);
    drive(fsm, now, Input::Encoder, -1);
    assert(fsm.view().selected == 0);
    drive(fsm, now, Input::Encoder, -1);
    assert(fsm.view().selected == 9);
    drive(fsm, now, Input::Right);
    assert(fsm.view().mask == 1 && fsm.view().cursor == 1);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    drive(fsm, now, Input::Encoder, 8);
    assert(fsm.view().selected == 7);
    drive(fsm, now, Input::Left);
    assert(fsm.view().selected == 9);
    drive(fsm, now, Input::LeftHold);
    assert(fsm.view().mask == 0 && fsm.view().cursor == 0);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    type(fsm, now, FixturePin);
    drive(fsm, now, Input::Right);
    assert(fsm.view().cursor == 3 && fsm.view().mask == 15);
    assert(fsm.view().state == SafeState::PIN_ENTRY);
    drive(fsm, now, Input::Ok);
    assert(fsm.view().state == SafeState::AMBIENT_CHECK && fsm.ldrSession() != 0);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    assert(fsm.view().lastUnlockMethod == UnlockMethod::None);
    conditions = ready;
    conditions.qualified = true;
    conditions.storageReady = false;
    fsm.step(++now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::AMBIENT_CHECK);
    conditions.storageReady = true;
    fsm.step(++now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::AMBIENT_CHECK);
    assert(fsm.record().state == StoredState::Unlocked);
    conditions.storageReady = false;
    fsm.step(++now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::AMBIENT_CHECK);
    conditions.storageReady = true;
    assert(fsm.step(++now, conditions, {}, FixturePin) == Sound::Success);
    assert(fsm.view().state == SafeState::UNLOCKED && fsm.ldrSession() == 0);
    assert(fsm.view().lastUnlockMethod == UnlockMethod::PinAndLdr);
    drive(fsm, now, Input::Ok);
    assert(fsm.view().state == SafeState::UNLOCKED && fsm.record().state == StoredState::Locked);
    conditions.storageReady = false;
    fsm.step(++now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::UNLOCKED);
    drive(fsm, now, Input::None);
    assert(fsm.view().state == SafeState::IDLE);
    assert(fsm.view().lastUnlockMethod == UnlockMethod::PinAndLdr);

    drive(fsm, now, Input::None);
    type(fsm, now, FixturePin);
    drive(fsm, now, Input::Ok);
    conditions.storageReady = true;
    fsm.step(++now, conditions, {}, FixturePin);
    fsm.step(++now, conditions, {}, FixturePin);
    fsm.step(now + Cfg::UnlockDurationMs, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::UNLOCKED && fsm.record().state == StoredState::Locked);
    fsm.step(now + Cfg::UnlockDurationMs + 1, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::IDLE);
}
void cancelPendingUnlock()
{
    for (bool storageReady : {false, true})
    {
        for (auto lost : {&FsmConditions::present, &FsmConditions::sensorsReady, &FsmConditions::enabled})
        {
            SafeFsm fsm;
            uint32_t now = 0;
            fsm.begin(now, {});
            drive(fsm, now, Input::None);
            type(fsm, now, FixturePin);
            drive(fsm, now, Input::Ok);
            auto conditions = ready;
            conditions.qualified = true;
            fsm.step(++now, conditions, {}, FixturePin);
            assert(fsm.record().state == StoredState::Unlocked);
            conditions.*lost = false;
            conditions.storageReady = storageReady;
            assert(fsm.step(++now, conditions, {}, FixturePin) != Sound::Success);
            assert(fsm.view().state == SafeState::IDLE && fsm.ldrSession() == 0);
            assert(fsm.record().state == StoredState::Locked);
            drive(fsm, now, Input::None);
            assert(fsm.view().state == SafeState::PIN_ENTRY && fsm.view().mask == 0);
        }
    }
}

void failuresAndRecovery()
{
    SafeFsm fsm;
    uint32_t now = UINT32_MAX - 8000;
    fsm.begin(now, {});
    drive(fsm, now, Input::None);
    drive(fsm, now, Input::Encoder, 1);
    now += Cfg::PinInactivityMs;
    drive(fsm, now, Input::None);
    assert(fsm.view().mask == 0 && fsm.record().attempts == 0);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    type(fsm, now, FixturePin);
    drive(fsm, now, Input::Ok);
    auto conditions = ready;
    conditions.present = false;
    fsm.step(++now, conditions, {}, FixturePin);
    assert(fsm.view().state == SafeState::IDLE && fsm.record().attempts == 0);
    assert(fsm.view().selected == SafeView::EmptyDigit);
    drive(fsm, now, Input::None);
    type(fsm, now, FixturePin);
    drive(fsm, now, Input::Ok);
    now += Cfg::AmbientTimeoutMs;
    assert(drive(fsm, now, Input::None) == Sound::Error);
    assert(fsm.record().attempts == 1);
    for (unsigned count = 2; count <= 3; ++count)
    {
        type(fsm, now, "0000");
        drive(fsm, now, Input::Ok);
        assert(fsm.record().attempts == count);
    }
    assert(fsm.view().state == SafeState::TAMPER_ALARM && fsm.record().tamper);
    assert(fsm.record().state == StoredState::Alarm);
    assert(fsm.view().alarmRemainingMs == Cfg::TamperAlarmMs);
    drive(fsm, now, Input::Ok);
    drive(fsm, now, Input::Encoder, 4);
    assert(fsm.view().state == SafeState::TAMPER_ALARM && fsm.view().mask == 0);

    SafeFsm reboot;
    const uint32_t boot = UINT32_MAX - 3000;
    reboot.begin(boot, fsm.record());
    assert(reboot.view().restoredState == StoredState::Alarm);
    assert(reboot.view().alarmSeconds() == 30);
    conditions = ready;
    conditions.alarmHealthy = true;
    const uint32_t expires = boot + Cfg::TamperAlarmMs;
    reboot.step(expires - 1, conditions, {}, FixturePin);
    assert(reboot.record().tamper && reboot.view().alarmRemainingMs == 1);
    conditions.alarmHealthy = false; // A fault is still active at the deadline.
    reboot.step(expires, conditions, {}, FixturePin);
    assert(reboot.record().tamper && reboot.view().alarmRemainingMs == 0);
    conditions.alarmHealthy = true;
    reboot.step(expires + 1, conditions, {}, FixturePin);
    assert(reboot.view().state == SafeState::TAMPER_ALARM && !reboot.record().tamper);
    reboot.fault(expires + 2); // A new fault during the pending clear restores the alarm record.
    assert(reboot.record().tamper && reboot.record().attempts == 3);
    reboot.step(expires + 3, conditions, {}, FixturePin);
    assert(!reboot.record().tamper);
    conditions.storageReady = false;
    reboot.step(expires + 4, conditions, {}, FixturePin);
    assert(reboot.view().state == SafeState::TAMPER_ALARM);
    conditions.storageReady = true;
    conditions.alarmCleared = true;
    reboot.step(expires + 5, conditions, {}, FixturePin);
    assert(reboot.view().state == SafeState::IDLE && reboot.record().attempts == 0);
    assert(reboot.view().tamperReason == TamperReason::NONE &&
           reboot.record().tamperReason == TamperReason::NONE);
}

void incompleteOkPresses()
{
    SafeFsm fsm;
    uint32_t now = 10;
    fsm.begin(now, {});
    drive(fsm, now, Input::None);
    assert(drive(fsm, now, Input::Ok) == Sound::Error);
    assert(fsm.record().attempts == 1 && fsm.view().denied);

    // The two entered positions match the PIN prefix. The empty positions must still fail.
    drive(fsm, now, Input::Encoder, 1);
    drive(fsm, now, Input::Right);
    drive(fsm, now, Input::Encoder, 5);
    assert(fsm.view().mask == 3);
    assert(drive(fsm, now, Input::Ok) == Sound::Error);
    assert(fsm.record().attempts == 2 && fsm.view().mask == 0 && fsm.view().denied);

    // Even when the empty position defaults to the correct digit zero, the mask must fail.
    drive(fsm, now, Input::Right);
    drive(fsm, now, Input::Encoder, 5);
    drive(fsm, now, Input::Right);
    drive(fsm, now, Input::Encoder, 3);
    drive(fsm, now, Input::Right);
    drive(fsm, now, Input::Encoder, 10);
    assert(fsm.view().mask == 14);
    assert(drive(fsm, now, Input::Ok) == Sound::Alarm);
    assert(fsm.record().attempts == 3 && fsm.view().state == SafeState::TAMPER_ALARM);
    assert(fsm.record().tamperReason == TamperReason::FAILED_ATTEMPTS);
}

void tamperReasons()
{
    Safety safety;
    assert(tamperReasonFor(Fault::Attempts) == TamperReason::FAILED_ATTEMPTS);
    assert(tamperReasonFor(Fault::OledDriver) == TamperReason::I2C_OLED);
    assert(tamperReasonFor(Fault::ImuData) == TamperReason::I2C_MPU);
    assert(tamperReasonFor(Fault::Bus) == TamperReason::I2C_MPU);
    safety.latch(Fault::Shock, tamperReasonFor(Fault::Shock));
    safety.latch(Fault::Adc, tamperReasonFor(Fault::Adc));
    assert(safety.tamperReason == TamperReason::SHOCK);
    safety.clearLatch();
    assert(safety.tamperReason == TamperReason::NONE);

    SafeFsm fsm;
    fsm.begin(0, {});
    fsm.fault(1, TamperReason::SHOCK);
    fsm.fault(2, TamperReason::LDR_WIRE);
    assert(fsm.view().tamperReason == TamperReason::SHOCK);
    for (const auto reason : {TamperReason::NONE, TamperReason::FAILED_ATTEMPTS, TamperReason::SHOCK,
                              TamperReason::I2C_OLED, TamperReason::I2C_MPU, TamperReason::LDR_WIRE})
    {
        Security saved = fsm.record();
        saved.tamperReason = reason;
        saved.baseline = 1000;
        Security restored;
        assert(StorageRecord_Unpack(StorageRecord_Pack(saved), restored) && saved == restored);
        SafeFsm reboot;
        reboot.begin(0, restored);
        assert(reboot.view().state == SafeState::TAMPER_ALARM && reboot.view().tamperReason == reason);
    }
    Security restored;
    assert(StorageRecord_Unpack(0x7203afffU, restored));
    assert(restored.tamper && restored.tamperReason == TamperReason::FAILED_ATTEMPTS);
    assert(!StorageRecord_Unpack(UINT32_MAX, restored));
    assert(StorageRecord_Unpack(StorageRecord_Pack(Security{}), restored));
    assert(!restored.tamper && restored.tamperReason == TamperReason::NONE);
}

void telemetryFaults()
{
    Snapshot snap;
    constexpr char topic[] = "techquest2026/smartsafe/team-11/status";
    char json[TelemetryJsonCapacity];
    assert(Telemetry_FormatJson(json, sizeof(json), snap, topic, false));
    assert(std::strstr(json, "\"tamper_reason\":\"NONE\",\"active_faults\":[]"));
    snap.safety.latch(Fault::Imu, TamperReason::I2C_MPU);
    snap.safety.active = static_cast<uint16_t>(Fault::Imu) | static_cast<uint16_t>(Fault::ImuData) |
                         static_cast<uint16_t>(Fault::Adc);
    snap.safe.restoredState = StoredState::Alarm;
    assert(Telemetry_FormatJson(json, sizeof(json), snap, topic, true));
    assert(std::strstr(json, "\"tamper_reason\":\"I2C_MPU\",\"active_faults\":[\"I2C_MPU\",\"LDR_WIRE\"]"));
    assert(std::strstr(json, "\"event\":\"power_restore\",\"restored_state\":\"TAMPER_ALARM\""));
    snap.safety.active = 0;
    assert(Telemetry_FormatJson(json, sizeof(json), snap, topic, false));
    assert(std::strstr(json, "\"tamper_reason\":\"I2C_MPU\",\"active_faults\":[]"));
    snap.safety.active = UINT16_MAX;
    snap.safe.lastUnlockMethod = UnlockMethod::PinAndLdr;
    snap.angle = INT16_MIN;
    snap.sensors.ldr.average = INT16_MAX;
    assert(Telemetry_FormatJson(json, sizeof(json), snap, topic, true));
    assert(!Telemetry_FormatJson(json, std::strlen(json), snap, topic, true));
}

void restoreUnlocked()
{
    SafeFsm fsm;
    Security saved;
    saved.state = StoredState::Unlocked;
    constexpr uint32_t boot = 100;
    fsm.begin(boot, saved);
    assert(fsm.view().state == SafeState::UNLOCKED && fsm.view().restoredState == StoredState::Unlocked);
    assert(fsm.view().lastUnlockMethod == UnlockMethod::None);
    FsmConditions cold;
    cold.storageReady = true;
    fsm.step(boot + Cfg::UnlockDurationMs - 1, cold, {}, FixturePin);
    assert(fsm.record().state == StoredState::Unlocked);
    fsm.step(boot + Cfg::UnlockDurationMs, cold, {}, FixturePin);
    assert(fsm.view().state == SafeState::UNLOCKED && fsm.record().state == StoredState::Locked);
    fsm.step(boot + Cfg::UnlockDurationMs + 1, cold, {}, FixturePin);
    assert(fsm.view().state == SafeState::IDLE);

    fsm.begin(boot, saved);
    fsm.fault(boot + 1); // A startup fault supersedes the restored state.
    assert(fsm.view().state == SafeState::TAMPER_ALARM && fsm.record().tamper);
    assert(fsm.view().restoredState == StoredState::Unlocked);

    saved.tamper = true;
    fsm.begin(boot, saved);
    assert(fsm.view().state == SafeState::TAMPER_ALARM);
    assert(fsm.view().restoredState == StoredState::Alarm && fsm.record().state == StoredState::Alarm);
}
void light()
{
    LdrFilter filter;
    uint32_t now = UINT32_MAX - 600;
    const auto sample = [&](unsigned value) { filter.sample(value, now += Cfg::LdrIntervalMs); };
    for (unsigned i = 0; i < 50; ++i)
        sample(1000);
    assert(filter.source() == BaselineSource::Live && filter.baseline() == 1000);
    filter.arm(true);
    for (unsigned i = 0; i < 8; ++i)
        sample(1650);
    assert(filter.qualifying() && !filter.qualified());
    for (unsigned i = 0; i < 24; ++i)
        sample(1650);
    assert(!filter.qualified());
    sample(1650);
    assert(filter.qualified());
    for (unsigned i = 0; i < 8; ++i)
        sample(1500);
    assert(filter.qualified());
    filter.arm(true);
    assert(!filter.qualified());
    sample(0);
    sample(4095);
    assert(!filter.lineFault());
    sample(0);
    assert(filter.lineFault() && !filter.qualified());
    for (unsigned i = 0; i < 3; ++i)
        sample(1000);
    assert(!filter.lineFault() && filter.lineHealthy());
}
void calibrationFallbacks()
{
    for (const auto expected : {BaselineSource::Stored, BaselineSource::Default,
                                BaselineSource::Missing})
    {
        LdrFilter ldr;
        ldr.setFallbacks(expected == BaselineSource::Stored ? 1200 : -1,
                         expected == BaselineSource::Default ? 1400 : -1);
        for (unsigned i = 0; i < 150; ++i)
            ldr.sample(i % 2 ? 2000 : 800, i * 20);
        assert(ldr.source() == expected);
        assert(ldr.showFallbackNotice() == (expected != BaselineSource::Missing));
        const uint32_t retry = 149 * 20 + Cfg::LdrRecalIntervalMs;
        for (unsigned i = 0; i < Cfg::LdrCalibrationSamples; ++i)
            ldr.sample(1000, retry + i * Cfg::LdrIntervalMs, true);
        assert(ldr.source() == BaselineSource::Live && ldr.baseline() == 1000);
        assert(!ldr.showFallbackNotice());
    }
    assert(!LdrFilter::validBaseline(3800)); // The configured margin must fit below the rail.
}

void backgroundCalibrationGuards()
{
    LdrFilter ldr;
    ldr.setFallbacks(1000, -1);
    uint32_t now = UINT32_MAX - 10000;
    const auto sample = [&](uint16_t raw, bool eligible) {
        now += Cfg::LdrIntervalMs;
        ldr.sample(raw, now, eligible);
    };
    for (unsigned i = 0; i < 150; ++i)
        sample(i % 2 ? 2000 : 800, true);
    assert(ldr.source() == BaselineSource::Stored && ldr.baseline() == 1000);
    assert(ldr.showFallbackNotice());
    const uint32_t fallback = now;
    ldr.sample(900, fallback + Cfg::LdrFallbackNoticeMs - 1, true);
    assert(ldr.showFallbackNotice());
    ldr.sample(900, fallback + Cfg::LdrFallbackNoticeMs, true);
    assert(!ldr.showFallbackNotice());

    now = fallback + Cfg::LdrRecalIntervalMs;
    for (unsigned i = 0; i < 60; ++i)
        sample(900, false);
    assert(ldr.source() == BaselineSource::Stored);
    ldr.arm(true);
    for (unsigned i = 0; i < 60; ++i)
        sample(900, true);
    assert(ldr.source() == BaselineSource::Stored && ldr.baseline() == 1000);
    ldr.arm(false);
    const int low = ldr.baseline() + Cfg::LdrMargin - Cfg::LdrHysteresis;
    for (unsigned i = 0; i < 60; ++i)
        sample(low + 1, true);
    assert(ldr.source() == BaselineSource::Stored && ldr.baseline() == 1000);

    for (unsigned i = 0; i < Cfg::LdrAverageSamples; ++i)
        sample(900, false);
    for (unsigned i = 0; i < Cfg::LdrCalibrationSamples / 2; ++i)
        sample(900, true);
    sample(low + 1, true); // Abort even before a short spike raises the moving average.
    now += Cfg::LdrRecalIntervalMs;
    for (unsigned i = 0; i < Cfg::LdrAverageSamples; ++i)
        sample(900, false);
    for (unsigned i = 1; i < Cfg::LdrCalibrationSamples; ++i)
        sample(900, true);
    assert(ldr.source() == BaselineSource::Stored);
    sample(900, true);
    assert(ldr.source() == BaselineSource::Live && ldr.baseline() == 900);
}

void calibrationSpread()
{
    LdrFilter ldr;
    for (unsigned i = 0; i < Cfg::LdrCalibrationSamples; ++i)
        ldr.sample(i % 2 ? 1100 : 900, i * Cfg::LdrIntervalMs);
    assert(ldr.source() == BaselineSource::Live && ldr.baseline() == 1000);
}

void rgbColors()
{
    constexpr uint32_t now = 500;
    SafeFsm fsm;
    Security saved;
    saved.state = StoredState::Unlocked;
    fsm.begin(now, saved);
    Snapshot snapshot;
    snapshot.safe = fsm.view();
    assert(snapshot.safe.booting && snapshot.sensors.warming &&
           snapshot.sensors.ldr.source == BaselineSource::Calibrating);
    assert(Rgb_ColorFor(snapshot, now) == 0x00ff00);

    saved.tamper = true;
    fsm.begin(now, saved);
    snapshot.safe = fsm.view();
    assert(Rgb_ColorFor(snapshot, now) == 0xff0000);
    assert(Rgb_ColorFor(snapshot, now + 125) == 0x0000ff);

    snapshot.safe.state = SafeState::PIN_ENTRY;
    assert(Rgb_ColorFor(snapshot, now) == 0x0000ff);
    snapshot.safe.state = SafeState::AMBIENT_CHECK;
    assert(Rgb_ColorFor(snapshot, now) == 0xffff00);

    snapshot.safe.state = SafeState::UNLOCKED;
    snapshot.safety.latched = static_cast<uint16_t>(Fault::Adc);
    assert(Rgb_ColorFor(snapshot, now) == 0xff0000);
    snapshot.safety.latched = 0;
    snapshot.safe.state = SafeState::IDLE;
    assert(Rgb_ColorFor(snapshot, now) == 0x400000);
    snapshot.sensors.warming = false;
    snapshot.wifiConnected = true;
    assert(Rgb_ColorFor(snapshot, now) == 0x400000);
#if WIFI_MODULE
    snapshot.wifiConnected = false;
    assert(Rgb_ColorFor(snapshot, now) == 0xff00ff);
    assert(Rgb_ColorFor(snapshot, now + 500) == 0);
#endif
}
}

int main()
{
    pinAndRelock();
    cancelPendingUnlock();
    failuresAndRecovery();
    incompleteOkPresses();
    tamperReasons();
    telemetryFaults();
    restoreUnlocked();
    light();
    calibrationFallbacks();
    backgroundCalibrationGuards();
    calibrationSpread();
    rgbColors();
    std::puts("PASS PIN-01, PIN-02, FSM-01, FSM-02, ALARM-01, TAMPER-01, JSON-01, RESTORE-01, LDR-01, LDR-02, LDR-03, LDR-04, RGB-01");
}
