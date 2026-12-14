# Smart Safe Lock

ESP32 firmware for a presence → PIN → light authentication sequence. Hardware supervision, actuation, UI, persistence, and network transport run in separate FreeRTOS tasks.

## Arduino IDE setup

1. Open `Smart-Safe-Lock.ino` in Arduino IDE and select **ESP32 Dev Module** for a classic ESP32. Confirm the actual board and its pinout before connecting hardware.
2. Use Arduino-ESP32 **3.x** and install **PubSubClient** through Library Manager. This project was built against Arduino-ESP32 **3.1.1** and PubSubClient **2.8**. Wire, Wi-Fi, Networking, HTTPClient, NetworkClientSecure, and Preferences are bundled with that core at **3.1.1**. The SSD1306, MPU, and PWM drivers use the core directly.
3. If you do not already have a local configuration, copy `src/PrivateConfig.example.h` to `src/PrivateConfig.h`. Git ignores the private file. Set `SMART_SAFE_LOCK_PIN_CODE` to the assigned four-digit string, preserving leading zeroes. The production build rejects an unset, nonnumeric, or wrong-length PIN.
4. Set `SMART_SAFE_LOCK_WIFI_SSID` and `SMART_SAFE_LOCK_WIFI_PASSWORD` for live transport. HTTPS also requires a trusted root CA in `SMART_SAFE_LOCK_HTTP_CA` and working SNTP time. Team **11** is fixed in `CFG.h`.
5. Leave `SMART_SAFE_LOCK_DEFAULT_LDR_BASELINE` unset until the team has a measured fallback. It is used when boot calibration and stored calibration are unavailable. With neither fallback, authentication remains locked until a background calibration succeeds.
6. Verify the wiring and servo position before installing the horn. Open Serial Monitor at **115200** for startup messages, state changes, and a five-second status summary. The summary shows what the FSM is waiting for, sensor and I²C health, named faults, the commanded servo angle, NVS activity, and Wi-Fi/MQTT/HTTPS status. Serial reports the number of filled PIN positions and the cursor. Logs omit PIN digits and network credentials. Enable `SerialStackDetails` in `CFG.h` to include per-task stack high-water marks with the 15-second memory report.

`SMART_SAFE_LOCK_DEV_BUILD=1` is a build-only diagnostic option with authentication disabled. It allows compilation without a team PIN. `CFG.h` contains feature switches for the FSM, inputs, sensors, watchdog, servo, buzzer, OLED, storage, Wi-Fi, MQTT, HTTPS, RGB, and microphone. Disabling a component required for authentication prevents unlock authorization. RGB is enabled and the microphone is disabled by default.

## Repository tree and file responsibilities

```text
Smart-Safe-Lock/
  README.md
  Smart-Safe-Lock.ino
  tests/SecurityTests.cpp
  src/
    CFG.h
    PrivateConfig.example.h
    Actuators/
      Buzzer/Buzzer.hpp, Buzzer.cpp
      RGB/RGB.hpp, RGB.cpp, RGBColor.cpp
      Servo/Servo.hpp, Servo.cpp
    App/
      Types.hpp
      Communication/Communication.hpp, Communication.cpp
      FSM/FSM.hpp, FSM.cpp, FsmTask.cpp
    Buttons/
      Encoder/Encoder.hpp, Encoder.cpp
      PushButtons/PushButtons.hpp, PushButtons.cpp
    eepromMgr/Storage/Storage.hpp, Storage.cpp, StorageRecord.hpp, StorageRecord.cpp
    MqttClient/MqttClient.hpp, MqttClient.cpp
    Oled/Oled.hpp, Oled.cpp
    SchMgr/SchMgr.hpp, SchMgr.cpp, Diagnostics.cpp, I2c.hpp, I2c.cpp
    Sensors/
      IMU/IMU.hpp, IMU.cpp
      LDR/LDR.hpp, LDR.cpp, LdrFilter.cpp
      Microphone/Microphone.hpp, Microphone.cpp
      PIR/PIR.hpp, PIR.cpp
    Telemetry/Telemetry.hpp, Telemetry.cpp, TelemetryJson.cpp
    Watchdog/Watchdog.hpp, Watchdog.cpp
    WIFI/WIFI.hpp, WIFI.cpp
```

| Files | Change and interface |
|---|---|
| `Smart-Safe-Lock.ino` | Updated. `setup` starts the system and `loop` yields between diagnostics. |
| `src/CFG.h` | Updated with PIN validation, fixed team 11, thresholds, timers, and feature flags. GPIO assignments live in hardware headers. |
| `.gitignore`, `src/PrivateConfig.example.h` | Added. Ignore the private configuration and provide an empty template. |
| `App/Types.hpp`, `App/Communication/*` | Added. Typed input, fault, state and sensor snapshots, plus `Comm_*` queue and notification APIs. |
| `App/FSM/FSM.hpp`, `FSM.cpp`, `FsmTask.cpp` | Added. The header defines `SafeFsm`, the implementation owns the PIN and transitions, and the task connects it to events, persistence, outputs, and authorization. |
| `Actuators/Servo/*`, `Buzzer/*`, `RGB/*` | Split the old actuator driver. Headers own pins and startup/control APIs. Sources own PWM and the respective worker. |
| `Buttons/PushButtons/*`, `Encoder/*` | Replaced the old input module. Headers define pins and startup APIs. Sources implement three independent debouncers and interrupt-driven quadrature decoding. |
| `Sensors/LDR/LDR.hpp`, `LDR.cpp`, `LdrFilter.cpp` | Split out the ADC driver/task and testable calibration, averaging, qualification, and line supervision. |
| `Sensors/PIR/*`, `IMU/*`, `Microphone/*` | Split out presence, register-level MPU motion/health, and optional microphone sampling. Headers own the hardware constants and interfaces. |
| `Watchdog/*` | Added. Independent per-device I²C counters, bounded recovery, and ADC fault ingress. |
| `eepromMgr/Storage/*` | Replaced previous storage code. `Storage_Begin`, `Storage_Start`, `Storage_Offer`, and `Storage_Ready` restore, commit, and gate security decisions. |
| `Oled/*` | Updated. Keeps the SSD1306 page driver and adds task-driven, change-only rendering of masked state. |
| `SchMgr/SchMgr.*`, `SchMgr/I2c.*` | Replaced cooperative update path. Own task registration, diagnostics, shared bus pin definitions, and bounded bus mutex. |
| `WIFI/*`, `MqttClient/*`, `Telemetry/*` | Updated. Independent station, broker, JSON and HTTPS fallback workers. `MqttClient_Offer` publishes the latest packet and `MqttClient_Delivered` reports local publish success. |
| `tests/SecurityTests.cpp` | Host tests cover the PIN editor, FSM, persisted transitions, power restoration, alarms, and the LDR filter. |
| `README.md` | Added setup, architecture, and bench procedures. |

The old aggregate `Actuators`, `App`, `Buttons`, `Sensors`, and `eepromMgr` source pairs were replaced by the files above.

## GPIO and power

| Owning header | Hardware | GPIOs |
|---|---|---|
| `SchMgr/I2c.hpp` | Shared OLED and GY-521 IMU bus | SDA 21, SCL 22 |
| `Sensors/IMU/IMU.hpp` | IMU interrupt reserved | 23 |
| `Buttons/Encoder/Encoder.hpp` | Rotary CLK, DT, SW | 16, 17, 4 |
| `Buttons/PushButtons/PushButtons.hpp` | LEFT, OK, RIGHT | 32, 14, 13 |
| `Sensors/LDR/LDR.hpp` | LDR ADC1_CH6 | 34 |
| `Sensors/PIR/PIR.hpp` | HC-SR501 OUT | 36 |
| `Actuators/Servo/Servo.hpp` | SG90 PWM | 18 |
| `Actuators/Buzzer/Buzzer.hpp` | Passive buzzer PWM | 19 |
| `Actuators/RGB/RGB.hpp` | RGB red, green, blue | 25, 26, 27 |
| `Sensors/Microphone/Microphone.hpp` | KY-037 AO, DO | 33, 35 |

- Run the ESP32 from USB. Use a common ground, 5 V for the servo and PIR module, and 3.3 V for logic where specified. Measure the PIR output before connecting GPIO36. GPIO34, 35 and 36 are input-only and use no internal pull resistors.
- Wire each pushbutton between its GPIO and ground. Inputs are active low with internal pull-ups and independent 30 ms debounce. Power the encoder at 3.3 V.
- Fit a **100 kΩ pull-down** between GPIO34 and ground for ADC open-wire detection. Place a **470–1000 µF, ≥10 V** capacitor near the servo across its 5 V rail and ground, observing polarity. Verify current capacity and brownout behavior on the assembled hardware.
- Verify module power pin order. OLED address is **0x3C**, MPU address **0x68** at **400 kHz** with a **20 ms** Wire timeout. MPU AD0 goes to ground. Leave XDA/XCL and INT unconnected for polling.
- The BOM includes the ESP32, three momentary buttons, rotary encoder, LDR module, GY-521 IMU with an MPU-6500-compatible chip, HC-SR501, 0.96-inch SSD1306, SG90, passive buzzer, two 830-point breadboards, approximately 25 female–male and 20 male–male jumpers, capacitor, 100 kΩ resistor and spares, data cable, and multimeter. The RGB module is a KY-016 with a common cathode. Verify whether the module needs 220 Ω series resistors. The KY-037 microphone is optional.

## Input, state, and display

Use LEFT and RIGHT to move the cursor. Encoder SW has the same effect as RIGHT. Rotary motion sets an empty position to zero on its first detent and adjusts set positions modulo 10. Hold LEFT for one second to clear the editor. Press OK to submit the current entry or manually relock when unlocked. Every submission in PIN_ENTRY that differs from the four-digit PIN counts as a failure, including an empty or partial entry. The third consecutive failure enters TAMPER_ALARM. The alarm ignores all buttons and encoder input.

The OLED shows the entered digit under the cursor. Other set slots show `*`, and empty slots show `_`. For example, `ENTER PIN: *7__` shows 7 in the second slot. The underline follows the cursor. The display flushes changed text pages in small chunks. PIN entry shows `TRIES 1/3` after a failed attempt when the access-denied message has cleared. The tamper screen shows the first cause, the countdown, and `FAULT ACTIVE` while any fault remains live.

| State | Trigger and condition | Next | Servo and persistence | UI and telemetry |
|---|---|---|---|---|
| Boot / IDLE | Storage restored and sensors ready, then valid PIR presence | PIN_ENTRY | Keep 0° | Show masked editor, public LOCKED |
| Boot | Saved UNLOCKED and no startup fault | UNLOCKED | First servo command is 90°, start a fresh 15 s timer | Show UNLOCKED, queue power-restore event |
| Boot | Saved alarm | TAMPER_ALARM | Command 0°, start a fresh 30 s timer | Resume the siren, RGB alarm, and countdown |
| PIN_ENTRY | LEFT, RIGHT, rotary step, or LEFT hold | PIN_ENTRY | Keep 0° | Update the visible digit, masks, and cursor when they change |
| PIN_ENTRY | 15 s inactivity | PIN_ENTRY | Keep 0° and retain failure count | Clear editor on inactivity |
| PIN_ENTRY | Correct complete PIN, submitted with OK | AMBIENT_CHECK | Keep 0°, start a new LDR session | CHECKING SENSOR, public LOCKED |
| PIN_ENTRY / AMBIENT_CHECK | PIR expires | IDLE | Keep 0°, retain failure count | LOCKED |
| PIN_ENTRY / AMBIENT_CHECK | Wrong or incomplete OK submission, or 10 s LDR timeout | PIN_ENTRY or TAMPER_ALARM | Commit the failure count. The third failure locks immediately and persists the alarm | ACCESS DENIED or 3 WRONG PIN, publish counter change |
| AMBIENT_CHECK | Fresh LDR qualification and valid authentication | UNLOCKED | Commit UNLOCKED and zero failures, then authorize 90° | Success audio, publish UNLOCKED after command |
| UNLOCKED | OK or 15 s expires | IDLE | Commit LOCKED, then command 0° | LOCKED, publish immediately |
| Any state | Confirmed shock or sensor fault | TAMPER_ALARM | Revoke authorization and command 0° immediately. Persist the alarm asynchronously | Siren, red/blue RGB, and urgent tamper snapshot |
| TAMPER_ALARM | 30 s elapsed, sensors healthy, and storage confirms clearance | IDLE | Keep 0°, clear tamper and reset attempts to zero | Refresh UI and publish cleared alarm |

Faults take priority over authentication and power restoration. Alarm recovery is automatic after the 30-second timer and sensor recovery. If a fault remains active, the safe stays in TAMPER_ALARM. A reboot with a saved alarm starts the full timer again. An NVS read or write failure blocks authentication and calls for local maintenance.

## Calibration and actuation

- **PIR**. Set repeat trigger H, minimum delay and middle sensitivity. Ignore output for 60 s, then extend presence for 30 s from the last sampled HIGH.
- **LDR**. Start with steady ambient light and no flashlight. GPIO34 uses raw 12-bit ADC and 11 dB attenuation. Each calibration attempt collects 50 samples at 20 ms intervals. The baseline needs a mean within 200–3800 and usable threshold headroom. The raw-sample standard deviation limit is **120 ADC counts** (`LdrMaxSpread`, TUNE_ON_BENCH) to tolerate moderate lighting flicker. The eight-sample moving average still drives light qualification.
- After three failed boot windows, the safe uses the last good NVS baseline, then the configured default. In IDLE, `LDR CAL?` is visible for up to five seconds after a fallback is selected. With neither fallback, IDLE shows `LDR NOT READY` and authentication stays locked. The sampler retries a 50-sample window every 10 seconds when IDLE or PIN_ENTRY and the line is healthy. An armed session, an alarm, or light above the current low threshold stops a retry. The light guard applies when a reference exists and checks both the raw reading and the moving average. A successful retry saves the new live baseline to NVS and clears the notice. Serial shows `[LDR] baseline <value> (<source>)` when the source changes.
- Light qualification requires 500 ms above the high threshold each session. The high threshold is baseline plus 600 counts, and the low threshold is 200 counts below the high one. A dip to the high threshold or below resets the initial qualification timer. After qualification, the low threshold clears the result. Three successive raw readings below 10 or above 4085 latch a fault. Three good samples establish recovery.
- **MPU**. The GY-521 uses an MPU-6500-compatible chip (`WHO_AM_I=0x70`). The firmware also accepts the MPU-6050 (`0x68`). Both use ±4 g, ±500 dps, and DLPF setting 1 (about 184 Hz). The MPU-6500 has a separate accelerometer filter setting at `0x1D`. A single sample of total acceleration above `ImuShockG` (1.85 g) triggers the alarm. Sampling is every 10 ms. Ignore windows apply while unlocked, for 1 s after a servo move, and for 400 ms after button press-down or encoder activity. Health checks continue during these windows. Enable `SMART_SAFE_LOCK_IMU_DEBUG=1` to log peak total acceleration once per second.
- **Servo**. Command 0° before fitting the horn. Check travel at both angles with the latch disconnected. Servo PWM runs at 50 Hz. The 500 ms hold begins at the PWM command because the system has no position feedback. Test mechanical retention with PWM detached and enable `ServoHoldLocked` if required. Tune the 544–2400 µs range for the actual assembly. The reported angle is the commanded target.
- **Buzzer/PWM**. Servo uses channel 0/timer 0, buzzer channel 2/timer 1, and RGB channels 4–6/timers 2–3. The alarm siren preempts other sound patterns. RGB applies the restored state as soon as its channels attach, then reads the current state each tick. It shows dim red in IDLE, blue during PIN entry, yellow during ambient check, and green when unlocked, including during startup recovery. After PIR warm-up, IDLE pulses purple when Wi-Fi is disconnected. The alarm alternates red and blue every 125 ms. `RgbCommonAnode` inverts the duties when needed.

## FreeRTOS tasks

ESP-IDF measures these stack allocations in bytes. With `SerialStackDetails` enabled, the Arduino loop reports measured high-water marks. The Arduino/ESP32 system task watchdog remains separate from the custom hardware watchdog.

| Task | Priority | Stack bytes | Core | Trigger and data |
|---|---:|---:|---:|---|
| Servo | 8 | 3072 | 1 | Authorization/fault notification and hold deadline |
| Watchdog | 7 | 3072 | 1 | 100 ms I²C checks, immediate raw ADC fault ingress from LDR |
| FSM | 6 | 4096 | 1 | Input/sensor/storage notifications, deadlines checked at most every 20 ms while idle |
| PushButtons | 5 | 2304 | 1 | 5 ms debounce polling, input queue |
| Encoder | 5 | 2304 | 1 | GPIO ISR notification and switch debounce timeout |
| PIR | 5 | 2048 | 1 | 50 ms presence polling, sensor snapshot on change |
| LDR | 5 | 2304 | 1 | 20 ms ADC sampling and session/health snapshots |
| IMU | 5 | 4096 | 1 | 10 ms sampling via bus mutex, health and shock latch |
| Buzzer | 3 | 2304 | 1 | Event and security-mode notifications, pattern deadlines |
| OLED | 3 | 4096 | 1 | View notifications, dirty-page chunks, bounded recovery |
| Storage | 3 | 4096 | 0 | Commit newest requested security record, return sequence acknowledgment |
| WiFi | 2 | 4096 | 0 | Connection/backoff polling when configured |
| MQTT | 2 | 6144 | 0 | Latest-packet queue, broker service and retry |
| Telemetry | 2 | 4096 | 0 | State/fault change notifications and 1 s periodic JSON |
| HTTPS | 2 | 8192 | 0 | Optional fallback packet and TLS retries when CA configured |
| RGB | 1 | 2048 | 0 | 5 ms update interval for state colors, Wi-Fi pulse, and alarm |
| Microphone | 1 | 2304 | 0 | Optional 50 ms ADC/digital snapshot, no authentication role |

| Producer → consumer | Mechanism and overflow |
|---|---|
| Buttons/encoder → FSM | 24-event queue. Drop newest on saturation and increment diagnostics. Pin editing can be retried by the user. |
| Sensors → FSM/HMI | Typed thread-safe snapshots, notifications on meaningful changes, current LDR qualification tagged with the authentication session. |
| Sensors/watchdog/storage → servo/FSM | Active and latched bit masks with revision, then direct notifications. Fault signals do not wait on the input queue. |
| FSM → servo | Current authorization with revision. Servo rechecks the live latch before commanding unlock and checks again after the PWM call. |
| FSM → storage → FSM | One-slot, latest-record request and commit sequence acknowledgment. Normal unlocking and relocking wait for the requested write. The emergency lock command runs before the alarm commit. |
| FSM → OLED/buzzer/telemetry | Read-only snapshots and notifications. Audio keeps the highest pending priority. Screen and transport coalesce updates. |
| Telemetry → MQTT/HTTPS | Separate one-slot latest-packet mailboxes. Offline transitions can be coalesced. |
| OLED/IMU/watchdog → Wire | One priority-inheritance mutex, bounded acquisition and Wire transactions. Networking, NVS, and sound do not run under this mutex. |

If both I²C devices fail, the watchdog attempts a bounded bus reinitialization at most once per second. Device drivers reinitialize after valid communication returns. The watchdog counts actual probe misses during startup.

Preferences stores `safe_state`, `failed_attempts`, `tamper_alert`, `tamper_reason`, and `ldr_base` in the `techquest-safe` namespace. The alarm reason is saved and cleared with the tamper flag, including in the NVS journal used to replay interrupted writes. Boot migrates older records. A previous three-attempt alarm without a stored reason is inferred as `FAILED_ATTEMPTS`. Other old alarms without a cause use `NONE`. A total power loss before a new alarm reaches durable flash can still interrupt that initial write.

## Team 11 telemetry

- Broker `broker.hivemq.com:1883`, topic `techquest2026/smartsafe/team-11/status`. This public connection is unencrypted.
- The latest status is offered every **second**, plus on security state, fault, attempt count, commanded angle, or unlock method change. JSON includes `safe_state`, `tamper_alert`, `failed_attempts`, `ambient_sensor_value`, `servo_angle`, `last_unlock_method`, and `topic`. The unlock method is `none` until the first successful PIN-and-LDR unlock after boot and `pin+ldr` thereafter. The ambient value is 0 until an LDR average is available.
- `tamper_reason` records the first alarm cause. `active_faults` lists faults currently active, grouping related OLED and MPU faults and mapping a shared bus fault to `I2C_MPU`. Updates are queued on changes to either field. Internal faults such as a storage failure appear by name in `active_faults`; when they trigger the alarm first, `tamper_reason` is `NONE` and the OLED shows `ALARM LATCHED`.
- Boot packets include `event: "power_restore"` and the `restored_state` until the MQTT client confirms a publish. The restored state describes NVS at boot. The current state can already be TAMPER_ALARM if a startup fault wins.
- HTTPS fallback posts the same structure to `https://techquest-portal-production.up.railway.app/api/telemetry/11` using a verified certificate. MQTT QoS 0 publish success is local transmission, not portal receipt. Blocking broker/TLS work is isolated from safety and JSON preparation. Fault delivery depends on connectivity and packets already in flight can arrive late.

## Build and test procedure

For a locked development compile with Arduino CLI:

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all --build-property "compiler.cpp.extra_flags=-DSMART_SAFE_LOCK_DEV_BUILD=1" .
```

With the real private PIN set, compile and upload from Arduino IDE in production mode. A checkout without the private PIN intentionally fails production compilation. No build uploads firmware or exercises the physical hardware.

A previous production build for `esp32:esp32:esp32` passed on Arduino-ESP32 3.1.1 with **966,196 bytes of flash** and **47,420 bytes of static RAM**.

To run the hardware-independent tests from the sketch directory with a C++17 compiler:

```bash
c++ -std=c++17 -DSMART_SAFE_LOCK_DEV_BUILD=1 -Wall -Wextra -Werror tests/SecurityTests.cpp src/App/FSM/FSM.cpp src/Sensors/LDR/LdrFilter.cpp src/Actuators/RGB/RGBColor.cpp src/eepromMgr/Storage/StorageRecord.cpp src/Telemetry/TelemetryJson.cpp -o /tmp/smart-safe-lock-tests
/tmp/smart-safe-lock-tests
```

Executed on Windows with a portable C++17 compiler. These results cover the state and filtering logic.

| ID | Initial state and action | Expected | Actual / status |
|---|---|---|---|
| FSM-02 | Lose presence, sensor readiness or authentication eligibility while waiting for storage, including the acknowledgment tick. | Cancel unlock and require a new PIN. | Host assertions passed |
| PIN-01 | Start absent, enter PIN_ENTRY on presence, then exercise an empty OK, cursor bounds and clear, and submit a complete PIN with a leading zero. | Empty OK counts once, masks and cursor update, and a correct complete PIN advances on OK. | Assertions passed / PASS |
| PIN-02 | Submit a PIN with 0, 2, then 3 digits. Leave the position containing a leading zero empty on the last submission. | All three fail. The third latches `FAILED_ATTEMPTS`. | Assertions passed / PASS |
| TAMPER-01 / JSON-01 | Latch two distinct faults, round-trip alarm records, and format active, cleared, and recovery packets. | First cause persists after reboot, active faults deduplicate and clear independently, and undersized output is rejected. | Assertions passed / PASS |
| FSM-01 | Qualify the LDR, withhold the commit reply, then exercise manual and timed relock. | Unlock and relock transitions wait for their respective commits. | Assertions passed / PASS |
| ALARM-01 | Exercise inactivity, presence cancellation, failed attempts, reboot, and recovery across clock rollover. | Only qualifying failures count. The third enters alarm, reboot starts a fresh 30 s, and clearance waits for health and storage. | Assertions passed / PASS |
| RESTORE-01 | Restore UNLOCKED with cold sensors. Repeat with an immediate fault and with a saved tamper flag. | Boot resumes UNLOCKED for a fresh 15 s, while a fault or saved tamper flag takes priority. | Assertions passed / PASS |
| RGB-01 | Evaluate restored states during warm-up, both alarm phases, PIN entry, ambient check, and IDLE with Wi-Fi changes. | Restored UNLOCKED is green, the alarm alternates red and blue, PIN entry is blue, ambient check is yellow, and IDLE is dim red during warm-up. | Assertions passed / PASS |
| LDR-01 | Calibrate at a known fixture value across rollover, apply high then band values, re-arm and inject three invalid raw samples. | Fresh 500 ms qualification, hysteresis, raw sample fault and healthy recovery. | Assertions passed / PASS |
| LDR-02 | Feed three unstable calibration windows, then a stable background window for each fallback fixture. | Stored, default, and missing sources recover to a live baseline when conditions permit. | Assertions passed / PASS |
| LDR-03 | Exercise a retry across clock rollover, a blocked state, an armed session, and light above the low threshold. Interrupt a partial window with a bright sample. | The fallback notice expires in five seconds. Ineligible or bright readings leave the reference alone. A fresh stable window replaces it. | Assertions passed / PASS |
| LDR-04 | Feed a 50-sample window with a 100-count standard deviation. | The window passes the 120-count spread limit. | Assertions passed / PASS |

Physical bench matrix follows.

| ID | Initial state / procedure | Expected result | Actual / status |
|---|---|---|---|
| BTN-H | Wire LEFT/OK/RIGHT per table. Boot holding each switch, then exercise bounce, each short press, holds and ignored states. | Independent 30 ms filtering, no action from boot-held switches, one hold and no release event afterward, cursor bounded. | No bench result / NOT TESTED |
| ENC-H | Enter PIN_ENTRY, rotate both directions across 0/9 and press/hold encoder SW. Tune 2/4 transitions and direction. | First detent sets zero, digits wrap, short SW moves right, long press does not submit, delete, or acknowledge. | No bench result / NOT TESTED |
| PIN-H | Wait for PIR warm-up and trigger presence. Press OK on an empty entry, then with two digits, then with a wrong entry. After alarm clearance, test a correct complete PIN. Separately test inactivity and PIR expiration. | Each mismatched OK counts once and clears the editor. The third starts `FAILED_ATTEMPTS`. A correct complete PIN advances. Inactivity and PIR expiration preserve the count. | No bench result / NOT TESTED |
| FSM-H | Authenticate normally. Repeat for timed relock and short OK relock. Inject a fault at the approval boundary and during unlock. | No unlock without all conditions. Each relock commands 0°. Fault overrides pending unlock. | No bench result / NOT TESTED |
| OLED-H | Step through startup, warm-up, PIN entry, denial, fallback and alarms. Reconnect OLED after a disconnect. | Selected digit, masks, cursor, and tries are readable. Alarm cause and countdown appear. | No bench result / NOT TESTED |
| LDR-H | Boot under unstable lighting, then stabilize the light in IDLE. Repeat while armed or with the light above the low threshold. Check the display with and without a saved baseline. | The fallback notice expires after five seconds. A missing baseline stays visible in IDLE until a stable retry succeeds. Bright or armed windows leave the reference alone. Sampling and line supervision continue. | No bench result / NOT TESTED |
| MPU-H | Confirm range and filter registers, then apply shocks above and below 1.85 g. Repeat while unlocked, near a servo move, and after an input. Disconnect the MPU during an ignore window. | A single over-threshold sample latches the shock alarm outside the ignore windows. I²C and MPU data faults remain active. | No bench result / NOT TESTED |
| WATCH-H | While locked and unlocked, open each I²C connection, open LDR AO, pull it to ground, and use a safe 3.3 V-source test for ADC high fault. Never apply 5 V to an ESP32 input. Test each with concurrent UI/network activity. | Independent two-miss I²C or three-sample ADC qualification. Instrument fault onset to the first 0° PWM command and check ≤500 ms. | No bench result / NOT TESTED |
| ALARM-H | Trigger three failures, a shock, or a wire cut. Operate all inputs during alarm, test a sensor remaining faulty past 30 s, and power-cycle during a saved alarm. | Servo locks immediately, inputs are ignored, LED and siren run, and the timer restarts after power restoration. Alarm clears automatically once both time and health conditions are met. | No bench result / NOT TESTED |
| NVS-H | Unplug USB while UNLOCKED and reconnect after 3 s. Observe the first servo angle and MQTT event. Repeat with a wire disconnected and test interrupted writes against a bench copy. | Saved UNLOCKED starts with a 90° command and restarts the 15 s timer. A confirmed startup fault takes priority. The journal recovers partially written fields. | No bench result / NOT TESTED |
| PWM-H | Observe power and servo pulses at boot, lock, unlock and fault. Measure holding and detachment, toggle hold-locked option and overlap buzzer/RGB with servo. Observe audio timing and preemption. | Correct angle pulse, 500 ms command hold, tested latch retention and no brownout. Expected event frequencies and durations without servo timer interference. | No bench result / NOT TESTED |
| RTOS-H | Run under encoder/UI/network load. Observe stack and heap telemetry, intentionally stress input queue, disconnect I²C devices and drop the network. | Bounded mutex access, no safety fault losses, sufficient measured stack, and no network-induced lock failure. | No bench result / NOT TESTED |
| IOT-H | Subscribe to the team topic and observe reboot, unlock, a fault, network loss, and reconnection. Verify HTTPS fallback with a valid root CA. | Valid JSON every second and on changes. The boot event includes the restored state and stops after MQTT publish confirmation. A tamper update is queued immediately. | No live result / NOT TESTED |

Record the assembled bench demonstration after these checks. Capture presence, PIN/LDR entry, servo, OLED, power restoration, the timed alarm, RGB, and an observed MQTT or portal update.

### Tamper-reason bench checks

Subscribe to the team MQTT topic. Begin each check with the previous alarm cleared.

| Reason | Bench action and expected OLED text |
|---|---|
| `FAILED_ATTEMPTS` | Submit three incomplete PINs. The OLED shows `3 WRONG PIN`. This cause adds no live sensor fault. |
| `SHOCK` | While locked and outside the servo and input ignore windows, apply a light tap that produces a measured sample over 1.85 g. Look for `SHOCK DETECTED`. |
| `I2C_OLED` | Open one OLED signal jumper at the OLED branch. Look for the MQTT reason while the display is offline, then reconnect it and check `OLED WIRE CUT`. |
| `I2C_MPU` | Open one MPU signal jumper at the MPU branch. The OLED shows `MPU WIRE CUT`. |
| `LDR_WIRE` | Open the LDR signal jumper with the GPIO34 pull-down installed. The OLED shows `LDR WIRE CUT`. |

During one alarm, trigger a second fault. Verify that the MQTT and OLED reason stays fixed while `active_faults` and the `FAULT ACTIVE` row track live faults. Power-cycle after the alarm write has committed and verify the same reason returns. Restore sensor health and let the timer expire. Verify `tamper_reason: "NONE"` and `active_faults: []`.

## Organizer confirmation and limitations

Confirm whether **three-button navigation/submission combined with rotary digit editing** satisfies the pushbutton/keypad input requirement. Strict button-only digit entry would need an agreed input mode. Also confirm whether the **FreeRTOS task architecture with a non-blocking FSM and monotonic elapsed-time checks** is accepted under the rulebook's documented `millis()` FSM language. Organizer approval has not been obtained.

The board pinout, encoder direction, calibration fallback, power budget, physical latch position and retention, fault latency, shock sensitivity, stack margins, and live portal behavior require physical verification. The 500 ms target requires a measured fault-to-servo-command interval. The microphone has no authentication role.
