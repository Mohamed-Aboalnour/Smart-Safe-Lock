#pragma once
#include <stdint.h>
namespace MicrophonePins
{
constexpr uint8_t Analog = 33;
constexpr uint8_t Digital = 35;
}
struct MicrophoneReading { uint16_t analog; bool digital; };
void Microphone_Begin();
bool Microphone_Start();
MicrophoneReading Microphone_Read();
