#include "FSM.hpp"
#include "../../CFG.h"

void SafeFsm::clearEditor()
{
    for (auto &digit : digits)
        digit = 0;
    ui.mask = ui.cursor = 0;
    ui.selected = SafeView::EmptyDigit;
}

void SafeFsm::enter(SafeState state, uint32_t now)
{
    ui.state = state;
    since = activity = now;
    ui.denied = false;
    clearEditor();
    ui.alarmRemainingMs = state == SafeState::TAMPER_ALARM ? Cfg::TamperAlarmMs : 0;
    if (state != SafeState::TAMPER_ALARM)
        ui.tamperReason = TamperReason::NONE;
    if (state == SafeState::AMBIENT_CHECK && ++session == 0)
        ++session;
}

void SafeFsm::begin(uint32_t now, Security restored)
{
    security = restored;
    ui.lastUnlockMethod = UnlockMethod::None;
    if (restored.tamper)
        security.state = StoredState::Alarm;
    ui.restoredState = security.state;
    enter(security.state == StoredState::Alarm ? SafeState::TAMPER_ALARM :
          security.state == StoredState::Unlocked ? SafeState::UNLOCKED : SafeState::IDLE, now);
    if (ui.state == SafeState::TAMPER_ALARM)
        ui.tamperReason = security.tamperReason;
    ui.attempts = security.attempts;
}
void SafeFsm::fault(uint32_t now, TamperReason reason)
{
    if (ui.state != SafeState::TAMPER_ALARM)
    {
        enter(SafeState::TAMPER_ALARM, now);
        ui.tamperReason = reason;
    }
    else if (!security.tamper)
        security.attempts = ui.attempts;
    security.state = StoredState::Alarm;
    security.tamper = true;
    security.tamperReason = ui.tamperReason;
}

void SafeFsm::confirmLatchedReason(TamperReason reason)
{
    ui.tamperReason = reason;
    if (security.tamper)
        security.tamperReason = reason;
}
Sound SafeFsm::deny(uint32_t now)
{
    if (++security.attempts >= Cfg::MaxFailedAttempts)
    {
        fault(now, TamperReason::FAILED_ATTEMPTS);
        return Sound::Alarm;
    }
    if (ui.state != SafeState::PIN_ENTRY)
        enter(SafeState::PIN_ENTRY, now);
    else
    {
        clearEditor();
        activity = now;
    }
    deniedAt = now;
    ui.denied = true;
    return Sound::Error;
}
Sound SafeFsm::edit(uint32_t now, InputEvent event, const char *pin)
{
    if (event.type == Input::None)
        return Sound::None;
    activity = now;
    ui.denied = false;
    switch (event.type)
    {
        case Input::Left:
            if (ui.cursor > 0)
                --ui.cursor;
            break;
        case Input::Right:
            if (ui.cursor < Cfg::PIN_LENGTH - 1)
                ++ui.cursor;
            break;
        case Input::LeftHold:
            clearEditor();
            break;
        case Input::Encoder:
        {
            const auto bit = 1U << ui.cursor;
            int steps = event.detents;
            auto &digit = digits[ui.cursor];
            if (!(ui.mask & bit))
            {
                ui.mask |= bit;
                digit = 0;
                steps -= steps > 0 ? 1 : -1;
            }
            digit = (digit + steps % 10 + 10) % 10;
            break;
        }
        case Input::Ok:
        {
            const unsigned fullMask = (1U << Cfg::PIN_LENGTH) - 1;
            unsigned difference = fullMask ^ ui.mask;
            for (unsigned i = 0; i < Cfg::PIN_LENGTH; ++i)
                difference |= digits[i] ^ (pin[i] - '0');
            if (difference)
                return deny(now);
            enter(SafeState::AMBIENT_CHECK, now);
            break;
        }
        default:
            break;
    }
    ui.selected = (ui.mask & (1U << ui.cursor)) ? digits[ui.cursor] : SafeView::EmptyDigit;
    return Sound::Click;
}
Sound SafeFsm::step(uint32_t now, const FsmConditions &c, InputEvent event, const char *pin)
{
    ui.booting = !c.sensorsReady;
    if (ui.denied && now - deniedAt >= 1500)
        ui.denied = false;

    Sound sound = Sound::None;
    switch (ui.state)
    {
        case SafeState::TAMPER_ALARM:
        {
            const uint32_t elapsed = now - since;
            ui.alarmRemainingMs = elapsed < Cfg::TamperAlarmMs ? Cfg::TamperAlarmMs - elapsed : 0;
            if (ui.alarmRemainingMs == 0 && c.alarmHealthy && c.storageReady)
            {
                if (c.alarmCleared)
                    enter(SafeState::IDLE, now);
                else if (security.tamper)
                {
                    security.state = StoredState::Locked;
                    security.tamper = false;
                    security.tamperReason = TamperReason::NONE;
                    security.attempts = 0;
                }
            }
            break;
        }
        case SafeState::UNLOCKED:
            if (security.state == StoredState::Locked)
            {
                if (c.storageReady)
                    enter(SafeState::IDLE, now);
            }
            else if (event.type == Input::Ok || now - since >= Cfg::UnlockDurationMs)
            {
                security.state = StoredState::Locked;
                if (event.type == Input::Ok)
                    sound = Sound::Click;
            }
            break;
        case SafeState::IDLE:
            if (c.enabled && c.present && c.sensorsReady && c.storageReady)
                enter(SafeState::PIN_ENTRY, now);
            break;
        case SafeState::PIN_ENTRY:
        case SafeState::AMBIENT_CHECK:
            // Storage can acknowledge a pending unlock after presence or sensor readiness expires.
            if (!c.present || !c.enabled || !c.sensorsReady)
            {
                security.state = StoredState::Locked;
                enter(SafeState::IDLE, now);
            }
            else if (ui.state == SafeState::AMBIENT_CHECK && security.state == StoredState::Unlocked)
            {
                if (c.storageReady)
                {
                    enter(SafeState::UNLOCKED, now);
                    ui.lastUnlockMethod = UnlockMethod::PinAndLdr;
                    sound = Sound::Success;
                }
            }
            else if (ui.state == SafeState::PIN_ENTRY)
            {
                if (now - activity >= Cfg::PinInactivityMs)
                {
                    activity = now;
                    clearEditor();
                }
                if (c.storageReady)
                    sound = edit(now, event, pin);
            }
            else if (now - since >= Cfg::AmbientTimeoutMs)
                sound = deny(now);
            else if (c.qualified && c.sensorsReady && c.storageReady)
            {
                security.attempts = 0;
                security.state = StoredState::Unlocked;
            }
            break;
    }
    if (ui.state != SafeState::TAMPER_ALARM || security.tamper)
        ui.attempts = security.attempts;
    return sound;
}
