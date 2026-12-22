# OpenEink Stack — Multi-MCU E-Paper Tag Firmware, ESP32-S3 Gateway & MCP Platform

[![License: GPL-3.0+](https://img.shields.io/badge/License-GPL--3.0--or--later-blue.svg)](LICENSES/GPL-3.0-or-later.txt)
[![Server License: AGPL-3.0+](https://img.shields.io/badge/VPS%20License-AGPL--3.0--or--later-purple.svg)](LICENSES/AGPL-3.0-or-later.txt)
[![MCUs](https://img.shields.io/badge/Tag%20MCUs-CC2640R2F%20%7C%20TLSR8359%20%7C%20OM6626B-orange.svg)](#supported-hardware)
[![Panels](https://img.shields.io/badge/Panels-2.13%22%20%7C%204.2%22%20BWR-red.svg)](#supported-hardware)
[![Gateway](https://img.shields.io/badge/Gateway-ESP32--S3%20%7C%20ESP32-green.svg)](#architecture)
[![Releases](https://img.shields.io/badge/Prebuilt%20Firmware-Ready-brightgreen.svg)](releases/README.md)

**[中文说明](#中文说明) | [English](#english)**

---

<a name="中文说明"></a>
## 中文说明

### 📖 1. 项目简介与洋葱架构

**OpenEink Stack** 是一套面向常见二手/商用**黑白红三色电子价签**的完整开源软硬件栈，打通了从**底层多芯片标签固件**、**免安装 Web Bluetooth 配置页**、**ESP32 / ESP32-S3 本地网关**到**自托管 VPS / OpenAPI / MCP 远程接口**的全链路。

项目采用**洋葱结构**——每一层都可以作为独立终点使用；移除外层后，内层仍按既有配置正常运行：

```text
┌──────────────────────────────────────────────────────────────────────┐
│  第 3 层 · 自托管 VPS / MCP API（AGPL-3.0+，可选）                      │
│  多网关集中管理 · SQLite 状态与回执 · OpenAPI · AI / Muse 远程写入       │
│  ┌────────────────────────────────────────────────────────────────┐  │
│  │  第 2 层 · ESP32 / ESP32-S3 网关（GPL-3.0+，可选）                │  │
│  │  自动 BLE 校时 · 和风天气直连 · 局域网 101 套模板编辑器 · RSSI 监控  │  │
│  │  ┌──────────────────────────────────────────────────────────┐  │  │
│  │  │  第 1 层 · 墨水屏标签固件（GPL-3.0+，核心）                  │  │  │
│  │  │  CC2640R2F · TLSR8359 · OM6626B                          │  │  │
│  │  │  独立走时 · 差分局刷 · 自由画布 · 离线相册 · 动态出厂 MAC      │  │  │
│  │  └──────────────────────────────────────────────────────────┘  │  │
│  └────────────────────────────────────────────────────────────────┘  │
└──────────────────────────────────────────────────────────────────────┘
        ▲ 免网关/免服务器直连：Chrome / Edge 打开 releases/web-config/m3-clock.html
```

**解决的核心痛点**：
- **多芯片 / 多屏幕碎片化**：市面电子价签主控各异（TI CC2640R2F / 泰凌 TLSR8359 / 昂瑞微 OM6626B），屏幕尺寸与驱动 IC 不同；本项目统一抽象了 **M3C 蓝牙事务协议** 与 **XL3N 刷图/相册协议**，做到**同一份配置网页、同一个网关管理全部平台**。
- **多屏幕协同与集中控制**：通过单台 ESP32-S3 网关即可同时管理多块不同尺寸与芯片的屏幕，统一分发和风天气、自动校时、共享字段与模板，实时监控各屏蓝牙 RSSI、电量、温度与刷新回执；接入可选 VPS 后还支持**跨网关多站点集中管理与共享布局**。
- **远程调用、显示与控制**：内置标准化 **REST API / OpenAPI / MCP 工具定义**，支持外部脚本、自动化系统或 AI 客户端（如 Muse）远程写入日程、通知与字段、查询屏幕状态、按需下发预渲染画面或切换显示模式；即便外网断开，本地网关与标签仍可自主运行。
- **无冲突动态 MAC 与数据保护**：彻底杜绝共享硬编码 MAC 冲突，所有新固件均**动态读取芯片出厂地址或从 Flash UID 派生**；刷写与运行时严格保护 `CCFG`、`CPFT`、`NVDS`、MAC 页与板级配置，避免误擦变砖。

> **新手快速部署**：**[QUICKSTART.zh-CN.md](QUICKSTART.zh-CN.md)**  
> **快速简易刷机**：**[FLASHING.zh-CN.md](FLASHING.zh-CN.md)**（推荐搭配 **[ESP32-S3-CherryDAP-cJTAG-SWire](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire)**）  
> **接线与避坑指南（必看，含智控 OM6626 血泪坑）**：**[WIRING.zh-CN.md](WIRING.zh-CN.md)**  
> **现成通用固件**：**[releases/](releases/README.md)**（含 SHA-256 校验与统一配置网页）

---

### 📸 效果展示与实机图集

> **实机全家福**：涵盖汉朔 M3（`212×104` / `250×122`）、智控 `ZKC21V-N`（`250×122`）、汉朔 XL3N 4.2" 天气预报板与智控 `ZKC42VM-NA` 4.2" 农历月历/进度条仪表盘同时运行效果。

![实机全家福：多型号黑白红墨水屏价签同时运行](docs/images/hardware-showcase.jpg)

#### 模板设计语言与字体对比（纯黑/白/红三色真实像素）

| 101 套内置版式风格示例（瑞士海报 / 圆角 Bento / 复古刊物） | 加粗点阵与 `DIN` / `Round` 大号数字对比 |
| :---: | :---: |
| ![模板风格展示](docs/images/templates-showcase.png) | ![字体与大号数字对比](docs/images/font-comparison.png) |

#### ESP32-S3 局域网管理端（可视化编辑器 & 和风天气调度）

| 2.13" 高分屏自由画布编辑器 | 4.2" 三色自由画布编辑器 | 和风天气接口频率与闲时降频控制 |
| :---: | :---: | :---: |
| ![2.13寸模板编辑器](docs/images/editor-250.png) | ![4.2寸模板编辑器](docs/images/editor-400.png) | ![和风天气调度配置](docs/images/weather-config.png) |

---

### 🖥️ 2. 适配芯片、屏幕型号与驱动矩阵

| 类别 | 设备 / 型号 | 主控芯片 | 屏幕尺寸 / 分辨率 | 面板 / 驱动兼容 | 色彩 | Flash / 关键容量 | 当前状态 | 预编译固件 / 源码 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **标签** | 汉朔 Stellar M3（低分版） | TI `CC2640R2F` (Cortex-M3) | 2.13" · `212 × 104` | `DEPG0213RHS75AF1CP`（`SSD1675B` 系） | BWR 三色 | 128 KiB 片内 | ✅ 稳定版 | [`releases/cc2640-m3/`](releases/cc2640-m3/) · [`cc2640/`](cc2640/) |
| **标签** | 汉朔 Stellar M3（高分版） | 泰凌 `TLSR8359F512ET32` | 2.13" · `250 × 122` | E31A（100 字节 LUT） | BWR 三色 | 512 KiB 片内 | ✅ 稳定版 | [`releases/tlsr8359-m3/`](releases/tlsr8359-m3/) · [`tlsr8359/`](tlsr8359/) |
| **标签** | 智控 `ZKC21V-N` | 昂瑞微 `OM6626B` (Cortex-M4F) | 2.13" · `250 × 122`（物理 `128 × 250`） | `SSD1680` 兼容（驱动号 `0x5B`） | BWR 三色 | 1 MiB 片内 / 80 KiB SRAM | ✅ SWD 版可用 | [`releases/om6626-zkc21v/`](releases/om6626-zkc21v/) · [`om6626/`](om6626/) |
| **标签** | 汉朔 `XL3N` 4.2" | TI `CC2640R2F` (Cortex-M3) | 4.2" · `400 × 300` | `HINK-E042A13-A0` | BWR 三色 | 128 KiB 片内 + 512 KiB 外置 NOR（`85 60 13` / `C8 42 13`） | ✅ 稳定版 / 🔶 相册局刷修正实验版 | [`releases/cc2640-xl3n/`](releases/cc2640-xl3n/) · [`releases/cc2640-xl3n-gallery-v2/`](releases/cc2640-xl3n-gallery-v2/) |
| **标签** | 智控 `ZKC42VM-NA` 4.2" | 昂瑞微 `OM6626B` (Cortex-M4F) | 4.2" · `400 × 300` | `SSD1683` 兼容（驱动号 `0x33`） | BWR 三色 | 1 MiB 片内 / 80 KiB SRAM | ✅ 已可用（全刷 / C2 局刷 / 晶振校准） | [`releases/om6626-zkc42v/`](releases/om6626-zkc42v/) · [`om6626/`](om6626/) |
| **网关** | ESP32-S3（推荐） | `ESP32-S3 N16R8` | —（提供 Web UI） | — | — | 16 MB Flash + 8 MB PSRAM | ✅ 主力版 | [`eink-mcp-gateway/gateway/`](eink-mcp-gateway/gateway/) |
| **网关** | 普通 ESP32 | `LOLIN32 Lite` 等 | —（无 Web UI） | — | — | 4 MB Flash（`huge_app`） | ✅ 基础版 | [`eink-mcp-gateway/gateway/`](eink-mcp-gateway/gateway/) |
| **配置端** | Web Bluetooth 网页工具 | Chrome / Edge | 兼容 `212×104` & `250×122` | — | BWR | 单文件离线 HTML（内嵌 OFL 字模） | ✅ 通用版 | [`releases/web-config/m3-clock.html`](releases/web-config/m3-clock.html) |

> **安全警示**：`CC2640R2F`、`TLSR8359`、`OM6626B` 以及不同分辨率面板的固件**严禁互刷**。刷写前请务必做全片备份，严禁凭壳体上的 `6.24V` / `4.9V` 等版本字样直接加压。

---

### ✨ 3. 已实现功能总览

#### 3.1 标签端固件能力对比

| 功能特性 | CC2640 M3 (`212×104`) | TLSR8359 M3 (`250×122`) | OM6626 ZKC21V (`250×122`) | CC2640 XL3N (`400×300`) | OM6626 ZKC42V (`400×300`) |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **动态获取出厂 MAC / UID 派生地址** | ✅ (`FCFG1`) | ✅ (`0x76000` / UID) | ✅ (`NVDS`) | ✅ (`FCFG1`) | ✅ (`NVDS`) |
| **出厂 32 MHz 晶振频偏校准 (`CTUNE`)** | — | — | ✅ | — | ✅ (`0x49` 诊断) |
| **三色全刷（黑白红 BWR）** | ✅ | ✅ | ✅ | ✅ | ✅ (`F7`) |
| **黑白差分局刷（防闪烁、省电）** | ✅ | ✅（100B LUT） | ✅ | ✅（RAM / NOR 暂存） | ✅（默认 C2 74 帧，可切换） |
| **脱离网关自主走时 + 漂移自学习 (±1500 ppm)** | ✅ | ✅ | ✅ | ⏳ 规划中 | ⏳ 规划中 |
| **经典 5 行时钟（短句 / 日程 / 日期 / 温度）** | ✅ | ✅ | ✅ | —（使用自由画布） | —（使用自由画布） |
| **整月日历 & 日历+大字时间模式** | ✅ | ✅ | ✅ | —（由网关/VPS 渲染） | —（由网关/VPS 渲染） |
| **自由画布（静态图 + 至多 18 项动态组件）** | ✅ | ✅ | ✅ | —（整帧 / 相册） | —（整帧 / RAM 暂存） |
| **可持久化刷新策略 / 波形切换** | ✅ (`0x53`/`0x54`) | ✅ (`0x53`/`0x54`) | ✅ (`0x53`/`0x54`) | 网关侧策略控制 | ✅ (`0x48` 四档策略) |
| **运行遥测：电压 / 温度 / 失败退避 / CRC** | ✅ | ✅ | ✅ | ✅ | ✅ |
| **只读画布身份摘要 (`0x56`)** | ✅ | ✅ | ✅ | — | — |
| **差别内容更新（保留红层时走局刷）** | ✅ | ✅ | ✅ | ✅ | ✅ |
| **屏内离线相册与定时轮播** | — | ⏳ 规划中 | — | 🔶 修正版待实机回归 | ⏳ 规划中（空闲区未启用） |
| **板载 RGB LED 控制（`OM26` 扩展）** | — | — | ✅ | — | — |
| **保留原厂数据/校准扇区 & 断传保护** | ✅ | ✅ | ✅ | ✅ | ✅ |

#### 3.2 网关、模板编辑器与服务端能力

| 层级 | 已实现功能 |
| :--- | :--- |
| **ESP32-S3 网关（免 VPS 可用）** | 局域网 Web 管理页、USB 串口配网（Wi-Fi/凭据写入 NVS）、BLE 定时自动校时、和风天气直连缓存（支持 API Key 与 JWT，含实况/预报/预警/日出日落）、被动/主动 BLE RSSI 信号监测、双分区 OTA 回滚保护、断网保留最后画面 |
| **可视化模板编辑器（S3 内置）** | 覆盖 `212×104`、`250×122`、`400×300` 三种分辨率共 **101 套版式**（经典 55 套、精简 46 套）；支持拖放/拉伸、黑白红、圆角/描边/反色/网点图元、`DIN`/`Round` 展示字体与加粗、动态月历与进度条（最多 128 元素 / 12 KiB 画布）、浏览器端图片裁切抖动（误差扩散 / 有序抖动 / 无抖动） |
| **VPS / 远程 API（可选）** | FastAPI/Python 服务 + SQLite（计划、版本、回执）、Caddy + systemd 部署、统一 REST API（[`openapi.yaml`](eink-mcp-gateway/codex-spec/openapi.yaml) / [接口白皮书](eink-mcp-gateway/docs/API-WHITEPAPER.zh-CN.md)）、远程字段订阅与共享布局、预渲染整帧下发、监控只读凭据、AI / Muse 工具调用接口（`mcp_tools.json`） |
| **测试与工程化** | 网关单元测试与契约测试、主机端 C 渲染回放测试（`replay_cc2640.py` / `replay_tlsr8359.py`）、浏览器端编辑器回归测试、OM6626 离线仿真与 SWD 安全校验脚本（备份→擦除校验→逐页写入→全片回读→最后更新 MBR） |

---

### 🚀 4. 快速开始与预编译固件

| 我想做什么 | 推荐入口 |
| :--- | :--- |
| **5 分钟刷一块 2.13" 桌面时钟，并用网页蓝牙校时** | [QUICKSTART.zh-CN.md · 路线 1](QUICKSTART.zh-CN.md#路线-1只做桌面时钟无网关无服务器) |
| **搭 ESP32-S3 网关，免 VPS 自动天气 + 网页编排模板** | [QUICKSTART.zh-CN.md · 路线 2](QUICKSTART.zh-CN.md#路线-2esp32-s3-网关本地管理--自动天气免-vps) |
| **部署自托管 VPS，多网关集中管理与 AI / Muse 接入** | [QUICKSTART.zh-CN.md · 路线 3](QUICKSTART.zh-CN.md#路线-3vps-集中管理与远程-apimcp) |
| **直接下载通用固件并校验 SHA-256** | [releases/README.md](releases/README.md) |
| **没有专业编程器？一块 ESP32-S3 通刷 cJTAG / SWire / SWD** | [FLASHING.zh-CN.md](FLASHING.zh-CN.md) · [ESP32-S3-CherryDAP-cJTAG-SWire](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire) |
| **查看完整 API 白皮书（Markdown / HTML / PDF）** | [API 白皮书](eink-mcp-gateway/docs/API-WHITEPAPER.zh-CN.md) · [docs/exports/](docs/exports/) |

---

### 🧩 5. Flash 分区保护与协议概要

| 芯片 | 固件区 | 用户数据 / 画布 / 暂存 | 绝对保护区（禁止擦写） | 烧录工具 |
| :--- | :--- | :--- | :--- | :--- |
| **CC2640R2F (`M3`)** | `0x00000..0x18FFF` | `0x19000` 暂存 · `0x1A000..0x1BFFF` 画布 · `0x1C000..0x1DFFF` 卡片/策略 | `0x1E000` BLE NV · `0x1FFD0..0x1FFD7` 地址覆写区保持 `FF` | ESP32-S3 cJTAG / XDS110 |
| **CC2640R2F (`XL3N`)** | 片内 128 KiB | 外置 NOR：`0x10000..0x59FFF` 相册与双目录 · `0x70000..0x7FFFF` 刷屏暂存 | `0x1FFD0..0x1FFD7` 保持 `FF`（使用 `FCFG1` 出厂地址） | `cc2640/firmware/flash-xl3n.cmd` |
| **TLSR8359 (`M3`)** | `0x00000` 起 | `0x70000..0x71FFF` 卡片 · `0x72000..0x73FFF` 画布 · `0x74000` 暂存 | `0x76000` MAC 页 · `0x77000` 校准页 | 泰凌 SWS 读写器 |
| **OM6626B (`ZKC21V-N`)** | `0x004000..0x048FFF` | `0x0F0000..0x0F4FFF`（Slot0/1、画布、差分快照） | `0x003000` `CPFT` · `0x0A6000..0x0A9FFF` 板级配置 · `0x0FC000..0x0FFFFF` `NVDS` | `om6626/flash_zkc21v.bat` (SWD) |
| **OM6626B (`ZKC42VM-NA`)** | `0x004000..0x041FFF` | 30,000 B RAM 暂存（空闲 Flash 尚未启用） | `0x003000` `CPFT` · `0x0A6000..0x0AAFFF` 板级配置 · `0x0FC000..0x0FEFFF` `NVDS` | SWD（见 [`releases/om6626-zkc42v/`](releases/om6626-zkc42v/)） |

---

### 🗺️ 6. 下一步计划（Roadmap）

| 优先级 | 方向 | 具体计划 |
| :---: | :--- | :--- |
| **P1** | **XL3N 离线相册闭环** | 将 `releases/cc2640-xl3n-gallery-v2/` 刷回实机完成同红层两图局刷回归，并目视核对三色显色与残影 |
| **P2** | **4.2" 大屏自主走时与可换字模** | 为 XL3N 等大容量平台引入独立时钟、公历/月历与随模板下发的自定义数字字模（`DIN`/圆体/点阵），普通分钟推进无需蓝牙传图 |
| **P2** | **TLSR8359 可换字模接入** | 先在高分 `250×122` 平台打通字模分区存储与按列读取，做到换字体无需重刷固件 |
| **P3** | **OM6626B `ZKC42VM-NA` 进阶能力** | 在已打通全刷、C2 局刷与出厂晶振校准的基础上，规划片内空闲 Flash 相册分区、解耦能力位（与 XL3N 相册区分）、降低局刷传图耗时并补齐低功耗策略 |
| **P3** | **标签 BLE OTA 升级** | 先完成各型号/硬件版本内外置 Flash 分区预算核算，再实现经网关本地下发、校验可回滚的无线升级 |
| **P3** | **全尺寸动态容量离线相册** | 取消固定 8 槽上限，改为按芯片实际可用 Flash 由固件动态上报槽位容量与像素格式，并规划排序、夜间暂停、手动翻页与时钟叠加 |
| **P4** | **本地生态扩展** | 完善网关本地 HTTP 接口与 Home Assistant 集成示例，持续打磨跨屏字段订阅、农历节气离线查表与多语言文档 |

---

### 📁 7. 仓库结构

```text
.
├── README.md                  # 项目总览（中英双语）
├── QUICKSTART.zh-CN.md        # 新手快速入门与部署指南（含 VPS 部署）
├── FLASHING.zh-CN.md          # 快速简易刷机指南（CherryDAP 一板通刷）
├── WIRING.zh-CN.md            # 硬件接线与避坑指南（智控 OM6626 / CC2640 / TLSR8359）
├── LICENSE                    # 根目录主许可（GPL-3.0-or-later）
├── LICENSES/                  # 完整许可证文本（GPL-3.0 / AGPL-3.0）
├── releases/                  # 通用预编译固件 + m3-clock.html（含 SHA-256）
├── eink-mcp-gateway/          # ESP32/S3 网关、VPS 服务端（AGPL-3.0+）、OpenAPI、测试、文档
├── cc2640/                    # CC2640R2F（M3 / XL3N）固件源码、cJTAG 烧录与 BLE 工具
├── tlsr8359/                  # TLSR8359（泰凌 M3 250×122）独立钟固件源码、测试与文档
├── om6626/                    # OM6626B（智控 ZKC21V / ZKC42V）固件源码、SWD 刷写与 LUT 实验
├── font-lab/                  # 点阵字体生成与对比实验（SIL OFL 1.1 字体与许可）
├── docs/exports/              # 接口白皮书导出件（HTML / PDF）
├── docs/images/               # 实机照片与管理端/模板截图
├── esp32-clock-test/          # 早期 ESP32 驱动 M3 时钟原型
├── esp32-gateway-test/        # 早期 ESP32 蓝牙发图测试原型
└── src/ tools/ platformio.ini # 早期 M3N 外接 ESP32 驱屏实验
```

---

### ⚖️ 8. 开源许可与第三方声明

本项目原创部分以 **GPL-3.0-or-later** 与 **AGPL-3.0-or-later** 为主；**凡引用或包含第三方代码、字体、资料的部分，一律保留并遵循其原有许可证**：

| 组件 / 路径 | 适用许可 | 说明 |
| :--- | :--- | :--- |
| **固件、网关、烧录与本地工具**（`cc2640/`、`tlsr8359/`、`om6626/`、`eink-mcp-gateway/gateway/`、`font-lab/` 脚本等） | **[GPL-3.0-or-later](LICENSES/GPL-3.0-or-later.txt)** | 根目录 [`LICENSE`](LICENSE) |
| **VPS 服务端与网络服务**（`eink-mcp-gateway/vps/`） | **[AGPL-3.0-or-later](LICENSES/AGPL-3.0-or-later.txt)** | 见 [`eink-mcp-gateway/vps/LICENSE`](eink-mcp-gateway/vps/LICENSE)（修改后通过网络提供服务须开源对应源码） |
| **离线点阵与日期字库**（`ZhengGeDianHei-16`、`fusion-pixel-12px-monospaced`、`Noto Sans CJK SC`） | **SIL OFL 1.1** | 见 `releases/web-config/FONT-LICENSES.txt`、`eink-mcp-gateway/LICENSES/Noto-Sans-CJK-OFL-1.1.txt`、`font-lab/OFL.txt`、`font-lab/ZhengGe-OFL.txt` |
| **第三方 SDK / 编译器 / 上游参考仓库 / 芯片手册** | 各上游原许可 | **不随本仓库再分发**；从源码重编译时请按 [QUICKSTART.zh-CN.md](QUICKSTART.zh-CN.md#从源码编译第三方-sdk-清单) 自行获取（包括 TI SimpleLink CC2640R2 SDK、`atc1441/ATC_TLSR_Paper`、OnMicro `OM6626.SDK`、`ihopebleepd`、`Stellar-M3_Epaper` 等） |

---

<a name="english"></a>
## English

### 📖 1. Overview & Onion Architecture

**OpenEink Stack** is a full-stack open-source toolkit for repurposing commercial **Black / White / Red (BWR) e-paper price tags** into autonomous desk clocks, weather boards, calendars, and offline photo frames. It uses an **onion architecture** — every ring works independently and keeps running even when outer layers are removed:

- **Ring 1 — Tag Firmware (`GPL-3.0-or-later`)**: Multi-MCU firmware for **CC2640R2F**, **TLSR8359**, and **OM6626B** with dynamic hardware MAC addresses, differential partial refresh, autonomous timekeeping, drift auto-learning, free canvases, widgets, and offline album prototypes.
- **Ring 2 — ESP32 / ESP32-S3 Gateway (`GPL-3.0-or-later`)**: Automatic BLE time sync, direct QWeather integration (no VPS required), BLE RSSI monitoring, and a built-in LAN visual template editor with **101 presets** across 3 resolutions.
- **Ring 3 — Optional Self-Hosted VPS / MCP API (`AGPL-3.0-or-later`)**: Multi-gateway management, SQLite plan/ACK persistence, OpenAPI specification, shared layouts, pre-rendered frames, and AI/MCP client integration.

**Core Problems Solved**:
- **Fragmented MCUs & Panels**: Unified M3C & XL3N BLE protocols let one web tool and one gateway drive `CC2640R2F`, `TLSR8359`, and `OM6626B` tags across 2.13" and 4.2" BWR panels.
- **Multi-Display Coordination & Centralized Control**: One ESP32-S3 gateway orchestrates multiple tags (shared weather, auto time sync, RSSI/battery/temperature telemetry, and ACK tracking); an optional VPS extends this to cross-gateway multi-site control and shared templates.
- **Remote Invocation, Rendering & Control**: Standardized REST API, OpenAPI spec, and MCP tool definitions allow scripts, automation platforms, or AI agents (e.g., Muse) to remotely push schedules, update fields, query device state, and render frames — while tags keep running autonomously offline.
- **Zero MAC Collisions & Safe Flash Handling**: All new firmware dynamically reads factory MACs or derives stable addresses from Flash UID, while preserving calibration and user data sectors.

For step-by-step setup, see **[QUICKSTART.zh-CN.md](QUICKSTART.zh-CN.md)** (Chinese). For a beginner-friendly flashing guide and hardware wiring/pitfall notes (especially for **Zkong OM6626B** SWD/BOOT/parasitic-power quirks), see **[FLASHING.zh-CN.md](FLASHING.zh-CN.md)** and **[WIRING.zh-CN.md](WIRING.zh-CN.md)** using our companion probe **[ESP32-S3-CherryDAP-cJTAG-SWire](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire)**. For ready-to-flash generic binaries and the single-file Web Bluetooth configurator, see **[releases/README.md](releases/README.md)**.

![Hardware Showcase](docs/images/hardware-showcase.jpg)

### 🖥️ 2. Supported Hardware Matrix

| Role | Device / Model | MCU | Size / Resolution | Panel / Driver | Color | Status | Artifacts |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| Tag | Hanshow Stellar M3 (Low-Res) | TI `CC2640R2F` | 2.13" · `212 × 104` | `DEPG0213RHS75AF1CP` (`SSD1675B` family) | BWR | ✅ Stable | [`releases/cc2640-m3/`](releases/cc2640-m3/) |
| Tag | Hanshow Stellar M3 (High-Res) | Telink `TLSR8359F512ET32` | 2.13" · `250 × 122` | E31A (100-byte LUT) | BWR | ✅ Stable | [`releases/tlsr8359-m3/`](releases/tlsr8359-m3/) |
| Tag | Zkong `ZKC21V-N` | OnMicro `OM6626B` | 2.13" · `250 × 122` (`128 × 250` native) | `SSD1680`-compatible (`0x5B`) | BWR | ✅ SWD Ready | [`releases/om6626-zkc21v/`](releases/om6626-zkc21v/) |
| Tag | Hanshow `XL3N` 4.2" | TI `CC2640R2F` | 4.2" · `400 × 300` | `HINK-E042A13-A0` | BWR | ✅ Stable / 🔶 Album v2 Exp. | [`releases/cc2640-xl3n/`](releases/cc2640-xl3n/) |
| Tag | Zkong `ZKC42VM-NA` 4.2" | OnMicro `OM6626B` | 4.2" · `400 × 300` | `SSD1683`-compatible (`0x33`) | BWR | ✅ Ready (Full / C2 Partial / XTAL Trim) | [`releases/om6626-zkc42v/`](releases/om6626-zkc42v/) |
| Gateway | ESP32-S3 (`N16R8`, recommended) | `ESP32-S3` | Web UI (16 MB / 8 MB PSRAM) | — | — | ✅ Primary | [`eink-mcp-gateway/gateway/`](eink-mcp-gateway/gateway/) |
| Gateway | Generic ESP32 (`LOLIN32 Lite`) | `ESP32` | Serial provisioning (no Web UI) | — | — | ✅ Basic | [`eink-mcp-gateway/gateway/`](eink-mcp-gateway/gateway/) |
| Config UI | Web Bluetooth HTML Tool | Chrome / Edge | `212×104` & `250×122` | — | BWR | ✅ Ready | [`releases/web-config/m3-clock.html`](releases/web-config/m3-clock.html) |

### 🗺️ 3. Roadmap

1. **Hardware regression for `xl3n-gallery-v2`**: Verify same-red-plane differential partial refresh on battery-powered 4.2" XL3N hardware.
2. **Autonomous clock & swap-in fonts on 4.2" & TLSR8359**: Deliver replaceable digit glyphs (`DIN` / `Round` / pixel) and on-tag calendar rendering without reflashing firmware.
3. **`ZKC42VM-NA` (OM6626B, 4.2" `SSD1683`) full port**: Bring the 4.2" Zkong tag up to feature parity with partial refresh waveforms and low-power sleep.
4. **BLE OTA with strict Flash budgeting**: Calculate per-model Flash budgets first, then add gateway-driven, rollback-safe wireless firmware updates.
5. **Dynamic-capacity offline album**: Replace the initial 8-slot limit with firmware-reported slot capacity across both internal-Flash and external-NOR tags.
6. **Home Assistant & ecosystem integration**: Expand local gateway HTTP APIs and offline lunar/solar-term lookup tables.

### ⚖️ 4. Licensing

- **Firmware, gateway, flashing & local tools**: **[GPL-3.0-or-later](LICENSES/GPL-3.0-or-later.txt)** (root [`LICENSE`](LICENSE)).
- **VPS / network server (`eink-mcp-gateway/vps/`)**: **[AGPL-3.0-or-later](LICENSES/AGPL-3.0-or-later.txt)** ([`eink-mcp-gateway/vps/LICENSE`](eink-mcp-gateway/vps/LICENSE)).
- **Embedded fonts**: **SIL OFL 1.1** (`ZhengGeDianHei-16`, `fusion-pixel-12px-monospaced`, `Noto Sans CJK SC`).
- **Third-party SDKs, toolchains & upstream references**: Not redistributed in this repository; retain their respective original licenses when building from source.
