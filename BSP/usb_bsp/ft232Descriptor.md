# FTDI JTAG 与 CDC USB 接口

`ft232Descriptor.c` 提供 FT2232 双接口和 CDC ACM 功能所需的常量描述符，`ft232Descriptor.h`
提供长度、端点和 FTDI vendor request 常量。USB 驱动拥有 EP0 状态机和端点寄存器，
描述符模块不访问 USB 外设，也不访问 `JTAGManager`。

## 设备形态

- 保留 BL702 使用的 `VID:PID = 0403:6010` 和 `bcdDevice = 0500`，主机按
  FT2232D 兼容设备处理。
- 本分支以本地 BL702 `1b27d3f` 为对照：USB 厂商自定义为 `CH32VX`，产品保留 `JTAG Debugger`，
  只读 EEPROM 保留参考固件的 `Open-EC` / `USB Debugger`，64 word 及校验和均一致。
  电源声明为总线供电、90 mA、可远程唤醒；主机实际使能唤醒的状态在 USB reset 后清零。
  描述符对照不代表 Windows 已实机验证，历史板测范围见[更新说明](../../legacyDocs/UPDATE_2026-09-21.md)。
- interface 0 是通道 A/JTAG，Bulk IN/OUT 为 `0x81/0x02`。
- interface 1 是通道 B/AUX，Bulk IN/OUT 为 `0x83/0x04`，保留独立原始数据面；
  当前 UART 转发使用 CDC，不接到 FTDI 通道 B。
- UART 转发或 ACM 调试启用时，追加 interface 2/3，由 IAD 组成 CDC ACM 控制/数据功能，
  通知 IN、Bulk OUT/IN 分别为 `0x85/0x06/0x87`。两项均关闭时不枚举 CDC。
- CDC 正常用于板型选定的 USART DMA 转发；`JTAG_ACM_TRACE=ON` 时由 JTAG 日志独占，
  CMake 同时关闭 UART 转发。
- 四个 FTDI Bulk 端点的 `wMaxPacketSize` 为 64，CDC 三个端点采用 16 字节。
  FTDI 的 `bInterval=1` 对齐 BL702，CDC 描述符与端点布局保持原样。
  无 CDC 时配置描述符长 55 B，有 CDC 时长 121 B；端点缓冲区位于 512 B USB PMA 内。
- `bcdUSB = 0x0210` 只用于 BOS/MS OS 2.0 发现，CH32 仍按 Full Speed 工作。
- 当前配置使用 `screenshow20pinout.h`：保留 PB6/PB7 的 115200 8N1 CDC UART 和屏幕。
  因此仍需 4 接口及 `EF/02/01` 设备类别；这两项是相对 BL702 的必要差异。

## EP0 的描述符回复

处理标准 `GET_DESCRIPTOR` 时，用 `wValue` 高字节选择类型、低字节选择索引。
实际发送长度始终是 `min(wLength, 描述符长度)`。
非零号固定字符串按索引返回，语言 ID 为 0 或 0409 时均可读取；未知索引仍 STALL。

| 请求 | 返回数组 |
| --- | --- |
| Device，type `01` index `00` | `FtdiUsbDeviceDescriptor` |
| Configuration，type `02` index `00` | `FtdiUsbConfigurationDescriptor` |
| String，type `03` index `00` | `FtdiUsbLanguageDescriptor` |
| String，type `03` index `01` | `FtdiUsbManufacturerDescriptor` |
| String，type `03` index `02` | `FtdiUsbProductDescriptor` |
| String，type `03` index `03` | `FtdiUsbSerialDescriptor` |
| BOS，type `0F` index `00` | `FtdiUsbBosDescriptor` |

没有发布 Device Qualifier；Full Speed-only 实现收到该请求时应 STALL。未知类型或索引也应 STALL。
`SET_ADDRESS` 必须在状态阶段完成后应用地址；`SET_CONFIGURATION(1)` 成功后启用两对
FTDI Bulk 端点；编译启用 CDC 时，同时初始化其 NAK 端点。

Windows 读取 BOS 后会发设备到主机的 vendor request：

```text
bmRequestType = C0
bRequest      = 20
wValue        = 0000
wIndex        = 0007
```

返回与 BL702 逐字节相同的 46 B `FtdiUsbMsOs20Descriptor`，长度同样截断到 `wLength`。
BOS 为 33 B，仅把 interface 0 绑定为 WinUSB，不再附加 `DeviceInterfaceGUIDs` 属性。
与 BL702 一样也接受 interface recipient 的 vendor 请求（C1/41）；CDC 的 A1/21 路由独立。

## 枚举完成后的 FTDI 控制请求

打开 MPSSE 通道时，上位机通常还会发送 FTDI vendor request。请求码已经在头文件中定义。
通道 A/B 分别使用 FTDI 的 `wIndex = 1/2`，两者都有独立 latency、bitmode 和端点状态。

当前 `Ft232Usbd` 已应答 reset/purge、set/get latency、set bitmode、set baudrate、set data、
set flow control、event/error char、modem status 和 read pins。`SET_BITMODE` 的 `wValue`
高字节只接受复位模式 `00` 和 MPSSE `02`；无数据 SET 正常完成状态阶段。GET latency
返回 1 字节，poll modem status 返回 `31 60`，因此 Linux `ftdi_sio` 探测时不再因 latency
请求收到 STALL。还实现 BL702 的有界 EEPROM word 读取。通道 A 的 reset/purge 通过事件
计数交给 JTAG 主循环映射，SETUP 包不会进入 Manager RX。

WCH EP0 会对 `wValue/wIndex` 整字执行 `ByteSwap`，因此所有非零字段均按
`USBwValue0/1`、`USBwIndex0/1` 的逻辑字节校验；不能把内部整字直接与线上的 `0001`
比较。FT2232C/D 通道 A/B 的 latency 请求使用逻辑 `wIndex=0001/0002`。

latency 值会保存并可读回，但当前回复一产生就提交 IN，不依赖 SOF 定时。MPSSE 数据流里的
`86 lo hi` 由 Manager 完整消费并丢弃，外部设置的 TCK 分频不会改变当前 GPIO 固定档位。
`SIO_SET_BAUDRATE` 不校验编码后的 `wIndex`：libftdi 会在其中混入除数高位和芯片代际信息，
而当前两个数据面都不使用该除数。参数直接丢弃，并由 EP0 返回零长度 Status-IN ACK。

CDC 的 `GET_LINE_CODING` 固定返回 `115200 8N1`。`SET_LINE_CODING` 会完整接收七字节
data stage 并正常 ACK，但内容只进入 EP0 临时槽，不修改编译期 UART 配置；DTR/RTS 和
SEND_BREAK 当前同样只完成控制传输。
UART 转发不以 DTR 为开关，避免未置位 DTR 的串口工具在屏幕开启时读不到数据。
屏幕与 USB 从同一个 RX DMA 环使用各自的消费位置，分别接收 FPGA 发来的 UART 字节。

UART 路由来自 `userconfig.cmake`，经 `BoardConfig.h` 提供给驱动：

| UART 模式 | 外设 | TX / RX | DMA1 RX / TX |
| --- | --- | --- | --- |
| `PB67` | USART1 | PB6 / PB7 | Channel5 / Channel4 |
| `PA23` | USART2 | PA2 / PA3 | Channel6 / Channel7 |
| `DISABLED` | 不编译 UART 转发 | 无 | 无 |

UART RX/TX 各有 512 B 静态环形区，USB、UART 与转发服务之间只通过
`ByteStreamPortOps` 交换连续片段。板型和功能开关详见[板级配置](../boardtype/README.md)。

## 64 字节包与 Manager 队列

Manager 使用 **RX 4096 B、TX 1024 B** 静态缓冲。端点 `wMaxPacketSize=64`
描述物理 USB 包上限，与软件队列总容量不同。普通 OUT 立即执行；匹配编程页头时
按页头收集，在短包（含 ZLP）、队列不足容纳下一整包或末包后空闲 2 ms 时交付。
满批在最后一包入队时立即执行，不依赖主机补发 OUT。详见[JTAG 内核说明](../../jtag_core/jtagManager.md)。

Bulk OUT 最多 64 B 有效载荷原样交给 Manager。真实 Bulk IN 回包在前面添加两个
FTDI 状态字节，因此每包最多承载 62 B Manager 回复：

```text
31 60 [最多 62 B Manager 回复]
```

TX 跨环尾时借用两段数据拼成同一个 USB 包，不因环尾提前发送短包。没有 RX 事务且
真实 TX 为空时，距最后真实 IN 提交超过 1 ms 后允许发送只有 `31 60` 的状态包。
状态包不刷新该计时，因此这不是严格的“每 1 ms 一包”。编程批次收集、执行期间不提交
新的 IN，已经提交给 PMA 的包保留原生命周期。

USB 层每通道有一个 64 B 静态 OUT 邮箱，另有 64 B MPSSE IN 拼包区。邮箱未消费时
OUT 保持 NAK；IN 数据交给 PMA 后才允许 Manager TX 出队。批次执行期间不因 TX 满
而解锁拆批，容量不足会报告 `TX_OVERFLOW`，停止执行并等待主机 reset。

通道 A 的 SIO reset/purge 清整个 MPSSE 内核与队列。USB reset/configuration 交接时先
NAK OUT，由主循环清理旧状态后再恢复接收；SET_BITMODE 本身不隐式清空通道 A 内核。

## 测试序列号

本分支关闭 `USER_USB_SERIAL_TIMESTAMP`，采用 `BL702_FTDI_000000000000` 固定测试串号，
字符布局和 48 B 描述符长度对齐 BL702，避免重新编译后产生新的 Windows 设备实例。
参考 BL702 在启动时用芯片 ID 替换末尾 12 位；这里保留全零后缀用于单板对照，不读取 BL702 ID。
重新开启时间戳时后缀仍由 CMake 按 UTC 构建时间生成。头文件是描述符的显式依赖，
串号改变后会重编描述符并重新链接；最终 UTF-16LE 数组仍全部存放在 Flash。
