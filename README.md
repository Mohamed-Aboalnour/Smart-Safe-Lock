# Smart Safe Lock

Smart Safe Lock is an ESP32 prototype that controls a servo latch and reports its state over MQTT. The ESP32 makes access decisions locally, so the lock can operate without Wi-Fi.

[Setup and wiring](Smart-Safe-Lock/README.md) · [Architecture diagrams](Smart-Safe-Lock/documents/Smart_Safe_Architecture_v3.pdf) · [Engineering report](Smart-Safe-Lock/documents/Smart_Safe_Lock_Team11_Engineering_Report.pdf)

## From motion to unlock

<img align="right" width="185" src="Smart-Safe-Lock/documents/Hardware.jpeg" alt="Assembled prototype with an ESP32, breadboards, sensors and a servo latch">

1. **Presence.** A PIR sensor detects motion and activates the PIN screen on the OLED.
2. **PIN entry.** The user rotates the encoder to select each digit and uses the buttons to navigate and submit a four-digit PIN.
3. **Light check.** A correct PIN starts a 10-second window. The light sensor reading must stay above its calibrated threshold for 500 ms.
4. **Release.** The controller saves the new state and commands the servo to 90°. It relocks after 15 seconds or when the user presses OK.

Three consecutive failed attempts trigger an alarm. The controller also monitors shock and sensor faults. It records the first alarm cause and tracks active faults separately. The alarm can clear after 30 seconds once the hardware is healthy and storage confirms the reset.

<br clear="right">

## Live telemetry

The **green panel at the bottom** of each screenshot shows the live MQTT message from Team 11’s ESP32. The simulator above it has its own controls and can show a different state.

| Locked · 0° command | Unlocked · 90° command |
|:---:|:---:|
| [![Live MQTT panel reporting a locked safe](Smart-Safe-Lock/documents/Locked.jpeg)](Smart-Safe-Lock/documents/Locked.jpeg) | [![Live MQTT panel reporting an unlocked safe](Smart-Safe-Lock/documents/Unlocked.jpeg)](Smart-Safe-Lock/documents/Unlocked.jpeg) |

The firmware publishes status once per second and on state changes. Reports include the light reading, failed attempts, alarm cause and commanded servo angle. The angle is a command, not a measurement of the latch position.

## Firmware design

The firmware runs C++ tasks under FreeRTOS. A state machine coordinates access while separate tasks handle sensor sampling, actuator control, storage and network traffic.

| Component | Responsibility |
| --- | --- |
| [State machine](Smart-Safe-Lock/src/App/FSM/FSM.cpp) | PIN editing, timing, access decisions and alarm recovery |
| [Storage](Smart-Safe-Lock/src/eepromMgr/Storage/Storage.cpp) | Saves state and failed attempts in ESP32 nonvolatile storage and recovers interrupted writes |
| [Telemetry](Smart-Safe-Lock/src/Telemetry/Telemetry.cpp) | Queues status updates and manages the optional HTTPS fallback |
| [Host tests](Smart-Safe-Lock/tests/SecurityTests.cpp) | Exercises state transitions, power restoration, light calibration and JSON formatting without a board |

## Getting started

1. Follow the [wiring and power guide](Smart-Safe-Lock/README.md#gpio-and-power). The prototype uses a classic ESP32 Dev Module.
2. Install Arduino-ESP32 and PubSubClient in Arduino IDE. The project was developed with Arduino-ESP32 3.1.1 and PubSubClient 2.8.
3. Copy [the configuration template](Smart-Safe-Lock/src/PrivateConfig.example.h) to `Smart-Safe-Lock/src/PrivateConfig.h` if it does not already exist. Set `SMART_SAFE_LOCK_PIN_CODE` locally as a quoted four-digit string. Git ignores the private file.
4. Open [Smart-Safe-Lock.ino](Smart-Safe-Lock/Smart-Safe-Lock.ino), select the board and port, then upload. Open Serial Monitor at **115200 baud** to follow startup and calibration.

**For an offline demo**, leave the Wi-Fi fields empty. The default MQTT broker is public and unencrypted. Keep credentials and compiled firmware private, since the firmware embeds the PIN.
