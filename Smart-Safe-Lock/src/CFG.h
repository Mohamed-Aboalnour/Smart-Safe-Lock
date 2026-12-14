#pragma once
#include <stdint.h>

#if __has_include("PrivateConfig.h")
#include "PrivateConfig.h"
#endif
#ifndef SMART_SAFE_LOCK_PIN_CODE
#define SMART_SAFE_LOCK_PIN_CODE ""
#endif
#ifndef SMART_SAFE_LOCK_WIFI_SSID
#define SMART_SAFE_LOCK_WIFI_SSID ""
#define SMART_SAFE_LOCK_WIFI_PASSWORD ""
#endif
#ifndef SMART_SAFE_LOCK_WIFI_PASSWORD
#define SMART_SAFE_LOCK_WIFI_PASSWORD ""
#endif
#ifndef SMART_SAFE_LOCK_HTTP_CA
#define SMART_SAFE_LOCK_HTTP_CA ""
#endif
#ifndef SMART_SAFE_LOCK_DEFAULT_LDR_BASELINE
#define SMART_SAFE_LOCK_DEFAULT_LDR_BASELINE -1
#endif
#ifndef SMART_SAFE_LOCK_DEV_BUILD
#define SMART_SAFE_LOCK_DEV_BUILD 0
#endif
#ifndef SMART_SAFE_LOCK_IMU_DEBUG
#define SMART_SAFE_LOCK_IMU_DEBUG 0 // TUNE_ON_BENCH
#endif
#ifndef WIFI_MODULE
#define WIFI_MODULE 1
#endif
#ifndef MQTT_CLIENT_MODULE
#define MQTT_CLIENT_MODULE 1
#endif
#ifndef HTTP_TELEMETRY_MODULE
#define HTTP_TELEMETRY_MODULE 1
#endif
#define TELEMETRY_ENABLED (WIFI_MODULE && (MQTT_CLIENT_MODULE || HTTP_TELEMETRY_MODULE))

namespace Cfg
{
constexpr bool FsmEnabled = true;
constexpr bool PushButtonsEnabled = true;
constexpr bool StorageEnabled = true;
constexpr bool EncoderEnabled = true;
constexpr bool PirEnabled = true;
constexpr bool LdrEnabled = true;
constexpr bool ImuEnabled = true;
constexpr bool ServoEnabled = true;
constexpr bool OledEnabled = true;
constexpr bool BuzzerEnabled = true;
constexpr bool WatchdogEnabled = true;
constexpr bool RgbEnabled = true;
constexpr bool RgbCommonAnode = false;
constexpr bool MicrophoneEnabled = false;
constexpr uint32_t SerialStatusMs = 5000;
constexpr uint32_t SerialMemoryMs = 15000;
constexpr bool SerialStackDetails = false;
constexpr bool CanAuthenticate = !SMART_SAFE_LOCK_DEV_BUILD && FsmEnabled && EncoderEnabled &&
    PushButtonsEnabled && StorageEnabled && PirEnabled && LdrEnabled && ImuEnabled &&
    ServoEnabled && OledEnabled && WatchdogEnabled;

constexpr uint8_t PIN_LENGTH = 4;
constexpr char PIN_CODE[] = SMART_SAFE_LOCK_PIN_CODE;
constexpr uint8_t TEAM_NUMBER = 11;

template <unsigned N>
constexpr bool decimal(const char (&text)[N], unsigned length)
{
    if (N != length + 1)
        return false;
    for (unsigned i = 0; i < length; ++i)
        if (text[i] < '0' || text[i] > '9')
            return false;
    return text[length] == '\0';
}
static_assert(SMART_SAFE_LOCK_DEV_BUILD || decimal(PIN_CODE, PIN_LENGTH),
              "Set SMART_SAFE_LOCK_PIN_CODE to four decimal digits in src/PrivateConfig.h");

constexpr uint32_t PinInactivityMs = 15000;
constexpr uint32_t AmbientTimeoutMs = 10000;
constexpr uint32_t UnlockDurationMs = 15000;
constexpr uint32_t TamperAlarmMs = 30000;
constexpr uint8_t MaxFailedAttempts = 3;
constexpr uint32_t EncoderDebounceMs = 30;
constexpr uint32_t LeftHoldMs = 1000;
constexpr uint32_t ButtonIntervalMs = 5;
constexpr uint8_t EncoderStepsPerDetent = 4; // TUNE_ON_BENCH
constexpr bool EncoderReverse = false; // TUNE_ON_BENCH
constexpr uint32_t PirWarmupMs = 60000;
constexpr uint32_t PirPresenceMs = 30000;
constexpr uint32_t PirIntervalMs = 50;
constexpr uint32_t LdrIntervalMs = 20;
constexpr uint8_t LdrAverageSamples = 8;
constexpr uint32_t LdrQualificationMs = 500;
constexpr uint8_t LdrCalibrationSamples = 50;
constexpr uint8_t LdrCalibrationAttempts = 3;
constexpr uint32_t LdrRecalIntervalMs = 10000;
constexpr uint32_t LdrFallbackNoticeMs = 5000;
constexpr int LdrBaselineMin = 200;
constexpr int LdrBaselineMax = 3800;
constexpr int LdrMaxSpread = 120; // TUNE_ON_BENCH
constexpr int LdrMargin = 600; // TUNE_ON_BENCH
constexpr int LdrHysteresis = 200; // TUNE_ON_BENCH
constexpr int DefaultLdrBaseline = SMART_SAFE_LOCK_DEFAULT_LDR_BASELINE; // Required if no usable measured/stored baseline exists.
constexpr int AdcFaultLow = 10;
constexpr int AdcFaultHigh = 4085;
constexpr uint8_t AdcFaultSamples = 3;
constexpr uint8_t ImuMpu6500Id = 0x70;
constexpr uint8_t ImuAcceptedIds[] = {0x68, ImuMpu6500Id};
constexpr uint32_t ImuShockIntervalMs = 10;
constexpr float ImuShockG = 1.85f; // TUNE_ON_BENCH
constexpr uint32_t ImuServoIgnoreMs = 1000; // TUNE_ON_BENCH
constexpr uint32_t ImuInputIgnoreMs = 400; // TUNE_ON_BENCH
constexpr uint32_t WatchdogIntervalMs = 100;
constexpr uint8_t I2cFaultChecks = 2;
constexpr uint32_t I2cClockHz = 400000;
constexpr uint16_t I2cTimeoutMs = 20;
constexpr uint32_t OledChunkMs = 5;
constexpr uint8_t ServoLockAngle = 0;
constexpr uint8_t ServoUnlockAngle = 90;
constexpr uint32_t ServoHoldAfterMoveMs = 500;
constexpr bool ServoHoldLocked = false; // TUNE_ON_BENCH
constexpr uint16_t ServoMinUs = 544; // ESP32Servo default. TUNE_ON_BENCH.
constexpr uint16_t ServoMaxUs = 2400;
static_assert(ServoMinUs >= 500 && ServoMinUs < ServoMaxUs && ServoMaxUs <= 2500);
constexpr uint32_t RgbIntervalMs = 5;
constexpr uint32_t TelemetryPeriodMs = 1000;
constexpr uint32_t ReconnectMs = 5000;
constexpr char StorageNamespace[] = "techquest-safe";
constexpr char WifiSsid[] = SMART_SAFE_LOCK_WIFI_SSID;
constexpr char WifiPassword[] = SMART_SAFE_LOCK_WIFI_PASSWORD;
constexpr char MqttHost[] = "broker.hivemq.com";
constexpr uint16_t MqttPort = 1883;
constexpr char HttpBaseUrl[] = "https://techquest-portal-production.up.railway.app/api/telemetry/";
constexpr char HttpRootCa[] = SMART_SAFE_LOCK_HTTP_CA;
}
