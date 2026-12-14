#pragma once
#include <stddef.h>
#include <stdint.h>

struct Snapshot;
constexpr size_t TelemetryJsonCapacity = 448;
bool Telemetry_FormatJson(char *out, size_t capacity, const Snapshot &snapshot, const char *topic, bool recovery);

void Telemetry_Topic(char *topic, size_t capacity);
bool Telemetry_Start();
enum class HttpsStatus : uint8_t { Disabled, NoCa, WaitingForClock, Standby, Sent, Failed };
struct TelemetryStatus
{
    uint32_t lastQueued;
    HttpsStatus https;
    int httpCode;
};
TelemetryStatus Telemetry_Status();
