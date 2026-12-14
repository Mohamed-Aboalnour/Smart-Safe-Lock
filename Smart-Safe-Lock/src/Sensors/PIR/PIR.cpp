#include "PIR.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>

namespace
{
uint32_t boot, lastHigh;
bool warming = true;
bool present;
}

void Pir_Begin(uint32_t now)
{
    pinMode(PirPins::Out, INPUT);
    boot = now;
}

void Pir_Update(uint32_t now)
{
    if (warming)
    {
        if (now - boot < Cfg::PirWarmupMs)
            return;
        warming = false;
    }
    if (digitalRead(PirPins::Out) == HIGH)
    {
        lastHigh = now;
        present = true;
    }
    if (present && now - lastHigh >= Cfg::PirPresenceMs)
        present = false;
}

bool Pir_Warming(uint32_t now)
{
    return warming && now - boot < Cfg::PirWarmupMs;
}

bool Pir_Present(uint32_t now)
{
    return present && now - lastHigh < Cfg::PirPresenceMs;
}

namespace
{
void task(void *)
{
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        const uint32_t now = millis();
        Pir_Update(now);
        Comm_Pir(Pir_Present(now), Pir_Warming(now));
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::PirIntervalMs));
    }
}
}
bool Pir_Start() { return Sch_Start("PIR", task, 2048, 5, 1); }
