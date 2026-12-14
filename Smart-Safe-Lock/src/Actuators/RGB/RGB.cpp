#include "RGB.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>

namespace
{
constexpr uint8_t pins[] = {RgbPins::Red, RgbPins::Green, RgbPins::Blue};
uint32_t applied;
bool reportedWriteFailure;

void applyColor(uint32_t color)
{
    bool success = true;
    for (unsigned i = 0; i < 3; ++i)
    {
        const uint8_t level = (color >> (16 - 8 * i)) & 0xff;
        const uint8_t duty = Cfg::RgbCommonAnode ? 255 - level : level;
        // Arduino-ESP32 can report 256 for 8-bit full-on duty.
        const uint32_t actual = color == applied ? ledcRead(pins[i]) : UINT32_MAX;
        if (actual != duty && !(duty == 255 && actual == 256) && !ledcWrite(pins[i], duty))
            success = false;
    }
    applied = success ? color : UINT32_MAX;
    if (!success && !reportedWriteFailure)
    {
        Serial.println("[RGB] PWM write failed; retrying");
        reportedWriteFailure = true;
    }
}

void task(void *)
{
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        const uint32_t now = millis();
        applyColor(Rgb_ColorFor(Comm_Read(), now));
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::RgbIntervalMs));
    }
}
}

bool Rgb_Start()
{
    // Channels 4 and 5 share the same 5 kHz timer. Channel 6 uses timer 3.
    unsigned attached = 0;
    while (attached < 3 && ledcAttachChannel(pins[attached], 5000, 8, 4 + attached))
        ++attached;
    if (attached == 3)
    {
        // Startup has already published the restored FSM view.
        applied = UINT32_MAX;
        applyColor(Rgb_ColorFor(Comm_Read(), millis()));
        if (Sch_Start("RGB", task, 2048, 1, 0))
            return true;
    }
    while (attached)
        ledcDetach(pins[--attached]);
    return false;
}
