# 预编译通用固件（Releases）

这里集中存放最新整理的**通用预编译固件与统一蓝牙配置网页**，不包含个人 Wi-Fi、VPS 域名、家庭 OTA 镜像、真实设备备份或本机用户名路径。

> **刷写前先做全片备份！** 不要擦除出厂校准区和 MAC 地址页，严禁不同型号互刷。

## 文件与校验表（SHA-256）

| 目录 / 文件 | 适用硬件 | 字节数 | SHA-256 | 说明 |
| --- | --- | ---: | --- | --- |
| `cc2640-m3/firmware.bin` | CC2640R2F 汉朔 M3 (`212×104`) | 131,072 | `0cb285725fc9469ddefcfe5833eacf1a348883b73b7c5e6026ffd954912c0e0f` | 128 KiB 填充版；刷写须保留 `0x19000..0x1EFFF` |
| `cc2640-m3/firmware.hex` | CC2640R2F 汉朔 M3 (`212×104`) | 277,889 | `aa95d66b908a304b301af47d77ef89a702708f6df6bc3cd52dd6e937eba50a39` | 推荐优先使用，已排除用户数据扇区 |
| `cc2640-xl3n/firmware.bin` | CC2640R2F 汉朔 XL3N 4.2" (`400×300`) | 131,072 | `565ae85c8cba3325f7c47ae51dccb02cd1b626b9b847b24303d942408af1eb7c` | 稳定版 `xl3n-p3`（支持 `85 60 13` / `C8 42 13` 外置 Flash） |
| `cc2640-xl3n/firmware.hex` | CC2640R2F 汉朔 XL3N 4.2" (`400×300`) | 228,878 | `559af982ea3e398287333cf95e1fdbb2bffca862a8f7bad14ffecef706dc2f32` | 稳定版 `xl3n-p3` HEX |
| `cc2640-xl3n-gallery-v2/firmware.bin` | CC2640R2F 汉朔 XL3N 4.2" (`400×300`) | 131,072 | `d764c8249e5ed1312ec57f8511bb7501160d37f8c73005bab0cfc22408c6920c` | **实验版**：修复同红层相册局刷问题 |
| `cc2640-xl3n-gallery-v2/firmware.hex` | CC2640R2F 汉朔 XL3N 4.2" (`400×300`) | 236,310 | `b85ee7e4992de4ea26adceb6056a76ba171fd26ae31acb1d85127d70bc156d2f` | 同上 HEX |
| `tlsr8359-m3/m3-tlsr8359-clock.bin` | TLSR8359 汉朔 M3 高分屏 (`250×122`, 100B LUT) | 79,000 | `07d38f4e92fd0fc993dca80a08416529d3ff00b9b9d1f34d7cb2e620726d07e6` | 已实机验证；保留 `0x70000..0x74FFF` 和 `0x76000` |
| `om6626-zkc21v/zkc21v-m3c-app.bin` | OM6626B 智控 ZKC21V-N (`250×122`) | 172,940 | `78bf12fce672a7305f5dbaae4e51bdcc3fe8223046c0b0f43cd68221063efa3c` | SWD 调试版，起始地址 `0x004000`，CRC16 `0xDA7F` |
| `om6626-zkc21v/zkc21v-m3c-app.hex` | OM6626B 智控 ZKC21V-N (`250×122`) | 486,487 | `2866a9038fd0de25a7c7df6e4e9d895309b94a72d8c78a558a308de338e52a9b` | 同上 HEX |
| `om6626-zkc42v/zkc42v-test.bin` | OM6626B 智控 ZKC42VM-NA 4.2" (`400×300`) | 186,860 | `0ec4f2e5060325b7a55d51b15842b39b8c6dfe345c053173384b384c66719d48` | 已实机验证（全刷 / C2 局刷 / 出厂晶振校准），CRC16 `0x11AB`，起始 `0x004000` |
| `om6626-zkc42v/zkc42v-test.hex` | OM6626B 智控 ZKC42VM-NA 4.2" (`400×300`) | 525,654 | `92d78166378f716526ae4a3532ed65b005c6f120e5647eadc9b565f7854e2a5c` | 同上 HEX |
| `web-config/m3-clock.html` | 上述全部 2.13" 平台 | 2,006,317 | `6a7abad0f1e676a1aa6cf57cd8a4937b7cc0ef0315ceeadb1d21ffc09b3c8144` | 单文件 Web Bluetooth 配置页（同时扫描 `M3-CLK-` / `ZKC21V-`，含 OM26 RGB 控制） |

## 校验方式（PowerShell）

```powershell
Get-FileHash .\releases\cc2640-m3\firmware.hex -Algorithm SHA256
```

## 说明

- ESP32 / ESP32-S3 网关固件**需要填入自己的 Wi-Fi / 绑定信息**，请按 [`QUICKSTART.zh-CN.md`](../QUICKSTART.zh-CN.md) 用 PlatformIO 从 `eink-mcp-gateway/gateway/` 自行编译烧录。
- 所有原始构建目录（`cc2640/firmware/dist/`、`tlsr8359/dist/`、`om6626/dist/`）仍保留在本地，本目录只精选了最新的通用分发文件。
- 字体授权见 `web-config/FONT-LICENSES.txt`（SIL OFL 1.1）。
