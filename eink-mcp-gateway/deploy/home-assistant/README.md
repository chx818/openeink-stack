# Home Assistant 家中墨水屏

家里使用站点 `home`、网关 `gw-home` 和屏幕 `home-xl3n`。学校使用现有站点 `office` 和网关 `gw-office`。Home Assistant 的监控凭据只允许读取指定网关和它登记的屏幕。

把 [eink_home.yaml](eink_home.yaml) 放到 Home Assistant 的 `packages/`，将以下配置合入现有 `homeassistant:` 区段。

```yaml
homeassistant:
  packages: !include_dir_named packages
```

用 VPS 管理脚本签发 `monitor:gw-home` 凭据，再写入 Home Assistant 的 `secrets.yaml`。
已经在 Windows 本机保存凭据时，可运行 `copy_home_monitor_secret.ps1` 将该行复制到剪贴板。

```yaml
eink_home_status_url: "https://eink.example.com/v1/monitor/status"
eink_home_authorization: "Bearer <监控凭据>"
```

检查配置后重启 Home Assistant。页面上会出现家中网关在线状态、最近心跳、大屏应用版本和电量。屏幕没有上报电量时，电量实体显示不可用。访问需通过 VPS 的 HTTPS 域名。
