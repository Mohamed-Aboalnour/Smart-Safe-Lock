#include "src/SchMgr/SchMgr.hpp"

void setup()
{
    Serial.begin(115200);
    SchMgr_Init();
}

void loop()
{
    SchMgr_Diagnostics();
    vTaskDelay(pdMS_TO_TICKS(250));
}
