#include "WIFI.hpp"
#include "../CFG.h"

#if WIFI_MODULE
#include "../App/Communication/Communication.hpp"
#include "../SchMgr/SchMgr.hpp"
#include <WiFi.h>

namespace
{
void task(void *)
{
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(Cfg::WifiSsid, Cfg::WifiPassword);
    uint32_t last = millis();
    for (;;)
    {
        const uint32_t now = millis();
        const bool connected = WIFI_Connected();
        Comm_Wifi(connected);
        if (!connected && now - last >= Cfg::ReconnectMs)
        {
            last = now;
            WiFi.reconnect();
        }
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}
}
bool WIFI_Start() { return !Cfg::WifiSsid[0] || Sch_Start("WiFi", task, 4096, 2, 0); }
bool WIFI_Connected() { return Cfg::WifiSsid[0] && WiFi.status() == WL_CONNECTED; }
#endif
