#include "uartDma.h"

#include <stdint.h>
#include <string.h>

#include "Hook.h"
#include "boardtype/BoardConfig.h"
#include "ch32v20x.h"

#define UART_DMA_FLASH __attribute__((section(".rodata.uart_dma")))
#define UART_DMA_BUFFER_ALIGNMENT __attribute__((aligned(4)))
#define UART_DMA_BRR_VALUE \
    ((BOARD_UART_PERIPHERAL_CLOCK_HZ + (UART_FORWARD_BAUD_RATE / 2UL)) / \
     UART_FORWARD_BAUD_RATE)
#define UART_DMA_RX_BUFFER_MASK (UART_FORWARD_RX_BUFFER_SIZE - 1U)
#define UART_DMA_TX_BUFFER_MASK (UART_FORWARD_TX_BUFFER_SIZE - 1U)
#define UART_DMA_RX_FORWARD_OVERFLOW (1U)
#define UART_DMA_RX_SCREEN_OVERFLOW  (2U)
#define UART_DMA_STATUS_ERROR_MASK \
    ((uint16_t)(USART_STATR_PE | USART_STATR_FE | USART_STATR_NE | USART_STATR_ORE))
#define UART_DMA_RX_CONFIG \
    ((uint32_t)(DMA_CFGR1_MINC | DMA_CFGR1_PL_0 | DMA_CFGR1_TCIE | \
                DMA_CFGR1_TEIE | DMA_CFGR1_CIRC))
#define UART_DMA_TX_CONFIG \
    ((uint32_t)(DMA_CFGR1_DIR | DMA_CFGR1_MINC | DMA_CFGR1_PL_0))

typedef struct
{
    USART_TypeDef *const usart;
    DMA_TypeDef *const dma;
    DMA_Channel_TypeDef *const rx_dma;
    DMA_Channel_TypeDef *const tx_dma;
    volatile uint32_t *const peripheral_clock_enable;
    volatile uint32_t *const peripheral_reset;
    const uint32_t peripheral_clock_mask;
    const uint32_t peripheral_reset_mask;
    const IRQn_Type rx_irq;
    const uint32_t rx_dma_global_flag;
    const uint32_t rx_dma_complete_flag;
    const uint32_t rx_dma_error_flag;
    const uint32_t tx_dma_global_flag;
    const uint32_t tx_dma_complete_flag;
    const uint32_t tx_dma_error_flag;
    const uint16_t brr;
} UartDmaConfig;

typedef struct
{
    uint8_t rx_buffer[UART_FORWARD_RX_BUFFER_SIZE];
    uint8_t tx_buffer[UART_FORWARD_TX_BUFFER_SIZE];
    volatile uint32_t rx_wrap_count;
    uint32_t rx_consumed;
#if BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED
    uint32_t rx_notified;
#endif
#if SPI_UART_SCREEN
    uint32_t rx_screen_consumed;
#endif
    uint32_t tx_produced;
    uint32_t tx_consumed;
    uint16_t tx_dma_length;
    volatile uint8_t rx_dma_fault;
    uint8_t rx_overflow_fault;
    uint8_t uart_fault;
    uint8_t tx_dma_fault;
    uint8_t tx_dma_active;
} UartDmaState;

struct UartDma
{
    const UartDmaConfig *const config;
    UartDmaState *const state;
};

static void uart_dma_configure(const UartDma *self);
static void uart_dma_service_uart_errors(const UartDma *self);
static void uart_dma_service_tx(const UartDma *self);
static void uart_dma_start_tx(const UartDma *self);
static uint32_t uart_dma_rx_produced(const UartDma *self);
static uint16_t uart_dma_rx_peek(const UartDma *self, uint32_t consumed,
                                 uint8_t overflow_mask, const uint8_t **data);

/* 外设、DMA 和中断与 GPIO 使用同一份板级路由。 */
static const UartDmaConfig uart_dma_config UART_DMA_FLASH = {
    .usart = BOARD_UART_PERIPHERAL,
    .dma = BOARD_UART_DMA,
    .rx_dma = BOARD_UART_RX_DMA,
    .tx_dma = BOARD_UART_TX_DMA,
    .peripheral_clock_enable = BOARD_UART_CLOCK_REGISTER,
    .peripheral_reset = BOARD_UART_RESET_REGISTER,
    .peripheral_clock_mask = BOARD_UART_CLOCK_MASK,
    .peripheral_reset_mask = BOARD_UART_RESET_MASK,
    .rx_irq = BOARD_UART_RX_DMA_IRQ,
    .rx_dma_global_flag = BOARD_UART_RX_DMA_GLOBAL_FLAG,
    .rx_dma_complete_flag = BOARD_UART_RX_DMA_DONE_FLAG,
    .rx_dma_error_flag = BOARD_UART_RX_DMA_ERROR_FLAG,
    .tx_dma_global_flag = BOARD_UART_TX_DMA_GLOBAL_FLAG,
    .tx_dma_complete_flag = BOARD_UART_TX_DMA_DONE_FLAG,
    .tx_dma_error_flag = BOARD_UART_TX_DMA_ERROR_FLAG,
    .brr = (uint16_t)UART_DMA_BRR_VALUE
};

static UartDmaState uart_dma_state UART_DMA_BUFFER_ALIGNMENT;

const UartDma UartDma0 UART_DMA_FLASH = {
    .config = &uart_dma_config,
    .state = &uart_dma_state
};

/* 复位收发计数和故障后启动循环 RX DMA；只初始化运行状态，不重新绑定硬件。 */
void UartDma_Init(const UartDma *const self)
{
    UartDmaState *const state = self->state;

    state->rx_wrap_count = 0U;
    state->rx_consumed = 0U;
#if BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED
    state->rx_notified = 0U;
#endif
#if SPI_UART_SCREEN
    state->rx_screen_consumed = 0U;
#endif
    state->tx_produced = 0U;
    state->tx_consumed = 0U;
    state->tx_dma_length = 0U;
    state->rx_dma_fault = 0U;
    state->rx_overflow_fault = 0U;
    state->uart_fault = UART_DMA_FAULT_NONE;
    state->tx_dma_fault = 0U;
    state->tx_dma_active = 0U;

    uart_dma_configure(self);
    __asm volatile ("" ::: "memory");
}

/* 主循环记录 UART 错误，按板型通知物理接收事件，再回收并推进 TX DMA。 */
void UartDma_Service(const UartDma *const self)
{
    uart_dma_service_uart_errors(self);
#if BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED
    /* 接收事件由实际 DMA 生产进度产生，与 USB 忙、屏幕队列或串口是否打开无关。
     * 这只是钩子通知位置，不参与两路读取或归还 DMA 字节。
     */
    const uint32_t produced = uart_dma_rx_produced(self);
    const uint32_t received = produced - self->state->rx_notified;
    if (received != 0U)
    {
        self->state->rx_notified = produced;
        Hook_UartReceived((received > UINT16_MAX) ? UINT16_MAX : (uint16_t)received);
    }
#endif
    uart_dma_service_tx(self);
}

/* 按 RX DMA、RX 溢出、UART、TX DMA 的顺序报告首个故障，不清除任何状态。 */
UartDmaFault UartDma_GetFault(const UartDma *const self)
{
    const UartDmaState *const state = self->state;

    if (state->rx_dma_fault != 0U)
    {
        return UART_DMA_FAULT_RX_DMA;
    }
    if ((state->rx_overflow_fault & UART_DMA_RX_FORWARD_OVERFLOW) != 0U)
    {
        return UART_DMA_FAULT_RX_OVERFLOW;
    }
    if (state->uart_fault != UART_DMA_FAULT_NONE)
    {
        return (UartDmaFault)state->uart_fault;
    }
    return (state->tx_dma_fault != 0U) ? UART_DMA_FAULT_TX_DMA
                                     : UART_DMA_FAULT_NONE;
}

/* USB 转发只读取自己的位置；屏幕有独立读取位置，不等待 USB 复制完成。 */
uint16_t UartDma_RxPeek(const UartDma *const self,
                        const uint8_t **const data)
{
    return uart_dma_rx_peek(self, self->state->rx_consumed,
                            UART_DMA_RX_FORWARD_OVERFLOW, data);
}

/* 快照 DMA 生产位置，借用当前接收方尚未消费的连续数据；溢出只标记对应接收方。 */
static uint16_t uart_dma_rx_peek(const UartDma *const self, uint32_t consumed,
                                 uint8_t overflow_mask, const uint8_t **const data)
{
    UartDmaState *const state = self->state;
    const uint32_t produced = uart_dma_rx_produced(self);
    const uint32_t available = produced - consumed;
    uint16_t contiguous;
    uint16_t read_pos;

    if (available > UART_FORWARD_RX_BUFFER_SIZE)
    {
        /* 循环 DMA 已追过消费端，旧字节不再可信，必须在 UART 边界显式报错。 */
        state->rx_overflow_fault |= overflow_mask;
        *data = (const uint8_t *)0;
        return 0U;
    }
    if (available == 0U)
    {
        *data = (const uint8_t *)0;
        return 0U;
    }

    read_pos = (uint16_t)(consumed & UART_DMA_RX_BUFFER_MASK);
    contiguous = (uint16_t)(UART_FORWARD_RX_BUFFER_SIZE - read_pos);
    if ((uint32_t)contiguous > available)
    {
        contiguous = (uint16_t)available;
    }
    __asm volatile ("" ::: "memory");
    *data = &state->rx_buffer[read_pos];
    return contiguous;
}

/* 推进 USB 转发的 RX 位置；普通板在这里触发钩子，接收灯板已按 DMA 进度通知。 */
void UartDma_RxConsume(const UartDma *const self, uint16_t length)
{
    /* consumed 只由主循环写，DMA 与中断只推进生产端，不需要扩大临界区。 */
    self->state->rx_consumed += length;
#if !(BOARD_UART_RX_LED_HOOK && RUN_LED_ENABLED)
    Hook_UartReceived(length);
#endif
}

#if SPI_UART_SCREEN
/* 从同一 DMA 环借出屏幕尚未读取的数据，不读取 USB 事务或 USB 的消费位置。 */
uint16_t UartDma_RxScreenPeek(const UartDma *const self,
                              const uint8_t **const data)
{
    return uart_dma_rx_peek(self, self->state->rx_screen_consumed,
                            UART_DMA_RX_SCREEN_OVERFLOW, data);
}

/* 两个消费位置都只由 UART 驱动修改；屏幕队列接收多少，就推进多少。 */
void UartDma_RxScreenConsume(const UartDma *const self, uint16_t length)
{
    self->state->rx_screen_consumed += length;
}

/* 共享物理 RX 错误，但分别记录读取超时；屏幕故障不会阻断 USB，反向亦然。 */
UartDmaFault UartDma_RxScreenGetFault(const UartDma *const self)
{
    if (self->state->rx_dma_fault != 0U)
    {
        return UART_DMA_FAULT_RX_DMA;
    }
    if ((self->state->rx_overflow_fault & UART_DMA_RX_SCREEN_OVERFLOW) != 0U)
    {
        return UART_DMA_FAULT_RX_OVERFLOW;
    }
    return (UartDmaFault)self->state->uart_fault;
}
#endif

/* 将整段数据复制进 TX 环形队列，允许跨环尾；忙或故障时不改队列，发送由 Service 推进。 */
UartDmaTxResult UartDma_TxWrite(
    const UartDma *const self,
    const uint8_t *const data,
    uint16_t length)
{
    UartDmaState *const state = self->state;
    const uint32_t used = state->tx_produced - state->tx_consumed;
    uint16_t write_pos;
    uint16_t first_length;

    if ((length == 0U) || (length > UART_FORWARD_TX_BUFFER_SIZE))
    {
        return UART_DMA_TX_INVALID_LENGTH;
    }
    if (data == (const uint8_t *)0)
    {
        __builtin_trap();
    }
    if (UartDma_GetFault(self) != UART_DMA_FAULT_NONE)
    {
        return UART_DMA_TX_FAULT;
    }
    if (used > UART_FORWARD_TX_BUFFER_SIZE)
    {
        __builtin_trap();
    }
    if ((uint32_t)length > (UART_FORWARD_TX_BUFFER_SIZE - used))
    {
        return UART_DMA_TX_BUSY;
    }

    write_pos = (uint16_t)(state->tx_produced & UART_DMA_TX_BUFFER_MASK);
    first_length = (uint16_t)(UART_FORWARD_TX_BUFFER_SIZE - write_pos);
    if (first_length > length)
    {
        first_length = length;
    }
    (void)memcpy(&state->tx_buffer[write_pos], data, first_length);
    if (first_length < length)
    {
        (void)memcpy(state->tx_buffer, &data[first_length],
                     (uint16_t)(length - first_length));
    }
    __asm volatile ("" ::: "memory");
    state->tx_produced += length;
    return UART_DMA_TX_OK;
}

/* 按板级路由设置 USART 和两个 DMA 通道，只立即开启循环 RX；TX 等有数据后启动。 */
static void uart_dma_configure(const UartDma *const self)
{
    const UartDmaConfig *const config = self->config;

    *BOARD_UART_DMA_CLOCK_REGISTER |= BOARD_UART_DMA_CLOCK_MASK;
    *config->peripheral_clock_enable |= config->peripheral_clock_mask;
    *config->peripheral_reset |= config->peripheral_reset_mask;
    *config->peripheral_reset &= ~config->peripheral_reset_mask;

    config->rx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
    config->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
    config->dma->INTFCR =
        config->rx_dma_global_flag | config->tx_dma_global_flag;

    config->usart->CTLR1 = 0U;
    config->usart->CTLR2 = 0U;             /* STOP=00：一个停止位。 */
    config->usart->CTLR3 = 0U;             /* 无流控，DMA 请求稍后单独打开。 */
    config->usart->BRR = config->brr;

    config->rx_dma->PADDR = (uint32_t)(uintptr_t)&config->usart->DATAR;
    config->rx_dma->MADDR = (uint32_t)(uintptr_t)self->state->rx_buffer;
    config->rx_dma->CNTR = UART_FORWARD_RX_BUFFER_SIZE;
    config->rx_dma->CFGR = UART_DMA_RX_CONFIG;

    config->tx_dma->PADDR = (uint32_t)(uintptr_t)&config->usart->DATAR;
    config->tx_dma->MADDR = (uint32_t)(uintptr_t)self->state->tx_buffer;
    config->tx_dma->CNTR = 0U;
    config->tx_dma->CFGR = UART_DMA_TX_CONFIG;

    NVIC_ClearPendingIRQ(config->rx_irq);
    NVIC_EnableIRQ(config->rx_irq);
    config->rx_dma->CFGR |= DMA_CFGR1_EN;
    config->usart->CTLR3 = USART_CTLR3_DMAR;
    config->usart->CTLR1 =
        (uint16_t)(USART_CTLR1_UE | USART_CTLR1_TE | USART_CTLR1_RE);
}

/* 仅在出现硬件错误时读 DATAR 清错误条件并锁存原因，避免正常接收时与 DMA 抢数据。 */
static void uart_dma_service_uart_errors(const UartDma *const self)
{
    const uint16_t status = self->config->usart->STATR;

    if ((status & UART_DMA_STATUS_ERROR_MASK) == 0U)
    {
        return;
    }
    /* 仅在硬件报告错误时读 DATAR，避免正常路径与 RX DMA 抢数据。 */
    (void)self->config->usart->DATAR;
    if ((status & USART_STATR_ORE) != 0U)
    {
        self->state->uart_fault = UART_DMA_FAULT_OVERRUN;
    }
    else if ((status & USART_STATR_FE) != 0U)
    {
        self->state->uart_fault = UART_DMA_FAULT_FRAMING;
    }
    else if ((status & USART_STATR_NE) != 0U)
    {
        self->state->uart_fault = UART_DMA_FAULT_NOISE;
    }
    else
    {
        self->state->uart_fault = UART_DMA_FAULT_PARITY;
    }
}

/* 处理 TX DMA 错误和完成标志；完成后归还队列空间，仍有数据且无故障时继续发送。 */
static void uart_dma_service_tx(const UartDma *const self)
{
    UartDmaState *const state = self->state;
    const uint32_t dma_flags = self->config->dma->INTFR;

    if ((dma_flags & self->config->tx_dma_error_flag) != 0U)
    {
        self->config->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
        self->config->usart->CTLR3 &= (uint16_t)~USART_CTLR3_DMAT;
        self->config->dma->INTFCR = self->config->tx_dma_global_flag;
        state->tx_dma_active = 0U;
        state->tx_dma_fault = 1U;
        return;
    }

    if ((state->tx_dma_active != 0U) &&
        ((dma_flags & self->config->tx_dma_complete_flag) != 0U))
    {
        const uint16_t completed_length = state->tx_dma_length;

        self->config->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
        self->config->usart->CTLR3 &= (uint16_t)~USART_CTLR3_DMAT;
        self->config->dma->INTFCR = self->config->tx_dma_global_flag;
        state->tx_consumed += state->tx_dma_length;
        state->tx_dma_length = 0U;
        state->tx_dma_active = 0U;
        Hook_UartSent(completed_length);
    }

    if ((state->tx_dma_active == 0U) &&
        (state->tx_produced != state->tx_consumed) &&
        (state->rx_dma_fault == 0U) &&
        ((state->rx_overflow_fault & UART_DMA_RX_FORWARD_OVERFLOW) == 0U) &&
        (state->uart_fault == UART_DMA_FAULT_NONE) &&
        (state->tx_dma_fault == 0U))
    {
        uart_dma_start_tx(self);
    }
}

/* 只发送当前读位置到环尾的一段，先保存长度和活动状态，再开放 DMA 与 USART 发送请求。 */
static void uart_dma_start_tx(const UartDma *const self)
{
    UartDmaState *const state = self->state;
    const uint16_t read_pos =
        (uint16_t)(state->tx_consumed & UART_DMA_TX_BUFFER_MASK);
    const uint32_t queued = state->tx_produced - state->tx_consumed;
    uint16_t contiguous =
        (uint16_t)(UART_FORWARD_TX_BUFFER_SIZE - read_pos);

    if ((uint32_t)contiguous > queued)
    {
        contiguous = (uint16_t)queued;
    }

    self->config->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
    self->config->dma->INTFCR = self->config->tx_dma_global_flag;
    self->config->tx_dma->MADDR =
        (uint32_t)(uintptr_t)&state->tx_buffer[read_pos];
    self->config->tx_dma->CNTR = contiguous;
    state->tx_dma_length = contiguous;
    state->tx_dma_active = 1U;
    __asm volatile ("" ::: "memory");
    self->config->tx_dma->CFGR |= DMA_CFGR1_EN;
    self->config->usart->CTLR3 |= USART_CTLR3_DMAT;
}

/* 短暂屏蔽 RX DMA 中断，结合回卷计数、剩余长度和待处理中断标志计算总接收量。 */
static uint32_t uart_dma_rx_produced(const UartDma *const self)
{
    const uint8_t irq_was_enabled =
        (NVIC_GetStatusIRQ(self->config->rx_irq) != 0U) ? 1U : 0U;
    uint32_t wraps;
    uint32_t flags_before;
    uint32_t flags_after;
    uint16_t remaining;

    NVIC_DisableIRQ(self->config->rx_irq);
    wraps = self->state->rx_wrap_count;
    flags_before = self->config->dma->INTFR;
    remaining = (uint16_t)self->config->rx_dma->CNTR;
    flags_after = self->config->dma->INTFR;
    if (((flags_before & self->config->rx_dma_complete_flag) == 0U) &&
        ((flags_after & self->config->rx_dma_complete_flag) != 0U))
    {
        /* 回卷恰好夹在两次寄存器采样之间时，重新取新一圈的 CNTR。 */
        remaining = (uint16_t)self->config->rx_dma->CNTR;
    }
    if (((flags_before | flags_after) &
         self->config->rx_dma_complete_flag) != 0U)
    {
        wraps++;
    }
    if (irq_was_enabled != 0U)
    {
        NVIC_EnableIRQ(self->config->rx_irq);
    }

    return (wraps * UART_FORWARD_RX_BUFFER_SIZE) +
           ((UART_FORWARD_RX_BUFFER_SIZE - remaining) &
            UART_DMA_RX_BUFFER_MASK);
}

void BOARD_UART_RX_DMA_IRQ_HANDLER(void)
    __attribute__((interrupt("WCH-Interrupt-fast")));

/* RX DMA 中断只累计回卷或锁存传输错误；不消费数据，不调用 USB 或转发服务。 */
void BOARD_UART_RX_DMA_IRQ_HANDLER(void)
{
    const uint32_t flags = UartDma0.config->dma->INTFR;

    if ((flags & UartDma0.config->rx_dma_error_flag) != 0U)
    {
        UartDma0.config->rx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
        UartDma0.config->dma->INTFCR =
            UartDma0.config->rx_dma_global_flag;
        UartDma0.state->rx_dma_fault = 1U;
        return;
    }
    if ((flags & UartDma0.config->rx_dma_complete_flag) != 0U)
    {
        __asm volatile ("" ::: "memory");
        UartDma0.state->rx_wrap_count++;
        UartDma0.config->dma->INTFCR =
            UartDma0.config->rx_dma_global_flag;
        return;
    }
    UartDma0.config->dma->INTFCR = UartDma0.config->rx_dma_global_flag;
}

_Static_assert(UART_FORWARD_BAUD_RATE == 115200UL,
               "UART forwarding baud rate must remain fixed at 115200");
_Static_assert(UART_FORWARD_STOP_BITS == 0U,
               "UART forwarding requires one stop bit");
_Static_assert(UART_FORWARD_PARITY == 0U,
               "UART forwarding requires no parity");
_Static_assert(UART_FORWARD_DATA_BITS == 8U,
               "UART forwarding requires eight data bits");
_Static_assert((BOARD_UART_PERIPHERAL_CLOCK_HZ %
                UART_FORWARD_BAUD_RATE) == 0UL,
               "UART BRR must be an exact compile-time divisor");
_Static_assert(UART_DMA_BRR_VALUE ==
                   (BOARD_UART_PERIPHERAL_CLOCK_HZ / UART_FORWARD_BAUD_RATE),
               "UART BRR must match the selected board clock exactly");
_Static_assert((UART_FORWARD_RX_BUFFER_SIZE & UART_DMA_RX_BUFFER_MASK) == 0U,
               "UART RX buffer size must be a power of two");
_Static_assert((UART_FORWARD_TX_BUFFER_SIZE & UART_DMA_TX_BUFFER_MASK) == 0U,
               "UART TX buffer size must be a power of two");
_Static_assert(sizeof(UartDmaState) <= 1056U,
               "UART DMA state exceeds its static RAM budget");
