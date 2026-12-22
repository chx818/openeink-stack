# 快速简易刷机指南（一块 ESP32-S3 通刷全系价签）

新手刷墨水屏价签最头疼的就是“每种芯片都要买不同的编程器”（TI XDS110、泰凌 BDT、J-Link……）。

**推荐方案**：用配套开源项目 **[ESP32-S3-CherryDAP-cJTAG-SWire](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire)** —— 只需**一块普通 ESP32-S3 开发板**（4 MB / 8 MB / 16 MB Flash 均可，无需 PSRAM），刷入同一份固件，即可同时支持本项目用到的**全部三种协议**：

- **TI cJTAG** → 刷写 `CC2640R2F`（汉朔 M3 `212×104` / XL3N `400×300`）
- **Telink SWire** → 刷写 `TLSR8359`（汉朔 M3 `250×122`）
- **ARM SWD** → 刷写 `OM6626B`（智控 `ZKC21V-N` / `ZKC42VM-NA`）

> 也完全兼容 XDS110、DAPLink、泰凌官方 SWS 烧录器等其他标准工具。

---

## 刷写前 4 条铁律

1. **先备份两遍，再动擦写**：每块板子都有唯一出厂校准、板级配置或 MAC 地址，绝不要把 A 板的整片备份刷到 B 板。
2. **只用 3.3 V 电平，严禁双供电**：拆掉电池后再用外部 3.3 V 供电（或按各板说明使用单供电），**不要同时装电池和接外部 3.3 V**。
3. **一次只接一块目标板**：探针的 `GPIO6`（`nRESET`）为多协议共用复位线，切勿同时连两块板子。
4. **不要凭外壳/排线上的 `6.24V` / `4.9V` 等字样直接加压**，那是版本区分标记，不是供电电压。

---

## 第 0 步：制作你的万能 ESP32-S3 探针（只需一次）

1. 前往 **[ESP32-S3-CherryDAP-cJTAG-SWire Releases](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire/releases/latest)** 下载合并固件 `CherryDAP-ESP32S3-merged.bin`。
2. 把 ESP32-S3 插上电脑（`esptool` 没装先 `pip install esptool`），从 `0x0` 一条命令刷入：

```powershell
python -m esptool --chip esp32s3 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_size detect --flash_freq 80m 0x0 CherryDAP-ESP32S3-merged.bin
```

3. 克隆或下载探针仓库后安装主机端依赖：

```powershell
pip install -r tools/requirements.txt
```

完成后电脑会识别出 `CMSIS-DAP v2.1`（WinUSB，`0D28:0204`）。

---

## 第 1 步：按芯片接线（一眼对照表）

> **接线前强烈建议先看 [WIRING.zh-CN.md](WIRING.zh-CN.md)** —— 附有**智控 `OM6626B` 拆壳焊盘丝印对照图**（免拆壳定位飞线），以及 `GPIO4(BOOT)` 时序、**SWD 寄生供电假断电**、晶振频偏等真实大坑。

| 目标价签芯片 | 协议 | ESP32-S3 引脚 | 价签焊盘 / 引脚 | 额外说明 |
| :--- | :--- | :--- | :--- | :--- |
| **TI `CC2640R2F`**<br>汉朔 M3 / XL3N | cJTAG | `GPIO16` / `GPIO17` / `GPIO6` / `GND` / `3V3` | `TMSC(TMS)` / `TCKC(TCK)` / `nRESET` / `GND` / `VCC` | 务必确认 `nRESET` 与屏幕排线的 `RST` 不是同一根线 |
| **泰凌 `TLSR8359`**<br>汉朔 M3 高分 | SWire | `GPIO8` / `GPIO6` / `GND` / `3V3` | `SWS` / `nRESET` / `GND` / `VCC` | 不要照搬 CC2640 的 cJTAG 接线 |
| **昂瑞微 `OM6626B`**<br>智控 ZKC21V / ZKC42V | SWD | `GPIO16` / `GPIO17` / `GND` | `SWDIO(GPIO1)` / `SWCLK(GPIO0)` / `GND` | 进 ROM ISP 需在**上电/复位前**将目标板 **`BOOT(GPIO4)` 接 `GND`**（原厂固件启动后会关闭 SWD） |

> 探针还自带 USB 转串口（`GPIO4` TX、`GPIO5` RX），平时调试网关或串口日志也能直接用。

---

## 第 2 步：备份与刷写（按型号直达）

所有通用预编译固件都在本仓库 **[`releases/`](releases/README.md)** 目录，无需自己安装 TI / Telink / OnMicro SDK。

### A. 汉朔 M3（`CC2640R2F`，`212×104`）

- **固件**：`releases/cc2640-m3/firmware.hex`（**优先用 HEX**，不含用户存储区；若用 `firmware.bin` 须保留 `0x19000..0x1EFFF`）
- **先用探针仓库工具读取 ID 与备份**：
  ```powershell
  python tools/cjtag_diagnose.py --read-id
  python tools/cc26xx_flash.py backup original-m3.bin
  ```
- **刷写**：使用本仓库 `cc2640/cjtag_flash.py` 或探针仓库 `tools/cc26xx_flash.py`（核对目标出厂地址，保留 `0x1E000` BLE NV 与 `0x1FFD0..0x1FFD7` 全 `FF`）。
  ```powershell
  python cc2640/cjtag_flash.py --panel 2in13 --image releases/cc2640-m3/firmware.bin --build-manifest releases/cc2640-m3/manifest.json --require-address AA:BB:CC:DD:EE:FF --readback cc2640/backups/m3-readback.bin
  ```

### B. 汉朔 XL3N 4.2"（`CC2640R2F`，`400×300`）

- **固件**：`releases/cc2640-xl3n/firmware.bin`（稳定版 `xl3n-p3`）
- **先备份**：内部 128 KiB Flash + 外置 512 KiB NOR Flash（`tools/cc26xx_flash.py backup original-xl3n.bin`）
- **一键刷写（Windows）**：直接运行本仓库脚本，按提示输入目标板出厂 BLE MAC：
  ```powershell
  cc2640\firmware\flash-xl3n.cmd AA:BB:CC:DD:EE:FF
  ```
  或手动执行 `cc2640/cjtag_flash.py`（详见 [QUICKSTART.zh-CN.md](QUICKSTART.zh-CN.md#42-寸大屏刷写说明xl3n--zkc42vm-na)）。

### C. 汉朔 M3 高分屏（`TLSR8359`，`250×122`）

- **固件**：`releases/tlsr8359-m3/m3-tlsr8359-clock.bin`（79,000 字节）
- **必须保留扇区**：`0x70000..0x74FFF`（数据/画布/暂存）、`0x76000`（MAC）、`0x77000`（校准）
- **用探针仓库工具读取 ID 并双备份**：
  ```powershell
  python tools/telink_sws.py --reset id
  python tools/telink_sws.py --reset backup read1.bin
  python tools/telink_sws.py --reset backup read2.bin
  # 回到本项目校验两份备份一致
  python tlsr8359/verify_backup.py read1.bin read2.bin
  ```
- **刷写**：仅写入固件区并做回读校验（使用 `telink_sws.py` 时若原厂带易失写保护，可参考探针仓库 `docs/ESP32S3-SWire.md`）。

### D. 智控 `ZKC21V-N` 2.13"（`OM6626B`，`250×122`）

- **固件**：`releases/om6626-zkc21v/zkc21v-m3c-app.bin`（起始 `0x004000`，CRC16 `0xDA7F`）
- **最简刷法（Windows）**：接好 SWD 并让 `GPIO4(BOOT)` 接 `GND` 进入 ISP 后，直接双击或运行：
  ```powershell
  om6626\flash_zkc21v.bat
  ```
  脚本会自动完成：**芯片/板型核对 → 1 MiB 全片备份校验 → 安全擦除 APP 区 → 写入新固件 → 全片回读核对 → 最后更新 MBR**（全程保护 `CPFT` / `0x0A6000` 板级配置 / `0x0FC000` NVDS）。

### E. 智控 `ZKC42VM-NA` 4.2"（`OM6626B`，`400×300`）

- **固件**：`releases/om6626-zkc42v/zkc42v-test.bin`（起始 `0x004000`，186,860 B，CRC16 `0x11AB`）
- **注意**：`om6626/flash_zkc21v.bat` 自带 2.13" 型号保护，**不要用默认模式刷 4.2"**。
- **备份与擦除工具**：可用 `python om6626/dump_zkc42v.py` 先只读备份全片 1 MiB，确认 `CHIP_ID == 0x00A16626` 及原厂 CRC16 后，再通过 SWD 将 `zkc42v-test.bin` 写入 `0x004000` 并更新活跃 MBR 的 APP 项（**务必保留 `0x003000` CPFT、`0x0A6000..0x0AAFFF` 板级配置、`0x0FC000..0x0FEFFF` NVDS**）。

---

## 第 3 步：刷完怎么验证？

1. 断开探针、装上电池。
2. **2.13" 屏**：用 Chrome / Edge 打开 **[`releases/web-config/m3-clock.html`](releases/web-config/m3-clock.html)**，点「连接」找到对应蓝牙名后缀 → 点「仅校时」→ 等待全刷出图。
3. **4.2" 屏**：在 ESP32-S3 网关网页添加设备并读取状态/刷新能力；或用脚本查询（如 `ZKC42VM-NA`：`python om6626/bench42.py trim` 可核对出厂晶振校准值）。

---

## 常见踩坑速查

| 现象 | 常见原因与解决 |
| :--- | :--- |
| 探针连不上 CC2640 | 检查 `GPIO16(TMSC)`、`GPIO17(TCKC)` 是否接反，确认 `GND` 共地与独立 3.3 V 供电 |
| `OM6626B` 始终扫不到 SWD | 原厂固件运行后会关闭 SWD；务必**彻底断电**（拔电池 + 断 3.3 V）后把 `GPIO4(BOOT)` 接地再重新上电 |
| 网关扫不到刷好的 `ZKC42VM-NA` | 确认使用的是 `releases/om6626-zkc42v/`（`0x11AB`）新版固件（已自动加载 `NVDS` 晶振校准 `CTUNE`），且未误擦 `0x0FC000` NVDS 区 |
| `cjtag_flash.py` 报错拒绝写入 | 检查 `--require-address` 是否与目标板 `FCFG1` 出厂地址完全一致，以及 `--build-manifest` 是否匹配 |
| 刷完显示反了 / 全白 / 没反应 | 先核对固件分辨率与板型是否匹配；保留备份随时可恢复 |

## 相关链接

- 万能多协议探针：**[ESP32-S3-CherryDAP-cJTAG-SWire](https://github.com/chx818/ESP32-S3-CherryDAP-cJTAG-SWire)**
- 网关 / VPS 部署与快速入门：[QUICKSTART.zh-CN.md](QUICKSTART.zh-CN.md)
- 全部通用预编译固件与 SHA-256：[releases/README.md](releases/README.md)
