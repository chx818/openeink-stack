# 来源与复用边界

本目录新增状态机/报文/主机工具是此次源码整合工作，尚未为整个项目选择公开许可证。
没有借文档给上游文件重新授权。

- 现有BLE/板级程序：ihopenot/ihopebleepd及muyuchl/cc2640BleEpd。
  工程生成器使用本地参考树，不将整个TI SDK纳入这里。上游许可继续逐项核对。
- 差分70字节LUT：GxEPD2 discussion107，附件19524575/drive.zip，EPaperDrive.h的LUTDefault_part_opm42。
  本地源在target-firmware/partial-reference/drive。它来自同标记单色屏例程，
  XL3N三色屏已做过往返RAM实验；M3未验证。波形再分发授权未单独确证，公开前核查来源，
  本地研究代码包含该表不代表其作者已授予任意开源许可。
- 电压/时序初值来自现有ihopebleepd BW路径，与已测试RAM实验一致，不称为厂商对全部面板的推荐参数。
- 控制器命令按现有成功流程和SSD1619A/SSD1675B命令说明；不写OTP。
- TI-RTOS Clock/Task、PIN、SPI属于TI SDK；完整构建可使用已验证的TI CGT + XDC + SDK，或上游IAR路径。
- 原始BIN与最小地址补丁仍是历史实测产物，不是本目录新固件构建产物。
