//
// 全局外设对象声明（只给 C++ 文件用）
// 定义在 ent_main.cpp，构造只绑定句柄不碰硬件，init() 在 ent_main() 里调用。
//
#ifndef THREE_FRICTION_ENT_DEVICES_HPP
#define THREE_FRICTION_ENT_DEVICES_HPP

#include "buzzer/drv_buzzer.hpp"
#include "led/drv_led.hpp"

extern Led    led;       // TIM3 CH1 / PA6（WS2812，PWM + DMA）


#endif //THREE_FRICTION_ENT_DEVICES_HPP
