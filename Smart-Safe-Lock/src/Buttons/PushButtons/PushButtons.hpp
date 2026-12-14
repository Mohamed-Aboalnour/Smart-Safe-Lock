#pragma once
#include <stdint.h>

namespace PushButtonPins
{
constexpr uint8_t Left = 32;
constexpr uint8_t Ok = 14;
constexpr uint8_t Right = 13;
}
void PushButtons_Begin();
bool PushButtons_Start();
