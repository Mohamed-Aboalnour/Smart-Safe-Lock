#include "StorageRecord.hpp"
#include "../../CFG.h"
#include "../../Sensors/LDR/LDR.hpp"

namespace
{
constexpr uint32_t Marker = 0x73000000;
constexpr uint32_t PreviousMarker = 0x72000000;
constexpr uint16_t NoBaseline = 0x0fff;
static_assert(Cfg::MaxFailedAttempts <= 3, "Storage record reserves two attempt bits");
}

bool StorageRecord_Valid(const Security &record)
{
    return record.state <= StoredState::Alarm && record.attempts <= Cfg::MaxFailedAttempts &&
           record.tamperReason <= TamperReason::LDR_WIRE &&
           (record.baseline == -1 || LdrFilter::validBaseline(record.baseline));
}

void StorageRecord_Normalize(Security &record, bool legacy)
{
    if (record.tamper || record.state == StoredState::Alarm ||
        record.attempts == Cfg::MaxFailedAttempts)
    {
        record.state = StoredState::Alarm;
        record.tamper = true;
        if (legacy && record.attempts == Cfg::MaxFailedAttempts)
            record.tamperReason = TamperReason::FAILED_ATTEMPTS;
    }
    else
        record.tamperReason = TamperReason::NONE;
}

uint32_t StorageRecord_Pack(const Security &record)
{
    return Marker | (static_cast<uint32_t>(record.tamperReason) << 18) |
           (static_cast<uint32_t>(record.attempts) << 16) | (record.tamper ? 0x8000U : 0U) |
           (static_cast<uint32_t>(record.state) << 12) |
           (record.baseline < 0 ? NoBaseline : static_cast<uint16_t>(record.baseline));
}

bool StorageRecord_Unpack(uint32_t data, Security &record)
{
    const bool legacy = (data & 0xff004000U) == PreviousMarker;
    if (!legacy && (data & 0xffe04000U) != Marker)
        return false;

    record.state = static_cast<StoredState>((data >> 12) & 3);
    record.attempts = (data >> 16) & (legacy ? 0xff : 3);
    record.tamperReason = legacy ? TamperReason::NONE : static_cast<TamperReason>((data >> 18) & 7);
    record.tamper = data & 0x8000U;
    const uint16_t baseline = data & NoBaseline;
    record.baseline = baseline == NoBaseline ? -1 : baseline;
    if (!StorageRecord_Valid(record))
        return false;
    StorageRecord_Normalize(record, legacy);
    return true;
}
