# 墨水屏网关接口白皮书

**E-ink Gateway　/　v1 接口　/　P4 实现快照　/　2026-12-22**

开发者、自动化工具和 Muse 可以用同一套字段接口完成一件事：把合适长度的内容送到订阅它的屏幕，并知道更新停在哪一步。

## 01　先决定接入哪一层

| 想做什么 | 最少需要 | 从哪里开始 |
|---|---|---|
| 让标签自己走时 | 兼容时钟固件和 BLE 校时工具 | 首次配置及断电后校时，见第 9 节 |
| 让一台网关管理屏幕 | 标签和兼容网关 | 在本地网页配网、绑定，见第 8 节 |
| 自动更新天气、管理屏内相册 | 支持对应功能的 S3 和标签 | 网关本地取天气，浏览器转换图片 |
| 让脚本或 Muse 写提醒 | 网关、VPS、已绑定的远程字段 | 第 2 节可直接运行 |
| 跨屏安排内容或查进度 | VPS 和相应权限 | 第 3 至 6 节 |
| 开发其他网关或标签 | 对应接口和测试设备 | 第 7 至 10 节及附录 |

### 两条内容路径

**字段路径**　客户端更新字段 → VPS 校验全部订阅位置 → 网关获取差异并在本地排版 → 标签更新 → 网关再次报告内容摘要。固定文字、网关天气和远程字段可以共用一块画布。

**整帧路径**　客户端提交日计划或模板内容 → VPS 重算目标帧 → 网关下载、传输 → 标签刷新 → 网关提交版本回执。已有整帧设备继续沿用这条路径。

> 每一层都可以独立承担已有的本地任务。上层离线时，标签能延续固件支持的本地行为，网关可按本地配置运行。依赖远程内容的区域在断联期间无法获得新值。

### 阅读约定

示例采用虚构站点 `home`、网关 `gw-demo` 和屏幕 `desk`。请换成自己的 ID。下文所有 `/v1` 路径均相对于自建 HTTPS 服务。文末按职责列出源码中的路由，开发进度与可复现实验另列在第 10 节。

## 02　第一次接入：先试排，再决定是否写入

以下脚本使用 Python 标准库。将服务根地址、凭据和已授权字段 ID 放进环境变量 `EINK_BASE`、`EINK_TOKEN` 和 `EINK_FIELD`。根地址不含 `/v1`。默认只读和试排。仅当确认全部订阅位置都应更新时，才设置 `EINK_APPLY=1`。

```python
import json, os
from urllib.request import Request, urlopen
from urllib.parse import quote

base = os.environ["EINK_BASE"].rstrip("/")
assert base.startswith("https://")
field = os.environ["EINK_FIELD"]
path = "/v1/fields/" + quote(field, safe="") + "/capacity"

def api(method, path, obj=None):
    data = None if obj is None else json.dumps(obj).encode()
    headers = {"Authorization": "Bearer " + os.environ["EINK_TOKEN"],
               "Content-Type": "application/json"}
    req = Request(base + path, data, headers, method=method)
    with urlopen(req, timeout=30) as res:
        return json.load(res)

cap = api("GET", path)
print("共同汉字上限", cap["han_capacity"])
for s in cap["slots"]:
    print(s["gateway_id"], s["display_id"], s["han_capacity"])
text = "下午三点开会"
test = api("POST", path, {"value": text})
print("能否放下", test["fits"], test["errors"])
if (os.getenv("EINK_APPLY") == "1" and cap["writable"]
        and cap["subscribed"] and test["fits"]):
    print(api("PATCH", "/v1/fields", {
        "values": {field: text},
        "if_versions": {field: cap["version"]},
        "capabilities": {field: cap["capability"]}}))
```

### 运行后看什么

若没有列出目标屏，先在网关模板编辑器选「远程字段」，绑定该 ID 并应用。待同步后重新查询。示例主动跳过无订阅写入，服务端本身允许预先设置底稿。请求失败时脚本会停下，按第 10 节处理。

## 03　设备发现与授权

### 最少查询次数

1. 已知字段 ID 时直接查容量。只需写字段的程序无需先列出全屋设备。
2. 只知道站点时先取简表，随后按网关和屏幕 ID 查详情。
3. 只关心可编排的区域时，查订阅列表或单屏 `surface`。写入前按字段核对全部订阅位置。

```http
GET /v1/displays?site=home&brief=true
GET /v1/gateway/status?gateway_id=gw-demo
GET /v1/fields/screens?site=home&gateway_id=gw-demo&brief=1
GET /v1/gateways/gw-demo/displays/desk
GET /v1/gateways/gw-demo/displays/desk/surface
```

```json
{"ok":true,"displays":[
  {"site":"home","gateway_id":"gw-demo","display_id":"desk"}
]}
```

前三个列表支持 `site`、`gateway_id`、`brief`。两项筛选同时出现取交集。无匹配返回空数组。简表接受 `true` 或 `1`，完整模式接受 `false` 或 `0`。不要重复传参或传空字符串。订阅列表的数组名是 `screens`，其余两个用 `displays`。简版状态不含网关遥测。

### 谁能看见什么

| 凭据 | 授权范围 |
|---|---|
| muse | 全局设备、字段、模板、日计划和天气管理等。已有自动化可以继续使用 |
| client | 逐字段读、写和单独的屏幕读图授权。写权限含读权限。列表只显示允许的内容 |
| gateway | 所属网关的登记、同步、下载和回执。字段管理、共享布局另有开关 |
| monitor | 所属网关的只读监测及适用的时钟查询 |

HTTPS 请求使用 `Authorization: Bearer <token>`。局域网管理登录与此分开。`/manage` 是网页入口，业务请求仍需凭据。密钥签发、轮换和撤销见 `deploy/ACCEPTANCE.md`。

> VPS 登记屏、纯本地屏和仅上报订阅的屏集合可以不同。当前正式登记仍需全局唯一屏幕 ID。客户端宜保存网关和屏幕两个 ID，改名后重新发现。不要从某个列表缺项推断设备已经离线。

## 04　字段容量：一块屏能显示多少字

### 从布局到接口

模板中的文字可以取自固定文案、本机数据、天气或远程字段。相同字段 ID 的所有订阅位置共享内容。`group_id` 用于整理字段。若两块屏需要独立文案，请分配两个 ID。同一行可以放多个字段，各自预留宽度和间距。

```http
GET /v1/fields/meeting/capacity
POST /v1/fields/meeting/capacity
Content-Type: application/json

{"value":"今天12点"}
```

GET 返回共同上限和各个位置。POST 试排候选文字，沿用正式写入的字宽与缺字检查。试排不更新版本、队列或屏幕。正常返回 HTTP 200 时仍须检查 `fits`。

| 属性 | 解释 |
|---|---|
| `max_chars` | 字段定义上限。槽位也有自己的字符限制 |
| `han_capacity` | 按全宽汉字计算的容量，顶层取所有订阅位置的最小值 |
| `effective_max_chars` | 半角宽度下的上限。混排应提交文字试排 |
| `subscribed` | 为 false 时仅校验字段定义，无法预测未来模板字宽 |
| `slots[]` | 网关、屏幕、行、分段、字号、像素预算及该位置容量 |
| `actual_px / remaining_px` | 试排实际宽度和剩余像素。负数代表超宽 |
| `missing / errors` | 缺字与校验错误。即使余量充足，也要处理缺字 |

### 同一字段绑定两块屏的算例

假设字号为 16 px，字段上限 24，两处槽位字符上限均为 20，单个汉字 16 px、数字 8 px。

| 订阅位置 | 可用宽度 | 汉字上限 | “今天12点” | “今天下午好” |
|---|---|---|---|---|
| 小屏 | 64 px | 4 | 64 px，刚好 | 80 px，超 16 px |
| 大屏 | 192 px | 12 | 64 px，余 128 px | 80 px，余 112 px |

共同汉字上限为 **4**。如果大屏要显示详情，可在同一行另加 `meeting_detail`，小屏只绑定 `meeting`。这样一份短标题仍能同步使用。

## 05　安全地更新字段

### 读取底稿与用途

`GET /v1/fields` 返回可写字段。`GET /v1/fields/{id}` 可查获授权的单项，响应在 `field` 中。`value` 是底稿，若存在有效 `overlay`，当前生效的是覆盖层。字段 ID 按 `[a-z0-9][a-z0-9_-]{0,63}` 校验。避免用 `screens`、`manage` 作为 ID，它们与目录路由同名。

### 两个不同的并发检查

`version` 跟踪底稿版本。`capability` 标识用途和排版约束等条件。按读取时的值分别提交，防止读写之间内容或布局变化。下面的版本与摘要都是示意值。

```http
PATCH /v1/fields
Content-Type: application/json

{
  "values": {"meeting":"今天12点","desk_note":"请带资料"},
  "if_versions": {"meeting":7,"desk_note":3},
  "capabilities": {"meeting":"0123456789abcdef"}
}
```

一次可提交 1 至 128 个字段，整批原子校验。任意一个字段失败，整批都不写。确实独立的紧急提醒可以单独提交。文本使用 NFC 规范化，单行，字段定义上限 1 至 80 个字符，写入还受 256 字节和各槽位像素限制。

### 临时覆盖与撤销

```http
PATCH /v1/fields
Content-Type: application/json

{"values":{"desk_note":"快递到了"},"ttl_seconds":1800}
```

有效期 1 至 604800 秒。临时覆盖与 `if_versions` 互斥，可带 `capabilities`。期间仍可修改底稿，到期后恢复最新底稿。提前撤销用 `DELETE /v1/fields/desk_note/overlay`。重复提交临时提醒可能延长有效期。

> 新建时用 PUT 提交用途、上限和可选初值。已有字段的 PUT 不接受 value，更新定义时应携带需要保留的定义项。删除前先解除所有订阅。绑定后仍要通过字段接口更新内容，不在本地编辑器改写远程值。

## 06　如何确认内容送到了哪里

### 字段同步的四个观察点

| 观察点 | 可以确认 | 仍需核对 |
|---|---|---|
| `changed`、`versions` | 哪些值有变化，底稿版本是多少 | 目标屏是否已订阅 |
| `queued` | 有多少个不同目标需要同步 | 该数字不代表成功刷新次数 |
| `pending`、`confirmed_at` | 当前订阅是否仍待同步，上次确认的时间 | 断联、临时覆盖到期或换绑会影响状态 |
| 快照或实物 | 已确认的像素，或肉眼看到的屏幕效果 | 快照不能检测残影、坏点、屏幕方向或光照 |

`queued=0` 常见于同值写入、没有订阅，或只改了覆盖层下面的底稿。同一绑定有新值待处理时，`confirmed_at` 可保留上一次确认时间。请同时看 `pending`。换绑后若内容还没匹配，确认时间会清空。

### 需要看图时

设 `D` 为 `/v1/gateways/gw-demo/displays/desk`。PNG 成功响应应按二进制读取，出错时先检查状态码和响应类型。

| 请求 | 语义 |
|---|---|
| `GET D/preview.png` | 获取可用预览。检查来源和时间。受限客户端需单独授权 |
| `GET D/vps-frame.png` | 显式查看服务器目标帧。仅 Muse，可与当前本地画面不同 |
| `POST D/preview` | 以可选 template_id、values 试渲染 VPS 模板，不提交 |
| `POST /v1/templates/{id}/preview` | 对指定服务器模板试排，返回 PNG |

`X-Preview-Source` 区分 `gateway_snapshot`、`gateway_simulation`、`vps_frame` 和 `dry_run`。模拟图的 `X-In-Sync` 为 `unknown`。按来源查看 `X-Confirmed-At`、`X-Sampled-At` 或目标与已应用版本。当前本地快照缺失可能返回 409，不要用旧服务器图冒充现状。

> 日常自动化先看字段容量和同步状态。只有核对版式、排查上屏异常或用户明确要求看图时，再取 PNG。对纯本地屏和仅有订阅记录的屏，不保证存在可查询的远程图。

## 07　网关如何与服务器同步

### 本地模板订阅

用归属网关的凭据调用 `POST /v1/gateway/fields`。每次描述这块屏当前的全部远程槽位。下面用空字符串的摘要演示一次订阅，`meeting` 需已创建。

```json
{
  "display_id":"desk","width":212,"field_only":true,
  "slots":[{"field":"meeting","line":1,"part":1,
    "size":16,"limit":96,"max_chars":12,"hash":"e3b0c44298fc1c14"}]
}
```

- `hash` 取当前文字 UTF-8 的 SHA-256 小写十六进制前 16 位。服务器将目标文字规范化后比较。`values` 只返回不一致的字段。实际更新后再次报告摘要，匹配才确认。
- `field_only` 支持只登记字段订阅。`slots:[]` 会撤销该屏订阅。临时离线不应发送空列表。
- 每屏至多 64 个槽位。`line` 取 1 至 128，`part` 取 1 至 16，同一对位置不可重复。同一行字号相同，预留宽度和不能超出画布。字号支持 12、16、24、32、36、48、64 px。

### VPS 整帧同步

1. 网关用 `POST /v1/gateway/poll` 报告 `gateway_id` 和 `known_versions`。按返回的更新项下载指定版本，使用 `Range` 续传时核对版本和图像摘要。
2. 服务端决定目标内容。切换绑定强制全刷，原因为 `template_switch`。同模板、同像素可去重。只有黑白变化且基准与局刷次数允许时才走 `partial_bw`。红层改变走 `full`。
3. 标签确认后按实际模式提交 `POST /v1/gateway/ack`。核对 `applied_version`、`applied_hash` 和 `refresh_mode_used`。整帧版本与远程字段版本分别计数。

### 共享模板

网关启用 `share_layouts` 后可按尺寸列出、发布和取回指定版本。`list` 使用 `before` 翻页，每页至多 20 项。下载先核对 SHA-256，再打开草稿。发布不自动切屏，版本冲突保留本地编辑。固定文字可能含私人信息，发布前应检查。

## 08　S3 局域网接口与图片管理

### 本地请求生命周期

S3 网页使用 HTTP Digest，用户名 `admin`。在可信局域网读取 `GET /api/state`，写请求带上本次状态里的 `csrf` 作为 `X-Eink-CSRF`。本地 HTTP 不提供传输加密。不要把网关登录信息、天气凭据或 CSRF 放进示例和日志。

```http
POST /api/action
Content-Type: application/json
X-Eink-CSRF: <从当前状态读取>

{"action":"scan"}
```

收到 HTTP 202 后保存 `operation_id`，轮询 `/api/state`，同时核对编号、`busy` 和 `operation`。任务编号切换后，先重读目标状态。字段目录与共享模板还要通过 `/api/field-result?id=...` 查询对应请求，202 表示结果未就绪。

### 屏幕相册操作顺序

1. 选择本地管理的 400 × 300 屏。用 `gallery` 动作的 `info` 查询能力。认准 `gallery_checked`、`gallery_capacity`、`gallery_mask` 和 `gallery_minutes`。仅支持单图时不显示相册写入。
2. 浏览器裁切和抖动，生成黑白、红色双平面。将 30,000 字节点阵以 multipart 文件字段 `frame` 发到 `POST /api/pictures/upload`。此步只暂存于 S3 的 PSRAM。
3. 随后调用 `POST /api/action`，包含 `action=gallery`、屏幕 `id`、`address`、`line_version`、`line_crc` 和 `config`。写入配置示例为 `{"op":"push","slot":0,"mask":0}`。使用刚读取的占用掩码和当前点阵 CRC32。界面位置 1 对应协议编号 0。
4. 等待标签校验后重新读取占用状态。存入相册不会立刻替换画面。`picture` 动作用于单图直显，会替换当前模板，网关仍保留该画面的刷新基准。

### 播放与删除

至少两张有效图片才可 `play`，间隔 `minutes` 为 1 至 1440。先 `stop` 再替换或 `delete`。停止时保留末帧，重新应用模板可恢复模板更新。现行协议用一个字节表示占用，最多 8 个位置，不能读回缩略图。旧图片文件仅供导入。

## 09　标签 BLE 与硬件边界

### 先查能力，再选命令

以下为仓库网关使用的显示协议摘要，指令码为十六进制。具体型号可只实现一部分。发现设备后按服务、几何和回执确认能力，不能只看广播名称或 Flash 容量。

```text
Service         f000fff0-0451-4000-b000-000000000000
Characteristic  f000fff1-0451-4000-b000-000000000000
```

使用写入和通知回执。多字节整数为小端序。协商 MTU 后按设备与链路共同上限分包。先订阅通知，再逐条等待回执。链路写入成功只代表交给了传输层。

| 指令 | 用途 | 接入注意事项 |
|---|---|---|
| `30 / 31` | CAPS、STATUS | 核对协议、尺寸、基准和事务状态 |
| `32 / 33` | BEGIN、DATA | 携带事务号，按偏移传输并核对响应 |
| `34 / 35` | COMMIT、ABORT | 提交可能等待面板 BUSY。断线后先核对状态 |
| `37` | 兼容标签的独立灯光 | XL3N 的 01 亮灯三秒，00 提前关闭 |
| `40` | 小屏自主时钟状态 | 核对尺寸、校时状态、代次与显示分钟 |
| `48` | 兼容智控大屏刷新策略 | 核对专用签名 Z42P，不能仅凭一个标志位写入 |
| `60 / 61 / 62` | 相册目录、开始写图、数据 | 读取有效目录回执，分块核对下一偏移 |
| `63 / 64 / 65` | 提交、取消、播放控制 | 提交后检查槽位，播放控制含停止、启动、删除 |

### 不同接口上的点阵不能直接互换

VPS 整帧按行打包，黑白在前，红层在后，每字节高位在先。一个平面大小为 `ceil(width/8) × height`。400 × 300 的双平面共 30,000 字节。控制器可能要求翻转行或转换红色掩码，由网关对应驱动完成。小屏时钟卡片也不能当作大屏整帧传入。

普通 ESP32 可承担基础网关任务，S3 增强管理页和本地天气取决于构建选项。兼容的小屏时钟初装及失去时基后需要校时，可用 BLE 网页工具。相册、整帧暂存、局刷策略和自主时钟分别探测。

## 10　异常处理与验收

| HTTP | 先检查什么 | 客户端下一步 |
|---|---|---|
| 200 | `fits`、`queued`、版本或图像头 | 依据操作语义判断结果 |
| 202 | 本地管理任务已受理 | 查询同一个任务，避免重复下发 |
| 400 | JSON 类型、参数名、空值、范围 | 修正请求。VPS JSON 正文应为对象 |
| 401 / 403 | 凭据失效、权限或网关归属 | 核对授权范围，不循环重试 |
| 404 | 路径、字段或设备 ID | 重新发现，检查是否改名 |
| 409 | 版本、容量变化、快照不可用、设备忙 | 根据 error 重读对应状态 |
| 413 / 416 | 请求体过大、下载范围错误 | VPS 请求体上限 65,536 字节，校验下载起点 |
| 422 | 字段或像素约束 | 按 errors 缩短文案、换字或调整模板 |
| 429 / 503 | 限流或暂不可用 | 遵循可用的重试提示，退避后再查 |

### 超时后的恢复

读请求可以有限重试。写请求先核对结果，底稿按版本重读，覆盖层核对到期时间，单图和相册重查设备状态。只在接口明确接受时使用 `idempotency_key`。S3 正在集中刷新时，网页目录轮询可能先超时。

### 已有验证与未覆盖范围

- 隔离测试覆盖两块屏不同容量、原子写入、过期恢复、读写权限、模拟跨网关共享与冲突。可执行 `python -m unittest discover -s tests` 和 `python tests/run_contract.py`。
- 家庭 S3 与测试大屏验证过空目录、写入一张、读回占用、删除、重读为空。原图库未新增文件。该次没有启动轮播。
- 真实双网关离线冲突、正式登记设备跨网关重名、超过八张的目录以及所有大容量标签上的相册支持仍属于后续验收。HA 和 MCP 集成以实际安装的适配器为准。

### 配套材料

`codex-spec/openapi.yaml` 描述主要 REST 数据结构，`codex-spec/schemas/` 提供部分请求校验规则，`vps/mcp_tools.json` 为工具声明。完整路由索引见附录。此白皮书依据当前工作区编写，未承诺所有固件分支均支持全部功能。

## 附录 A　VPS 路由 · 设备与字段

表中 M 表示 Muse，C 表示按字段或读图授权的客户端，G 表示网关，R 表示监测凭据。花括号内应替换为实际 ID。为便于和源码逐条比对，保留各个处理函数中的参数名称。

| 方法与路径 | 权限 | 用途 |
|---|---|---|
| `GET /health` | 公开 | 进程存活检查 |
| `GET /manage` | 公开页面 | 加载管理网页 |
| `GET /v1/monitor/status` | R | 单网关监测 |
| `GET /v1/displays` | M | 已登记设备列表 |
| `GET /v1/gateway/status` | M | 设备与网关概况 |
| `GET /v1/gateways/{gateway}/displays/{display_id}` | M | 单屏详情 |
| `POST /v1/displays/get_state` | M | 目标内容与状态 |
| `POST /v1/gateway/wake` | M | 请求临时唤醒 |
| `GET /v1/fields` | M C | 可写字段 |
| `GET /v1/fields/manage` | M | 字段、分组与目标 |
| `GET /v1/fields/screens` | M C | 按屏列出可见订阅 |
| `GET /v1/gateways/{gateway}/displays/{display}/surface` | M C | 单屏订阅 |
| `GET /v1/fields/{ident}` | M C | 字段详情 |
| `GET /v1/fields/{ident}/capacity` | M C | 共同与各槽容量 |
| `POST /v1/fields/{ident}/capacity` | M C | 试排，免写入 |
| `PUT /v1/fields/{ident}` | M | 创建或更新定义 |
| `DELETE /v1/fields/{ident}` | M | 删除未订阅字段 |
| `PATCH /v1/fields` | M C | 修改底稿或临时值 |
| `DELETE /v1/fields/{ident}/overlay` | M C | 提前清除覆盖层 |

唤醒请求传 `gateway_id`，可选 `duration_s` 为 60 至 3600 秒，默认 600 秒。指令由网关联网后获取。它无法让完全断电或失去网络的设备立即上线。

## 附录 B　VPS 路由 · 画面、时钟与天气

| 方法与路径 | 权限 | 用途 |
|---|---|---|
| `GET /v1/templates` | M | VPS 模板清单 |
| `POST /v1/templates` | M | 创建模板 |
| `POST /v1/templates/{ident}/preview` | M | 按模板试渲染 |
| `GET /v1/gateways/{gateway}/displays/{display_id}/preview.png` | M C | 可用预览 |
| `GET /v1/gateways/{gateway}/displays/{display_id}/vps-frame.png` | M | 服务器目标帧 |
| `POST /v1/gateways/{gateway}/displays/{display_id}/preview` | M | 按屏试渲染 |
| `PUT /v1/displays/{display_id}/template` | M | 绑定 template_id |
| `POST /v1/displays/set_content` | M | 设置模板内容 |
| `POST /v1/displays/set_desired_content` | M | 旧版内容兼容 |
| `POST /v1/dayplan` | M | 提交日计划 |
| `POST /v1/dayplan/patch` | M | 局部更新日计划 |
| `POST /v1/weather` | M | 旧版站点天气输入 |
| `POST /v1/clock/config` | M | 下发时钟策略 |
| `GET /v1/clock/{display_id}` | M R | 查时钟遥测和配置 |
| `GET /v1/admin/qweather` | M | 查看脱敏配置和状态 |
| `PUT /v1/admin/qweather/{gateway}` | M | 设置网关天气 |
| `PUT /v1/admin/qweather/{gateway}/schedule` | M | 设置请求频率 |
| `POST /v1/admin/qweather/{gateway}/refresh` | M | 请求手动更新 |

### 天气与时钟分工

S3 按接口统一获取天气，同一网关的不同屏幕可以使用同一份缓存。接口请求频率、屏幕内容更新周期、时钟自主走时和网关校时频率分别配置。改变模板不应让每台屏重复请求天气。

服务器可以下发天气配置，实际取数由支持该功能的网关完成。本地配置无需 VPS。具体参数见 `docs/qweather.zh-CN.md` 与 `docs/clock-gateway.md`。

## 附录 C　VPS 路由 · 网关专用

下列请求使用所属网关凭据。第三方内容程序应使用字段或内容接口，不代替设备上报结果。

| 方法与路径 | 用途 |
|---|---|
| `POST /v1/gateway/displays` | 动态登记设备 |
| `POST /v1/gateway/displays/rename` | 更改动态设备 ID |
| `POST /v1/gateway/heartbeat` | 健康、网络及设备遥测 |
| `POST /v1/gateway/poll` | 按已知版本获取待处理帧 |
| `GET /v1/images/{display_id}/{version}` | 下载指定版本双平面图 |
| `GET /v1/gateway/assetpack` | 下载网关使用的素材 |
| `POST /v1/gateway/ack` | 提交实际应用结果 |
| `POST /v1/gateway/clock` | 同步时钟配置和遥测 |
| `POST /v1/gateway/displays/{display_id}/snapshot` | 上传二进制快照 |
| `POST /v1/gateway/fields` | 提交完整绑定与内容摘要 |
| `POST /v1/gateway/field-admin` | 管理远程目录，要求 field_admin |
| `POST /v1/gateway/shared-layouts` | 交换模板版本，要求 share_layouts |
| `POST /v1/gateway/qweather` | 上报状态并获取天气配置 |

### 各种“版本”不要混用

| 名称 | 作用范围 |
|---|---|
| `version`（字段） | 一个字段生命周期内的底稿版本 |
| `capability` | 当前字段约束摘要，用于检测布局等变化 |
| `revision`（共享模板） | 某个共享布局的发布版本 |
| `desired_version / applied_version` | 某台设备的目标帧与已应用帧 |
| `layout_version` | 本地页面提交时用于核对当前设备布局 |
| `operation_id` | S3 当前管理操作，用于匹配异步结果 |

网关字段目录的 `list` 按 `offset` 分页，每次最多四项，继续使用响应的 `next`。网关上报心跳中的 `displays` 目前最多 16 个条目。此限制不能直接用来推算 BLE 的实际并发能力。

## 附录 D　S3 管理页路由

本表针对 `EINK_S3_WEB` 管理服务。路径相对于当前网关。页面和资源需本地管理登录。私有管理接口可能随网关固件升级改变，外部跨网关客户端优先使用 VPS 的版本化接口。

| 方法与路径 | 用途或参数 |
|---|---|
| `GET /` | 管理页面 |
| `GET /api/state` | 状态、任务编号、本地 CSRF |
| `POST /api/action` | 提交异步任务 |
| `GET /api/layout` | 按 id 读取本地布局 |
| `GET /api/clock/lines` | 兼容旧时钟布局读取 |
| `GET /api/canvas-draft` | 按 id 和 staged 查询画布副本 |
| `GET /api/templates` | 按 width、可选 name 查模板 |
| `POST /api/templates` | 按尺寸写入或管理模板 |
| `GET /api/local-fields` | 查询本机字段 |
| `POST /api/local-fields` | 编辑本机字段 |
| `GET /api/field-result` | 按 id 获取目录任务结果 |
| `POST /api/glyphs` | 获取画布所需字形 |
| `GET /api/pictures` | 导入升级前旧文件，可带 slot |
| `POST /api/pictures/upload` | 上传单幅临时点阵 |
| `POST /api/ota` | 更新网关固件，非标签升级 |
| `GET /clock-font-63ba4739.bin` | 12 px 字库资源 |
| `GET /clock-font-cc56bf7f.bin` | 16 px 字库资源 |
| `GET /clock-font-license12` | 12 px 字库许可 |
| `GET /clock-font-license` | 16 px 字库许可 |

### 源码定位

服务端路由见 `vps/production.py`、`vps/field_service.py`、`vps/weather_admin.py`、`vps/shared_layouts.py`。S3 入口见 `gateway/src/management.cpp`，任务执行与蓝牙分别见 `gateway/src/main.cpp` 和 `gateway/src/panel.cpp`。仓库内的 `INTERFACE_CONTRACT.md` 保留历史兼容约定。

