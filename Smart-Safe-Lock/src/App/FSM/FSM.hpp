#pragma once
#include "../Types.hpp"

struct FsmConditions
{
    bool enabled = false, present = false, sensorsReady = false, storageReady = false;
    bool qualified = false;
    bool alarmHealthy = false, alarmCleared = false;
};
class SafeFsm
{
public:
    void begin(uint32_t now, Security restored);
    Sound step(uint32_t now, const FsmConditions &conditions, InputEvent event, const char *pin);
    void fault(uint32_t now, TamperReason reason = TamperReason::NONE);
    void confirmLatchedReason(TamperReason reason);
    const SafeView &view() const { return ui; }
    const Security &record() const { return security; }
    uint32_t ldrSession() const { return ui.state == SafeState::AMBIENT_CHECK ? session : 0; }
    uint32_t changedAt() const { return since; }
    void baseline(int16_t value) { security.baseline = value; }

private:
    void enter(SafeState state, uint32_t now);
    void clearEditor();
    Sound deny(uint32_t now);
    Sound edit(uint32_t now, InputEvent event, const char *pin);
    SafeView ui;
    Security security;
    uint8_t digits[4] = {};
    uint32_t since = 0, activity = 0, deniedAt = 0, session = 0;
};

void Fsm_Begin(uint32_t now, Security restored);
bool Fsm_Start();
