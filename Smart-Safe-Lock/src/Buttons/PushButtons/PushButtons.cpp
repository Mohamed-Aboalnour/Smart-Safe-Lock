#include "PushButtons.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>

namespace
{
struct Button
{
    uint8_t pin;
    Input shortPress, hold;
    uint32_t holdMs;
    uint32_t changed = 0, pressed = 0;
    bool raw = false, stable = false, consumed = false;

    void update(uint32_t now)
    {
        const bool down = digitalRead(pin) == LOW;
        if (down != raw)
        {
            raw = down;
            changed = now;
            if (raw)
                Comm_InputActivity(now);
        }
        if (raw != stable && now - changed >= Cfg::EncoderDebounceMs)
        {
            stable = raw;
            if (stable)
            {
                pressed = changed;
                consumed = false;
            }
            else if (!consumed)
            {
                const Input type = holdMs && changed - pressed >= holdMs ? hold : shortPress;
                Comm_Input({type, 0, now, pressed});
            }
        }
        if (stable && raw && !consumed && holdMs && now - pressed >= holdMs)
        {
            consumed = true;
            Comm_Input({hold, 0, now, pressed});
        }
    }
};
Button buttons[] = {
    {PushButtonPins::Left, Input::Left, Input::LeftHold, Cfg::LeftHoldMs},
    {PushButtonPins::Ok, Input::Ok, Input::None, 0},
    {PushButtonPins::Right, Input::Right, Input::None, 0}
};

void task(void *)
{
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        const uint32_t now = millis();
        for (auto &button : buttons)
            button.update(now);
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::ButtonIntervalMs));
    }
}
}
void PushButtons_Begin()
{
    for (auto &button : buttons)
    {
        pinMode(button.pin, INPUT_PULLUP);
        button.raw = button.stable = button.consumed = digitalRead(button.pin) == LOW;
    }
}
bool PushButtons_Start() { return Sch_Start("PushButtons", task, 2304, 5, 1); }
