/*
 * main.cpp
 *
 *  Predictive Maintenance - FreeRTOS + C++ drivers + TinyML on STM32F103C8
 *
 *    MPU6050  -> vibration features -> tiny MLP (trained in PyTorch, ml/train.py)
 *    DHT11    -> temperature / humidity
 *    Health index + trend regression -> predicted time-to-failure
 *    Relay + L293D motor = the machine, RGB LED + buzzer = alarms,
 *    SSD1306 OLED = HMI, 3 buttons = RUN / ACK / MODE, USART1 = CSV log
 *
 *  Clock: HSI 8 MHz (reset default, set by SystemInit) - no PLL, no HAL_Init.
 */

#include "main.h"
#include "board.h"
#include "app_tasks.h"

#include "FreeRTOS.h"
#include "task.h"

int main(void)
{
    // Priority grouping 4 (all bits preemption) - required by the FreeRTOS CM3 port
    NVIC_SetPriorityGrouping(3U);

    const board::InitResult hw = board::init();

    if (!app::createTasks(hw.imuOk, hw.oledOk)) {
        Error_Handler();                      // not enough FreeRTOS heap
    }

    vTaskStartScheduler();                    // never returns

    Error_Handler();
    return 0;
}

// ============================================================================
//  Fail-safe handlers (C linkage: called from C code / the kernel)
// ============================================================================
extern "C" {

void Error_Handler(void)
{
    __disable_irq();
    board::enterSafeState();
    for (;;) {}
}

void vApplicationStackOverflowHook(TaskHandle_t task, char* taskName)
{
    (void)task;
    (void)taskName;                           // inspect in the debugger
    Error_Handler();
}

void vApplicationMallocFailedHook(void)
{
    Error_Handler();
}

void HardFault_Handler(void)
{
    board::enterSafeState();
    for (;;) {}
}

} // extern "C"
