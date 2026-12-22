# 屏幕事务协议 v1.0

状态：2026-12-13真实TI工具链完整构建、M3烧录/128KB读回、BLE协议v1整帧交互通过。
原ihopebleepd发布固件不支持本协议；当前M3已替换为源码构建的实验版。没有无线OTA。
本协议仅覆盖显示，不包含RTC、NFC或访问认证；后续可复用同一应用入口。

## 传输与数据

现有BLE服务 `f000fff0-0451-4000-b000-000000000000`，特征 `f000fff1-0451-4000-b000-000000000000`。
仍是WRITE_WITHOUT_RESPONSE + NOTIFY，但本层每一条请求都等待固件回执。
单个设备同时只允许一个命令在处理。新任务邮箱不会被第二个命令覆盖；超出返回BUSY。
回复最长20字节，适用ATT MTU23。数据块大小取设备上限和MTU推导值的较小者。
协议整数全部little-endian；CRC32为IEEE/zlib多项式（校验向量123456789→CBF43926）。

几何为控制器原生布局：XL3N400×300，每平面15000字节；M3为104×212，每平面2756字节。
每字节MSB先，row-major；帧第0行写到控制器Y=height-1，X递增、Y递减。
与实物横竖方向的变换由主机做，不能混用旧网页300×400/212×104画布坐标。
黑白平面0=黑/1=白，红色掩码1=有红色；它们与全刷时控制器接收的原始位排列一致。
红色像素所在黑白位即使在旧图为0，也不能用黑白局刷翻转。

## 命令

| 指令 | 请求长度 | 内容 |
| --- | --- | --- |
| 30 CAPS | 1 | 查询版本/面板能力 |
| 31 STATUS | 1 | 查询事务、帧版本和红平面CRC |
| 32 BEGIN | 16 | opcode, mode:u8, txid:u16, expectedRevision:u32, newBWcrc:u32, redCRC:u32 |
| 33 DATA | 6+N×2或3 | opcode, txid:u16, offset:u16, N:u8, payload |
| 34 COMMIT | 3 | opcode, txid:u16 |
| 35 ABORT | 3 | opcode, txid:u16 |
| 37 LED（XL3N） | 2 | `37 01` 亮灯3秒，`37 00` 立即熄灭 |

### XL3N 外置 Flash 暂存

`dist/xl3n-p3` 支持 512 KiB 的 `85 60 13` 与 `C8 42 13`。仅占用 0x70000 到 0x7FFFF。每次擦除后检查整个槽位为空再写标记，未识别的芯片仍可使用 RAM 直写。C8 42 13 新板测试记录见 [P3 验收](../dist/xl3n-p3/README.zh-CN.md)。

CAPS 的 flags bit 3 表示标签有可用的外置 Flash 暂存区。BEGIN 的 mode 0 和 1 沿用原来的直写屏幕 RAM 流程。支持暂存时，网关可发 mode 2（全刷）或 mode 3（黑白局刷）。例如旧客户端照常发送 mode 0，对 DATA 和 COMMIT 的处理保持一致。

暂存模式的 DATA 格式与对应的直写模式一致。标签在 BEGIN 擦除暂存槽，DATA 写 NOR 并逐块读回，COMMIT 核对 CRC 后才给屏幕上电，将数据写入屏幕 RAM 并触发刷新。主机应为全刷暂存事务预留 85 秒的 COMMIT 等待时间。暂存减少传图期间的屏幕通电时间，BLE 传输量不变。

两个 32 KiB 槽位轮用。开机只认已经标记为本固件使用的槽位，或逐字节确认为擦空的槽位。取消、超时和重启后的暂存不会自动出图。重启后须重新建立已显示帧基准。

XL3N 的蓝灯命令通过同一 GATT 特征写入，通知回执为 `37 status action`。例如 `37 00 01` 确认开始亮灯，`37 00 00` 确认关灯。重复发送亮灯命令会重新计时。灯光指令不改变屏幕内容或帧版本，也不要求先全刷。

mode=0为显式三色全刷，payload按 `[newBW:N][red:N]` 排列。
mode=1为黑白差分，payload按 `[oldBW:N][newBW:N][redMask:N]` 排列。
N为1..64且不能超过剩余字节、当前MTU和251字节固件接收上限。
MTU23时差分N<=4，全刷N<=7；客户端也会受设备CAPS上限约束。
两种mode都必须传完整原生平面的顺序字节，offset从0单调递增到planeBytes。
这是流式old/new差分，整屏扫描中未变化组合的LUT行全0（选择VSS/DCVCOM）；
这不等于已证明像素净电压/电荷为零，也不是硬件只扫描矩形窗口。
改变小矩形时仍需发送完整三平面，第一版重在正确性；不能把约1.14秒BUSY当成全部传输耗时。

BEGIN必须匹配当前revision；txid不得为0或刚完成的txid。
mode1必须已有本协议成功全刷/差分的已知物理基准；上电/重启后基准无效，必须先全刷。
新红CRC必须与已知红CRC一致。DATA收到红色像素上的old/new变化立即中止，且不激活显示。
COMMIT前再次校验整帧oldCRC、新BWCRC、redCRC；只有全部通过才执行显示扫描。
CRC主要检查传输/旧帧一致性，不作为密码学认证。

收到DATA时只写控制器RAM，不会改变可见画面。中断/CRC失败/主动ABORT在激活前可保留原物理基准。
激活后BUSY超时或硬件失败则图像状态未知，清除known标志，要求显式全刷恢复。
XL3N 三色全刷的 BUSY 等待上限为 60 秒，局刷和 M3 刷新为 30 秒。主机等待 XL3N 全刷回执时预留 75 秒，包含关屏和通知。传帧过程中仍采用 30 秒静默超时。刷新结束或失败后切断屏幕电源。BUSY 等待超时后直接断屏电源。
固件不根据局刷次数或经过时间强制全刷，也不自动选择全刷；周期/次数/画质策略由蓝牙网关决定。
CAPS的maxPartial=0表示没有固件次数上限。STATUS的partialCount仅用于统计，累计到65535后饱和，
不会回绕，也不会阻止继续局刷；只有网关明确提交全刷成功时重置为0。
重启后基准无效、可见刷新失败后基准未知，仍需由网关提交全刷建立可靠基准，这属于一致性校验。

## 回执格式

普通BEGIN/DATA/ABORT成功或错误：8字节
`opcode,status,txid:u16,nextOffset:u16,active:u8,lastError:u8`。
有效COMMIT成功：6字节 `opcode,0,newRevision:u32`。
传输入口忙/未初始化的快速错误可能仅2字节 `opcode,status`。

CAPS成功20字节：
`30,0,major=1,minor=0,panel:u8,flags:u8,width:u16,height:u16,maxBlock:u8,maxPartial:u8,revision:u32,bwCRC:u32`。
flags bit0=接受差分，bit1=实验波形，bit2=物理基准已知。
panel1=M3，panel2=XL3N。M3默认flags不含差分；实验构建明确含bit0/bit1。
maxPartial=0为网关自行管理全刷策略，不表示禁用局刷；是否支持局刷仍看flags bit0。

STATUS成功20字节：
`31,0,active:u8,lastError:u8,revision:u32,redCRC:u32,nextOffset:u16,partialCount:u16,txid:u16,lastCommitTxid:u16`。

状态码：0成功；1长度；2不支持；3状态/基准无效；4旧revision；5顺序/未收齐；
6 CRC；7改红；8硬件/超时；9事务到期；10需全刷/计数上限；11忙；12事务ID。

## 重试、断线与并发

相同BEGIN在事务中重复不会重置游标；不同BEGIN返回BUSY。
仅最后一包完全相同的DATA允许重复确认而不重复写入；同offset不同内容返回ORDER。
COMMIT成功后允许同txid重问成功，不重复刷新。
主机若丢COMMIT回执，可查询STATUS确认lastCommitTxid和revision，而非盲目重刷。
固件任务串行处理；时钟回绕使用无符号差值，离线测试覆盖回绕超时。

## 主机接口

`host/wire.py`负责Frame、CRC、报文生成；`tools/eink_client.py`负责真实BLE传输。
只有得到COMMIT成功回执才保存新基准文件，文件绑定设备地址与revision。
差分前对比CAPS/STATUS的几何、帧版本和两平面CRC。
不支持协议时明确报错，不退回旧指令，也不自动全刷覆盖红色布局。
旧发布版蓝牙工具仍保留，不能与新任务的协议混用。
