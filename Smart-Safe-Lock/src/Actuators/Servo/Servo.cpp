#include "Servo.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <Arduino.h>

namespace
{
constexpr uint8_t Channel = 0; // LEDC timer 0, reserved for the servo.
constexpr uint32_t Frequency = 50;
constexpr uint8_t Resolution = 14;
bool attached;
int16_t commanded = -1;
uint32_t commandTime;
}

bool Servo_Begin(uint8_t angle, uint32_t now)
{
    return Servo_Command(angle, now);
}

bool Servo_Command(uint8_t angle, uint32_t now)
{
    if (commanded == angle)
        return true;
    if (!attached)
        attached = ledcAttachChannel(ServoPins::Signal, Frequency, Resolution, Channel);
    if (!attached)
        return false;

    const uint32_t pulse = Cfg::ServoMinUs +
        static_cast<uint32_t>(Cfg::ServoMaxUs - Cfg::ServoMinUs) * angle / 180;
    const uint32_t duty = pulse * (1UL << Resolution) / (1000000UL / Frequency);
    if (!ledcWrite(ServoPins::Signal, duty))
    {
        commanded = -1;
        return false;
    }
    commanded = angle;
    commandTime = now;
    return true;
}

bool Servo_Update(uint32_t now)
{
    if (!attached || now - commandTime < Cfg::ServoHoldAfterMoveMs ||
        (Cfg::ServoHoldLocked && commanded == Cfg::ServoLockAngle))
        return true;

    if (!ledcDetach(ServoPins::Signal))
        return false;
    attached = false;
    pinMode(ServoPins::Signal, OUTPUT);
    digitalWrite(ServoPins::Signal, LOW);
    return true;
}

int16_t Servo_Angle() { return commanded; }

namespace
{
void task(void *)
{
    Comm_Listen(Worker::Servo);
    for (;;)
    {
        const auto requested = Comm_Read().safety;
        const uint32_t now = millis();
        if (requested.unlock && !requested.latched)
        {
            const auto gate = Comm_Read().safety;
            if (gate.unlock && !gate.latched && gate.revision == requested.revision &&
                !Servo_Command(Cfg::ServoUnlockAngle, now))
                Comm_Fault(Fault::Servo, true);
        }
        const auto current = Comm_Read().safety;
        if (!current.unlock || current.latched)
            Comm_Fault(Fault::Servo, !Servo_Command(Cfg::ServoLockAngle, now));
        if (!Servo_Update(now))
            Comm_Fault(Fault::Servo, true);
        Comm_Servo(Servo_Angle(), now);
        const bool holding = attached &&
            (!Cfg::ServoHoldLocked || commanded != Cfg::ServoLockAngle);
        const TickType_t wait = holding || commanded < 0 ? pdMS_TO_TICKS(10) : portMAX_DELAY;
        ulTaskNotifyTake(pdTRUE, wait);
    }
}
}

bool Servo_Start() { return Sch_Start("Servo", task, 3072, 8, 1); }
