//
// Created by ye on 2026/10/30.
//

#include "debug.hpp"

#include <cmath>
#include <stdint.h>

#include "FreeRTOS.h"
#include "task.h"

#include "drv_dji_motor.hpp"
#include "ent_devices.hpp"
#include "hal_can.hpp"
#include "cotr.hpp"
#include "vofa.hpp"


void debugTask(void *ptr)
{
        (void) ptr;

        static constexpr TickType_t kMotorCtrlPeriodMs = 5000U;

        TickType_t last_wake = xTaskGetTickCount();
        for (;;)
        {
                led.set(0, 255, 0);
                vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kMotorCtrlPeriodMs));

                led.set(0, 0, 255);
                vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kMotorCtrlPeriodMs));
        }
}
