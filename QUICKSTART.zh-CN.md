# 快速入门指南（新手向）

本指南按**从最简单到最完整**的顺序分成三条路线。不需要一次性看完，选你想做的那一条就行。

---

## 开始前必读：备份与安全

1. **先备份，再刷写**：每块价签的 Flash 里都有出厂校准参数、面板配置或蓝牙 MAC 地址。任何情况下都不要盲目执行整片擦除，也不要把 A 设备的整片备份刷到 B 设备。
2. **确认主控型号与屏幕规格**：汉朔 M3 存在 `CC2640R2F`（`212×104`）和 `TLSR8359`（`250×122`）等多个版本，智控 `ZKC21V-N` 则是 `OM6626B`。固件**严禁互刷**。
3. **不要同时用电池和外部电源供电**。
4. **不要凭壳体/排线上的 “6.24V / 4.9V” 等字样直接加压**，那不是供电电压。

---

## 路线 1：只做桌面时钟（无网关、无服务器）

适合只想把 2.13 寸价签刷成低功耗电子时钟、偶尔用手机/电脑蓝牙改字或校时的用户。

### 第 1 步：准备对应固件与烧录工具

固件全部在 [`releases/`](releases/README.md) 目录里，无需自己装 SDK 编译：

- **CC2640R2F 汉朔 M3 (`212×104`)**
  - 固件：`releases/cc2640-m3/firmware.hex`（优先用 HEX，不含用户存储扇区）或 `firmware.bin`（128 KiB 填充版，刷写时必须保留 `0x19000..0x1EFFF`）。
  - 工具：ESP32-S3 cJTAG 探针 + `cc2640/cjtag_flash.py`（或 TI XDS110）。
  - 说明：`cc2640/README.md`、`releases/cc2640-m3/README.md`。
- **TLSR8359 汉朔 M3 高分屏 (`250×122`)**
  - 固件：`releases/tlsr8359-m3/m3-tlsr8359-clock.bin`（79,000 字节）。
  - 保留扇区：`0x70000..0x74FFF`（数据/画布/暂存）和 `0x76000`（MAC）。
  - 备份校验工具：先读两遍全片 `0x00000..0x7FFFF`（512 KiB），运行 `python tlsr8359/verify_backup.py read1.bin read2.bin`。
  - 说明：`tlsr8359/README.md`、`releases/tlsr8359-m3/DEVICE-TEST.zh-CN.md`。
- **OM6626B 智控 ZKC21V-N (`250×122`)**
  - 固件：`releases/om6626-zkc21v/zkc21v-m3c-app.bin`（`0x004000` 起，同时更新 MBR0/MBR1 的 APP 项，保留 `0x003000` CPFT、`0x0A6000..0x0A9FFF` 板级配置、`0x0F0000..0x0F4FFF` 时钟数据、`0x0FC000..0x0FFFFF` NVDS）。
  - 快捷脚本（Windows）：接好 SWD 后双击 `om6626/flash_zkc21v.bat` 或运行 `python om6626/flash_zkc21v.py`。
  - 说明：`om6626/ZKC21V-固件分析与移植说明.md`、`releases/om6626-zkc21v/README.md`。

### 第 2 步：用浏览器校时与配置（免安装 App）

1. 用支持 Web Bluetooth 的 **Chrome 或 Edge** 打开 `releases/web-config/m3-clock.html`。
2. 点击「连接」，按蓝牙名称后六位选择你的设备。
3. 首次上电或更换电池后点「仅校时」，之后标签就会自主走时和刷新。
4. 还可以直接在页面里选择经典模板、编辑短句与日程、切换整月日历、自由画布/图片，OM6626 设备还可控制 RGB 指示灯。

---

## 路线 2：ESP32-S3 网关（本地管理 + 自动天气，免 VPS）

适合想自动校时、自动抓取和风天气、用局域网网页拖放编辑模板、并统一管理多块墨水屏（含 4.2 寸 XL3N）的用户。

### 第 1 步：安装依赖

```powershell
python -m pip install -r eink-mcp-gateway/requirements.txt platformio pyserial
```

### 第 2 步：准备本地配置文件（不会被 Git 提交）

在 `eink-mcp-gateway/gateway/include/` 下按示例复制生成本地文件：

- `site_config.example.h` → `site_config.h`（若免 VPS，占位值即可）
- `displays.example.h` → `displays.h`（可先留示例或按需添加屏）
- `secrets.example.h` → `secrets.h`

> 你也可以用脚本快速新增屏幕配置：`python eink-mcp-gateway/gateway/add_display.py AA:BB:CC:DD:EE:FF --model m3 --id desk-m3`

### 第 3 步：编译并烧录 ESP32-S3

推荐使用 **ESP32-S3 N16R8**（16 MB Flash + 8 MB PSRAM，带完整的局域网管理网页与离线模板编辑器）：

```powershell
python -m platformio run --project-dir eink-mcp-gateway/gateway -e esp32s3_n16r8
python -m platformio run --project-dir eink-mcp-gateway/gateway -e esp32s3_n16r8 -t upload
```

如果是普通 ESP32（如 LOLIN32 Lite，不含 S3 网页管理界面），把 `-e esp32s3_n16r8` 改为 `-e lolin32_lite`。

### 第 4 步：USB 配网与打开网页

1. 参见 [`eink-mcp-gateway/gateway/README.md`](eink-mcp-gateway/gateway/README.md) 通过 USB 串口写入 Wi-Fi（`provision.py`）。
2. 从串口日志查看分配到的局域网 IP（如果电脑开了系统代理/TUN，`http://eink-gateway.local/` 可能无法访问，直接打开局域网 IP 最稳）。
3. 在网页首页添加屏幕、配置[和风天气](eink-mcp-gateway/docs/qweather.zh-CN.md)、在模板编辑器中选择版式或拖放组件。

### 4.2 寸 XL3N 大屏刷写说明

- 稳定版固件：`releases/cc2640-xl3n/firmware.bin`（`xl3n-p3`，已实机验证 BLE 整帧、局刷与本地天气板）。
- 相册局刷修正版：`releases/cc2640-xl3n-gallery-v2/firmware.bin`（实验版，修复同红层相册局刷问题）。
- **快捷脚本（Windows）**：`cc2640/firmware/flash-xl3n.cmd` 已更新为默认指向 `releases\cc2640-xl3n\` 且不写死地址，运行后按提示输入你自己的目标 MAC 地址即可（或作为第一个参数传入）。也可以直接用命令：

```powershell
python cc2640/cjtag_flash.py --resume-sectors --panel 4in2 --clock 1000000 `
  --image releases/cc2640-xl3n/firmware.bin `
  --build-manifest releases/cc2640-xl3n/manifest.json `
  --require-address AA:BB:CC:DD:EE:FF `
  --readback cc2640/backups/readback.bin
```

---

## 路线 3：VPS 集中管理与远程 API（MCP）

适合需要外网管理多网关、远程写入日程/通知、或让 AI 客户端（如 Muse）调用 REST API 的用户。

1. 准备一台 Linux VPS，安装 Python 依赖与 Caddy，按 [`eink-mcp-gateway/deploy/ACCEPTANCE.md`](eink-mcp-gateway/deploy/ACCEPTANCE.md) 配置域名、systemd（`eink-gateway.service`、`eink-rules.service`）和反代。
2. 使用 `eink-mcp-gateway/deploy/token_admin.py` 生成管理凭据与网关 Token。
3. 在网关侧填入 VPS 地址与 Token（通过 USB 配网写入 NVS）。
4. 使用 `eink-mcp-gateway/examples/day_plan_2026-12-14.json` 验证 HTTPS 轮询、刷新与 ACK。
5. 完整接口文档见 [`eink-mcp-gateway/docs/API-WHITEPAPER.zh-CN.md`](eink-mcp-gateway/docs/API-WHITEPAPER.zh-CN.md) 与 [`eink-mcp-gateway/codex-spec/openapi.yaml`](eink-mcp-gateway/codex-spec/openapi.yaml)。

---

## 常用离线验证命令（无需连接硬件）

```powershell
# 网关单元测试与契约测试
python -m unittest discover -s eink-mcp-gateway/tests
python eink-mcp-gateway/tests/run_contract.py

# 标签共享时钟逻辑测试
python cc2640/firmware/tools/test_clock.py

# 泰凌 / OM6626 离线验证
python tlsr8359/test_offline.py -v
python om6626/test_native.py
```

---

## 从源码编译（第三方 SDK 清单）

出于版权与仓库体积考虑，本仓库**不上传第三方 SDK 和编译器安装包**。仅在你打算**修改并重新编译标签固件**时才需要自行准备（普通用户直接用 `releases/` 中的预编译固件即可）：

| 平台 | 需要自行准备的第三方依赖 | 构建命令 |
| --- | --- | --- |
| **CC2640R2F** | TI `simplelink_cc2640r2_sdk_1_40_00_45`、`ti-cgt-arm_16.9.3.LTS`、`xdctools_3_50_02_20_core`（参考 `cc2640/firmware/README.md`） | `cd cc2640/firmware; python tools/build_ti_cgt.py --panel m3 --standalone --output dist/m3-custom` |
| **TLSR8359** | Telink TC32 1.3 工具链 + `atc1441/ATC_TLSR_Paper`（commit `903fd6174e858d5fdd70c7ad66cbce14c06c29f8`）放入 `tlsr8359/atc/` 与 `tlsr8359/tc32/` | `cd tlsr8359; python build.py --clock --output dist/clock-custom` |
| **OM6626B** | OnMicro `OM6626.SDK` 放入 `om6626/OM6626.SDK/` + ARM GCC 工具链 | `python om6626/build.py` |
| **ESP32 / S3 网关** | 只需 `platformio`（会自动拉取 `espressif32 @ 9.0.0` 与 `ArduinoJson @ 7.4.3`） | `python -m platformio run --project-dir eink-mcp-gateway/gateway -e esp32s3_n16r8` |

> 重建 `m3-clock.html` 时如需提取点阵字库，需要 `Pillow` 和 `fonttools`（字库与 SIL OFL 许可已在 `font-lab/` 和 `eink-mcp-gateway/fonts/pixel/` 内）。
