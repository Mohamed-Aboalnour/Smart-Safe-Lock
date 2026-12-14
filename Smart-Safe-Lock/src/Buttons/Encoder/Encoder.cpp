#include "Encoder.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>
#include <driver/gpio.h>

namespace
{
DRAM_ATTR const int8_t transitions[] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t worker;
volatile int16_t movement;
volatile uint8_t phase;

uint8_t IRAM_ATTR readPhase()
{
    return (gpio_get_level(static_cast<gpio_num_t>(EncoderPins::A)) << 1) |
            gpio_get_level(static_cast<gpio_num_t>(EncoderPins::B));
}
void IRAM_ATTR onChange()
{
    portENTER_CRITICAL_ISR(&mux);
    const uint8_t next = readPhase();
    const int16_t sum = movement + transitions[(phase << 2) | next];
    if (sum >= -120 && sum <= 120)
        movement = sum;
    phase = next;
    portEXIT_CRITICAL_ISR(&mux);
    BaseType_t wake = pdFALSE;
    vTaskNotifyGiveFromISR(worker, &wake);
    if (wake)
        portYIELD_FROM_ISR();
}
void IRAM_ATTR onSwitch()
{
    BaseType_t wake = pdFALSE;
    vTaskNotifyGiveFromISR(worker, &wake);
    if (wake)
        portYIELD_FROM_ISR();
}
void task(void *)
{
    worker = xTaskGetCurrentTaskHandle();
    phase = readPhase();
    bool stable = digitalRead(EncoderPins::Switch) == LOW;
    bool raw = stable, requireRelease = stable;
    uint32_t changed = millis(), began = changed;
    int16_t remainder = 0;
    attachInterrupt(EncoderPins::A, onChange, CHANGE);
    attachInterrupt(EncoderPins::B, onChange, CHANGE);
    attachInterrupt(EncoderPins::Switch, onSwitch, CHANGE);

    for (;;)
    {
        const uint32_t now = millis();
        portENTER_CRITICAL(&mux);
        const int16_t delta = movement;
        movement = 0;
        portEXIT_CRITICAL(&mux);
        remainder += Cfg::EncoderReverse ? -delta : delta;
        const int8_t detents = remainder / Cfg::EncoderStepsPerDetent;
        remainder %= Cfg::EncoderStepsPerDetent;
        if (detents)
            Comm_Input({Input::Encoder, detents, now, now});

        const bool down = digitalRead(EncoderPins::Switch) == LOW;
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
                began = changed;
            else
            {
                if (!requireRelease && changed - began < Cfg::LeftHoldMs)
                    Comm_Input({Input::Right, 0, now, began});
                requireRelease = false;
            }
        }
        ulTaskNotifyTake(pdTRUE, raw == stable ? portMAX_DELAY :
                         pdMS_TO_TICKS(Cfg::EncoderDebounceMs));
    }
}
}
void Encoder_Begin()
{
    pinMode(EncoderPins::A, INPUT_PULLUP);
    pinMode(EncoderPins::B, INPUT_PULLUP);
    pinMode(EncoderPins::Switch, INPUT_PULLUP);
}
bool Encoder_Start() { return Sch_Start("Encoder", task, 2304, 5, 1); }
