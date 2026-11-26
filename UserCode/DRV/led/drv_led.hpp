//
// WS2812 RGB LED 驱动（TIM PWM + DMA）
// 基于 STM32G474 @ 170 MHz：TIM3 PSC=0, ARR=212（周期 1.2529 us，798.1 kHz）
//   - '0' 码：CCR = 60  （0.353 us 高 / 0.900 us 低）
//   - '1' 码：CCR = 119 （0.700 us 高 / 0.553 us 低）
//   - RESET ：尾部 240 个 0（~300.7 us 低，兼容 WS2812B 与 WS2812B-V5/C）
// DMA 通道须配置为 Memory -> Periph、HalfWord、Normal 模式，并使能 DMA 中断。
//
#ifndef THREE_FRICTION_DRV_LED_HPP
#define THREE_FRICTION_DRV_LED_HPP

#include <stdint.h>

#include "stm32g4xx_hal.h"

namespace ws2812Cfg
{
        inline constexpr uint16_t kCode0         = 60U;  // 0.3529 us @ 170 MHz
        inline constexpr uint16_t kCode1         = 119U; // 0.7000 us @ 170 MHz
        inline constexpr uint16_t kBitsPerLed    = 24U;  // G8 R8 B8，MSB first
        inline constexpr uint16_t kLeadZeroSlots = 2U;   // 前导低电平，避免首拍毛刺
        inline constexpr uint16_t kResetSlots    = 240U; // ~300.7 us 锁存低电平
        inline constexpr uint16_t kMaxLedCount   = 64U;  // 单条灯带上限（可按需调大）
        inline constexpr uint8_t  kMaxInstances  = 4U;
}

class Led
{
        public:
                struct Rgb
                {
                        uint8_t r = 0;
                        uint8_t g = 0;
                        uint8_t b = 0;
                };

                /// 构造只绑定外设与灯珠数，不碰硬件（安全：可全局/静态定义）
                Led(TIM_HandleTypeDef *htim,
                    uint32_t           channel   = TIM_CHANNEL_1,
                    uint16_t           led_count = 1U);

                ~Led();

                Led(const Led &)            = delete;
                Led &operator=(const Led &) = delete;

                /// 初始化状态（须在 MX_TIMx_Init 之后调用），默认清空并关闭所有灯珠
                void init();

                /// 设置全部灯珠为同一颜色并立即触发 DMA 发送（兼容原 Led::set 接口）
                void set(uint8_t r, uint8_t g, uint8_t b);

                /// 关闭全部灯珠并立即发送
                void off() { set(0, 0, 0); }

                /// 设置单颗灯珠缓存（不立即发送，配合 show() 批量刷新）
                void setPixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b);

                /// 填充全部灯珠缓存（不立即发送）
                void fill(uint8_t r, uint8_t g, uint8_t b);

                /// 清空全部灯珠缓存（不立即发送）
                void clear() { fill(0, 0, 0); }

                /// 编码 GRB 数据并启动 DMA 发送；若上一帧尚未发完返回 HAL_BUSY
                HAL_StatusTypeDef show();

                /// 全局亮度缩放（0~255，默认 255；下次 show() 生效）
                void    setBrightness(uint8_t brightness) { brightness_ = brightness; }
                uint8_t brightness() const { return brightness_; }

                bool     isBusy() const { return busy_; }
                uint16_t count() const { return led_count_; }

                /// 兼容查询接口：返回 0 号灯珠当前颜色
                uint8_t red() const { return pixels_[0].r; }
                uint8_t green() const { return pixels_[0].g; }
                uint8_t blue() const { return pixels_[0].b; }

        private:
                static void pwmPulseFinishedCallback(TIM_HandleTypeDef *htim);
                static void timErrorCallback(TIM_HandleTypeDef *htim);

                void onDmaComplete();
                bool matchesActiveChannel(HAL_TIM_ActiveChannel active) const;

                static Led *instances_[ws2812Cfg::kMaxInstances];

                TIM_HandleTypeDef *htim_       = nullptr;
                uint32_t           channel_    = TIM_CHANNEL_1;
                uint16_t           led_count_  = 1U;
                uint8_t            brightness_ = 255U;
                volatile bool      busy_       = false;

                Rgb pixels_[ws2812Cfg::kMaxLedCount] = {};

                // DMA 发送缓冲：前导 0 + N*24 bit + RESET 0（HalfWord 对齐匹配 DMA 配置）
                static constexpr uint32_t kDmaBufLen =
                        ws2812Cfg::kLeadZeroSlots +
                        static_cast<uint32_t>(ws2812Cfg::kMaxLedCount) * ws2812Cfg::kBitsPerLed +
                        ws2812Cfg::kResetSlots;
                uint16_t dma_buf_[kDmaBufLen] = {};
};

#endif //THREE_FRICTION_DRV_LED_HPP
