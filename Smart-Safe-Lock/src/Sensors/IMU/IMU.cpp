#include "IMU.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/I2c.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

namespace
{
ImuStatus status;

struct IgnoreWindow
{
    uint32_t started = 0;
    bool seen = false;
    bool suppressed = false;

    bool active(bool valid, uint32_t timestamp, uint32_t now, uint32_t duration)
    {
        if (valid && (!seen || timestamp != started))
        {
            started = timestamp;
            seen = suppressed = true;
        }
        if (suppressed && now - started >= duration)
            suppressed = false;
        return suppressed;
    }
};

#if SMART_SAFE_LOCK_IMU_DEBUG
void printPeaks(uint32_t now)
{
    static uint32_t lastPrint;
    static float accelPeak;
    static bool sampled;
    if (status.communicating)
    {
        sampled = true;
        accelPeak = fmaxf(accelPeak, status.accelG);
    }
    if (now - lastPrint < 1000)
        return;
    lastPrint = now;
    if (sampled)
        Serial.printf("[IMU] peak total acceleration=%.3f g\n", accelPeak);
    else
        Serial.println("[IMU] No valid samples in the last second");
    sampled = false;
    accelPeak = 0;
}
#endif

bool writeRegister(uint8_t address, uint8_t value)
{
    const I2cGuard guard;
    if (!guard)
        return false;
    Wire.beginTransmission(ImuAddress);
    Wire.write(address);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool readRegisters(uint8_t address, uint8_t *out, uint8_t count)
{
    const I2cGuard guard;
    if (!guard)
        return false;
    Wire.beginTransmission(ImuAddress);
    Wire.write(address);
    if (Wire.endTransmission(false) || Wire.requestFrom(ImuAddress, count) != count)
        return false;
    for (uint8_t i = 0; i < count; ++i)
        out[i] = Wire.read();
    return true;
}

int16_t word(const uint8_t *p)
{
    return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}
float magnitude(const uint8_t *p, float units)
{
    const float x = word(p), y = word(p + 2), z = word(p + 4);
    return sqrtf(x * x + y * y + z * z) / units;
}
}

bool Imu_Begin()
{
    uint8_t id = 0;
    status.motion = false;
    status.quiet = false;
    const bool detected = readRegisters(0x75, &id, 1);
    status.whoAmI = id;
    static int lastLoggedId = -1;
    if (detected && id != lastLoggedId)
    {
        Serial.printf("IMU WHO_AM_I=0x%02X\n", static_cast<unsigned>(id));
        lastLoggedId = id;
    }

    bool accepted = false;
    for (const uint8_t supported : Cfg::ImuAcceptedIds)
        accepted |= id == supported;

    status.initialized = detected && accepted &&
        writeRegister(0x6b, 0x01) && // Wake with gyro clock.
        writeRegister(0x1a, 0x01) && // Gyro DLPF and, on MPU-6050, accelerometer DLPF.
        writeRegister(0x1b, 0x08) && // Gyroscope +/-500 dps.
        writeRegister(0x1c, 0x08) && // Accelerometer +/-4 g.
        (id != Cfg::ImuMpu6500Id || writeRegister(0x1d, 0x01)); // MPU-6500 accelerometer DLPF.
    status.communicating = false; // Require a successful measurement before declaring recovery.
    return status.initialized;
}

void Imu_Update(bool monitorMotion)
{
    status.motion = false;
    if (!status.initialized)
    {
        status.quiet = false;
        return;
    }

    uint8_t sample[14];
    status.communicating = readRegisters(0x3b, sample, sizeof(sample));
    if (!status.communicating)
    {
        status.quiet = false;
        return;
    }

    status.accelG = magnitude(sample, 8192.0f);
    status.gyroDps = magnitude(sample + 8, 65.5f);
    const bool shock = status.accelG > Cfg::ImuShockG;
    status.quiet = !shock;
    status.motion = monitorMotion && shock;
}

void Imu_Invalidate()
{
    status.initialized = status.communicating = status.motion = status.quiet = false;
}

ImuStatus Imu_Status() { return status; }

namespace
{
void task(void *)
{
    uint32_t lastRetry = millis() - 250;
    unsigned misses = 0;
    IgnoreWindow servoWindow, inputWindow;
    TickType_t tick = xTaskGetTickCount();
    for (;;)
    {
        const auto snapshot = Comm_Read();
        const uint32_t now = millis();
        const bool servoSuppressed = servoWindow.active(snapshot.moved, snapshot.servoMoved, now, Cfg::ImuServoIgnoreMs);
        const bool inputSuppressed = inputWindow.active(snapshot.hasInput, snapshot.lastInput, now, Cfg::ImuInputIgnoreMs);

        if (!snapshot.sensors.imuAck)
            Imu_Invalidate();
        else if (!status.initialized && now - lastRetry >= 250)
        {
            lastRetry = now;
            if (!Imu_Begin())
                Comm_Fault(Fault::ImuData, true);
        }
        else if (status.initialized)
        {
            Imu_Update(!servoSuppressed && !inputSuppressed && snapshot.safe.state != SafeState::UNLOCKED);
            if (status.communicating)
            {
                misses = 0;
                Comm_Fault(Fault::ImuData, false);
            }
            else if (++misses >= 2)
            {
                Imu_Invalidate();
                Comm_Fault(Fault::ImuData, true);
            }
        }
        const auto latest = Comm_Read();
        // An input, servo move or unlock can arrive while the I2C transfer is in flight.
        const uint32_t finished = millis();
        const bool servoActive = servoWindow.active(latest.moved, latest.servoMoved, finished, Cfg::ImuServoIgnoreMs);
        const bool inputActive = inputWindow.active(latest.hasInput, latest.lastInput, finished, Cfg::ImuInputIgnoreMs);
        if (servoActive || inputActive || latest.safe.state == SafeState::UNLOCKED)
            status.motion = false;
        Comm_Fault(Fault::Shock, status.motion);
        Comm_Imu(status.initialized && status.communicating, status.motion, status.quiet);
#if SMART_SAFE_LOCK_IMU_DEBUG
        printPeaks(finished);
#endif
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(Cfg::ImuShockIntervalMs));
    }
}
}
bool Imu_Start() { return Sch_Start("IMU", task, 4096, 5, 1); }
