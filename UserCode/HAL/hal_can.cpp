//
// Created by ye on 2026/10/30.
//

#include "hal_can.hpp"

etl::vector<CanNode *, canCfg::kCanNodeSizeMax> CanNode::node_tab;

namespace
{
        constexpr uint32_t kClassicPayloadMax = 8U; // 经典帧上限（DJI 电机只用 8 字节）

        // 长度 → FDCAN DLC 编码（0~8 直接对应，9/10/11/12/13/14/15 → 12/16/20/24/32/48/64 字节）
        uint32_t dlcFromLen(uint16_t len)
        {
                if (len <= kClassicPayloadMax) { return len; } // FDCAN_DLC_BYTES_n == n

                switch (len)
                {
                        case 12: return FDCAN_DLC_BYTES_12;
                        case 16: return FDCAN_DLC_BYTES_16;
                        case 20: return FDCAN_DLC_BYTES_20;
                        case 24: return FDCAN_DLC_BYTES_24;
                        case 32: return FDCAN_DLC_BYTES_32;
                        case 48: return FDCAN_DLC_BYTES_48;
                        case 64: return FDCAN_DLC_BYTES_64;
                        default: return FDCAN_DLC_BYTES_8;
                }
        }

        // FDCAN DLC 编码 → 实际字节数
        uint16_t lenFromDlc(uint32_t dlc)
        {
                switch (dlc)
                {
                        case FDCAN_DLC_BYTES_12: return 12;
                        case FDCAN_DLC_BYTES_16: return 16;
                        case FDCAN_DLC_BYTES_20: return 20;
                        case FDCAN_DLC_BYTES_24: return 24;
                        case FDCAN_DLC_BYTES_32: return 32;
                        case FDCAN_DLC_BYTES_48: return 48;
                        case FDCAN_DLC_BYTES_64: return 64;
                        default: return static_cast<uint16_t>(dlc > kClassicPayloadMax ? kClassicPayloadMax : dlc);
                }
        }
}

HAL_StatusTypeDef CanNode::send(const uint8_t *data, uint16_t len)
{
        if (hfdcan_ == nullptr || data == nullptr) { return HAL_ERROR; }
        if (len > kClassicPayloadMax) { len = kClassicPayloadMax; } // 经典 CAN 单帧上限

        FDCAN_TxHeaderTypeDef tx_header = {};
        tx_header.Identifier           = id_ & canCfg::kStdIdMask;
        tx_header.IdType               = FDCAN_STANDARD_ID;
        tx_header.TxFrameType          = FDCAN_DATA_FRAME;
        tx_header.DataLength           = dlcFromLen(len);
        tx_header.ErrorStateIndicator  = FDCAN_ESI_ACTIVE;
        tx_header.BitRateSwitch        = FDCAN_BRS_OFF;
        tx_header.FDFormat             = FDCAN_CLASSIC_CAN;
        tx_header.TxEventFifoControl   = FDCAN_NO_TX_EVENTS;
        tx_header.MessageMarker        = 0;

        // HAL 的 pData 形参是 uint8_t[]（非 const），只能就地去掉 const
        return HAL_FDCAN_AddMessageToTxFifoQ(hfdcan_, &tx_header, const_cast<uint8_t *>(data));
}

HAL_StatusTypeDef CanNode::sendEx(const uint8_t *data, uint16_t len)
{
        if (hfdcan_ == nullptr || data == nullptr) { return HAL_ERROR; }
        if (len > kClassicPayloadMax) { len = kClassicPayloadMax; }

        FDCAN_TxHeaderTypeDef tx_header = {};
        tx_header.Identifier           = id_ & canCfg::kExtIdMask;
        tx_header.IdType               = FDCAN_EXTENDED_ID;
        tx_header.TxFrameType          = FDCAN_DATA_FRAME;
        tx_header.DataLength           = dlcFromLen(len);
        tx_header.ErrorStateIndicator  = FDCAN_ESI_ACTIVE;
        tx_header.BitRateSwitch        = FDCAN_BRS_OFF;
        tx_header.FDFormat             = FDCAN_CLASSIC_CAN;
        tx_header.TxEventFifoControl   = FDCAN_NO_TX_EVENTS;
        tx_header.MessageMarker        = 0;

        return HAL_FDCAN_AddMessageToTxFifoQ(hfdcan_, &tx_header, const_cast<uint8_t *>(data));
}

HAL_StatusTypeDef CanNode::onFrame(const uint8_t *data, uint16_t len)
{
        return HAL_ERROR;
}


HAL_StatusTypeDef CanNode::filterInit(FDCAN_HandleTypeDef *hfdcan)
{
        if (hfdcan == nullptr) { return HAL_ERROR; }

        // FDCAN 的过滤器是"全局资源"：bxCAN 的 FilterBank/SlaveStartFilterBank 概念不再存在。
        // 若 CubeMX 分配了标准 ID 过滤器（StdFiltersNbr > 0），先配一个 mask=0 的全匹配过滤器，
        // 保证所有帧都进 RX FIFO0；未匹配的帧再由全局过滤器放行。ID 分发仍留给软件层。
        if (hfdcan->Init.StdFiltersNbr > 0U)
        {
                FDCAN_FilterTypeDef filter = {};
                filter.IdType       = FDCAN_STANDARD_ID;
                filter.FilterIndex  = 0U;
                filter.FilterType   = FDCAN_FILTER_MASK;
                filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
                filter.FilterID1    = 0U; // 匹配 ID
                filter.FilterID2    = 0U; // mask=0 → 不关心任何位 → 全匹配

                const HAL_StatusTypeDef fst = HAL_FDCAN_ConfigFilter(hfdcan, &filter);
                if (fst != HAL_OK) { return fst; }
        }

        const HAL_StatusTypeDef st = HAL_FDCAN_ConfigGlobalFilter(
                                                                  hfdcan,
                                                                  FDCAN_ACCEPT_IN_RX_FIFO0,
                                                                  FDCAN_ACCEPT_IN_RX_FIFO0,
                                                                  FDCAN_REJECT_REMOTE,
                                                                  FDCAN_REJECT_REMOTE
                                                                 );
        if (st != HAL_OK) { return st; }

        return HAL_FDCAN_ActivateNotification(hfdcan, FDCAN_IT_RX_FIFO0_NEW_MESSAGE, 0);
}

// ─────────────── FDCAN 中断回调（覆盖 HAL 的 weak 版本）───────────────
extern "C" void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t RxFifo0ITs)
{
        if ((RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) == 0U) { return; }

        FDCAN_RxHeaderTypeDef hdr      = {};
        uint8_t               data[64] = {};

        while (HAL_FDCAN_GetRxFifoFillLevel(hfdcan, FDCAN_RX_FIFO0) > 0U)
        {
                if (HAL_FDCAN_GetRxMessage(hfdcan, FDCAN_RX_FIFO0, &hdr, data) != HAL_OK) { break; }

                const uint32_t id  = hdr.Identifier;
                const uint16_t len = lenFromDlc(hdr.DataLength);

                for (CanNode *n : CanNode::nodes())
                {
                        if (n == nullptr || n->getHcan() != hfdcan) { continue; }
                        if ((id & n->getIdMask()) == (n->getFeedbackId() & n->getIdMask()))
                        {
                                (void) n->onFrame(data, len);
                        }
                }
        }
}
