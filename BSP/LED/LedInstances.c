#include "LedInstances.h"
#if RUN_LED_ENABLED && BOARD_UART_RX_LED_HOOK
#include "Hook/Hook.h"
#endif

#if SPI_UART_SCREEN
#include "SPI/ScreenBuffer.h"
/* 屏幕默认使用 PA13/PA14；运行灯不得把已释放的 SW-DP 调试复用重新打开。 */
#define RUN_LED_EFFECTIVE_REMAP_VALUE SPI_UART_SCREEN_SWJ_REMAP_VALUE
#else
#define RUN_LED_EFFECTIVE_REMAP_VALUE BOARD_RUN_LED_REMAP_VALUE
#endif

/* 运行灯的存在性、引脚和电气属性统一由 boardtype 指定。 */
#if RUN_LED_ENABLED != 0U
LED_DEFINE(RunLed0,
           BOARD_RUN_LED_PORT,
           BOARD_RUN_LED_PORT_CLOCK,
           BOARD_RUN_LED_PIN_NUMBER,
           BOARD_RUN_LED_ACTIVE_LEVEL,
           BOARD_RUN_LED_OUTPUT_TYPE,
           BOARD_RUN_LED_REMAP_REGISTER,
           BOARD_RUN_LED_REMAP_MASK,
           RUN_LED_EFFECTIVE_REMAP_VALUE,
           RUN_LED_SERVICE_PERIOD_TICKS);
#endif

void LedInstances_Init(void)
{
#if RUN_LED_ENABLED != 0U
    Led_Init(&RunLed0);
#endif
}

void LedInstances_Service(void)
{
#if RUN_LED_ENABLED != 0U
#if BOARD_UART_RX_LED_HOOK
    /* 接收指示板只由钩子续亮和检查超时，不再与周期心跳抢同一盏灯。 */
    Hook_UartReceived(0U);
#else
    Led_Service(&RunLed0);
#endif
#endif
}
