#include "FSM.hpp"
#include "../../CFG.h"
#include "../Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include "../../eepromMgr/Storage/Storage.hpp"
#include <Arduino.h>

namespace
{
SafeFsm fsm;

void task(void *)
{
    Comm_Listen(Worker::Fsm);
    for (;;)
    {
        const uint32_t now = millis();
        const auto snap = Comm_Read();
        const bool alarmHealthy = Comm_AlarmHealthy(snap);
        if (snap.safety.latched && (fsm.view().state != SafeState::TAMPER_ALARM || !alarmHealthy))
            fsm.fault(now, snap.safety.tamperReason);

        const bool stored = Cfg::StorageEnabled && Storage_Ready();
        InputEvent event;
        if (fsm.view().state == SafeState::TAMPER_ALARM)
            Comm_DiscardInputs();
        else if (fsm.view().state != SafeState::PIN_ENTRY || stored)
            Comm_InputNext(event);
        if (event.type != Input::None && static_cast<int32_t>(event.began - fsm.changedAt()) < 0)
            event.type = Input::None;

        const bool alarmCleared = snap.safety.latched && !fsm.record().tamper && stored &&
                                  Comm_ClearAlarm(snap.safety.revision);

        const auto &sensors = snap.sensors;
        const auto &ldr = sensors.ldr;
        if (ldr.source == BaselineSource::Live)
            fsm.baseline(ldr.baseline);
        const bool calibrated = ldr.source != BaselineSource::Calibrating &&
                                ldr.source != BaselineSource::Missing;
        const bool ready = calibrated && ldr.healthy && sensors.imuReady && sensors.imuAck &&
                           sensors.oledAck && sensors.oledReady && !sensors.warming && snap.angle >= 0;
        const FsmConditions c = {Cfg::CanAuthenticate, sensors.presence, ready, stored,
                                 ldr.qualified && ldr.session == fsm.ldrSession() &&
                                 ldr.session != 0, alarmHealthy, alarmCleared};
        const Sound sound = fsm.step(now, c, event, Cfg::PIN_CODE);
        if (sound == Sound::Alarm)
            Comm_Latch(Fault::Attempts);

        const auto latest = Comm_Read();
        if (latest.safety.latched)
        {
            if (fsm.view().state != SafeState::TAMPER_ALARM || !Comm_AlarmHealthy(latest))
                fsm.fault(now, latest.safety.tamperReason);
            // The shared latch resolves faults that raced with the third failed attempt.
            fsm.confirmLatchedReason(latest.safety.tamperReason);
        }
        Comm_Authorize(fsm.view().state == SafeState::UNLOCKED, latest.safety.revision);
        Comm_ArmLdr(fsm.ldrSession());
        if (Cfg::StorageEnabled && !Storage_Offer(fsm.record()))
            Comm_Fault(Fault::Storage, true);
        Comm_View(fsm.view());
        Comm_Sound(sound);

        // Drain available input without sleeping a full timeout between events.
        if (event.type == Input::None)
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
    }
}
}
void Fsm_Begin(uint32_t now, Security restored)
{
    fsm.begin(now, restored);
    Comm_View(fsm.view());
}
bool Fsm_Start() { return Sch_Start("FSM", task, 4096, 6, 1); }
