#ifndef CH32_FT232_HOOK_H
#define CH32_FT232_HOOK_H

#include <stdint.h>

/* 默认实现均为空，板级代码提供同名强符号即可接管。
 * 普通板 UART RX 在数据离开 DMA 环时触发；屏幕板接收灯启用时改为主循环
 * 观察到 DMA 新数据即触发，避免依赖 USB/屏幕的消费进度；length=0 只检查灯超时。
 * UART TX 在 DMA 发送完成时触发。
 * JTAG 在一轮 service 首次真正产生 TCK 前触发，不进入逐位翻转热路径。
 * HardFault 位于异常上下文。所有钩子都必须快进快出。
 */
void Hook_UartReceived(uint16_t length);
void Hook_UartSent(uint16_t length);
void Hook_JtagToggleStart(void);
void Hook_HardFault(void);

#endif /* CH32_FT232_HOOK_H */
