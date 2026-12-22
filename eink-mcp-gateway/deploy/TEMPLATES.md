# 模板管理

在 VPS 的 HTTPS 域名打开 `/manage`，用既有 Muse 权限连接。S3 管理页也提供入口。可选屏幕、预览兼容模板、绑定、编辑槽位，以及导入自定义元素 JSON。

`GET /v1/templates` 列出八套预设和自定义模板。`POST /v1/templates` 创建自定义模板，`POST /v1/templates/{id}/preview` 返回 `image/png`。`PUT /v1/displays/{id}/template` 绑定版式，`POST /v1/displays/set_content` 合并槽位。预览可传 `display_id`，以继承当前站点的日计划和天气。

`notice` 是临时覆盖。管理页选择「通知覆盖」后填写文字和有效期，也可以用 `set_content` 传 `note_line`、`note_line2` 和 Unix 秒 `expires_at`。旧写入接口在省略过期时间时默认两分钟。期满后服务端重新渲染已绑模板。非通知的旧写入支持旧语义字段，系统会保存模板绑定和槽位而后重算。切换模板走 `template_switch` 全刷，同模板继续由红层哈希和局刷计数决定。

`daily_note` 接受最多三组 `{title, body}`。家里日计划会填入家中极简和速记大字模板；学校日计划中的该字段不用于自动速记填充。屏幕状态包含 `binding` 与已重算的 `desired`。
