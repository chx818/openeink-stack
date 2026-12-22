# 中文点阵字体

在项目根目录的 fonts.local.json 中添加下面两个条目，保留已有的 regular 或 bold 作为数字、拉丁字母及缺字的后备字体。服务端可通过 EINK_FONTS_CONFIG 指向不同的配置文件，路径相对配置文件解析。

```json
{
  "regular": {"path": "/path/to/your/cjk-font.ttf"},
  "pixel12": {"path": "fonts/pixel/fusion-pixel-12px-monospaced-zh_hans.ttf"},
  "pixel16": {"path": "fonts/pixel/ZhengGeDianHei-16.ttf"}
}
```

重启 VPS 的 API 与规则服务后重新生成画面和 M3 素材。删除两个 pixel 条目即可恢复原字体路径。网关本地时钟数字不受影响。

11 至 14 像素字号用缝合像素 12，15 至 22 用正格点黑 16。更大字号取可容纳的最大整数倍网格，同尺寸优先正格点黑。字格允许最后一行留白。极窄槽位中的 11 像素以下字号用 12 像素字形缩小。

- [缝合像素字体](https://github.com/TakWolf/fusion-pixel-font/releases/tag/2026.11.10) 简体等宽版，保留 OFL.txt 与 LICENSES。
- [正格点黑 16](https://github.com/yzdnn/ZhengGeDianHei-16) 保留 ZhengGe-OFL.txt。

本目录只包含上述点阵字体与相关许可。配置中的其他字体由部署者提供。
400×300 大屏额外加粗汉字。每个点阵字格内向右增加最多一个墨点，保留单像素间隙。数字、英文、标点及 M3 不参与这一步。

启用两款点阵字体后，home_minimal 使用放大布局。日期和短标题优先用 24 像素，日程与速记正文使用 16 像素。所有字号均仅对汉字额外加粗。每组速记的第二行回到左边距，超过两行时用省略号标记。calendar_schedule 和 m3_clock 保留各自原有的排版。
