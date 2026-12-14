#pragma once
#include <stdint.h>
#include "../../App/Types.hpp"
namespace LdrPins { constexpr uint8_t Analog = 34; }

class LdrFilter
{
public:
    static bool validBaseline(int baseline);
    void sample(uint16_t raw, uint32_t now, bool allowRecalibration = false);
    void setFallbacks(int stored, int configured);
    void arm(bool enabled);
    bool lineFault() const;
    bool lineHealthy() const;
    bool qualifying() const { return timing; }
    bool qualified() const { return passed; }
    int average() const;
    int baseline() const { return reference; }
    BaselineSource source() const { return origin; }
    bool showFallbackNotice() const { return fallbackNotice; }

private:
    void calibrate(uint16_t raw, bool valid, uint32_t now);
    void resetCalibration();
    int storedBaseline = -1;
    int defaultBaseline = -1;
    int reference = -1;
    BaselineSource origin = BaselineSource::Calibrating;
    uint32_t sum = 0, squares = 0, rolling = 0, highSince = 0;
    uint32_t lastRecalibration = 0;
    uint16_t samples[8] = {};
    uint8_t index = 0, filled = 0, bad = 0, good = 0, count = 0, attempts = 0;
    bool calibrationClean = true, armed = false, timing = false, passed = false;
    bool fallbackNotice = false;
};

void Ldr_Begin(uint32_t now, int storedBaseline);
bool Ldr_Start();
