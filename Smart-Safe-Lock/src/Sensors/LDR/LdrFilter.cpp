#include "LDR.hpp"
#include "../../CFG.h"

bool LdrFilter::validBaseline(int baseline)
{
    return baseline >= Cfg::LdrBaselineMin && baseline <= Cfg::LdrBaselineMax &&
           baseline + Cfg::LdrMargin < Cfg::AdcFaultHigh &&
           baseline + Cfg::LdrMargin - Cfg::LdrHysteresis > Cfg::AdcFaultLow;
}

void LdrFilter::setFallbacks(int stored, int configured)
{
    storedBaseline = stored;
    defaultBaseline = configured;
}

void LdrFilter::resetCalibration()
{
    sum = squares = count = 0;
    calibrationClean = true;
}

void LdrFilter::calibrate(uint16_t raw, bool valid, uint32_t now)
{
    sum += raw;
    squares += static_cast<uint32_t>(raw) * raw;
    calibrationClean &= valid;
    if (++count < Cfg::LdrCalibrationSamples)
        return;

    const int mean = (sum + count / 2) / count;
    const uint64_t varianceNumerator = static_cast<uint64_t>(squares) * count -
                                       static_cast<uint64_t>(sum) * sum;
    const uint32_t spreadLimit = Cfg::LdrMaxSpread * count;
    if (calibrationClean && validBaseline(mean) &&
        varianceNumerator < static_cast<uint64_t>(spreadLimit) * spreadLimit)
    {
        reference = mean;
        origin = BaselineSource::Live;
        fallbackNotice = false;
    }
    else if (origin == BaselineSource::Calibrating && ++attempts == Cfg::LdrCalibrationAttempts)
    {
        if (validBaseline(storedBaseline))
        {
            reference = storedBaseline;
            origin = BaselineSource::Stored;
        }
        else if (validBaseline(defaultBaseline))
        {
            reference = defaultBaseline;
            origin = BaselineSource::Default;
        }
        else
            origin = BaselineSource::Missing;
        lastRecalibration = now;
        fallbackNotice = origin != BaselineSource::Missing;
    }
    resetCalibration();
}

void LdrFilter::sample(uint16_t raw, uint32_t now, bool allowRecalibration)
{
    static_assert(Cfg::LdrAverageSamples == sizeof(samples) / sizeof(samples[0]));
    if (fallbackNotice && now - lastRecalibration >= Cfg::LdrFallbackNoticeMs)
        fallbackNotice = false;
    const bool valid = raw >= Cfg::AdcFaultLow && raw <= Cfg::AdcFaultHigh;
    if (origin == BaselineSource::Calibrating)
        calibrate(raw, valid, now);

    if (!valid)
    {
        if (origin != BaselineSource::Calibrating)
            resetCalibration();
        if (bad < Cfg::AdcFaultSamples)
            ++bad;
        good = 0;
        rolling = filled = index = 0;
        timing = passed = false;
        return;
    }
    // Keep a confirmed line fault active until three good raw samples follow it.
    if (good < Cfg::AdcFaultSamples)
        ++good;
    if (bad < Cfg::AdcFaultSamples || good == Cfg::AdcFaultSamples)
        bad = 0;

    if (filled == Cfg::LdrAverageSamples)
        rolling -= samples[index];
    else
        ++filled;
    samples[index] = raw;
    rolling += raw;
    index = (index + 1) % Cfg::LdrAverageSamples;

    if (origin != BaselineSource::Calibrating && origin != BaselineSource::Live)
    {
        const int low = reference + Cfg::LdrMargin - Cfg::LdrHysteresis;
        const bool ambient = reference < 0 || (raw <= low && average() <= low);
        if (!allowRecalibration || armed || !lineHealthy() || filled < Cfg::LdrAverageSamples || !ambient)
            resetCalibration();
        else if (count || now - lastRecalibration >= Cfg::LdrRecalIntervalMs)
        {
            if (!count)
                lastRecalibration = now;
            calibrate(raw, true, now);
        }
    }

    if (!armed || reference < 0 || lineFault() || filled < Cfg::LdrAverageSamples)
        return;

    const int high = reference + Cfg::LdrMargin;
    const int light = average();
    if (passed)
    {
        if (light < high - Cfg::LdrHysteresis)
            passed = timing = false;
        return;
    }
    if (light <= high)
    {
        timing = false; // The full initial qualification must be above the high threshold.
        return;
    }
    if (!timing)
    {
        timing = true;
        highSince = now;
    }
    else if (now - highSince >= Cfg::LdrQualificationMs)
        passed = true;
}

void LdrFilter::arm(bool enabled)
{
    if (enabled && origin != BaselineSource::Calibrating)
        resetCalibration();
    armed = enabled;
    timing = passed = false;
}

bool LdrFilter::lineFault() const { return bad >= Cfg::AdcFaultSamples; }
bool LdrFilter::lineHealthy() const { return good >= Cfg::AdcFaultSamples && !lineFault(); }
int LdrFilter::average() const { return filled ? static_cast<int>(rolling / filled) : -1; }
