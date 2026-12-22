# CC2640 价签实验（XL3N / M3N）

当前M3固件：[BLE应用重写版](firmware/dist/m3-ble-rewrite/README.md)，供电正极线修复后90秒广播和5轮连接/断线重发现通过。
全刷正常，8帧局刷允许残影，取消固件局刷次数配额；SHA256以同目录manifest为准。

更新：2026-12-13。这里保存从相邻 CherryDAP 项目迁来的价签端资料。
CherryDAP 目录继续保存 ESP32-S3 探针固件；本目录保存目标价签固件、烧录工具、BLE 刷图、局刷及 NFC 研究。

当前已验证：XL3N / CC2640R2F / 4.2 寸 400×300，面板 HINK-E042A13-A0。
使用 ESP32-S3 cJTAG 成功擦除、烧录 ihopebleepd 4IN2、完整 128KB 读回一致、BLE 三色刷图。
用户已确认 64×40 白→黑→白差分更新生效，红色与其余区域保持。
M3局刷实验版已用TI CGT完整构建并烧录/全片校验，BLE v1和黑白往返显示有效；有明显红色残影，清理后出现分界线，待照片复核，继续保留实验标记。
XL3N已通过的仍是此前RAM实验。
NFC已确认SPI引脚并通过RAM Type4服务恢复手机读取，正式BLE固件尚未整合NFC。

## 入口

- [显示事务固件源码](firmware/README.md)：M3实验版完整编译链接、128KB烧录读回和BLE v1通过，局刷实测记录已保存。

- [NFC 调查和 XDS110 评估](docs/NFC-and-XDS110-20261213.md)
- [历史可行性评估](docs/可行性-CJTAG.md)
- `migration-20261213.json`：迁移源、目标和脚本原始哈希。
- `artifacts/xl3n-after-erase-128k.bin`：擦除后的读回。
- `target-firmware/xl3n-programmed-readback.bin`：烧录后完整读回。
- `target-firmware/nfc-research/reference-taginfo-20261213.txt`：用户提供的另一块同方案板的原始记录。

## 常用命令

使用装有 pyusb/libusb-package 的 Python。BLE/编译分析依赖位于 `target-firmware/python-deps`。
脚本数据路径锚定本目录，工作目录可以在任意位置。

```powershell
python cjtag_diagnose.py
python xl3n_ble_test.py --mode inspect
python xl3n_ble_test.py --mode test
python xl3n_partial_ram.py --stage probe
```

`cjtag_flash.py` 执行真实 Flash 写入；`cjtag_target.py --erase` 执行真实芯片擦除，
日常只读检查不需要调用这两个操作。`xl3n_partial_ram.py --stage test/revert` 改变实际屏幕图像，
要求上一次基准帧/目标帧与脚本已知状态匹配。

当前板已取消共享测试地址，实测使用芯片出厂地址 **<XL3N-MAC>**。
不要把参考仓库的其他 MCU 固件或引脚表直接刷到这块 CC2640。

