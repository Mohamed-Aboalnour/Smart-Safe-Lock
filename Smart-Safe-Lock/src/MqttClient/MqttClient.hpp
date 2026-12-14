#pragma once
#include <stdint.h>
#include "../Telemetry/Telemetry.hpp"

struct TelemetryPacket { uint32_t sequence; char json[TelemetryJsonCapacity]; };
bool MqttClient_Start();
bool MqttClient_Offer(const TelemetryPacket &packet);
bool MqttClient_Delivered(uint32_t sequence);
struct MqttStatus
{
    int brokerCode;
    uint32_t lastSent;
    bool publishFailed;
};
MqttStatus MqttClient_Status();
