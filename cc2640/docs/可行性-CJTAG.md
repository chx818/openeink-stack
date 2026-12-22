# ESP32-S3 + CherryDAP 跑 cJTAG 的可行性评估

## 最新实测（2026-12-12）：XL3N 已成功芯片擦除并完整读回验证

使用 ESP32-S3 的两根 cJTAG 信号和现有 CherryDAP USB bulk 接口，已在用户新换的
XL3N / CC2640R2F 上读到 ICEPick `0xBB99A02F`、ARM DAP `0x4BA00477`。
通过 WUC 发出芯片擦除和 MCU VD 复位请求后，完整读回 128KB Flash；
应用区域 `0x00000000..0x0001FFA7` 全部为 FF，顶部 CCFG 单独保存。
CPU ID 和 ROM 中不同数据的独立读取也通过，避免将浮空全 FF 当成擦除成功。

结论更新：**ESP32-S3 作为 cJTAG 探针、擦除 CC2640R2F 已经实测可行**。
本次使用 `cjtag_target.py` 的通用扫描路径；加速 `DAP_Transfer` 路径的修复已编译、尚待烧录验证，
没有宣称已支持所有上位机或完成烧写/单步调试。旧 M3N 的 NRST 低电平问题另行保留。
详细记录见 `esp32s3-cjtag-bringup-20261212.md`。

下文包含移植前及初期评估，涉及“没有目标板”“未验证”的叙述均属于历史状态。

目标：用这块 ESP32-S3 探针，以 cJTAG（IEEE 1149.7，2-wire）烧写 CC26xx。

## 当前状态（2026-12-09）：L1 已完成

cJTAG 层已移植到 esp32s3 并烧录验证：

| 指标 | 移植前 | 现在 |
| --- | --- | --- |
| `DAP_Capabilities` | `0x0133`（cJTAG=0） | **`0x0333`（cJTAG=1）** |
| `DAP_Connect(3)` | `0x00` 拒绝 | **`0x03` 接受** |
| 复现 | `python dap_raw_probe.py` | 同左 |

**这只证明固件"声称并接受 cJTAG 端口"，不证明 2-wire 时序正确**——
没有目标板、没有测过波形，`PIN_DELAY` 也还是猜的。详见第八节。

## 一、当前板子的实测结论：不能

三条独立证据，全部指向同一个结论。

| 证据 | 实测值 | 说明 |
| --- | --- | --- |
| 源码 | `esp32s3/DAP_config.h` 无 `DAP_CJTAG` | `DAP.c:52` 有 `#ifndef DAP_CJTAG / #define DAP_CJTAG 0`，所有 cJTAG 代码编译期被裁掉 |
| DAP_Capabilities | `0x0133` | byte1 = `0x01`，cJTAG 位（byte1 bit1）为 **0** |
| DAP_Connect(3) | `0x00` | 返回 `DAP_PORT_DISABLED`，即 cJTAG 端口**被拒绝** |

复现：`python dap_raw_probe.py`

同级对比：整个仓库只有 `projects/HSLink-Pro` 和 `projects/HSLink-Lite`（HPMicro 板）设了
`DAP_CJTAG 1`，并各自带一份 `CJTAG_DP/CJTAG_DP.c`（1060 行）。**esp32s3 移植没有这一层。**

## 二、缺的不止一行 `#define`

cJTAG 不是"JTAG 换个线序"，它是一套独立的 2-wire 链路层：

- TMS 复用为双向数据线（TMSC），需要在每个 bit 内快速切换输入/输出方向
- 上电后目标默认就是 2-pin cJTAG 模式，**必须先建立 cJTAG 连接**才能切到 4-pin
  （TI 文档 SWCU185 明确：power up 后 2-pin 是默认且唯一入口）
- 连接靠 IEEE 1149.7 的 online escape 序列（OScan1）

所以"接上 TCK/TMS 当 JTAG 用"这条路是堵死的。

## 三、主机端更麻烦：OpenOCD 的 cJTAG 还没合并

OpenOCD Gerrit 上是一整串 **全部 NEW 状态**的补丁（截至 2026-11-02）：

| Change | 标题 |
| --- | --- |
| 10135 | `cmsis-dap: add CherryDAP cJTAG OScan1 support` |
| 10149 | `jtag: support cJTAG scan format changing` |
| 10150 | `jtag: add queue command for cJTAG escape sequence` |
| 10151 | `jtag/tcl: add cJTAG initialization related Tcl commands` |
| 10197 | `jtag/adapter: cJTAG support for bitbang adapters` |
| 10272 | `bcm2835gpio: add cJTAG support` |
| 10173 | `linuxgpiod: add cJTAG support` |
| 10388 | `tool to test TCKC edge cJTAG device samples at` |

意思是：**即使固件移植好了，也得自己编译一套打过这些 refs 的 OpenOCD**，
发行版里的 0.12 用不了。这是比固件移植更被低估的成本。

## 四、没有 CC26xx 时，怎么逐级验证

从"零成本"到"真板子"，每级能证明什么、不能证明什么：

| 级别 | 方法 | 成本 | 能证明 | 不能证明 |
| --- | --- | --- | --- | --- |
| L0 | 读 DAP_Capabilities + DAP_Connect(3) | 0 | 固件是否声称支持 cJTAG | 时序、波形 |
| L1 | 移植 `CJTAG_DP.c` 后重测 L0 指标 | 1–2 天 | 能力位与端口选择打通，OpenOCD 能 `transport select cjtag` | 物理层正确性 |
| L2 | 逻辑分析仪抓 TCK/TMS | ¥20–50 | 是否发出正确的 escape 序列、TMSC 双向转向时序 | 目标芯片是否买账 |
| L3 | CC2652P 模块 / 二手 LaunchPad | ¥20–200 | 真的能烧 | —— |

**L2 是没有目标板时信息量最大的一步**：cJTAG 的 online escape 是固定比特图样，
接上逻辑分析仪（PulseView）对着时序数 TCK 边沿、看 TMS 何时改方向，
就能判断固件到底是"真在跑 cJTAG"还是"号称支持但波形是错的"。
这比买板子快，也比盲猜固件可靠。

## 五、三条更省事的替代路线

如果目标只是"给 CC26xx 烧固件/救砖"，cJTAG 未必是最短路径：

1. **XDS110（首选，实测同价位最优）**
   淘宝/立创约 ¥50，CC26xx 的官方调试器，UniFlash / CCS / TI 的 OpenOCD 分支原生支持。
   插上就能烧，零编译零魔改。**综合成本和风险全面优于 DIY 路线。**

1b. **FT2232H / FT232H + released OpenOCD**（价格与 XDS110 重叠，已无优势）
   FTDI 适配器的 cJTAG（`ftdi_oscan1_mode on`）**已经合入主线**，不用编魔改版。
   但在 XDS110 只要 ¥50 的前提下，这个方案没有存在意义。
2. **TI XDS110 + UniFlash**（官方路径，LaunchPad 自带调试器就是 XDS110）
3. **CC26xx 片内 ROM 串口 bootloader**：CC13xx/CC26xx 支持 UART 串口刷写，
   完全不碰 cJTAG 也能烧固件（但**不能调试、不能救变砖**，只能擦写）

## 六、移植到 ESP32-S3 的工作量评估

好消息：`CJTAG_DP.h` 已经把时序全部收敛到几个宏后面，目标相关的只有：

- `PIN_CJTAG_TCK_SET/CLR`、`PIN_CJTAG_TMSC_IN/OUT/DIR_IN/DIR_OUT`
- `PIN_DELAY()`
- `CJTAG_DP.c` 里 34 处 `gpio_write_pin / gpio_read_pin` 类调用

需要做的：

1. 用 ESP32-S3 直写寄存器替换（`GPIO_OUT_W1TS/W1TC`、`GPIO_ENABLE_W1TS/W1TC`、`GPIO_IN`）
   —— HPM 版额外用了一个 `SWDIO_DIR` 方向脚，ESP32-S3 上方向由 `GPIO_ENABLE` 承担，反而更简单
2. `PIN_DELAY()` 做标定（`esp_rom_delay_us` 太粗，1 µs 只能到 1 MHz TCK；需要 NOP 环）
3. `CJTAG_DP.c` 加进 `main/CMakeLists.txt`，`DAP_config.h` 里加 `DAP_CJTAG 1` + `PORT_CJTAG_SETUP()`
4. 关键风险：**Flash cache miss 和中断抖动**会破坏 cJTAG 时序。
   必须把位操作放 `IRAM_ATTR`、执行期间关中断。
   默认 `USE_JLINK_STANDARD_SEQUENCE=1`（模拟 J-Link 标准连接序列），正好是 TI 芯片需要的。

结论：固件侧是 1–2 天量级的小工程，不是拦路虎；
真正的成本在 OpenOCD 补丁和最终的目标板验证。

## 七、建议的推进顺序

**结论：为了"烧 CC26xx"去折腾这块板子，不划算。买 XDS110，¥50，十分钟收工。**

ESP32-S3 改 cJTAG 只有在"就是想让它行"这个前提下才成立。若真要做：

1. 先用 XDS110 把 CC26xx 跑通，确认目标板、固件、流程都没问题
   —— 把变量消掉，否则后面出问题分不清是探针还是目标板
2. 做 L1：能力位 + `transport select cjtag` 能过
3. 上逻辑分析仪调时序（L2），最后才验收（L3）

这块 ESP32-S3 保留现有用途：**已验证可用的 SWD/JTAG 探针**，
配 STM32 等 ARM 目标很顺手，这部分价值不受 cJTAG 结论影响。

## 八、L1 移植记录（已完成）

改动清单：

| 文件 | 改动 |
| --- | --- |
| `projects/esp32s3/main/cjtag/CJTAG_DP.c` | 从 HSLink-Lite 移植，替换 `cjtag_pin_init()`，`board_delay_us` → `esp_rom_delay_us` |
| `projects/esp32s3/main/cjtag/CJTAG_DP.h` | 新写，ESP32-S3 版 `PIN_CJTAG_*` 宏（直写 `GPIO_OUT_W1TS/W1TC`、`GPIO_ENABLE_*`） |
| `projects/esp32s3/main/DAP_config.h` | 加 `#define DAP_CJTAG 1` |
| `projects/esp32s3/main/port_common.h` | 加 `PORT_CJTAG_SETUP()` 原型 |
| `projects/esp32s3/main/CMakeLists.txt` | 加入 `cjtag/*.c` 与 include 目录 |

线程化映射：TCK=GPIO17，TMSC=GPIO16（双向，靠 `GPIO_ENABLE` 切方向，不需要 HPM 那个独立 DIR 脚），nSRST=GPIO6。

### 还剩的坑（按严重程度）

1. **时序未标定**：`CJTAG_DELAY_LOOPS = 6` 是估值，TCK 实际频率未知。必须用示波器/逻辑分析仪校准。
2. **热路径不在 IRAM**：Flash cache miss 会造成抖动，破坏 cJTAG 的转向窗口。
   需要给 `CJTAG_TAP7_CYCLE` 等加 `IRAM_ATTR`，并在序列期间关中断。
3. **未验证 escape 序列**：`CJTAG_write_escape_seq()` 出来的比特图样是否合规，只有目标板或分析仪能证明。
4. **主机端未解决**：OpenOCD 的 CMSIS-DAP cJTAG 补丁仍是 NEW 状态。

### 下一步（按顺序）

1. 装 WSL 里的 OpenOCD 构建依赖，拉 `refs/changes/35/10135/2` 等补丁编译
2. 把热路径搬进 IRAM + 关中断
3. 拿逻辑分析仪抓 `CJTAG_connect` 期间的 TCK/TMSC 波形，对照 1149.7 的 OScan1 escape
4. 最后上 CC26xx 真板子
