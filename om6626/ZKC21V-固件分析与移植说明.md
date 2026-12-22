# 智控 ZKC21V-N (`OM6626B` 2.13" BWR) 原厂固件逆向分析与 M3C 移植说明

## 1. 原厂固件基本画像

- **备份文件**：[om6626b-1mb-16de153a5b2b.bin](om6626b-1mb-16de153a5b2b.bin)
- **容量与哈希**：`1,048,576` 字节（1 MiB 内部 SPI Flash，XIP 基址 `0x00400000`），`SHA256 = 16de153a5b2b0c8bad26cd5ed5b7b0ad196bb74998eed524f44670134359cbb2`
- **主控信息**：OnMicro `OM6626B`（ARM Cortex-M4F，80 KiB SRAM，内部 32.768 kHz RC 振荡器，板载无外接 32.768 kHz 晶体）
  - `DPIDR`: `0x2BA01477`
  - `CPUID`: `0x410FC241`
  - `SYS (0x40000000)`: `0x00000201`
  - `CHIP (0x40000004)`: `0x00A16626`
- **原厂主应用向量表（`@ 0x004000`）**：
  - 初始栈顶 `SP = 0x2000B7B0`
  - 入口 `Reset_Handler = 0x004040E1`，`NMI = 0x004132E1`，`HardFault = 0x0040FA09`，`0x403C = 0x00416331`

---

## 2. 1 MiB Flash 分区布局与 M3C 存储规划

通过解析原厂全片镜像、`ROM MBR` 元数据与擦除/烧录边界核验，整片 Flash 空间划分如下：

| 物理偏移范围 | 大小 | 原厂/新固件用途 | 保护策略 |
| --- | --- | --- | --- |
| `0x001000..0x001FFF` | 4 KiB | `MBR0` 分区表主区（末尾 `0x11FE=55 AA`） | 仅由 `mbr_write_part(0x60, ...)` 更新 APP 项 |
| `0x002000..0x002FFF` | 4 KiB | `MBR1` 分区表备份/OTA 交替区 | 同上（双份 ping-pong 备份） |
| `0x003000..0x003FFF` | 4 KiB | `CPFT` 芯片出厂校准（魔数 `43 50 46 54`） | **绝对禁止擦写** |
| `0x004000..0x048FFF` | 276 KiB | 原厂主应用（新固件占 `0x004000..0x02B5F3`） | 仅擦除新固件所需扇区（当前 `40` 个扇区） |
| `0x055000..0x099FFF` | 276 KiB | 原厂第二应用 / OTA 槽位 | 闲置 |
| `0x0A6000..0x0A9FFF` | 16 KiB | 智控板级配置区（`0x0A7000` 含 `ZKC21V-N`）与原厂缓存图像（`0x0A9000`） | **原样保留，禁止覆盖** |
| `0x0F0000..0x0F4FFF` | 20 KiB | **M3C 持久化区（5 × 4 KiB）** | `0x0F0000` Slot 0、`0x0F1000` Slot 1、`0x0F2000..0x0F3FFF` 画布（`8144B`）、`0x0F4000` 上一帧差分快照（`4080B`） |
| `0x0FC000..0x0FFFFF` | 16 KiB | `NVDS` / `BKUP` / `CONF`（魔数 `4E 56 44 53`） | **原样保留** |

---

## 3. 硬件引脚与外设配置（实测自 `0x0A7000` 与逆向代码）

原厂板级配置记录（`0x0A7000`）前 32 字节如下：

```text
5b 06 00 00 00 00 00 00  16 ff 10 0f 15 14 03 07
08 00 00 00 5a 4b 43 32  31 56 2d 4e ff ff ff ff
```

- **驱动编号**：`0x5B`（对应原厂分发入口 `0x40D868`）
- **机型标识**：`"ZKC21V-N"`（偏移 `0x0A7014`）
- **EPD 8 字节引脚表（偏移 `0x0A7008..0x0A700F`：`[CS, BS, RST, SCLK, MOSI, DC, BUSY, EN]`）**：

| 功能 | 原始字节 | OM6626 GPIO / 复用 | 说明与极性 |
| --- | --- | --- | --- |
| `EPD_CS` | `0x16` | `GPIO22`（GPIO 输出） | 低电平选中，空闲/断电时拉低 |
| `EPD_BS` | `0xFF` | 未使用 | 硬件固定 4 线 SPI 模式 |
| `EPD_RST` | `0x10` | `GPIO16`（GPIO 输出） | 低电平复位 |
| `EPD_SCLK` | `0x0F` | `GPIO15`（`PINMUX_PAD15_SPI1_SCK_CFG`） | 工作时接硬件 `SPI1`，休眠恢复 GPIO 低电平输出防漏电 |
| `EPD_MOSI` | `0x15` | `GPIO21`（`PINMUX_PAD21_SPI1_DO_CFG`） | 工作时接硬件 `SPI1`，休眠恢复 GPIO 低电平输出防漏电 |
| `EPD_DC` | `0x14` | `GPIO20`（GPIO 输出） | `0 = 命令`，`1 = 数据` |
| `EPD_BUSY` | `0x03` | `GPIO3`（GPIO 输入下拉） | **高电平有效**：`1 = 忙`，`0 = 空闲` |
| `EPD_EN` | `0x07` | `GPIO7`（GPIO 输出） | **高电平供电**：`1 = 上电`，`0 = 断电` |

- **板载其余外设与调试引脚**：
  - `GPIO4`：`RED LED`（低有效），同时是芯片 **`BOOT` 启动脚**；早期初始化必须保持上拉输入，严禁在早期下拉导致进 ISP；调试期间将 `GPIO4` 持续接 `GND` 可强制进入 ROM ISP。
  - `GPIO18` / `GPIO17`：`GREEN` / `BLUE LED`（低有效，空闲拉高熄灭）。
  - `GPIO19`：`NFC_EN`（新固件固定拉低关闭 NFC 供电）；`GPIO2` 为 `NFC_IRQ`（下拉输入）。
  - `GPIO0 (SWCLK)` / `GPIO1 (SWDIO)`：SWD 调试口（与板载 NFC `SCL`/`SDA` 复用，开发板固件中保留默认 JTAG/SWD 复用以维持 SWD 可连性）。

---

## 4. `0x5B` 墨水屏驱动协议与显存格式

通过对原厂固件函数（`0x40D868`、`0x410458`、`0x40A1A0`）反汇编及 `0x0A9000` 压缩缓存图像解包，确认屏幕为 **SSD1680 兼容 2.13" 三色（BWR）屏**：

- **分辨率与步长**：物理控制器 `128 × 250`（可见区域 `122 × 250`，每列 `16` 字节 × `250` 行 = **`4000` 字节/平面**，双平面共 `8000` 字节），与 M3C `BIG` 模式（`CARD_SIZE = 1728u`、`0x20` 能力位）完全一致；未使用的 `row[15]` 低 6 位填充 `0`。
- **字节/位极性**：
  - `0x24`（黑白 RAM）：`1 = 白`，`0 = 黑`
  - `0x26`（红 RAM / 差分旧画面 RAM）：全刷时 `1 = 红`，`0 = 无红`；差分局刷时写入上一帧 BW 数据。
- **原厂全刷初始化序列**：
  - 拉高 `EN(GPIO7)` -> 硬件复位 `RST` -> 软件复位 `0x12`（等 `BUSY==0`）
  - `0x01 = {0xF9, 0x00, 0x00}`（Gate MUX = 249）
  - `0x11 = {0x01}`（X 递增，Y 递减）
  - `0x44 = {0x00, 0x0F}`（X 窗口 `0..15`）
  - `0x45 = {0xF9, 0x00, 0x00, 0x00}`（Y 窗口 `249..0`）
  - `0x3C = {0x05}`（边框波形）
  - `0x21 = {0x00, 0x80}`（显示更新控制 1）
  - `0x18 = {0x80}`（启用内部温度传感器读取内置 OTP LUT）
  - 写入 `0x24`/`0x26` 数据（`0x4E = off & 0x0F`，`0x4F = {249 - (off >> 4), 0x00}`）
  - 触发全刷：`0x22 = {0xF7}`, `0x20`，等待 `BUSY` 变高再落回 `0`。
- **差分局刷序列（与 [tlsr8359/panel.c](../tlsr8359/panel.c) 对齐）**：
  - `0x3C = {0xC0}`、`0x21 = {0x00, 0x80}`、`0x32` 写入 153 字节差分 LUT（`[12]=0x80`, `[24]=0x40`, `[60]=0x08`, `[144..149]=0x22`）
  - `0x26` 写入旧 BW 平面，`0x24` 写入新 BW 平面
  - 触发局刷：`0x22 = {0xC7}`, `0x20`，等待 `BUSY` 完成。
- **退电收尾**：发送深度休眠 `0x10 = {0x01}`，切换 `SPI1` 引脚为低电平 GPIO 输出，拉低 `EN(GPIO7)` 并释放 `PM_ID_USER0` 休眠锁。

---

## 5. ROM MBR 校验机制与 SWD 烧录经验总结

1. **MBR 记录结构与 CRC16**：
   - ROM MBR 活跃区可通过结尾 `0x11FE..0x11FF`（或备区 `0x21FE..0x21FF`）的 `55 AA`（小端 uint16 `0xAA55`）标志识别。
   - APP 分区项位于活跃 MBR 偏移 `+0x180`（即 `0x001180` 或 `0x002180`）：类型 `0x60`，紧随 2 字节小端 `CRC16`、4 KiB 对齐起始块号（`0x04` 表示 `0x004000`）与 4 字节小端应用长度。
   - `CRC16` 算法为非反转标准 CCITT（多项式 `0x1021`，初值 `0x0000`，`om_crc16_ccitt(0, app, len)`，已通过原厂镜像 `0x0449E0` 字节算出 `0xE686` 双向验证）。
2. **基于 OpenOCD + `OM662XX.elf` 的直刷要点（实现于 [flash_swd.py](flash_swd.py)）**：
   - **栈指针限制**：在 ROM ISP 下仅低 64 KiB SRAM（`0x20000000..0x2000FFFF`）可靠供电/可用，烧录算法栈顶必须设为 `0x2000FE00`（设为 `0x20014000` 会导致 `EraseSector` 异常挂起）。
   - **规避 `UnInit` 死循环**：`OM662XX.elf` 中 `UnInit` 会轮询 `0xE004200C`（ICACHE 状态位），在未开启 ICACHE 的 ROM ISP 模式下会永久阻塞；改为直接调用 `mbr_write_part @ 0x200007B0`（参数 `0x60, 0x004000, app_len, app_crc16`）原子更新 MBR0/MBR1。
   - **OpenOCD Windows 管道防阻塞与同步**：OpenOCD 子进程不可使用未消费的 `stdout=PIPE`（4 KiB 满后会锁死 Tcl 端口），需重定向到日志文件；同时函数调用返回监测使用 `poll; om6626.cpu curstate` 轮询代替 `wait_halt`，消除快速 `BKPT #0` 竞态超时。

---

## 6. M3C 新固件代码与构建产物总览

- **固件源码**：[board.h](firmware/board.h)、[panel.h](firmware/panel.h)、[panel.c](firmware/panel.c)、[radio.h](firmware/radio.h)、[radio.c](firmware/radio.c)、[clock_main.c](firmware/clock_main.c)
- **复用核心**：构建脚本 [build.py](build.py) 自动引入并宏适配 [m3_clock.c](../cc2640/firmware/src/m3_clock.c)（`0x3243334d` / `CARD_SIZE=1728u`）、[eink.c](../cc2640/firmware/src/eink.c) 与 [native_assets.h](../tlsr8359/native_assets.h)，不修改共享基线源码。
- **构建与测试命令**：
  - 编译：`python om6626/build.py` -> 输出至 [om6626/dist/zkc21v-m3c/](dist/zkc21v-m3c)（[zkc21v-m3c-app.bin](dist/zkc21v-m3c/zkc21v-m3c-app.bin) `161,268` 字节，`om_crc16_ccitt(0) = 0x07B3`）
  - 离线仿真测试：`python om6626/test_native.py`（含 `panel.c` 模拟 HAL、`250x122` M3C 端到端测试与 [replay_tlsr8359.py](../eink-mcp-gateway/gateway/test/replay_tlsr8359.py) 网关回放）
  - SWD 烧录与核验：`python om6626/flash_swd.py --speed 1000 --reset`
