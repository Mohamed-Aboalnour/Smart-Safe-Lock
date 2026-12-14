#pragma once
#include "../../App/Types.hpp"

bool StorageRecord_Valid(const Security &record);
void StorageRecord_Normalize(Security &record, bool legacy);
uint32_t StorageRecord_Pack(const Security &record);
bool StorageRecord_Unpack(uint32_t data, Security &record);
