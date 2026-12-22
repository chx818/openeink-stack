# 汉朔 XL3N 4.2 寸固件（`xl3n-p3`）

适用于 **CC2640R2F + 400×300 黑白红三色屏（HINK-E042A13-A0）** 的 BLE 刷图与局刷固件。芯片启动时动态读取 `FCFG1` 出厂 MAC，不含硬编码蓝牙地址。

## 主要特性

- 支持 **RAM 直写** 与 **外置 512 KiB NOR Flash 暂存**（兼容 JEDEC `85 60 13` 与 `C8 42 13`）。
- 支持双平面三色全刷（黑白 + 红，共 30,000 字节）与黑白差分局刷（旧黑白 + 新黑白 + 红，共 45,000 字节）。
- 兼容 `eink-mcp-gateway`（ESP32-S3 本地模板模式与 VPS 整帧模式）。
- 默认使用芯片出厂 BLE 地址并自动拼接广播名后缀（`CCFG IEEE_BLE_0/1` 保持全 `FF`）。
- 本版本专注 BLE 整帧与局刷，暂不支持脱离网关的独立时钟。

## 刷写与验证

- 刷写前请先备份原厂 128 KiB 内部 Flash 及外置 NOR Flash。
- Windows 可运行 `cc2640/firmware/flash-xl3n.cmd`（按提示输入目标板出厂 MAC 地址），或直接使用 `cc2640/cjtag_flash.py` 传入本目录的 `firmware.bin` 与 `manifest.json`。
- 文件哈希见 [`../README.md`](../README.md)。

## 从源码构建

安装 TI `simplelink_cc2640r2_sdk_1_40_00_45`、`ti-cgt-arm_16.9.3.LTS`、`xdctools_3_50_02_20_core` 后运行：

```powershell
Set-Location cc2640/firmware
python tools/build_ti_cgt.py --panel xl3n --output dist/xl3n-p3
```
