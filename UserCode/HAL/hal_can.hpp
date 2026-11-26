//
// Created by ye on 2026/10/30.
//

#ifndef THREE_FRICTION_HAL_CAN_HPP
#define THREE_FRICTION_HAL_CAN_HPP

#include <stdint.h>
#include "fdcan.h"
#include <etl/vector.h>

class CanNode;

namespace canCfg
{
        // FDCAN 没有 bxCAN 的过滤器组/bank 概念：本驱动用全局过滤器
        // （全部放行到 RX FIFO0），ID 匹配在软件层按 CanNode 分发。
        inline constexpr uint32_t kStdIdMask = 0x7FFU;
        inline constexpr uint32_t kExtIdMask = 0x1FFFFFFFU;

        //掩码预设
        inline constexpr uint32_t kIdMaskNone = 0x7FF; //标准帧11位全匹配
        inline constexpr uint32_t kIdMaskLow8 = 0x780; //只比较高4位(ID 分组)

        inline constexpr uint8_t kCanNodeSizeMax = 32;
}

class CanNode
{
        public:
                CanNode(
                        FDCAN_HandleTypeDef *hfdcan,
                        uint32_t             id,
                        uint32_t             feedback_id,
                        uint32_t             id_mask
                )
                        : hfdcan_(hfdcan),
                          id_(id),
                          feedback_id_(feedback_id),
                          id_mask_(id_mask)
                {
                        uint32_t primask = __get_PRIMASK();
                        __disable_irq();
                        if (node_tab.size() < canCfg::kCanNodeSizeMax)
                                node_tab.push_back(this);
                        else
                                __BKPT(0);
                        __set_PRIMASK(primask);
                }

                virtual ~CanNode()
                {
                        uint32_t primask = __get_PRIMASK();
                        __disable_irq();
                        node_tab.erase(
                                       etl::remove(
                                                   node_tab.begin(),
                                                   node_tab.end(), this
                                                  ),
                                       node_tab.end()
                                      );
                        __set_PRIMASK(primask);
                }

                // 会自我注册进全局表的对象不能被拷贝：
                // 拷贝构造不执行注册逻辑（对象不在表里），但析构却会去表里删自己。
                CanNode(const CanNode &)            = delete;
                CanNode &operator=(const CanNode &) = delete;



                // 只读遍历接口（供中断分发使用），增删仍由构造/析构负责
                static const etl::ivector<CanNode *> &nodes() { return node_tab; }

                FDCAN_HandleTypeDef *getHcan() const { return hfdcan_; }
                uint32_t             getId() const { return id_; }
                uint32_t             getFeedbackId() const { return feedback_id_; }
                uint32_t             getIdMask() const { return id_mask_; }

                void setHcan(FDCAN_HandleTypeDef *hfdcan) { hfdcan_ = hfdcan; };
                void setId(uint32_t id) { id_ = id; }
                void setFeedbackId(uint32_t feedback_id) { feedback_id_ = feedback_id; }
                void setIdMask(uint32_t id_mask) { id_mask_ = id_mask; }

                virtual HAL_StatusTypeDef onFrame(const uint8_t *data, uint16_t len);

                // FDCAN 接收配置：全局过滤器全放行 + 打开 RX FIFO0 新报文中断
                static HAL_StatusTypeDef filterInit(FDCAN_HandleTypeDef *hfdcan);


        protected:
                HAL_StatusTypeDef send(const uint8_t *data, uint16_t len);

                HAL_StatusTypeDef sendEx(const uint8_t *data, uint16_t len);

        private:
                static etl::vector<CanNode *, canCfg::kCanNodeSizeMax> node_tab;

                FDCAN_HandleTypeDef *hfdcan_      = nullptr;
                uint32_t             id_          = 0x00;
                uint32_t             feedback_id_ = 0x00;
                uint32_t             id_mask_     = 0x00;
};

#endif //THREE_FRICTION_HAL_CAN_HPP
