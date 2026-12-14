#pragma once
#include <stdint.h>
namespace EncoderPins
{
constexpr uint8_t A = 16;
constexpr uint8_t B = 17;
constexpr uint8_t Switch = 4;
}
void Encoder_Begin();
bool Encoder_Start();
