#include "I2c.hpp"
#include "../CFG.h"
#include <Wire.h>
#include <freertos/semphr.h>

namespace
{
SemaphoreHandle_t busMutex;
bool startBus()
{
    if (!Wire.begin(I2cPins::Sda, I2cPins::Scl, Cfg::I2cClockHz))
        return false;
    Wire.setTimeOut(Cfg::I2cTimeoutMs);
    return true;
}
}

I2cGuard::I2cGuard() : held(busMutex && xSemaphoreTake(busMutex, pdMS_TO_TICKS(25)) == pdTRUE) {}
I2cGuard::~I2cGuard() { if (held) xSemaphoreGive(busMutex); }

bool I2c_Begin()
{
    busMutex = xSemaphoreCreateMutex();
    return busMutex && startBus();
}

bool I2c_Restart()
{
    const I2cGuard guard;
    if (!guard)
        return false;
    Wire.end();
    return startBus();
}

bool I2c_Probe(uint8_t address)
{
    const I2cGuard guard;
    if (!guard)
        return false;
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
}
