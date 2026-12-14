#pragma once
#include <stdint.h>

class DeviceWatch
{
public:
    void sample(bool responded);
    bool healthy() const { return ack && misses == 0; }
    bool fault() const;
private:
    uint8_t misses = 0;
    bool ack = false;
};

struct WatchStatus
{
    DeviceWatch oled;
    DeviceWatch imu;
};

void Watchdog_ObserveAdc(bool fault);
bool Watchdog_Start();
