#pragma once
#include "../Types.hpp"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

enum class Worker : uint8_t { Fsm, Servo, Oled, Buzzer, Telemetry, Ldr, Imu, Count };
bool Comm_Begin();
void Comm_Listen(Worker listener);
void Comm_Wake(Worker listener);
Snapshot Comm_Read();
void Comm_Fault(Fault fault, bool active);
void Comm_Latch(Fault fault, TamperReason reason = TamperReason::NONE);
bool Comm_AlarmHealthy(const Snapshot &snapshot);
bool Comm_ClearAlarm(uint32_t revision);
void Comm_Authorize(bool unlock, uint32_t revision);
void Comm_Servo(int16_t angle, uint32_t now);
void Comm_View(const SafeView &view);
void Comm_ArmLdr(uint32_t session);
uint32_t Comm_LdrSession();
void Comm_Ldr(const LdrView &view);
void Comm_Pir(bool presence, bool warming);
void Comm_Imu(bool ready, bool motion, bool quiet);
void Comm_Oled(bool ready);
void Comm_Checks(bool oled, bool imu);
void Comm_Wifi(bool connected);
void Comm_Input(InputEvent event);
void Comm_InputActivity(uint32_t now);
void Comm_DiscardInputs();
bool Comm_InputNext(InputEvent &event);
uint32_t Comm_DroppedInputs();
void Comm_Sound(Sound sound);
Sound Comm_TakeSound();
