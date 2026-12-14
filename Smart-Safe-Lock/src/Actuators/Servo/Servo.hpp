#pragma once
#include <stdint.h>

namespace ServoPins { constexpr uint8_t Signal = 18; }

bool Servo_Begin(uint8_t angle, uint32_t now);
bool Servo_Start();
bool Servo_Command(uint8_t angle, uint32_t now);
bool Servo_Update(uint32_t now);
int16_t Servo_Angle();
