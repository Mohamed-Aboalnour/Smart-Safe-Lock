#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

bool Sch_Start(const char *name, TaskFunction_t entry, uint32_t stackBytes, unsigned priority, int core);
void SchMgr_Init();
void SchMgr_Diagnostics();
bool SchMgr_DiagnosticsReady();
void SchMgr_PrintMemory();
