# Smart Safe Lock

An ESP32 prototype that checks presence, a four-digit PIN and a light sensor before moving a servo latch. FreeRTOS tasks handle the display, sensors, alarm, storage and optional network reporting.

![Assembled Smart Safe Lock prototype](Smart-Safe-Lock/documents/Hardware.jpeg)

## Run the firmware

1. Open [Smart-Safe-Lock.ino](Smart-Safe-Lock/Smart-Safe-Lock.ino) in Arduino IDE. The tested setup uses Arduino-ESP32 3.1.1 and PubSubClient 2.8.
2. Copy [the configuration template](Smart-Safe-Lock/src/PrivateConfig.example.h) to `Smart-Safe-Lock/src/PrivateConfig.h` if it does not exist. Set `SMART_SAFE_LOCK_PIN_CODE` locally. An empty PIN blocks production builds.
3. Leave Wi-Fi credentials empty for offline use. Configuring Wi-Fi enables status reports to a public, unencrypted MQTT topic by default. These reports include lock state and failed attempts. Review the transport settings before connecting a real device.

Keep credentials and compiled firmware out of Git. The PIN is compiled into the firmware. This prototype has not been validated as a production security device.

## Project resources

- [Wiring, setup, state transitions and test instructions](Smart-Safe-Lock/README.md)
- [Architecture diagrams](Smart-Safe-Lock/documents/Smart_Safe_Architecture_v3.pdf)
- [Engineering report](Smart-Safe-Lock/documents/Smart_Safe_Lock_Team11_Engineering_Report.pdf)
- [Host tests](Smart-Safe-Lock/tests/SecurityTests.cpp)
