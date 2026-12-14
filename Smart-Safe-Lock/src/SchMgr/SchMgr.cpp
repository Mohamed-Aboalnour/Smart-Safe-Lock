#include "SchMgr.hpp"
#include "I2c.hpp"
#include "../CFG.h"
#include "../Actuators/Buzzer/Buzzer.hpp"
#include "../Actuators/RGB/RGB.hpp"
#include "../Actuators/Servo/Servo.hpp"
#include "../App/Communication/Communication.hpp"
#include "../App/FSM/FSM.hpp"
#include "../Buttons/Encoder/Encoder.hpp"
#include "../Buttons/PushButtons/PushButtons.hpp"
#include "../MqttClient/MqttClient.hpp"
#include "../Oled/Oled.hpp"
#include "../Sensors/IMU/IMU.hpp"
#include "../Sensors/LDR/LDR.hpp"
#include "../Sensors/Microphone/Microphone.hpp"
#include "../Sensors/PIR/PIR.hpp"
#include "../Telemetry/Telemetry.hpp"
#include "../WIFI/WIFI.hpp"
#include "../Watchdog/Watchdog.hpp"
#include "../eepromMgr/Storage/Storage.hpp"
#include <Arduino.h>
#include <esp_arduino_version.h>

static_assert(ESP_ARDUINO_VERSION_MAJOR == 3, "Use Arduino-ESP32 Core 3.x");

namespace
{
struct TaskEntry { const char *name; TaskHandle_t handle; };
TaskEntry tasks[17];
unsigned count;
bool diagnosticsReady;

void require(bool success)
{
    if (!success)
        Comm_Fault(Fault::Startup, true);
}
bool startOptional(bool success, const char *name)
{
    if (!success)
        Serial.printf("TASK START FAILED: %s\n", name);
    return success;
}
}

bool Sch_Start(const char *name, TaskFunction_t entry, uint32_t stackBytes, unsigned priority, int core)
{
    TaskHandle_t handle = nullptr;
    if (count == sizeof(tasks) / sizeof(tasks[0]) ||
        xTaskCreatePinnedToCore(entry, name, stackBytes, nullptr, priority, &handle, core) != pdPASS)
    {
        Serial.printf("[Boot] %s task could not start\n", name);
        return false;
    }
    tasks[count++] = {name, handle};
    Serial.printf("[Boot] %s task started\n", name);
    return true;
}

void SchMgr_Init()
{
    const uint32_t now = millis();
    Serial.printf("[Boot] Smart Safe Lock team %u. Authentication %s. RGB %s. Microphone %s.\n",
                  static_cast<unsigned>(Cfg::TEAM_NUMBER), Cfg::CanAuthenticate ? "enabled" : "disabled",
                  Cfg::RgbEnabled ? "enabled" : "disabled", Cfg::MicrophoneEnabled ? "enabled" : "disabled");
    if (!Comm_Begin())
    {
        if (Cfg::ServoEnabled)
            Servo_Begin(Cfg::ServoLockAngle, millis());
        Serial.println("INPUT QUEUE ALLOCATION FAILED");
        return;
    }

    Security restored;
    if (Cfg::StorageEnabled)
    {
        const bool storageRead = Storage_Begin(restored);
        const bool storageOk = storageRead && Storage_Start();
        if (!storageRead)
            restored = Security{};
        if (restored.tamper)
            Comm_Latch(Fault::Restored, restored.tamperReason);
        Comm_Fault(Fault::Storage, !storageOk);
        if (storageRead)
            Serial.printf("[NVS] restored %s, attempts=%u, tamper=%u\n",
                          restored.tamper ? "TAMPER_ALARM" :
                          restored.state == StoredState::Unlocked ? "UNLOCKED" : "LOCKED",
                          unsigned(restored.attempts), unsigned(restored.tamper));
        else
            Serial.println("[NVS] Could not restore security record");
    }
    if (Cfg::OledEnabled || Cfg::ImuEnabled)
        Comm_Fault(Fault::Bus, !I2c_Begin());

    if (!Cfg::CanAuthenticate && restored.state == StoredState::Unlocked)
        restored.state = StoredState::Locked; // Development builds stay locked.
    if (Cfg::ServoEnabled)
    {
        const auto safety = Comm_Read().safety;
        const bool resumeUnlocked = restored.state == StoredState::Unlocked && !safety.latched;
        Comm_Authorize(resumeUnlocked, safety.revision);
        const uint32_t servoTime = millis();
        Comm_Fault(Fault::Servo, !Servo_Begin(resumeUnlocked ? Cfg::ServoUnlockAngle : Cfg::ServoLockAngle,
                                            servoTime));
        Comm_Servo(Servo_Angle(), servoTime);
        if (!Servo_Start())
        {
            require(false);
            const uint32_t lockedAt = millis();
            Comm_Fault(Fault::Servo, !Servo_Command(Cfg::ServoLockAngle, lockedAt));
            Comm_Servo(Servo_Angle(), lockedAt);
        }
    }

    if (Cfg::EncoderEnabled)
    {
        Encoder_Begin();
        require(Encoder_Start());
    }
    if (Cfg::PushButtonsEnabled)
    {
        PushButtons_Begin();
        require(PushButtons_Start());
    }
    if (Cfg::PirEnabled)
    {
        Pir_Begin(now);
        require(Pir_Start());
    }
    if (Cfg::LdrEnabled)
    {
        Ldr_Begin(now, restored.baseline);
        require(Ldr_Start());
    }
    if (Cfg::WatchdogEnabled)
        require(Watchdog_Start());
    else
        Comm_Checks(Cfg::OledEnabled, Cfg::ImuEnabled);

    if (Cfg::ImuEnabled)
        require(Imu_Start());
    if (Cfg::FsmEnabled)
    {
        Fsm_Begin(now, restored);
        require(Fsm_Start());
    }
    if (Cfg::OledEnabled)
        require(Oled_Start());
    if (Cfg::BuzzerEnabled)
    {
        Buzzer_Begin();
        startOptional(Buzzer_Start(), "Buzzer");
    }
    if (Cfg::RgbEnabled)
        startOptional(Rgb_Start(), "RGB");
    if (Cfg::MicrophoneEnabled)
        startOptional(Microphone_Start(), "Microphone");

#if WIFI_MODULE
    startOptional(WIFI_Start(), "WiFi");
#endif
#if TELEMETRY_ENABLED
#if MQTT_CLIENT_MODULE
    if (Cfg::WifiSsid[0])
        startOptional(MqttClient_Start(), "MQTT");
#endif
    if (Cfg::WifiSsid[0])
        startOptional(Telemetry_Start(), "Telemetry");
#endif
    diagnosticsReady = true;
}

bool SchMgr_DiagnosticsReady() { return diagnosticsReady; }

void SchMgr_PrintMemory()
{
    if (!diagnosticsReady)
        return;
    Serial.printf("[Memory] heap=%u min_heap=%u dropped_inputs=%u\n",
                  static_cast<unsigned>(ESP.getFreeHeap()),
                  static_cast<unsigned>(ESP.getMinFreeHeap()),
                  static_cast<unsigned>(Comm_DroppedInputs()));
    if (Cfg::SerialStackDetails)
        for (unsigned i = 0; i < count; ++i)
            Serial.printf("[Stack] %s min_free=%u\n", tasks[i].name,
                          static_cast<unsigned>(uxTaskGetStackHighWaterMark(tasks[i].handle)));
}
