#pragma once
#include <stdint.h>
namespace ImuPins { constexpr uint8_t Interrupt = 23; }
constexpr uint8_t ImuAddress = 0x68;

struct ImuStatus
{
    uint8_t whoAmI = 0;
    bool initialized = false;
    bool communicating = false;
    float accelG = 0;
    float gyroDps = 0;
    bool motion = false;
    bool quiet = false;
};

bool Imu_Begin();
void Imu_Update(bool monitorMotion);
void Imu_Invalidate();
ImuStatus Imu_Status();
bool Imu_Start();
