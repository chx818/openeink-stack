# M3 两区点阵试用

以下两个页面仅用于对比旧字体。发给学生请使用 [通用配置页](../cc2640/firmware/tools/m3-clock.html)。

用支持 Web Bluetooth 的 Chrome 或 Edge 打开相应单文件页面。点阵字模和许可均已内嵌，运行时不下载字体。

| 页面 | 配套固件 | 右上每行 | 日程每行 | 分包数 |
| --- | --- | --- | --- | --- |
| cc2640-pixel.html | CC2640 M3 212 × 104 | 12 px，5 个全角字 | 16 px，12 个全角字 | 79 |
| tlsr8359-pixel.html | 泰凌 M3 250 × 122 原生布局 | 16 px，5 个全角字 | 16 px，14 个全角字 | 108 |

请按板型和地址后六位选择自己的设备。两种固件使用同一名称前缀，页面无法自动区分。发送将覆盖两区并校时，空行会清除对应内容。页面不读取现有字卡，改写前请自行记下原文。仅校时保留已写入的两区。日期、星期及出厂默认字卡由固件绘制。

点阵模式按整数坐标排字，缺字或超宽时停止写入。使用原版模式需要本地微软雅黑粗体。样张来自浏览器模拟传输中的图像数据，两组文字拼版展示，未模拟电子纸显色、反光或残影。

## 复现

在 Windows 上使用安装了 Pillow 和 fonttools 的 Python 执行 `python build.py`，再执行 `python check.py`。检查使用 Chrome 和本机微软雅黑粗体，在模拟蓝牙接口验证分包内容、CRC、缺字、清空、宽度限制及原版兼容性，不连接硬件。对比测试的旧页面已保存在本目录下的两个 original.html 文件中。

- [正格点黑 16](https://github.com/yzdnn/ZhengGeDianHei-16) 的 Fonts/ZhengGeDianHei-16.ttf，附 ZhengGe-OFL.txt。
- [缝合像素字体](https://github.com/TakWolf/fusion-pixel-font/releases/tag/2026.11.10) 的 12 px monospaced TTF 简体版，附 OFL.txt 和 LICENSES。

M3 字模从以上字体提取，使用 SIL OFL 1.1。构建时只收录适合字框且在基本多文种平面内的可显示字符和半角、全角空格。
