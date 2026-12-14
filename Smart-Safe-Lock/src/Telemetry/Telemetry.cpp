#include "Telemetry.hpp"
#include "../CFG.h"

#if TELEMETRY_ENABLED
#include "../App/Communication/Communication.hpp"
#include "../MqttClient/MqttClient.hpp"
#include "../SchMgr/SchMgr.hpp"
#include "../WIFI/WIFI.hpp"
#include <Arduino.h>
#include <atomic>
#if HTTP_TELEMETRY_MODULE
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <freertos/queue.h>
#include <time.h>
#endif

void Telemetry_Topic(char *topic, size_t capacity)
{
    snprintf(topic, capacity, "techquest2026/smartsafe/team-%02u/status",
             static_cast<unsigned>(Cfg::TEAM_NUMBER));
}

namespace
{
std::atomic<uint32_t> lastQueued{0};
std::atomic<HttpsStatus> httpsStatus{HttpsStatus::Disabled};
std::atomic<int> httpCode{0};
#if HTTP_TELEMETRY_MODULE
struct HttpRequest { TelemetryPacket packet; uint32_t offeredAt; };
QueueHandle_t httpPending;

bool publishHttp(char *json)
{
    if (time(nullptr) < 1700000000)
    {
        httpsStatus.store(HttpsStatus::WaitingForClock);
        return false;
    }

    WiFiClientSecure connection;
    connection.setCACert(Cfg::HttpRootCa);
    connection.setHandshakeTimeout(5);
    HTTPClient http;
    http.setConnectTimeout(2000);
    http.setTimeout(2000);
    char url[sizeof(Cfg::HttpBaseUrl) + 4];
    snprintf(url, sizeof(url), "%s%u", Cfg::HttpBaseUrl, static_cast<unsigned>(Cfg::TEAM_NUMBER));
    if (!http.begin(connection, url))
    {
        httpCode.store(0);
        httpsStatus.store(HttpsStatus::Failed);
        return false;
    }
    http.addHeader("Content-Type", "application/json");
    const int status = http.POST(reinterpret_cast<uint8_t *>(json), strlen(json));
    http.end();
    const bool sent = status >= 200 && status < 300;
    httpCode.store(status);
    httpsStatus.store(sent ? HttpsStatus::Sent : HttpsStatus::Failed);
    return sent;
}

void httpTask(void *)
{
    configTime(0, 0, "pool.ntp.org");
    uint32_t lastAttempt = millis() - 500, delivered = 0;
    for (;;)
    {
        HttpRequest request;
        const uint32_t now = millis();
        if (xQueuePeek(httpPending, &request, 0) == pdTRUE &&
            request.packet.sequence != delivered && WIFI_Connected() &&
            now - request.offeredAt >= (MQTT_CLIENT_MODULE ? 350U : 0U) &&
            now - lastAttempt >= 500)
        {
            const bool mqttDelivered =
#if MQTT_CLIENT_MODULE
                MqttClient_Delivered(request.packet.sequence);
#else
                false;
#endif
            if (mqttDelivered)
                delivered = request.packet.sequence;
            else
            {
                lastAttempt = now;
                if (publishHttp(request.packet.json))
                    delivered = request.packet.sequence;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
#endif

void task(void *)
{
    Comm_Listen(Worker::Telemetry);
    char topic[48];
    Telemetry_Topic(topic, sizeof(topic));
    TelemetryPacket packet{};
    Snapshot prior;
    bool reportedFormatError = false;
    bool recoveryPending = MQTT_CLIENT_MODULE;
    uint32_t periodic = millis() - Cfg::TelemetryPeriodMs;
    for (;;)
    {
        const uint32_t now = millis();
        const auto snap = Comm_Read();
        bool recoverySent = false;
#if MQTT_CLIENT_MODULE
        if (recoveryPending)
        {
            const uint32_t lastSent = MqttClient_Status().lastSent;
            // Every packet queued since boot carries the event until one is sent over MQTT.
            recoverySent = lastSent != 0 && MqttClient_Delivered(lastSent);
            recoveryPending = !recoverySent;
        }
#endif
        const bool due = now - periodic >= Cfg::TelemetryPeriodMs;
        const bool changed = snap.safe.state != prior.safe.state || snap.angle != prior.angle ||
            snap.safe.attempts != prior.safe.attempts ||
            snap.safe.lastUnlockMethod != prior.safe.lastUnlockMethod ||
            snap.tamperReason() != prior.tamperReason() ||
            snap.safety.latched != prior.safety.latched || snap.safety.active != prior.safety.active;
        if (due || changed || recoverySent)
        {
            if (due)
                periodic += ((now - periodic) / Cfg::TelemetryPeriodMs) * Cfg::TelemetryPeriodMs;
            prior = snap;
            if (Telemetry_FormatJson(packet.json, sizeof(packet.json), snap, topic, recoveryPending))
            {
                if (++packet.sequence == 0)
                    ++packet.sequence;
                bool queued = false;
#if MQTT_CLIENT_MODULE
                queued = MqttClient_Offer(packet);
#endif
#if HTTP_TELEMETRY_MODULE
                if (httpPending)
                {
                    const HttpRequest request = {packet, now};
                    queued = (xQueueOverwrite(httpPending, &request) == pdTRUE) || queued;
                }
#endif
                if (queued)
                    lastQueued.store(packet.sequence);
            }
            else if (!reportedFormatError)
            {
                reportedFormatError = true;
                Serial.println("[Telemetry] JSON formatting failed or packet exceeded buffer");
            }
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    }
}
}
bool Telemetry_Start()
{
#if HTTP_TELEMETRY_MODULE
    if (Cfg::HttpRootCa[0])
    {
        httpPending = xQueueCreate(1, sizeof(HttpRequest));
        httpsStatus.store(HttpsStatus::Standby);
        if (!httpPending || !Sch_Start("HTTPS", httpTask, 8192, 2, 0))
        {
            httpPending = nullptr;
            httpsStatus.store(HttpsStatus::Failed);
            Serial.println("HTTPS FALLBACK TASK FAILED");
        }
    }
    else
        httpsStatus.store(HttpsStatus::NoCa);
#endif
    return Sch_Start("Telemetry", task, 4096, 2, 0);
}
TelemetryStatus Telemetry_Status()
{
    return {lastQueued.load(), httpsStatus.load(), httpCode.load()};
}
#endif
