#include "SchMgr.hpp"
#include "../CFG.h"
#include "../App/Communication/Communication.hpp"
#include "../MqttClient/MqttClient.hpp"
#include "../Telemetry/Telemetry.hpp"
#include "../WIFI/WIFI.hpp"
#include "../eepromMgr/Storage/Storage.hpp"
#include <Arduino.h>

namespace
{
const char *stateName(SafeState state)
{
    switch (state)
    {
        case SafeState::IDLE: return "IDLE";
        case SafeState::PIN_ENTRY: return "PIN_ENTRY";
        case SafeState::AMBIENT_CHECK: return "AMBIENT_CHECK";
        case SafeState::UNLOCKED: return "UNLOCKED";
        case SafeState::TAMPER_ALARM: return "TAMPER_ALARM";
    }
    return "unknown";
}

const char *activity(const Snapshot &status)
{
    if (status.safety.latched)
        return status.safety.active ? "Fault active" : "Waiting for automatic alarm recovery";
    switch (status.safe.state)
    {
        case SafeState::IDLE:
            if (!Cfg::CanAuthenticate) return "Authentication disabled";
            if (status.sensors.warming) return "Waiting for PIR warm-up";
            if (status.sensors.ldr.source == BaselineSource::Missing) return "Waiting for a usable LDR baseline";
            return status.safe.booting ? "Waiting for sensors" : "Waiting for PIR presence";
        case SafeState::PIN_ENTRY: return status.safe.denied ? "Access denied" : "Enter PIN and press OK";
        case SafeState::AMBIENT_CHECK: return "Waiting for sustained light";
        case SafeState::UNLOCKED: return "Waiting for OK or auto-relock";
        case SafeState::TAMPER_ALARM: return "Alarm recovery in progress";
    }
    return "";
}

const char *baselineName(BaselineSource source)
{
    switch (source)
    {
        case BaselineSource::Calibrating: return "calibrating";
        case BaselineSource::Live: return "live";
        case BaselineSource::Stored: return "NVS fallback";
        case BaselineSource::Default: return "configured fallback";
        case BaselineSource::Missing: return "missing";
    }
    return "unknown";
}

void printFaults(const char *label, uint16_t bits)
{
    constexpr struct { Fault fault; const char *name; } names[] = {
        {Fault::Adc, "LDR_ADC"}, {Fault::Oled, "OLED_ACK"}, {Fault::Imu, "MPU_ACK"},
        {Fault::Bus, "I2C_BUS"}, {Fault::Shock, "MPU_SHOCK"}, {Fault::Servo, "SERVO"},
        {Fault::Storage, "NVS"}, {Fault::Startup, "STARTUP"},
        {Fault::ImuData, "MPU_DATA"}, {Fault::OledDriver, "OLED_DRIVER"},
        {Fault::Attempts, "FAILED_ATTEMPTS"}, {Fault::Restored, "RESTORED_ALARM"}
    };
    Serial.printf("[Watchdog] %s:", label);
    if (!bits)
        Serial.print(" none");
    for (const auto &entry : names)
        if (bits & static_cast<uint16_t>(entry.fault))
            Serial.printf(" %s", entry.name);
    Serial.println();
}

#if TELEMETRY_ENABLED
const char *httpsName(HttpsStatus status)
{
    switch (status)
    {
        case HttpsStatus::Disabled: return "disabled";
        case HttpsStatus::NoCa: return "waiting for CA configuration";
        case HttpsStatus::WaitingForClock: return "waiting for clock";
        case HttpsStatus::Standby: return "standby";
        case HttpsStatus::Sent: return "POST accepted";
        case HttpsStatus::Failed: return "fallback error";
    }
    return "unknown";
}
#endif
}

void SchMgr_Diagnostics()
{
    if (!SchMgr_DiagnosticsReady())
        return;

    static Snapshot previous;
    static uint32_t lastStatus, lastMemory;
    static bool reported, previousPending;
    const uint32_t now = millis();
    const auto snap = Comm_Read();
    const auto &safe = snap.safe;
    const auto &sensors = snap.sensors;
    const auto &ldr = sensors.ldr;
    const auto &prior = previous.sensors;
    const bool heartbeat = !reported || now - lastStatus >= Cfg::SerialStatusMs;
    if (heartbeat)
        lastStatus = now;

    if (heartbeat || safe.state != previous.safe.state || safe.denied != previous.safe.denied ||
        safe.booting != previous.safe.booting || safe.attempts != previous.safe.attempts ||
        snap.safety.active != previous.safety.active ||
        snap.safety.latched != previous.safety.latched)
        Serial.printf("[FSM] %s | %s | failed_attempts=%u\n",
                      stateName(safe.state), activity(snap), unsigned(safe.attempts));

    if (safe.state == SafeState::PIN_ENTRY &&
        (heartbeat || previous.safe.state != SafeState::PIN_ENTRY ||
         safe.mask != previous.safe.mask || safe.cursor != previous.safe.cursor))
        Serial.printf("[PIN editor] positions_set=%u/%u cursor=%u\n",
                      unsigned(__builtin_popcount(safe.mask)), unsigned(Cfg::PIN_LENGTH), unsigned(safe.cursor) + 1);

    if (heartbeat || sensors.warming != prior.warming || sensors.presence != prior.presence)
        Serial.printf("[PIR] %s\n", !Cfg::PirEnabled ? "disabled" : sensors.warming ?
                      "warming up" : sensors.presence ? "presence detected" : "no presence");

    if (Cfg::LdrEnabled && (!reported || ldr.source != prior.ldr.source))
        Serial.printf("[LDR] baseline %d (%s)\n", int(ldr.baseline), baselineName(ldr.source));

    if (heartbeat || ldr.source != prior.ldr.source || ldr.healthy != prior.ldr.healthy ||
        ldr.fault != prior.ldr.fault || ldr.qualified != prior.ldr.qualified)
        Serial.printf("[LDR] %s | baseline=%d average=%d | %s%s\n",
                      Cfg::LdrEnabled ? baselineName(ldr.source) : "disabled",
                      int(ldr.baseline), int(ldr.average), ldr.fault ? "ADC line fault" :
                      ldr.healthy ? "line healthy" : "waiting for valid samples", ldr.qualified ? " | light qualified" : "");

    if (heartbeat || sensors.oledAck != prior.oledAck || sensors.imuAck != prior.imuAck ||
        sensors.oledReady != prior.oledReady || sensors.imuReady != prior.imuReady || sensors.motion != prior.motion)
        Serial.printf("[I2C] OLED %s | MPU %s%s\n",
                      !Cfg::OledEnabled ? "disabled" : sensors.oledReady && sensors.oledAck ? "ready" :
                      sensors.oledAck ? "initializing" : "no ACK",
                      !Cfg::ImuEnabled ? "disabled" : sensors.imuReady && sensors.imuAck ? "ready" :
                      sensors.imuAck ? "initializing" : "no ACK",
                      sensors.motion ? " | motion alarm" : "");

    if (heartbeat || snap.safety.active != previous.safety.active || snap.safety.latched != previous.safety.latched)
    {
        printFaults("active", snap.safety.active);
        printFaults("latched", snap.safety.latched);
    }

    if (heartbeat || snap.angle != previous.angle || safe.state != previous.safe.state)
    {
        if (snap.angle < 0)
            Serial.println("[Servo] No angle command recorded");
        else
            Serial.printf("[Servo] commanded_angle=%d degrees\n", int(snap.angle));
        Serial.printf("[Buzzer] %s\n", !Cfg::BuzzerEnabled ? "disabled" :
                      snap.safety.latched || safe.state == SafeState::TAMPER_ALARM ? "alarm requested" :
                      "event feedback mode");
    }

    const bool pending = Cfg::StorageEnabled && Storage_WritePending();
    const auto nvsFault = static_cast<uint16_t>(Fault::Storage);
    if (heartbeat || pending != previousPending || ((snap.safety.active ^ previous.safety.active) & nvsFault))
        Serial.printf("[Storage] %s\n", !Cfg::StorageEnabled ? "disabled" : (snap.safety.active & nvsFault) ?
                      "NVS error" : pending ? "commit pending" : "no pending writes");
    previousPending = pending;

#if WIFI_MODULE
    static bool wasConnected;
    const bool connected = WIFI_Connected();
    if (heartbeat || connected != wasConnected)
        Serial.printf("[WiFi] %s\n", !Cfg::WifiSsid[0] ? "credentials absent" :
                      connected ? "connected" : "disconnected, retrying");
    wasConnected = connected;
#endif
#if TELEMETRY_ENABLED
#if MQTT_CLIENT_MODULE
    static MqttStatus previousMqtt{};
    const auto mqtt = MqttClient_Status();
    if (heartbeat || mqtt.brokerCode != previousMqtt.brokerCode ||
        mqtt.publishFailed != previousMqtt.publishFailed || (mqtt.lastSent && !previousMqtt.lastSent))
        Serial.printf("[MQTT] %s | broker_code=%d last_sent=%lu%s\n",
                      !Cfg::WifiSsid[0] ? "waiting for Wi-Fi configuration" : !connected ? "waiting for Wi-Fi" :
                      mqtt.brokerCode == 0 ? "connected" : "broker disconnected", mqtt.brokerCode,
                      static_cast<unsigned long>(mqtt.lastSent), mqtt.publishFailed ? " | publish failed" : "");
    previousMqtt = mqtt;
#endif
    static TelemetryStatus previousTelemetry{};
    const auto telemetry = Telemetry_Status();
    if (heartbeat || telemetry.https != previousTelemetry.https || telemetry.httpCode != previousTelemetry.httpCode)
        Serial.printf("[Telemetry] last_queued=%lu | HTTPS %s | HTTP result=%d\n",
                      static_cast<unsigned long>(telemetry.lastQueued), httpsName(telemetry.https), telemetry.httpCode);
    previousTelemetry = telemetry;
#endif

    if (!reported || now - lastMemory >= Cfg::SerialMemoryMs)
    {
        SchMgr_PrintMemory();
        lastMemory = now;
    }
    previous = snap;
    reported = true;
}
