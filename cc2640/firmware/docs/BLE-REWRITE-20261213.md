# BLE应用层重写与验证

用户反馈广播经常搜不到，电脑实测旧版连续35秒及复位后60秒均无目标广播，
其他设备可被扫描；手机偶尔能看到、随后同样搜不到。
旧应用/角色变量均为ADVERTISING(2)、AdvEnabled=1，连接句柄FFFF（未连接），
故不能将此次现象只归因于host等待状态。主控未报告CFSR/HFSR异常，RTC可推进。
芯片BATMON读取约2.52V，单次值不代表射频发送或Flash写入瞬时供电稳定性。

## 改写范围

`ports/ti_ble_app.c`替换UART示例应用，TI BLE协议栈/GAP role和现有GATT服务UUID保留。
`ports/ti_main.c`使用原TI启动入口并移除debug UART初始化。不是从零重写射频协议栈。

- 主广播带GENERAL标志、完整128位服务UUID和M3-EPD名称；scan response带出厂地址后三字节后缀。
- 显式关闭general discovery超时，三个广播信道均启用，广播间隔100ms。
- off-time=1000ms允许停止后自动重开；应用在STARTED/WAITING/超时断线后确认enabler。
- 状态回调使用静态邮箱；响应使用4×20字节固定队列，不再为每个显示回复分配多层堆对象。
- 一次任务迭代只尝试发送一次，失败回复最多保留3秒；ATT响应重试上限32次/5秒。
- 断线清理待发回复和ATT缓冲；不把旧连接回执发到下一个连接。
- 删除阻塞debug UART及无上限重发循环；导出`eink_ble_diagnostics`供调试器读取。
- opcode0x36返回20字节：36,0,appVersion=2,role,u32 loops,u32 advertisingEnables,u32 connections,u32 txDrops。
  该诊断不触发屏幕刷新。

显示驱动沿用用户选定v2，全刷策略仍由网关决定，maxPartial=0。
新的诊断命令不改变30..35报文格式。

## 目前状态

真实TI构建成功，第一版BIN SHA256：
`f4f6ea129a215445c2a8f6351f9b390cfb615717c80a207b438f5e5859d14474`。
首次烧录启动RAM helper后调试链中断，没有报告任何扇区成功；随后仍能读ICEPick，
CPU DAP无法正常加入。用户确认电池正极断线并修复，最终烧录和短期验证已完成，见下节。

新测试脚本`tools/test_ble_lifecycle.py`：90秒每10秒窗口扫描，随后5轮连接读取CAPS/STATUS/DIAG，
断开并检查重新可发现。测试不发屏幕命令。实际成功/失败证据将保存到交付目录。

## 供电线修复后

用户发现并修复M3电池正极断线。这能解释写入中断，之前广播问题的供电贡献未单独隔离。
重新连接后通过WUC非擦除电源域复位恢复CPU调试口，重写版32扇区写入、完整128KB读回一致。
SHA256仍为`f4f6ea12...`，不需要更改ESP32供电方式（ESP32 3V3仍断开）。
修复供电加新应用后电脑开始持续收到目标广告，前50秒每10秒窗口均有事件。
最终90秒扫描9个窗口共335条目标广播；5轮CAPS/STATUS/36诊断、断线重发现全部通过，
断线后重发现2.05～3.20秒，回复丢弃计数0。过程中未发任何屏幕命令。
完整结果见`dist/m3-ble-rewrite/lifecycle-after-supply-repair.json`及qualification-summary.json，
不将此次组合修复宣称为已单独证明旧应用停止广播就是根因。
