#pragma once
#include <stdint.h>

namespace PirPins { constexpr uint8_t Out = 36; }

void Pir_Begin(uint32_t now);
bool Pir_Start();
void Pir_Update(uint32_t now);
bool Pir_Warming(uint32_t now);
bool Pir_Present(uint32_t now);
