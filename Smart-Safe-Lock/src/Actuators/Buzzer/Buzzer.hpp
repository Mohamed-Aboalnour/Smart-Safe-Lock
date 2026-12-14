#pragma once
#include "../../App/Types.hpp"

namespace BuzzerPins { constexpr uint8_t Signal = 19; }
void Buzzer_Begin();
bool Buzzer_Start();
void Buzzer_Play(Sound event, uint32_t now);
void Buzzer_SetMode(Sound mode, uint32_t now);
void Buzzer_Update(uint32_t now);
