# ADC / COMP 引脚重排方案

## Context

`armor.ioc` 当前的 11 路模拟输入散在 PA0/PA1/PA2/PA4、PA7、PB0/PB1、PB11/PB12/PB13/PB14，
PCB 还没开始画，想趁现在把输入排成连续脚段，减少走线交叉。

已确认的需求：
- 7 个 COMP 各需独立 INP 引脚，用于检测 7 个点位的**首波到达**，判断波源
- **6 路用于定位**（阈值相同），**1 路用于粗判断波幅**（独立阈值），其余分配不限
- 6 路定位要**由定时器捕获打时间戳**，定时器越密集越好（尽量塞满少数几个 TIM，减少跨时基）
- 1 路波幅判断配**中断**
- 4 路 ADC 作为 COMP 效果不好时的备份，做**相关法**定位 ⇒ 采样率越高越好

结论：**4 个 ADC 必须各采一路**（见采样率一节）；6 路捕获用 **TIM2（4 路）+ TIM5（2 路）**，
两个都是 32 位、170MHz、无溢出；剩下的 **COMP6 走 EXTI 中断**。11 个模拟脚落在 3 个连续簇。

## 硬件约束（LQFP48，数据来自 `/opt/stm32cubemx/db/mcu/STM32G474C(B-C-E)Tx.xml`）

封装引脚序：

| 位置 | 引脚 |
|---|---|
| 左列 1→12 | VBAT, PC13, PC14, PC15, **PF0**(HSE), **PF1**(HSE), NRST, **PA0**, **PA1**, **PA2**, **PA3**, **PA4** |
| 底边 13→24 | **PA5**, **PA6**, **PA7**, **PB0**, **PB1**, **PB2**, VSSA, VREF+, VDDA, **PB10**, VSS, VDD |
| 右边 25→36 | **PB11**, **PB12**, **PB13**, **PB14**, **PB15**, **PA8**, **PA9**, PA10, PA11, PA12, VSS, VDD |
| 顶边 37→48 | PA13(SWD), PA14(SWD), PA15, PB3, PB4, PB5, PB6, PB7, PB8, PB9, VSS, VDD |

可用模拟脚：PA0–PA7、PB0–PB2、PB10–PB15、PA8、PA9（PF0/PF1 被 HSE 占用）。

### COMP 输入/负端的硬约束

| COMP | INP 可选脚 | INM（DAC）可选 |
|---|---|---|
| COMP1 | PA1(9) / PB1(17) | DAC1_CH1 / DAC3_CH1 |
| COMP2 | PA3(11) / PA7(15) | DAC1_CH2 / DAC3_CH2 |
| COMP3 | **仅 PA0(8)** | DAC1_CH1 / DAC3_CH1 |
| COMP4 | **仅 PB0(16)** | DAC1_CH1 / DAC3_CH2 |
| COMP5 | **仅 PB13(27)** | DAC1_CH2 / DAC4_CH1 |
| COMP6 | **仅 PB11(25)** | DAC2_CH1 / DAC4_CH2 |
| COMP7 | **仅 PB14(28)** | DAC2_CH1 / DAC4_CH1 |

⇒ 7 个 COMP 至少占 PA0、PB0、PB11、PB13、PB14，无法全部挤到一条线上。
⇒ 单个 DAC 通道最多带 3 个 COMP（DAC1_CH1 → COMP1/3/4），所以 6 路“同阈值”只能靠
**3 个 DAC 通道写相同数值**实现，物理上不可能 6 路共用一个 DAC 输出。

### ADC 通道的硬约束

| ADC | 48 脚上可用的输入脚 |
|---|---|
| ADC1 | PA0/PA1/PA2/PA3, PB0/PB1, PB11/PB12/PB14 |
| ADC2 | PA0/PA1/PA4/PA5/PA6/PA7, PB2/PB11/PB15 |
| ADC3 | **仅 PB0 / PB1 / PB13** |
| ADC4 | **仅 PB12 / PB14 / PB15** |
| ADC5 | PA8 / PA9（本封装只引出这两路） |

## 采样率：为什么不能把 4 路 ADC 合并到一个 ADC

- G474 数据手册保证的 12-bit 最大转换率是 **4 MSPS/ADC**（15 ADC 周期 @ ~60MHz ADC 时钟）。
- 一个 ADC 内部多通道是**顺序转换**：单 ADC 扫 4 路 ⇒ 每路 1 MSPS。
- 4 个 ADC 各自采一路 ⇒ **每路 4 MSPS（总吞吐 16 MSPS）**，这是相关法需要的。
- G474 的 ADC 只有 dual 模式（`ADC_MODE_INDEPENDENT` / `ADC_DUALMODE_*`），**没有四重同步**；
  4 路同时刻只能靠「ADC1+2 dual 同步 + ADC3+4 dual 同步 + 同一 TIM TRGO 触发」，
  两组之间有固定 skew，相关法可标定补偿。
- 当前 `RCC.ADC12Freq_Value = 170 MHz` + 2.5 cycles 采样已超出手册 4 MSPS 规格；
  建议单独把 ADC 时钟改到 HCLK/4 = 42.5 MHz（≈2.83 MSPS/路，余量足），本轮不动。

## 引脚方案 Z1（11 个模拟脚 → 3 个连续簇）

| 信号 | 引脚 | pin | 用途 | 簇 |
|---|---|---|---|---|
| COMP3_INP | PA0 | 8 | 定位捕获 | A |
| COMP1_INP | PA1 | 9 | 定位捕获 | A |
| ADC1_IN3 | PA2 | 10 | 相关法 | A |
| COMP2_INP | PA3 | 11 | 定位捕获 | A |
| ADC2_IN17 | PA4 | 12 | 相关法 | A |
| COMP4_INP | PB0 | 16 | 定位捕获 | B |
| ADC3_IN1 | PB1 | 17 | 相关法 | B |
| COMP6_INP | PB11 | 25 | **波幅判断 + EXTI** | C |
| ADC4_IN3 | PB12 | 26 | 相关法 | C |
| COMP5_INP | PB13 | 27 | 定位捕获 | C |
| COMP7_INP | PB14 | 28 | 定位捕获 | C |

- **簇 A：pin8–12 五连脚**（左列末尾一条直线）
- **簇 B：pin16–17 两连**（底边）
- **簇 C：pin25–28 四连**（右边）
- 释放 PA5(13)、PA6(14)、PA7(15)、PB2(18)、PB10(22)、PB15(29)、PA8/PA9(30/31) 给 LED/通信

## COMP 6 + 1 分组与阈值

| 组 | COMP | INP | 阈值（INM） |
|---|---|---|---|
| 定位 6 路（同值） | COMP1 | PA1 | DAC1_CH1 |
| | COMP3 | PA0 | DAC1_CH1 |
| | COMP4 | PB0 | DAC1_CH1 |
| | COMP2 | PA3 | DAC1_CH2 |
| | COMP5 | PB13 | DAC4_CH1 |
| | COMP7 | PB14 | DAC4_CH1 |
| 波幅 1 路（独立） | COMP6 | PB11 | **DAC4_CH2**（只连 COMP6，天然独立） |

实现方式：`DAC1_CH1`、`DAC1_CH2`、`DAC4_CH1` 在软件里写同一个阈值，
`DAC4_CH2` 写波幅判断的阈值。**现有 `.ioc` 的负端接法已经正好是这样，不需要改 COMP 的 INM 配置。**

## TIM 捕获（6 路，尽量密集）

原则：先塞满一个 32 位定时器，再补第二个，避免 16 位定时器的溢出处理。

| TIM | 通道 | 捕获源 | 说明 |
|---|---|---|---|
| TIM2（32-bit，已配） | IC1 | COMP3（PA0） | PSC=0，170 MHz，1 count = 5.88 ns |
| | IC2 | COMP2（PA3） | |
| | IC3 | COMP4（PB0） | G474 上 TIM2_TI3 只能选 COMP4 |
| | IC4 | COMP1（PA1） | TIM2_TI4 只能选 COMP1/COMP2 |
| TIM5（32-bit，新增） | IC1 | COMP5（PB13） | TI1 可选 COMP1–COMP7 任意 |
| | IC2 | COMP7（PB14） | TI2 可选 COMP1–COMP7 任意 |

- 全部：Input Capture direct mode、上升沿、ICPSC=DIV1、ICFilter=0、ARR=0xFFFFFFFF
- 两个定时器同为 APB1 170 MHz；软件同时使能，启动偏差 < 1 个时钟周期（≈6 ns）；
  若要求严格零偏差，可把 TIM5 配成 slave trigger mode、由 TIM2 的 TRGO 启动
- 捕获中断：`TIM2_IRQn`（已使能）、`TIM5_IRQn`（新增）
- **不动 TIM2 现有配置**：`Core/Src/tim.c` 里已经是 IC1=COMP3、IC2=COMP2、IC3=COMP4、IC4=COMP1，
  `.ioc` 重新生成后保持即可
- TIM5 用内部虚拟引脚（`VP_TIM5_VS_NoInput1/2`），不占 PA0/PA1（那两个脚已经给 COMP3/COMP1）

为什么不是 TIM3/TIM4：它们也能接 COMP（TIM4 可以 4 路：TI1/TI2 任意 + TI3=COMP5 + TI4=COMP6），
但都是 16 位、385 µs 就溢出，要额外维护溢出计数；TIM2/TIM5 是 32 位，直接存时间戳。

## 波幅那一路（COMP6）的 EXTI 中断

- COMP6 的 `TriggerMode` = `COMP_TRIGGERMODE_IT_RISING`（当前是 `COMP_TRIGGERMODE_NONE`）
- G474 的 COMP 中断向量是分组的：COMP6 属于 **`COMP4_5_6_IRQn`**（EXTI line 26），
  handler 里用 `__HAL_COMP_GET_FLAG(&hcomp6, COMP_FLAG_C1/…)` 区分来源
- NVIC 需使能 `COMP4_5_6_IRQn`
- 波幅判断那一路不需要捕获，所以 COMP6 不接任何 TIM 的 TI

## Files to modify

- `armor.ioc`
  - 引脚：`PA0/PA1/PA2/PA3/PA4/PB0/PB1/PB11/PB12/PB13/PB14` 的 `.Mode`/`.Signal`
    （COMP1/3/4/5/6/7_INP、ADC1_IN3、ADC2_IN17、ADC3_IN1、ADC4_IN3）
  - `Mcu.PinNN` 列表（去掉 PA5/PB2 等；PB12 保留）
  - `ADC1/2/3/4.Channel-*#ChannelRegularConversion` 通道号
  - 新增 `TIM5`：`Mcu.IP*`、`TIM5.IPParameters`、2 个 `Channel-Input_Capture*` 与 TI remap 键、
    虚拟引脚 `VP_TIM5_VS_NoInput1/2`、`ProjectManager.functionlistsort` 加 `MX_TIM5_Init`
  - `NVIC.TIM5_IRQn`、`NVIC.COMP4_5_6_IRQn`
  - `COMP6.TriggerMode=COMP_TRIGGERMODE_IT_RISING`（其余 COMP 保持 NONE）
- 由 CubeMX 重新生成（不手改）：
  `Core/Src/{adc,comp,gpio,tim}.c`、`Core/Src/stm32g4xx_it.c`、`Core/Src/stm32g4xx_hal_msp.c`、
  `Core/Inc/{adc,comp,main,tim,stm32g4xx_it}.h`、`cmake/stm32cubemx/CMakeLists.txt`
- 不动：`CMakeLists.txt`（用户文件）、时钟树、DAC 负端接法、`startup_stm32g474xx.s`、`*.ld`

## Steps

- [x] 确认 Z1 引脚表与 6+1 分组（COMP6 = 波幅）
- [x] 改 `armor.ioc`：11 个引脚的 Signal/Mode + 4 个 ADC 通道号
- [x] 在 `armor.ioc` 里加 TIM5（2 路 IC + TI1/TI2 remap + 虚拟引脚 + NVIC）与
      `COMP6.TriggerMode`、`NVIC.COMP4_5_6_IRQn`
- [x] `stm32cubemx -q armor.ioc` 重新生成；`git diff` 确认只有预期改动
- [x] `cmake --preset Debug && cmake --build --preset Debug` 编译通过
- [x] CubeMX GUI 复核：pinout 无冲突、COMP6 出现在 EXTI 面板、TIM5 的 TI selection 正确
- [x] （下一轮，非本次 CubeMX 范围）`main.c` 里加 `HAL_TIM_IC_Start_IT(&htim2/&htim5, …)`、
      `HAL_COMP_Start(&hcomp6)`，以及 4 ADC 的触发/DMA 配置

## Verification

- 编译：`cmake --preset Debug && cmake --build build/Debug`
- 静态复核：
  - `grep -n "GPIO_PIN" Core/Src/comp.c Core/Src/adc.c` 与 Z1 表对照
  - `grep -n "TISelection" Core/Src/tim.c` 应为 TI1=COMP3、TI2=COMP2、TI3=COMP4、TI4=COMP1，
    并新增 TIM5 的 TI1=COMP5、TI2=COMP7
  - `grep -n "TriggerMode" Core/Src/comp.c`，只有 COMP6 是 `IT_RISING`
- 打样后硬件：DAC 扫阈值→测 6 路 COMP 翻转点与首波延迟（CCR 值）；
  COMP6 中断计数与波幅一致；ADC 4 路注入已知波形，验证 4 MSPS 与通道间 skew
