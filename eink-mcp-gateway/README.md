# E-ink gateway

[中文接口白皮书](docs/API-WHITEPAPER.zh-CN.md) · [OpenAPI](codex-spec/openapi.yaml)

[Muse 接入更新 · 屏幕筛选、单屏详情与预置字段](docs/MUSE-P4-UPDATE.zh-CN.md)

项目采用**洋葱结构**。从内到外依次是标签、网关和 VPS，每一圈都可以作为搭建的终点。外圈依赖内圈，移除外圈后，内圈仍能按已有配置独立运行。Muse 等客户端按需调用 VPS 的远程 API。

| 想做什么 | 需要什么 | 接入方式 |
| --- | --- | --- |
| 只用时钟 | 刷有兼容独立时钟固件的标签 | 首次配置和断电重启后用配套 HTML 工具通过 BLE 校时，之后标签自主走时、刷新 |
| 自动校时、采集传感器、同步多屏 | 再加 ESP32 或 ESP32-S3 网关 | 按固件版本选择烧录时绑定或局域网管理。S3 支持本机管理页、离线字库、缓存和直连天气 |
| 自动天气，无服务器 | ESP32-S3 和兼容的 2.13 寸独立时钟或本地 4.2 寸屏 | 在局域网配置和风天气，网关联网直查，按模板选择天气区域，无需域名或 VPS Token |
| 集中管理和统一远程 REST API | 在网关上接入自托管 VPS | 管理多网关、下发配置、提供预渲染内容。VPS 使用 SQLite 保存计划、版本和回执 |
| 自动写入日程或通知 | 用 Muse 或其他客户端调用 VPS API | Muse 可选，使用集中管理也可以只开网页 |

普通 ESP32 和 S3 都是网关。目前普通 ESP32 构建保留 USB 配网、编译时绑定及 BLE 同步，未编入 S3 的局域网管理网页。网关的本地 HTTP 接口服务本地管理，可供未来本地 Home Assistant 扩展使用。统一远程、跨网关及面向 Muse 的 REST API 在 VPS 上提供。

XL3 / XL3N 可由 VPS 渲染整帧，也可在 S3 上使用本地模板。VPS 断开后，远程整帧保留最后的画面。本地模板仍能使用网关直连获取的天气。网关可以接受 VPS 下发的预渲染帧和天气配置。

## 快速开始

先看[改布局、改文字和改天气分别去哪里](docs/screen-layouts.zh-CN.md#选择管理入口)。

只需要本地天气请从[免 VPS 配网与绑定](gateway/README.md#本地独立运行)开始。接入 VPS 后也可在 `/manage` 设置[和风天气](docs/qweather.zh-CN.md)。支持 API Key 与 JWT，保存后均由网关直连和风。

S3 的[模板编辑器](gateway/README.md#模板编辑器)支持 2.13 寸低分 212×104、高分 250×122 和 4.2 寸 400×300，按分辨率合计 101 个版式（经典 55 个、精简 46 个），两种小屏的经典五行时钟均排在经典模板首位，支持圆角/描边/反色/网点图元、`DIN`/`Round` 展示字体、文字加粗、动态月历/进度条、最多 128 个元素 / 12 KB 画布容量。经典时钟五个区域可分别绑定天气、历法/进度系统字段或编辑文字；4.2 寸支持自由画布与跨天自动更新。S3 统一获取和缓存和风天气（含实况、预报、预警及日出日落时间），无屏时也可配置、定时或手动更新。详见[模板导入与统一 BLE 协议](docs/screen-layouts.zh-CN.md)。

> **局域网访问提示**：若电脑开启了系统代理或 TUN 模式，`http://eink-gateway.local/` 可能被解析到非私网地址而无法打开；请优先使用串口输出的局域网 IP 并直连内网网段。

### 查看屏幕蓝牙信号

S3 首页显示每块屏最近一次蓝牙 RSSI。点「扫描蓝牙信号」可立即扫描。VPS 的 `/manage` 登录后在「墨水屏蓝牙信号」中显示各网关上报的数据，每 30 秒读取一次。VPS 的刷新按钮只读取已上报的值。

S3 在正常连接时采样，空闲时约每 5 分钟被动扫描 4.2 秒。按已绑定的蓝牙地址匹配，扫描不连接标签、不触发刷新。没有新读数时保留本次开机以来最近一次成功采样，超过 10 分钟标记为旧读数。数值越接近 0，信号越强。网页按 −60、−75、−85 dBm 分档，仅供摆放参考。

| 查询入口 | 数据位置 |
| --- | --- |
| S3 管理员使用 `GET /api/state` | `displays[]`，按 `id` 匹配 |
| VPS 使用现有 Muse 凭据调用 `GET /v1/displays` 或 `GET /v1/gateway/status` | `displays[]`，按 `gateway_id` 和 `display_id` 匹配 |
| VPS 调用 `POST /v1/displays/get_state`，提交 `{"display_id":"m3"}` | `display` |
| 只读监控凭据调用 `GET /v1/monitor/status` | `displays[屏幕 ID]`，只含该网关的屏幕 |

以上屏幕对象均提供 `ble_rssi`（dBm）、`ble_rssi_at`（采样时的 Unix 秒）和 `ble_rssi_source`（`scan` 广播或 `connection` 连接）。没有读数时为 `null`。老固件可能只上报强度。VPS 的 `gateway_online` 依据最近 90 秒心跳判断，失联时屏幕对象的三个信号字段返回 `null`。原始心跳仍保留历史值。采样不改变刷屏回执或屏幕的 `last_seen`。

### 可选的 VPS 集中管理

1. VPS 安装依赖，按照 [部署与凭据](deploy/ACCEPTANCE.md) 配置域名、Caddy 和 systemd。
2. 执行 `python -m pip install -r requirements.txt platformio pyserial`。
3. 按照 [ESP32 文档](gateway/README.md) 配置、烧录、通过 USB 写入 Wi-Fi 与网关 token。
4. 用 [示例日计划](examples/day_plan_2026-12-14.json) 验证 HTTPS 轮询、屏幕刷新与 ACK。使用时将样例日期改成站点本地日期。

## 开发验证

```sh
python -m unittest discover -s tests
python tests/run_contract.py
python -m platformio run --project-dir gateway
```

渲染器默认查找系统 CJK 字体，Linux 可安装 `fonts-noto-cjk`。也可以在项目根目录创建 `fonts.local.json`，为 XL3 画面和 M3 文字素材指定现有的字体文件。服务器部署可通过 `EINK_FONTS_CONFIG` 指向它，修改后重启 API 和规则服务。字体路径可相对于配置文件，`index` 是 TTC 字体集合的面编号，默认为 0。只设置一个字重时，两种字重都会用这一文件。该配置由本机维护。

```json
{
  "regular": {"path": "/path/to/regular.ttf"},
  "bold": {"path": "/path/to/bold.ttc", "index": 0}
}
```

契约测试会启动临时服务并自动生成测试凭据。

接口定义位于 [OpenAPI](codex-spec/openapi.yaml) 和 [JSON Schema](codex-spec/schemas)。[接口说明](INTERFACE_CONTRACT.md) 和 [语义规范](codex-spec/SPEC.md) 记录 API、面板格式和刷新规则。发布前查看 [发布说明](PUBLISHING.md)。

跨境部署可参考 [链路设置与联调](deploy/LINK-TESTING.md)。
