#include "LDR.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include "../../Watchdog/Watchdog.hpp"
#include <Arduino.h>

namespace
{
LdrFilter filter;

void task(void *)
{
    uint32_t session = 0;
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        const auto raw = analogRead(LdrPins::Analog);
        const auto snapshot = Comm_Read();
        const uint32_t next = Comm_LdrSession();
        if (next != session)
        {
            session = next;
            filter.arm(session != 0);
        }
        const bool allowRecalibration = !snapshot.safety.latched &&
            (snapshot.safe.state == SafeState::IDLE || snapshot.safe.state == SafeState::PIN_ENTRY);
        filter.sample(raw, millis(), allowRecalibration);
        const LdrView view = {filter.source(), static_cast<int16_t>(filter.average()),
                              static_cast<int16_t>(filter.baseline()), session, filter.qualified(),
                              filter.lineHealthy(), filter.lineFault(), filter.showFallbackNotice()};
        Comm_Ldr(view);
        // A short confirmed fault must survive recovery before the watchdog's next bus poll.
        Watchdog_ObserveAdc(view.fault);
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::LdrIntervalMs));
    }
}
}

void Ldr_Begin(uint32_t, int storedBaseline)
{
    pinMode(LdrPins::Analog, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(LdrPins::Analog, ADC_11db);
    filter.setFallbacks(storedBaseline, Cfg::DefaultLdrBaseline);
}
bool Ldr_Start() { return Sch_Start("LDR", task, 2304, 5, 1); }
