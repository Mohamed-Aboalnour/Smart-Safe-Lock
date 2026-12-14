#include "Watchdog.hpp"
#include "../CFG.h"
#include "../App/Communication/Communication.hpp"
#include "../SchMgr/SchMgr.hpp"
#include "../Oled/Oled.hpp"
#include "../SchMgr/I2c.hpp"
#include "../Sensors/IMU/IMU.hpp"
#include <Arduino.h>

namespace
{
WatchStatus status;
}

void DeviceWatch::sample(bool responded)
{
    ack = responded;
    if (responded)
        misses = 0;
    else if (misses < Cfg::I2cFaultChecks)
        ++misses;
}
bool DeviceWatch::fault() const { return misses >= Cfg::I2cFaultChecks; }

void Watchdog_ObserveAdc(bool fault)
{
    Comm_Fault(Fault::Adc, fault);
}

namespace
{
void pollBus()
{
    if (Cfg::OledEnabled)
        status.oled.sample(I2c_Probe(OledAddress));
    if (Cfg::ImuEnabled)
        status.imu.sample(I2c_Probe(ImuAddress));
}

void task(void *)
{
    TickType_t tick = xTaskGetTickCount();
    uint32_t lastRestart = millis() - 1000;
    for (;;)
    {
        const uint32_t now = millis();
        pollBus();
        Comm_Fault(Fault::Oled, status.oled.fault());
        Comm_Fault(Fault::Imu, status.imu.fault());
        Comm_Checks(status.oled.healthy(), status.imu.healthy());
        const bool bothFailed = status.oled.fault() && status.imu.fault();
        if ((bothFailed || (Comm_Read().safety.active & static_cast<uint16_t>(Fault::Bus))) &&
            now - lastRestart >= 1000)
        {
            lastRestart = now;
            Comm_Fault(Fault::Bus, !I2c_Restart());
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::WatchdogIntervalMs));
    }
}
}
bool Watchdog_Start() { return Sch_Start("Watchdog", task, 3072, 7, 1); }
