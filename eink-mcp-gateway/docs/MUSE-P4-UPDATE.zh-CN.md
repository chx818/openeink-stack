# Muse 接入更新 · P4 屏幕发现与字段写入

## 可以直接交给 Muse 的指令

沿用现有 HTTPS 地址和 Muse 凭据。保留已有 dayplan、日程和定时任务。用户指定屏幕时，先按站点或网关列简表，再查目标屏详情，按字段用途和容量安排内容。只改用户要求的字段。同一个字段的修改会影响所有订阅它的屏幕，要求仅改一屏时先查订阅范围。没有匹配字段就说明缺少绑定，别改整帧或自行换模板。已知字段可直接查字段，无需反复下载截图。请区分已保存、等待同步、网关已确认和用户目视确认。

## 查屏

服务地址为 `https://einkgateway.miku.re`，请求头沿用 `Authorization: Bearer <已有凭据>`。包内没有凭据。若工具尚未更新，可直接调用 REST。mcp_tools.json 仅为工具声明。

```http
GET /v1/displays?site=home&brief=true
GET /v1/displays?gateway_id=gw-office&brief=1
GET /v1/fields/screens?gateway_id=gw-home&brief=1
GET /v1/gateways/gw-home/displays/home-xl3n
GET /v1/gateways/gw-home/displays/home-xl3n/surface
```

| 目的 | 入口与响应 |
|---|---|
| 查 VPS 登记的设备 | `/v1/displays` 返回 `displays`。纯本地设备可能不在其中 |
| 只查有远程订阅的屏 | `/v1/fields/screens` 返回 `screens`，包括仅登记字段订阅的屏。去掉 brief 可查字段 ID 与槽位 |
| 查单屏 | `/v1/gateways/{gateway_id}/displays/{display_id}` 返回 display、subscribed、fields、slots、pending、confirmed_at。未订阅时字段与槽位为空，网关与屏幕不匹配返回 404 |
| 只查订阅 | 单屏路径追加 `/surface`。适用于仅有字段权限的客户端，返回范围受授权限制 |

两个列表及 `/v1/gateway/status` 均可带 site、gateway_id、brief。家庭为 home 和 gw-home，学校为 office 和 gw-office。两个筛选条件同时给出取交集，查无结果返回空数组。brief=true 或 1 时每项只含 site、gateway_id、display_id，省略或传 false、0 恢复详情。筛选只影响查询，不能限制字段写入的传播范围。

## 可直接调用的预置字段

在网关「经典模板 → 远程字段」选择对应模板并应用，等待网关登记订阅。经典五行原版仍保留。首次部署没有自动替换任何屏幕的模板。

| 模板 | 尺寸 | 字段 | 用途 | 定义上限 |
|---|---|---|---|---|
| 五行时钟 · 远程安排 | 212×104、250×122 | eink_clock_plan | 底部第一行安排 | 12 |
| 同上 | 同上 | eink_clock_note | 底部第二行提醒 | 12 |
| 今日清单 · 远程待办 | 两种小屏及 400×300 | eink_task_1、eink_task_2、eink_task_3 | 前三项，各自独立 | 各 10 |
| 同上 | 400×300 | eink_task_4 | 第四项 | 17 |

## 查询一个字段能放多少字

`GET /v1/fields/eink_clock_note/capacity` 只读，不含底稿文字。先看 subscribed。为 false 时还没有屏幕绑定，返回的只是字段定义上限。已绑定时，han_capacity 是全部订阅位置共同能容纳的全宽汉字数，effective_max_chars 是半角字符上限，max_chars 是字段定义上限。slots 列出每个网关、屏幕、行和分段的容量。只改一个共享字段时也要满足所有位置。

混排、标点和特殊字符可用以下请求试排。不更新版本，不写屏，也不需要读图。

```http
POST /v1/fields/eink_clock_note/capacity
Content-Type: application/json

{"value":"今天12点"}
```

看 fits 判断能否放下。各槽位包含 actual_px、remaining_px 和 missing。负余量表示超宽，缺字时即使余量为正也不能直接提交。无订阅时只能校验字段本身，不保证未来模板能放下。正式写入可附上此次返回的 capability 和 version。

## 写入及确认

1. `GET /v1/fields` 列出可写字段，或 `GET /v1/fields/eink_clock_note` 查单项。按 purpose 选字段，核对 slots 中全部目标，参考 effective_max_chars、汉字容量 han_capacity 和各槽位像素限制。模板变化后重新读取。无订阅也能更新底稿。
2. 用当前 version 写底稿。下面假定读到版本 1，实际使用时替换成刚读到的值。也可将返回的 capability 放进同名字段的 capabilities 映射，防止布局约束过期。

```http
PATCH /v1/fields
Content-Type: application/json

{"values":{"eink_clock_note":"出门带伞"},"if_versions":{"eink_clock_note":1}}
```

3. 临时提醒用同一 PATCH，正文如 `{"values":{"eink_clock_note":"快递到了"},"ttl_seconds":1800}`。有效期 1 至 604800 秒，不能同时传 if_versions。到期恢复最新底稿，提前撤销用 `DELETE /v1/fields/eink_clock_note/overlay`。有覆盖层时修改底稿不会立即改变画面。
4. changed 列出有变化的字段，versions 为底稿版本，queued 是需要同步的目标数。同值、没有订阅或底稿被覆盖时可能为 0。查单屏或 surface 核对 pending 与 confirmed_at。pending 为真时，时间可能仍指上一次确认。仅在需要看排版且有读图授权时再查预览。
5. 批量写入原子生效。403 检查授权或字段可写性，409 重读版本与容量后再决定是否重试，422 按 errors 中的 field_id、overflow_px、missing 等调整。互不依赖的紧急提醒可单独提交。不要原样循环重试。
