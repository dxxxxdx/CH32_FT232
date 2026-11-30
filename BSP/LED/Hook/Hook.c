#include "Hook.h"
#include "boardtype/BoardConfig.h"

#if BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED && UART_FORWARD_ENABLED
#include "LedInstances.h"
#include "SystemTimebase.h"
#endif

void Hook_UartReceived(uint16_t length) __attribute__((weak));
void Hook_UartSent(uint16_t length) __attribute__((weak));
void Hook_JtagToggleStart(void) __attribute__((weak));
void Hook_HardFault(void) __attribute__((weak));

/* 屏幕板在主循环查询到 UART DMA 新字节时续亮 0.5 秒；length=0 只检查熄灯时间。
 * SysTick 自由运行，不延时、不重置计数；无符号差值允许 32 位低字回绕。
 */
void Hook_UartReceived(uint16_t length)
{
#if BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED && UART_FORWARD_ENABLED
    static uint32_t last_received;
    const uint32_t now = SystemTimebase_Now(&SystemTimebase0);
    if (length != 0U)
    {
        last_received = now;
        Led_On(&RunLed0);
    }
    else if ((uint32_t)(now - last_received) >= SystemCoreClock / 2U)
    {
        Led_Off(&RunLed0);
    }
#else
    (void)length;
#endif
}

/* 默认不使用 UART 发送事件；板级强符号可以覆盖这个弱实现。 */
void Hook_UartSent(uint16_t length)
{
    (void)length;
}

/* 默认不使用 JTAG 首次翻转事件，保持其时序热路径不变。 */
void Hook_JtagToggleStart(void)
{
}

/* 默认不在异常上下文操作 LED 或调用阻塞服务。 */
void Hook_HardFault(void)
{
}
