# 跨境 HTTPS 联调

## 客户端

网关在同一 HTTP/1.1 TLS 连接上发送 ACK、轮询和素材请求。固件验证域名和证书链，连接失败后允许使用部署配置中的备用地址，SNI 与证书名仍采用原域名。响应完整读完后才继续复用连接。开始 BLE 前关闭底层套接字以释放堆，下一次 HTTPS 握手会尝试恢复 RAM 中的会话。

普通 ESP32 的当前 PlatformIO 构建支持 TLS 1.2。Caddy 同时允许 TLS 1.2 和 1.3。应用接口继续使用原 JSON 与二进制图像格式。素材支持 ETag，图像以哈希校验。

## 服务端

可选 Linux tunings 在 `90-eink-network.conf`、`eink-bbr.conf` 和 `eink-fq.service`。使用 `sysctl net.ipv4.tcp_congestion_control net.ipv4.tcp_mtu_probing`、`tc qdisc show dev <iface>` 和 `ss -tin` 验证。网卡 MTU 由云平台网络决定。当前由 TCP MTU 探测处理黑洞。

验证站点的 TLS 1.2 session ticket：

```sh
openssl s_client -tls1_2 -connect eink.example.com:443 -servername eink.example.com -reconnect </dev/null
```

## 串口指标

- `TLS_CONNECTED` 输出连接序号、是否提交了缓存票据和连接耗时。提交票据与服务端接受是两个不同的状态。
- `POLL_HTTP reused=1` 表示本次轮询保持了同一条 TCP/TLS 连接。日志同时记录请求耗时。
- `POLL_OK` 给出当前堆、最大连续块与最低堆。
- `REMOTE_FRAME` 表示 BLE 刷新完成。VPS 状态接口的 `applied_version` 用于核对服务端是否已收到 ACK。
- `CLOCK_FRAME` 表示本地时钟帧完成刷新，`mode` 为全刷或黑白局刷。
