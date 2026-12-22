# ESP32 墨水屏网关

普通 ESP32 和 ESP32-S3 都能绑定屏幕并通过 BLE 同步。普通 ESP32 当前使用 USB 配网和编译时绑定。这里的网页、天气直连和本地策略编辑针对 ESP32-S3 N16R8。只用 M3 独立时钟可以跳过网关，首次使用及断电重启后用配套 HTML 工具经 BLE 校时。

## 本地独立运行

准备 ESP32-S3 N16R8、已烧录兼容独立时钟固件的 2.13 寸屏幕 和 2.4 GHz Wi-Fi。以下命令在 `gateway` 目录执行。把 `COMx` 换成实际端口，Linux 可用对应的 `/dev/ttyACM0` 等设备。

```sh
python -m pip install platformio pyserial
python -m platformio run -e esp32s3_home -t upload --upload-port COMx
python provision.py COMx --local
```

1. 按提示输入 Wi-Fi 名称、密码和 16 至 64 个 ASCII 字符的网页密码。首次使用可直接用示例站点配置，默认时区为 UTC+8。无需域名、VPS Token 或 Muse。
2. 打开 `http://eink-gateway.local/`，也可以使用串口输出的 IP（若电脑开启系统代理或 TUN，mDNS 域名可能被劫持到非私网地址，请优先用串口 IP 直连）。用 `admin` 和刚设置的密码登录。在「添加或修改屏幕」选择「2.13 寸」「独立时钟」「本地模板 · 不上报」，填写屏幕 ID 和蓝牙地址，保存后等待标签回报。
3. 经典 212×104 或 250×122 固件初始卡片通过校验后就能在本机改校时和刷新策略。可以直接读取电压与芯片温度。自定义画布或无法还原的卡片保持只读保护，保留原图。
4. 打开「本地天气」配置[和风天气](../docs/qweather.zh-CN.md)。S3 自己联网校时并获取天气。选择「启用经典天气行」后，右侧三行使用本机天气。只做天气采集时可跳过屏幕绑定。完全断网时标签依照自身时钟继续运行，天气保留旧值。

**已经接入 VPS 的网关** 可在局域网页暂停和恢复 VPS 连接，原凭据和屏幕绑定保留。只想把一块已登记的经典时钟改由本机管理时，先点「启用本地独立运行」核对当前卡片并保存原卡片。选择「本地模板 · 不上报」只使用本机数据和历史缓存。选择「本地模板 + VPS 状态与字段」会登记该屏，上传状态和传感器读数，并按模板订阅指定远程字段。两者都保留本地排版。要恢复远程整卡，请选择「VPS 整卡 / 整帧」并在屏幕卡片中点「启用 VPS 整卡」。

**以后再接入 VPS** 时，按下节配置自己的站点和网关 ID，使用相同构建环境升级，再用 `python provision.py COMx` 配网并填入网关 Token。已有的仅本地屏幕继续保留本地绑定。远程、跨网关和 Muse 的统一 REST API 由 VPS 提供。局域网管理使用网关自身的 HTTP 接口，可供本地扩展使用。

## 模板编辑器

打开「屏幕」下的「试排模板」或「编辑模板」。已有 VPS 绑定的设备可先试排、导出 JSON，再切换到本地管理并导入。也可运行 `python make_layout_demo.py preview.html` 生成免网关试排网页。详见[尺寸、协议与模板导入](../docs/screen-layouts.zh-CN.md)。

- **远程字段**　经典模板中的「远程字段」分类包含五行时钟和今日清单。选中后先读取全局目录，确认共享范围后再应用。详见 [Muse 字段对照表](../docs/MUSE-P4-UPDATE.zh-CN.md)。
- **2.13 寸**　按固件回报自动识别低分 212×104 和高分 250×122。经典时钟右侧三行和底部两行均可独立使用天气、固定文字、保留底图或清空。时间由标签绘制。启用本地独立运行后才可写入。兼容独立固件可切换到自由画布，自由摆放时间、日期、温度、月历等组件，暂停五行天气。标签仅存一张自由画布，应用前请导出。可在设备卡片恢复经典五行。
- **4.2 寸**　400×300 三色自由画布支持分段文字、天气、远程字段、矩形和分隔线。两种本地模板模式都可替换整幅画面，VPS 管理时展示试排示例。
- 两种尺寸均可拖放、拉伸、选择黑红颜色、调整图层、撤销和重做。文字可分段、检查逐字宽度、设置段前间隔与像素预算。试排不写标签，应用前会再次确认。启用 VPS 整卡会恢复远程文字和策略。本地模板可逐段使用固定文字、本机天气或已登记的 VPS 远程字段。拖动文字框会重新计算汉字与半角字符容量。详见[选择管理入口](../docs/screen-layouts.zh-CN.md#选择管理入口)。

展开首页的「本次启动后的运行统计」可看最低空闲内存、天气请求次数、读取的成功响应正文大小、天气缓存写入次数、标签整卡提交与确认次数。确认耗时包含可能的蓝牙重连和等待。统计不写入 Flash，重启后归零。

## ESP32-S3 N16R8

检测到 PSRAM 后，普通分配和 TLS 分配中超过 256 字节的块优先使用外部内存，外部空间不足时可回退到内部堆。屏幕状态表和小屏局刷基准在启动时按此规则分配。专用 JSON 分配器仍直接使用 PSRAM。任务栈、蓝牙协议栈和要求内部内存的驱动缓冲区沿用平台配置。普通 ESP32 构建不应用这套分配策略。

在局域网登录后读取 `/api/state`。用 `heap` 和 `internal_block` 分别查看当前可用内部堆与最大连续可用内部块，`psram_free` 为当前外部余量，单位均为字节。`min_heap` 与 `min_psram` 记录本次启动以来的低点。`tls_psram_allocs` 统计 TLS 库在 PSRAM 成功分配的累计次数。比较内存时请在相同操作完成后取样，重启前后的最低值可能对应不同负载。

家里单独使用 `esp32s3_home` 构建环境。接入 VPS 时，复制 `include/home_site_config.example.h` 和 `include/home_displays.example.h` 为同目录去掉 `.example` 的本地文件。这个环境在独立 NVS 命名空间保存家中 Wi-Fi、网关凭据和屏幕列表。学校的普通 ESP32 继续使用 `lolin32_lite` 环境及原站点配置。

使用 `python -m platformio run -e esp32s3_home -t upload --upload-port COMx` 从原生 USB 下载。已有 `esp32s3_n16r8` 站点继续使用原环境，两种环境的本地配置分开存储。原生 USB 同时提供配置、日志与 USB-JTAG 调试。首次配置 Wi-Fi 与网关凭据使用 `python provision.py COMx`。局域网打开 `http://eink-gateway.local/` 或串口显示的 IP。管理员用户名为 `admin`，首次生成的密码只在 USB 控制台输出。可以用 `python provision.py COMx --set-web-password` 重新设定。网页使用 HTTP Digest 和操作令牌，适用于可信局域网。

网页支持添加、编辑、暂停、移出或重试屏幕，扫描附近标签，选择 XL3 的 Flash 自动模式或 RAM 模式。仅本地屏幕在网关保存，接入 VPS 的屏幕 ID 会在 VPS 对应网关下登记。BLE 地址只保存在网关。每台可配置至多 16 块屏，刷新串行进行，每轮内容同步至多处理一块远程屏，M3 时钟到期优先。XL3 和 XL3N 仍接收 VPS 渲染的整帧，连接暂停时保留上次画面。

网关通过独立心跳上报状态，可在 `GET /v1/gateway/status` 的 `gateways` 数组中查看，与各屏自己的刷新回执分开。夜间模式只限制刷新，网页可切换为整点刷新或照常刷新。可使用 Muse 权限向 `POST /v1/gateway/wake` 发送 `{"gateway_id":"gw-office","duration_s":600}`，临时解除夜间限制。此命令依赖正在供电且联网的网关，最迟下一次成功心跳生效。各屏待发回执写入 LittleFS，成功联网后按顺序补发。

| 板载 RGB 灯 | 含义 |
| --- | --- |
| 熄灭 | 无故障 |
| 红色常亮 | 文件系统或屏幕模块初始化失败 |
| 红色慢闪 | Wi-Fi 持续掉线 |
| 紫色慢闪 | VPS 心跳持续失败 |
| 琥珀色双闪 | 有已启用的屏幕更新失败 |

板载 RGB 默认使用开发板配置的引脚，异型板可用 `EINK_RGB_PIN` 指定。

如果 XL3N 上报外置暂存能力，网关可以用协议 v1 的 mode 2/3。原有标签走 mode 0/1。Flash 全刷提交最长等待 85 秒，RAM 全刷仍等待 75 秒。

## 普通 ESP32

PlatformIO 目标为 `lolin32_lite`（普通 ESP32，4 MB flash）。复制 `include/site_config.example.h` 为 `include/site_config.h` 并填写 VPS 域名。用下面的命令添加 M3 地址，再执行 `python -m platformio run -e lolin32_lite`。板子接通后，先识别 USB 串口和芯片，再执行 `python -m platformio run -e lolin32_lite -t upload --upload-port COMx`。通过 `python provision.py COMx` 以不回显的方式输入 Wi-Fi 密码和对应网关的 token。凭据写入 ESP32 的 NVS。

## 通过编译配置添加远程屏幕

在项目根目录运行，按标签上的实际地址替换示例 MAC：

```sh
python gateway/add_display.py 12:34:56:78:9A:BC --model m3 --id stellar-m3
python gateway/add_display.py 12:34:56:78:9A:BD --model xl3 --id desk-xl3
```

脚本写入本地 `gateway/include/displays.h`，同时生成或更新 `deploy/config.local.json`。首次部署可从示例配置开始。已有 VPS 注册表时，先用现有的 `/etc/eink-gateway/config.json` 作为本地副本，传给 `--registry`，避免覆盖已有站点和屏幕。把更新后的注册表安装回 VPS 并重启 `eink-gateway` 和 `eink-rules`，然后重新编译和烧录 ESP32。

支持使用事务协议 v1 的 M3 和 XL3 标签，MAC 用于选择具体标签。以下说明适用于网关合成分钟画面的旧模式。每台网关至多启用一块这种时钟屏，其余远程屏从 VPS 获取画面。新增 M3 若要由网关生成时间画面，可用 `--local-clock`，或沿用默认注册表的 `stellar-m3`。标签自主走时使用前文的「M3 独立时钟」。

网关经 HTTPS 拉取素材和临时推送，使用证书包验证服务器。M3 时钟每分钟本地合成。23:00–07:00 默认只在整点刷新。夜间选项、BLE 地址和提前量在 `include/gateway_config.h`。目标地址来自工作区已记录的 M3。横屏坐标到控制器的映射与 `esp32-clock-test` 的最后一次方向修正一致。首次验证应确认显示方向、时钟局刷、整点全刷、临时内容和 ACK。首次全刷及断线恢复的耗时应从串口日志使用实机数据调整。

网关按标签协议 v1 读取 CAPS/STATUS，再按协商的 ATT MTU 分块发送，确认 COMMIT 后更新已知版本。示例配置默认关闭 XL3。启用后两块屏串行更新，XL3 的 30 KB 双平面通过 HTTP Range 续传至 ESP32 的 LittleFS。黑白局刷从上一帧文件逐块读取旧黑白数据，并用标签 CRC 核对基准。标签重启或基准丢失时先全刷恢复，回执报告实际模式。标签端流式写屏幕 RAM，外置 Flash 暂存需标签固件提供协议。Wi-Fi 断开后已同步的 M3 时钟可用 LittleFS 素材继续运行。

XL3 的 `led_blink`、刷新模式和可选 `target_at` 由 VPS 决定。计划全刷和局刷分别预留约 60 秒和 30 秒，网关在 `target_at` 才提交；传输超过预留时间会延后完成。XL3 走独立的整帧和回执路径，以 `panel_ram` 标记，并可上报空电池字段。

XL3N 全刷提交后等待 COMMIT 回执最多 75 秒，覆盖标签端 60 秒 BUSY 上限与关屏等待。标签明确返回硬件状态 8 时，同一版本最多重试一次，中间等待至少 120 秒。串口会记录提交的本地时间与回执耗时。

轮询、素材和 ACK 通过 HTTP/1.1 复用连接。BLE 刷新前关闭 TLS 套接字以释放堆，重连尝试复用保存在 RAM 的 TLS 会话。网关继续验证证书链和域名。串口的 `TLS_CONNECTED` 与 `POLL_HTTP` 用于检查重连与复用。

日期行使用 14 px 粗体，显示完整年月日与星期。断网时使用同字号的内置粗体字形，日程和任务继续使用缓存。底部两行分别显示当前或下一项日程，以及最小任务。缓存写入文件，合成结束后释放素材对象。串口的 `POLL_OK` 同时记录当前可用堆、最大连续块与启动以来最低可用堆。

可选临时文字沿用 `set_desired_content`，对时钟 M3 发送 `template: notice`、`fields.note_line` 和可选的 Unix 秒 `expires_at`。单行占用日程行并保留最小任务，换行可占用两行。时钟继续本地合成，过期后下方按原日计划显示。较新的空通知也可清除当前通知。

Muse 使用自己的 Bearer token 调用 `POST /v1/weather`，发送站点、当地日期、天气、最低与最高摄氏温度和可选风况。例如 `{"site":"office","date":"2026-12-14","condition":"多云","temp_min_c":12,"temp_max_c":19,"wind":"微风"}`。同一站点和日期的更新会覆盖上一条。当天的天气进入素材包，在下一次正常刷屏时显示于右侧。没有当天的独立天气时，依次使用服务器天气和当日日计划提供的天气。

## 图片管理

在本地 4.2 寸屏上选择「读取屏幕相册」，按标签返回的位置写入、替换、删除或启停轮播。图片在浏览器内裁切和抖动，经 S3 内存中转存入标签 Flash。旧文件仅供导入。无相册能力时可以直接显示单图。详见[屏内相册和轮播](../docs/standalone-clock-and-gallery.zh-CN.md)。
