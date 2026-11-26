//
// WS2812 RGB LED 驱动实现（TIM PWM + DMA）
//
#include "led/drv_led.hpp"

#include <cstring>

Led *Led::instances_[ws2812Cfg::kMaxInstances] = {};

namespace
{
        inline uint8_t scaleChannel(uint8_t value, uint8_t brightness)
        {
                if (brightness == 255U) { return value; }
                return static_cast<uint8_t>((static_cast<uint16_t>(value) * brightness + 127U) / 255U);
        }

        inline void encodeByte(uint16_t *dst, uint8_t byte)
        {
                for (uint8_t bit = 0U; bit < 8U; ++bit)
                {
                        dst[bit] = ((byte & 0x80U) != 0U) ? ws2812Cfg::kCode1 : ws2812Cfg::kCode0;
                        byte <<= 1U;
                }
        }
} // namespace

Led::Led(TIM_HandleTypeDef *htim, uint32_t channel, uint16_t led_count)
        : htim_(htim),
          channel_(channel)
{
        if (led_count == 0U) { led_count = 1U; }
        if (led_count > ws2812Cfg::kMaxLedCount) { led_count = ws2812Cfg::kMaxLedCount; }
        led_count_ = led_count;

        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        for (uint8_t i = 0U; i < ws2812Cfg::kMaxInstances; ++i)
        {
                if (instances_[i] == nullptr)
                {
                        instances_[i] = this;
                        break;
                }
        }
        __set_PRIMASK(primask);
}

Led::~Led()
{
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        for (uint8_t i = 0U; i < ws2812Cfg::kMaxInstances; ++i)
        {
                if (instances_[i] == this)
                {
                        instances_[i] = nullptr;
                        break;
                }
        }
        __set_PRIMASK(primask);
}

void Led::init()
{
        if (htim_ == nullptr) { return; }

        busy_ = false;
        for (Rgb &px : pixels_) { px = {}; }
        std::memset(dma_buf_, 0, sizeof(dma_buf_));
        __HAL_TIM_SET_COMPARE(htim_, channel_, 0U);

        // 注册 TIM PWM DMA 完成与错误回调（依赖 USE_HAL_TIM_REGISTER_CALLBACKS == 1）
        (void) HAL_TIM_RegisterCallback(htim_, HAL_TIM_PWM_PULSE_FINISHED_CB_ID, &Led::pwmPulseFinishedCallback);
        (void) HAL_TIM_RegisterCallback(htim_, HAL_TIM_ERROR_CB_ID, &Led::timErrorCallback);
}

void Led::setPixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b)
{
        if (index >= led_count_) { return; }
        pixels_[index] = {r, g, b};
}

void Led::fill(uint8_t r, uint8_t g, uint8_t b)
{
        for (uint16_t i = 0U; i < led_count_; ++i)
        {
                pixels_[i] = {r, g, b};
        }
}

void Led::set(uint8_t r, uint8_t g, uint8_t b)
{
        fill(r, g, b);
        (void) show();
}

HAL_StatusTypeDef Led::show()
{
        if (htim_ == nullptr) { return HAL_ERROR; }

        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        if (busy_)
        {
                __set_PRIMASK(primask);
                return HAL_BUSY;
        }
        busy_ = true;
        __set_PRIMASK(primask);

        // 1) 前导低电平
        uint32_t pos = 0U;
        for (uint16_t i = 0U; i < ws2812Cfg::kLeadZeroSlots; ++i)
        {
                dma_buf_[pos++] = 0U;
        }

        // 2) WS2812 帧数据：GRB 顺序，每字节 MSB first
        for (uint16_t i = 0U; i < led_count_; ++i)
        {
                const uint8_t g = scaleChannel(pixels_[i].g, brightness_);
                const uint8_t r = scaleChannel(pixels_[i].r, brightness_);
                const uint8_t b = scaleChannel(pixels_[i].b, brightness_);

                encodeByte(&dma_buf_[pos], g);
                pos += 8U;
                encodeByte(&dma_buf_[pos], r);
                pos += 8U;
                encodeByte(&dma_buf_[pos], b);
                pos += 8U;
        }

        // 3) RESET 锁存低电平
        std::memset(&dma_buf_[pos], 0, ws2812Cfg::kResetSlots * sizeof(uint16_t));
        pos += ws2812Cfg::kResetSlots;

        // 4) 启动 PWM + DMA（DMA 已配成 HalfWord，HAL 接口形参需转为 uint32_t*）
        __HAL_TIM_SET_COMPARE(htim_, channel_, 0U);
        __HAL_TIM_SET_COUNTER(htim_, 0U);

        const HAL_StatusTypeDef st = HAL_TIM_PWM_Start_DMA(
                htim_,
                channel_,
                reinterpret_cast<uint32_t *>(dma_buf_),
                static_cast<uint16_t>(pos)
        );
        if (st != HAL_OK)
        {
                busy_ = false;
        }
        return st;
}

bool Led::matchesActiveChannel(HAL_TIM_ActiveChannel active) const
{
        switch (channel_)
        {
                case TIM_CHANNEL_1: return active == HAL_TIM_ACTIVE_CHANNEL_1;
                case TIM_CHANNEL_2: return active == HAL_TIM_ACTIVE_CHANNEL_2;
                case TIM_CHANNEL_3: return active == HAL_TIM_ACTIVE_CHANNEL_3;
                case TIM_CHANNEL_4: return active == HAL_TIM_ACTIVE_CHANNEL_4;
                default: return false;
        }
}

void Led::onDmaComplete()
{
        if (htim_ != nullptr)
        {
                (void) HAL_TIM_PWM_Stop_DMA(htim_, channel_);
                __HAL_TIM_SET_COMPARE(htim_, channel_, 0U);
        }
        busy_ = false;
}

void Led::pwmPulseFinishedCallback(TIM_HandleTypeDef *htim)
{
        if (htim == nullptr) { return; }

        for (uint8_t i = 0U; i < ws2812Cfg::kMaxInstances; ++i)
        {
                Led *inst = instances_[i];
                if (inst != nullptr &&
                    inst->htim_ == htim &&
                    inst->matchesActiveChannel(htim->Channel))
                {
                        inst->onDmaComplete();
                }
        }
}

void Led::timErrorCallback(TIM_HandleTypeDef *htim)
{
        if (htim == nullptr) { return; }

        for (uint8_t i = 0U; i < ws2812Cfg::kMaxInstances; ++i)
        {
                Led *inst = instances_[i];
                if (inst != nullptr && inst->htim_ == htim && inst->busy_)
                {
                        inst->onDmaComplete();
                }
        }
}
