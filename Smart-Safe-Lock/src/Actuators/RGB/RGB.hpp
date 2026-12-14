#pragma once
#include <stdint.h>

struct Snapshot;

namespace RgbPins
{
constexpr uint8_t Red = 25;
constexpr uint8_t Green = 26;
constexpr uint8_t Blue = 27;
}
bool Rgb_Start();
uint32_t Rgb_ColorFor(const Snapshot &snapshot, uint32_t now);
