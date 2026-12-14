#pragma once
#include "../../App/Types.hpp"

bool Storage_Begin(Security &restored);
bool Storage_Start();
bool Storage_Offer(const Security &record);
bool Storage_Ready();
bool Storage_WritePending();
