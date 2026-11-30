#include "uartForwardService.h"

#include "ft232Usbd.h"
#include "uartDma.h"

#define UART_FORWARD_FLASH __attribute__((section(".rodata.uart_forward")))

/* 固定连接只保存 USB 和 UART 两个对象，不再提供通用端口或运行期重绑定。 */
typedef struct
{
    const Ft232Usbd *const usb;
    const UartDma *const uart;
} UartForward;

typedef enum
{
    UART_FORWARD_PUMP_IDLE = 0,
    UART_FORWARD_PUMP_PROGRESS,
    UART_FORWARD_PUMP_WAIT,
    UART_FORWARD_PUMP_FAULT
} UartForwardPumpResult;

static UartForwardServiceResult uart_forward_poll(const UartForward *self);
static UartForwardServiceResult uart_forward_check_faults(const UartForward *self);
static UartForwardPumpResult uart_forward_uart_to_usb(const UartForward *self);
static UartForwardPumpResult uart_forward_usb_to_uart(const UartForward *self);
static uint8_t uart_forward_discard_uart_rx(const UartForward *self);

static const UartForward uart_forward UART_FORWARD_FLASH = {
    .usb = &Ft232Usbd0,
    .uart = &UartDma0
};
static volatile uint8_t uart_forward_last_result;

/* GPIO 配置完成后启动 UART DMA 与 CDC 数据面；对象和缓冲均已静态装配。 */
void UartForwardService0_Init(void)
{
    uart_forward_last_result = UART_FORWARD_SERVICE_IDLE;
    UartDma_Init(uart_forward.uart);
    Ft232Usbd_CdcDataEnable(uart_forward.usb);
}

/* 轮询固定转发连接并保存结果，主循环无需了解内部缓冲或 DMA 状态。 */
void UartForwardService0_Poll(void)
{
    uart_forward_last_result = (uint8_t)uart_forward_poll(&uart_forward);
}

/* 仅读取最近一次轮询结果，不触发收发，也不清除故障。 */
UartForwardServiceResult UartForwardService0_LastResult(void)
{
    return (UartForwardServiceResult)uart_forward_last_result;
}

/* 先回收 DMA，再优先搬走持续产生的 UART RX，最后处理 USB 下发并启动 TX。
 * USB 未就绪时丢弃转发端旧输入；屏幕启用时，未打开 CDC 也不保留 USB 待发日志。
 * 屏幕使用独立读取位置，转发端消费和忙等待都不会影响屏幕。
 */
static UartForwardServiceResult uart_forward_poll(const UartForward *const self)
{
    UartForwardServiceResult fault;
    UartForwardPumpResult uart_to_usb;
    UartForwardPumpResult usb_to_uart;

    UartDma_Service(self->uart);
    fault = uart_forward_check_faults(self);
    if (fault != UART_FORWARD_SERVICE_IDLE)
    {
        return fault;
    }
    if (Ft232Usbd_CdcIsReady(self->usb) == 0U)
    {
        return (uart_forward_discard_uart_rx(self) != 0U)
                   ? UART_FORWARD_SERVICE_DISCONNECTED_RX_DISCARDED
                   : UART_FORWARD_SERVICE_WAIT_CONFIGURATION;
    }

#if SPI_UART_SCREEN
    /* DTR 未打开时仍接收 USB 下发，只是不积压发往电脑的旧日志。
     * 屏幕始终由另一读取位置消费，不受此处丢弃或 USB 忙等待影响。
     */
    if (Ft232Usbd_CdcIsOpen(self->usb) == 0U)
    {
        uart_to_usb = (uart_forward_discard_uart_rx(self) != 0U)
                          ? UART_FORWARD_PUMP_PROGRESS : UART_FORWARD_PUMP_IDLE;
    }
    else
#endif
    {
        uart_to_usb = uart_forward_uart_to_usb(self);
    }
    usb_to_uart = uart_forward_usb_to_uart(self);
    UartDma_Service(self->uart);

    if ((uart_to_usb == UART_FORWARD_PUMP_FAULT) ||
        (usb_to_uart == UART_FORWARD_PUMP_FAULT))
    {
        return uart_forward_check_faults(self);
    }
    if ((uart_to_usb == UART_FORWARD_PUMP_PROGRESS) ||
        (usb_to_uart == UART_FORWARD_PUMP_PROGRESS))
    {
        return UART_FORWARD_SERVICE_PROGRESS;
    }
    if ((uart_to_usb == UART_FORWARD_PUMP_WAIT) ||
        (usb_to_uart == UART_FORWARD_PUMP_WAIT))
    {
        return UART_FORWARD_SERVICE_BACKPRESSURE;
    }
    return UART_FORWARD_SERVICE_IDLE;
}

/* UART 接收数据按 CDC 单包容量提交；USB 已复制到 PMA 后才归还 RX 字节。 */
static UartForwardPumpResult uart_forward_uart_to_usb(const UartForward *const self)
{
    const uint8_t *data;
    uint16_t length = UartDma_RxPeek(self->uart, &data);
    Ft232UsbdResult result;

    if (length == 0U)
    {
        return UART_FORWARD_PUMP_IDLE;
    }
    if (length > FTDI_USB_CDC_DATA_PACKET_SIZE)
    {
        length = FTDI_USB_CDC_DATA_PACKET_SIZE;
    }
    result = Ft232Usbd_CdcTxWrite(self->usb, data, length);
    if (result == FT232_USBD_OK)
    {
        UartDma_RxConsume(self->uart, length);
        return UART_FORWARD_PUMP_PROGRESS;
    }
    if ((result == FT232_USBD_TX_BUSY) || (result == FT232_USBD_NOT_CONFIGURED))
    {
        return UART_FORWARD_PUMP_WAIT;
    }
    /* 数据由受信驱动借用，长度已受 USB 包容量限制。 */
    __builtin_trap();
}

/* 将完整 CDC 邮箱复制进 UART TX 队列；排队成功才释放 USB 包，
 * 队列满时保持邮箱和 EP6 的 NAK，等待 DMA 腾出空间。
 */
static UartForwardPumpResult uart_forward_usb_to_uart(const UartForward *const self)
{
    const uint8_t *data;
    const uint16_t length = Ft232Usbd_CdcRxPeek(self->usb, &data);
    UartDmaTxResult result;

    if (length == 0U)
    {
        return UART_FORWARD_PUMP_IDLE;
    }
    result = UartDma_TxWrite(self->uart, data, length);
    if (result == UART_DMA_TX_OK)
    {
        Ft232Usbd_CdcRxConsume(self->usb);
        return UART_FORWARD_PUMP_PROGRESS;
    }
    if (result == UART_DMA_TX_BUSY)
    {
        return UART_FORWARD_PUMP_WAIT;
    }
    if (result == UART_DMA_TX_FAULT)
    {
        return UART_FORWARD_PUMP_FAULT;
    }
    /* USB 已校验包长，正常邮箱必定能满足 UART 写入参数约束。 */
    __builtin_trap();
}

/* 保持原有断开策略：每轮丢弃当前连续 RX 片段，防止旧串口输入留到重连后。
 * 消费仍交给 UART 驱动，转发层不直接修改 DMA 缓冲或读位置。
 */
static uint8_t uart_forward_discard_uart_rx(const UartForward *const self)
{
    const uint8_t *data;
    const uint16_t length = UartDma_RxPeek(self->uart, &data);

    if (length == 0U)
    {
        return 0U;
    }
    UartDma_RxConsume(self->uart, length);
    return 1U;
}

/* 原生 USB/UART 故障直接转换为转发结果，保留具体原因；
 * 不清故障、不自动重试，避免把溢出或 DMA 错误当作暂时忙继续消费数据。
 */
static UartForwardServiceResult uart_forward_check_faults(const UartForward *const self)
{
    switch (Ft232Usbd_CdcGetFault(self->usb))
    {
    case FT232_USBD_CDC_FAULT_NONE:
        break;
    case FT232_USBD_CDC_FAULT_OUT_LENGTH:
        return UART_FORWARD_SERVICE_USB_RX_LENGTH_FAULT;
    case FT232_USBD_CDC_FAULT_OUT_OVERWRITE:
        return UART_FORWARD_SERVICE_USB_RX_OVERWRITE_FAULT;
    default:
        __builtin_trap();
    }
    switch (UartDma_GetFault(self->uart))
    {
    case UART_DMA_FAULT_NONE:
        return UART_FORWARD_SERVICE_IDLE;
    case UART_DMA_FAULT_RX_OVERFLOW:
        return UART_FORWARD_SERVICE_UART_RX_OVERFLOW_FAULT;
    case UART_DMA_FAULT_RX_DMA:
        return UART_FORWARD_SERVICE_UART_RX_DMA_FAULT;
    case UART_DMA_FAULT_TX_DMA:
        return UART_FORWARD_SERVICE_UART_TX_DMA_FAULT;
    case UART_DMA_FAULT_PARITY:
        return UART_FORWARD_SERVICE_UART_PARITY_FAULT;
    case UART_DMA_FAULT_FRAMING:
        return UART_FORWARD_SERVICE_UART_FRAMING_FAULT;
    case UART_DMA_FAULT_NOISE:
        return UART_FORWARD_SERVICE_UART_NOISE_FAULT;
    case UART_DMA_FAULT_OVERRUN:
        return UART_FORWARD_SERVICE_UART_OVERRUN_FAULT;
    default:
        __builtin_trap();
    }
}

_Static_assert(FTDI_USB_CDC_DATA_PACKET_SIZE <= UART_FORWARD_RX_BUFFER_SIZE,
               "CDC packet must fit the UART RX buffer");
_Static_assert(FTDI_USB_CDC_DATA_PACKET_SIZE <= UART_FORWARD_TX_BUFFER_SIZE,
               "CDC packet must fit the UART TX buffer");
