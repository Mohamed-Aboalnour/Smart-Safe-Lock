#include "RGB.hpp"
#include "../../App/Types.hpp"
#include "../../CFG.h"

uint32_t Rgb_ColorFor(const Snapshot &snapshot, uint32_t now)
{
    constexpr uint32_t alarmHalfPeriodMs = 125;
    if (snapshot.safety.latched || snapshot.safe.state == SafeState::TAMPER_ALARM)
        return now / alarmHalfPeriodMs % 2 ? 0x0000ff : 0xff0000;

    switch (snapshot.safe.state)
    {
        case SafeState::PIN_ENTRY: return 0x0000ff;
        case SafeState::AMBIENT_CHECK: return 0xffff00;
        case SafeState::UNLOCKED: return 0x00ff00;
        case SafeState::IDLE:
#if WIFI_MODULE
            // The offline indicator starts after PIR warm-up.
            if (!snapshot.sensors.warming && !snapshot.wifiConnected)
            {
                constexpr uint32_t halfPeriodMs = 500;
                const uint32_t phase = now % (2 * halfPeriodMs);
                const uint32_t ramp = phase < halfPeriodMs ? phase : 2 * halfPeriodMs - phase;
                const uint32_t brightness = ramp * 255 / halfPeriodMs;
                return (brightness << 16) | brightness;
            }
#endif
            return 0x400000;
        case SafeState::TAMPER_ALARM: break; // Handled with the fault latch above.
    }
    return 0;
}
