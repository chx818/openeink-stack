# 生产部署与验收

- 使用 SSH 登录自己的 VPS。客户端使用对应的 HTTPS 公网域名。
- Ubuntu 使用 `python3-flask python3-jsonschema python3-pil gunicorn fonts-noto-cjk caddy`。以 root 执行 `EINK_SITE=eink.example.com sh deploy/install.sh`。使用专用 VPS 时将 TCP 80 和 443 放行，并把域名 A 记录指向公网地址。
- 配置在 `/etc/eink-gateway/config.json`，状态在 `/var/lib/eink-gateway/state.sqlite3`。Caddy 终止 TLS，Gunicorn 只监听 `127.0.0.1:8765`。规则进程每 15 秒检查当天日程，开通天气后每小时更新天气。
- 可选天气配置按站点添加，例如 `"weather": {"office": {"latitude": 0.0, "longitude": 0.0}}`。将示例坐标替换成实际站点坐标，再重启 `eink-rules`。天气未配置时可用日计划里的天气字段。
- Gunicorn 固定一个进程，多个线程共享请求限流和审计日志。部署时保留 SQLite 文件及现有配置。API 审计日志保存在 `/var/log/eink-gateway/audit.log`，按 UTC 日轮换。Muse 幂等键写入审计时使用指纹。
- 专用 Linux VPS 可选用本目录的 BBR、FQ 和 TCP MTU 探测配置。加载 `tcp_bbr` 后应用 sysctl，启用 `eink-fq.service` 前把单元中的 `ens3` 换成实际接口。共享服务器应先核对其他服务依赖的队列策略。

## 凭据与轮换

在私有 SSH 终端运行 `sudo python3 /opt/eink-gateway/deploy/token_admin.py issue muse` 或把最后一个参数换成 `gw-office`。新 token 只输出一次。Muse token 填进 Muse 的安全输入框，gateway token 通过 USB 写入 ESP32。请勿将 token 粘贴进聊天、仓库、URL 或运行日志。新版服务每次鉴权读取原子更新后的凭据文件。

轮换时生成同范围的新 token，同时验证旧、新 token。迁移客户端后运行 `sudo python3 /opt/eink-gateway/deploy/token_admin.py retire muse`（网关同理） 回收旧 token。无需重启。

受限客户端示例为 `sudo python3 /opt/eink-gateway/deploy/token_admin.py issue client:planner --read eink_clock_plan --write eink_clock_note --preview gw-home/m3-preview`。权限参数可重复，按实际需要选择。再次 issue 轮换，迁移后用 retire client:planner 回收旧凭据，revoke client:planner 撤销整个客户端。读图还需网关主动共享该屏。

在需要参与共享模板的网关配置上单独启用 `"share_layouts": true`，变更服务配置后重启服务。字段目录管理由 field_admin 独立控制。发布前检查固定文字，下载后仍需手动应用。

## 验收

`python tests/run_contract.py` 会创建独立 SQLite 状态和临时 token，运行附件的 27 项 HTTP 检查。测试关闭五秒写入合并，以适应该脚本的密集连续写入。生产实例保留限制。另用 `python -m unittest discover -s tests` 验证持久化、跨网关隔离和重复 ACK。

不要对有正在使用的屏幕运行原始有状态验收脚本。公网检查可请求 `/health` 与受保护的只读路由，再通过实体设备验证一轮轮询、成像、BLE 和 ACK。

## P4 首批部署验收

- 正式 HTTPS 实测登记 8 屏，家庭 6、学校 2，家庭网关与学校站点交集为空。brief 每屏只返回 site、gateway_id、display_id。按网关和屏幕 ID 查询家庭 400×300 设备成功。家庭网关本地还有纯本地设备，两份清单口径不同。
- 六个预置字段初次创建后均无订阅。提醒字段同值写入没有排队，过期版本和超长文本分别返回 409、422，底稿保持版本 1。未自动换屏或修改日计划。
- 家庭 S3 网页实测两种小屏的经典首项、三种尺寸的远程模板入口及共享模板空列表。重启后多屏集中刷新期间，共享目录可能超过 45 秒轮询窗口。列表遇到忙状态最多额外重试 10 次。若仍提示超时，待刷新完成再读目录，先核对结果再处理写入。
- 92 项服务端、27 项契约、24 项网关单测和四套网页回归通过。跨网关共享使用模拟双网关验证，真实双机同步及正式设备重名仍待验收。

## 屏内相册与字段容量补测

- 家庭 S3 使用浏览器生成三色点阵，测试大屏 xl3n-test 经 BLE 读取空目录，写入位置 1，标签校验后重新读取为 1/8，删除后重新读取为 0/8。升级前的图片文件数量始终为 0。本次未启动轮播、未应用单图。离线浏览器回归另覆盖四位置相册、只支持单图的屏幕及轮播时禁用改图。
- 正式环境读取 eink_clock_note 容量为 12，尚无订阅。试排 4 个汉字通过、13 个数字拒绝，版本保持 1。不同屏幕容量交集和缺少授权使用隔离测试验证。更新后 93 项服务端、27 项契约、24 项网关单测通过。
