//
// Created by ye on 2026/10/30.
//

#include "ent_main.hpp"

#include "debug.hpp"
#include "dwt.hpp"
#include "ent_devices.hpp"
#include "hal_can.hpp"
#include "tim.h"
#include "usart.h"
#include "vofa.hpp"

// 全局外设对象：构造只绑定句柄，不碰硬件
// WS2812 灯带：TIM3_CH1 / PA6（PWM + DMA1_CH1），第 3 个参数为灯珠数（上限 ws2812Cfg::kMaxLedCount）
Led    led(&htim3, TIM_CHANNEL_1, 64U);

void ent_main(void)
{
        Dwt::init(HAL_RCC_GetHCLKFreq() / 1000000U);

        // CAN 启动顺序：MX_FDCAN1_Init()（main.c 里已完成）
        //   → CanNode::filterInit()（全局过滤器 + RX FIFO0 中断）→ HAL_FDCAN_Start()
        // 顺序错了会收不到任何帧（过滤器必须在启动前配好）。
        if (CanNode::filterInit(&hfdcan1) == HAL_OK)
        {
                (void) HAL_FDCAN_Start(&hfdcan1);
        }

        // VOFA 调试串口：必须在 MX_USART6_UART_Init 之后、任务并发之前初始化
        vofa::init(&huart1);

        // WS2812（TIM3 CH1 / PA6 + DMA）：初始化缓存
        led.init();

        led.set(0, 255, 0);                                     // 绿灯：启动完成


        xTaskCreate(debugTask, "DeBug", 512, nullptr, 5, nullptr);
}
