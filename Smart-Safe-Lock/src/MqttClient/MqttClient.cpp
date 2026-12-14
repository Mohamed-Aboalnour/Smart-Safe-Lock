#include "MqttClient.hpp"
#include "../CFG.h"

#if TELEMETRY_ENABLED && MQTT_CLIENT_MODULE
#include "../SchMgr/SchMgr.hpp"
#include "../WIFI/WIFI.hpp"
#include "../Telemetry/Telemetry.hpp"
#include <WiFi.h>
#include <PubSubClient.h>
#include <freertos/queue.h>
#include <atomic>

namespace
{
QueueHandle_t pending;
std::atomic<uint32_t> delivered{0};
std::atomic<int> brokerCode{MQTT_DISCONNECTED};
std::atomic<bool> publishFailed{false};

void task(void *)
{
    WiFiClient transport;
    PubSubClient client(transport);
    char clientId[24];
    const uint64_t mac = ESP.getEfuseMac();
    snprintf(clientId, sizeof(clientId), "tq-%04x%08lx",
             static_cast<unsigned>((mac >> 32) & 0xffff),
             static_cast<unsigned long>(mac & 0xffffffff));
    char topic[48];
    Telemetry_Topic(topic, sizeof(topic));
    client.setServer(Cfg::MqttHost, Cfg::MqttPort);
    client.setSocketTimeout(2);
    if (!client.setBufferSize(TelemetryJsonCapacity + 64))
    {
        brokerCode.store(MQTT_CONNECT_FAILED);
        Serial.println("MQTT BUFFER ALLOCATION FAILED");
        for (;;)
            vTaskDelay(portMAX_DELAY);
    }
    uint32_t lastAttempt = millis() - Cfg::ReconnectMs;
    for (;;)
    {
        if (WIFI_Connected())
        {
            const uint32_t now = millis();
            if (!client.connected() && now - lastAttempt >= Cfg::ReconnectMs)
            {
                lastAttempt = now;
                client.connect(clientId);
            }
            TelemetryPacket packet;
            if (client.connected() && client.loop() &&
                xQueuePeek(pending, &packet, 0) == pdTRUE &&
                !MqttClient_Delivered(packet.sequence))
            {
                const bool sent = client.publish(topic, packet.json, false);
                publishFailed.store(!sent);
                if (sent)
                    delivered.store(packet.sequence);
            }
            brokerCode.store(client.state());
        }
        else
            brokerCode.store(MQTT_DISCONNECTED);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
}
bool MqttClient_Start()
{
    pending = xQueueCreate(1, sizeof(TelemetryPacket));
    return pending && Sch_Start("MQTT", task, 6144, 2, 0);
}
bool MqttClient_Offer(const TelemetryPacket &packet)
{
    return pending && xQueueOverwrite(pending, &packet) == pdTRUE;
}
bool MqttClient_Delivered(uint32_t sequence) { return delivered.load() == sequence; }
MqttStatus MqttClient_Status()
{
    return {brokerCode.load(), delivered.load(), publishFailed.load()};
}
#endif
