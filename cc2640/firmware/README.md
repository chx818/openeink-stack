# 价签固件：显示事务和黑白差分

当前交付为[dist/m3-ble-rewrite](dist/m3-ble-rewrite/README.md)：重写BLE应用层，供电正极修复后
90秒335次广播和5轮连接/断线重发现短测通过，128KB烧录校验一致。显示驱动基于`4b742eff...`关屏修订版，
原厂全刷正常，8帧局刷允许局部粉色残影；取消局刷次数配额，全刷策略由网关决定。
旧网关策略版在`dist/m3-gateway-policy`、旧选定版在`dist/m3-selected`，后续6帧/VCOM试验仍留档，不混入当前交付。

M3 实验版已用真实 TI SDK / CGT / XDC 完成完整 BLE 编译链接，生成可烧录的
[128KB BIN](dist/m3-experimental/firmware.bin)。现已烧入 M3，全片读回一致，BLE 协议 v1 已实测响应。
新增代码作为普通 Flash 应用运行，不依赖调试器在 RAM 后台服务。
初版M3黑白往返有效，但有粉色残影，局刷后的全刷未恢复正常波形。修订关屏/断电/复位后，
全刷BUSY恢复为约18.42秒，纯白已由用户确认清除了分界和残影；黑白局刷BUSY约0.91秒，
仅用局刷擦白仍有局部粉色残影。6帧候选的黑块本身发红；相同黑块用OTP全刷可呈纯黑。
保持6帧、仅将部分刷新的VCOM由0x5A改为参考值0x00，擦白粉色仍无明显改善。
当前这套M3差分波形判为画质不合格，未进行4帧或盲换VSH2试验；老化影响仍未排除。
旧版按用户要求保留为[快速刷新研究候选](archives/m3-initial-6e67c6ae/README.md)。
普通构建[dist/m3](dist/m3/manifest.json)默认只使用屏内原厂三色波形，禁用自定义局刷；
实验构建保留显式入口。自定义波形尚无厂家寿命验证，不作同寿命承诺。
各版本证据分别位于`hardware/power-cycle-v2`、`hardware/pulse-v3`、`hardware/vcom-v4`及`archives`，
根目录`hardware/qualification.json`是初版历史记录，不代表最新版本。

## 已写内容

- C99可移植事务核心：CRC、旧帧revision、红色掩码、分包顺序、重复请求、超时/取消、硬件失败恢复。
- SPI屏幕驱动：流式写入old/new显存、XL3N已实测差分波形、受限BUSY等待、总是关屏收尾。
- TI-RTOS显示任务：单命令邮箱，异步BLE回执，100ms任务等待用于处理事务过期；没有无限BUSY循环。
- M3普通构建仅全刷；M3实验构建可尝试独立几何下的初始差分候选，未经过小屏验证。
- Python协议库及BLE客户端；TI CGT完整构建脚本及两个板型的IAR工程生成器，保留芯片出厂BLE地址。

## 构建和验证

从本目录或任意工作目录执行：

```powershell
python tools/build_offline.py
python tools/build_ti_cgt.py --panel m3 --m3-experimental --ti-root D:/ti
python tools/make_m3_test_frames.py
```

已验证工具链：`simplelink_cc2640r2_sdk_1_40_00_45`、`ti-cgt-arm_16.9.3.LTS`、
`xdctools_3_50_02_20_core`，均位于 `D:/ti`。无需 CCS GUI 或 IAR，也无需 XDS110 才能构建。
脚本在 ASCII 临时目录生成 RTOS 配置，编译 28 个蓝牙栈源文件、24 个应用源文件，
与 SDK 预编译库链接，检查向量、Flash 范围、BLE 地址配置及 CPU 调试/擦除权限。

交付目录 `dist/m3-experimental/` 包含 BIN / HEX / ELF OUT / MAP / 链接 XML、
`manifest.json`（哈希/内存/工具链）以及 `build-evidence.zip`（应用源快照/命令日志）。
最新BIN SHA256以同目录`manifest.json`为准。最初的`6e67c6ae...`版本及源码已移入归档，未删除。
详细构建和上板步骤见 [M3验收说明](docs/M3-CGT-BUILD-20261213.md)。

IAR 工程生成路径仍保留，未实际运行 IAR：

```powershell
python tools/prepare_ti_project.py --panel xl3n
python tools/prepare_ti_project.py --panel m3
python tools/prepare_ti_project.py --panel m3 --m3-experimental
```

离线构建会运行C行为测试、Python/C跨语言整帧测试，并生成Cortex-M3核心目标文件。
`build/eink.arm.o`和`eink_panel.arm.o`只是ARM目标文件，不可直接刷入，里面不包含BLE栈。
本机Zig位于上级target-firmware/python-deps/ziglang，可用--zig覆盖。

另一构建路径沿用上游的 IAR EWARM 8.11 工程，需要 IAR 及其 SDK 自定义变量文件。
本机已安装 TI SDK、CGT、XDC；没有 IarBuild。上述 CGT 路径已经实际构建成功。

```powershell
python tools/build_ti.py --panel xl3n --iarbuild C:/path/to/IarBuild.exe --sdk C:/ti/simplelink_cc2640r2_sdk_1_40_00_45 --varfile C:/path/to/sdk.custom_argvars
```

该脚本先构建stack的FlashROM_Library，再构建app的FlashROM_StackLibrary，不会自动烧录。
缺依赖时保存build-status.json并明确退出，不伪造BIN。
生成项目在build/ti_*，不修改原始参考目录；以后修改源码后重新生成工程以同步源文件。

## 主机使用

先安装了新协议固件才能使用；旧固件会被能力查询拒绝。

```powershell
python tools/eink_client.py caps --address <M3-MAC>
python tools/eink_client.py full --address DEVICE --frame native-frame.json --save-baseline baseline.json
python tools/eink_client.py partial --address DEVICE --frame changed-frame.json --baseline baseline.json --save-baseline baseline-next.json --allow-experimental
```

Frame JSON包含width/height、bw/red两段原生顺序十六进制字符串；详见[协议](docs/PROTOCOL-v1.md)。
小屏M3的正常观看方向用户确认是上方红/黑/白、下方棋盘格；不要将显示坐标直接当原生RAM坐标。

## 支持边界

| 项目 | 状态 |
| --- | --- |
| C核心/屏幕状态机/跨语言报文 | 离线实测通过 |
| ARM核心目标文件 | Clang Cortex-M3编译通过 |
| TI任务/完整BLE链接 | M3实验版完整编译链接、烧录及128KB读回通过，BLE v1已运行 |
| XL3N波形 | 旧RAM实验白→黑→白通过；新Flash集成版待上板 |
| M3局刷 | 黑白变化有效但8/6帧及VCOM对照均未通过颜色质量；保持实验状态，普通构建默认关闭 |
| RTC独立时钟/NFC正式整合/蓝牙OTA | 本次未实现，不宣称具备 |

本轮使用电池供电：仅接GND/TCK/TMS/NRST，ESP32的3V3未接。尚未做长期残影、温度或功耗验收。
第三方来源见[THIRD-PARTY](docs/THIRD-PARTY.md)，不能把波形或上游BLE固件统一声称自研。
