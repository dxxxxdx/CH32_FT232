#include "ft232JtagStream.h"

#include "jtagTrace.h"
#include "SystemTimebase.h"

#define FT232_JTAG_STREAM_FLASH \
    __attribute__((section(".rodata.ft232_jtag_stream")))
#define FT232_JTAG_STREAM_IDLE_TIMEOUT_MS (2U)

typedef enum
{
    FT232_JTAG_STREAM_IDLE = 0U,
    FT232_JTAG_STREAM_COLLECTING,
    FT232_JTAG_STREAM_READY
} Ft232JtagStreamPhase;

struct Ft232JtagStreamState
{
    /* USB 批次相位只在本模块维护；解析进度仍只属于 manager。 */
    uint32_t last_rx_at;
    uint8_t rx_phase;
};

static uint8_t ft232_jtag_has_page_header(const uint8_t *data, uint16_t length);

static Ft232JtagStreamState ft232_jtag_stream_state;

const Ft232JtagStream Ft232JtagStream0 FT232_JTAG_STREAM_FLASH = {
    .usb = &Ft232Usbd0,
    .state = &ft232_jtag_stream_state
};

/* 清除 USB 批次相位并开放 JTAG 数据面；解析器和 GPIO 应已由外层初始化。 */
void Ft232JtagStream_Init(const Ft232JtagStream *const self)
{
    self->state->last_rx_at = 0U;
    self->state->rx_phase = FT232_JTAG_STREAM_IDLE;
    Ft232Usbd_DataEnable(self->usb);
}

/* 丢弃旧 USB 收集相位并释放当前 OUT 邮箱；队列和解析器由服务层先复位。 */
void Ft232JtagStream_Reset(const Ft232JtagStream *const self)
{
    self->state->last_rx_at = 0U;
    self->state->rx_phase = FT232_JTAG_STREAM_IDLE;
    Ft232Usbd_MpsseRxConsume(self->usb);
}

/* 检查一个 OUT 邮箱，将数据放入 RX 队列；短包、满批或空闲超时后交付。
 * READY 表示可解析本批；BATCH_FULL 表示先执行旧批次，当前触发包仍须保留。
 */
Ft232JtagRxResult Ft232JtagStream_Receive(const Ft232JtagStream *const self,
                                          const JTAGManager *const jtag)
{
    const uint8_t *data;
    const uint16_t length = Ft232Usbd_MpsseRxPeek(self->usb, &data);

    if (data == (const uint8_t *)0)
    {
        /* USB 整包写入不保证附带短包或 ZLP，不能靠下一次 OUT 才执行。
         * 时基低字用无符号差值，允许在这次 2 ms 等待期间发生回绕。
         */
        if ((self->state->rx_phase == FT232_JTAG_STREAM_COLLECTING) &&
            ((uint32_t)(SystemTimebase_Now(&SystemTimebase0) -
                        self->state->last_rx_at) >=
             (SystemCoreClock / 1000U) * FT232_JTAG_STREAM_IDLE_TIMEOUT_MS))
        {
            self->state->rx_phase = FT232_JTAG_STREAM_READY;
            return FT232_JTAG_RX_READY;
        }
        return FT232_JTAG_RX_IDLE;
    }
    if ((self->state->rx_phase == FT232_JTAG_STREAM_COLLECTING) &&
        (JTAGManager_RxFree(jtag) < FTDI_USB_BULK_PACKET_SIZE))
    {
        /* 旧批次放不下下一整包时先执行，当前邮箱留给新批次。
         * 不提前消费触发包，避免跨批次丢失数据。
         */
        self->state->rx_phase = FT232_JTAG_STREAM_READY;
        return FT232_JTAG_RX_BATCH_FULL;
    }
    if (length == 0U)
    {
        JtagTrace_Rx(&JtagTrace0, length);
        /* ZLP 明确终止整包长度的主机写入；最后一个邮箱仍由 BatchComplete
         * 在执行后释放，避免把后续 OUT 混入本次交付。
         */
        if (self->state->rx_phase == FT232_JTAG_STREAM_COLLECTING)
        {
            self->state->rx_phase = FT232_JTAG_STREAM_READY;
            return FT232_JTAG_RX_READY;
        }
        Ft232Usbd_MpsseRxConsume(self->usb);
        return FT232_JTAG_RX_IDLE;
    }
    if (JTAGManager_RxWritePacket(jtag, data, length) != JTAG_RX_PACKET_ACCEPTED)
    {
        /* USB 已校验包长；容量分支在写入前处理，内部交付必须完整成功。 */
        __builtin_trap();
    }
    self->state->last_rx_at = SystemTimebase_Now(&SystemTimebase0);
    JtagTrace_Rx(&JtagTrace0, length);
    if (self->state->rx_phase == FT232_JTAG_STREAM_IDLE)
    {
        self->state->rx_phase = (ft232_jtag_has_page_header(data, length) != 0U)
                                   ? FT232_JTAG_STREAM_COLLECTING
                                   : FT232_JTAG_STREAM_READY;
    }
    if ((length < FTDI_USB_BULK_PACKET_SIZE) ||
        (JTAGManager_RxFree(jtag) < FTDI_USB_BULK_PACKET_SIZE))
    {
        /* 满批在最后一个包入队时立即就绪，主机无需再发一包来触发。 */
        self->state->rx_phase = FT232_JTAG_STREAM_READY;
    }
    if (self->state->rx_phase == FT232_JTAG_STREAM_COLLECTING)
    {
        Ft232Usbd_MpsseRxConsume(self->usb);
        return FT232_JTAG_RX_PROGRESS;
    }
    return FT232_JTAG_RX_READY;
}

/* 外层执行本批且未出现解析故障后调用；rx_result 必须来自本批的
 * READY/BATCH_FULL 结果，据此决定释放最后一包还是留给下一轮。
 */
void Ft232JtagStream_BatchComplete(const Ft232JtagStream *const self,
                                   Ft232JtagRxResult rx_result)
{
    self->state->rx_phase = FT232_JTAG_STREAM_IDLE;
    if (rx_result != FT232_JTAG_RX_BATCH_FULL)
    {
        /* 最后一个邮箱直到整个批次执行完才释放并重新打开 EP2。 */
        Ft232Usbd_MpsseRxConsume(self->usb);
    }
}

/* 非收集阶段最多提交 62 字节裸回复，跨环尾时合并两段借用数据。
 * 复制到 USB PMA 后才消费 TX；发送忙则保留队列，队列为空时处理空状态包。
 */
Ft232JtagTxResult Ft232JtagStream_Transmit(const Ft232JtagStream *const self,
                                           const JTAGManager *const jtag)
{
    const uint8_t *head;
    const uint8_t *tail = (const uint8_t *)0;
    uint16_t head_length;
    uint16_t tail_length = 0U;
    Ft232UsbdResult result;

    if (self->state->rx_phase != FT232_JTAG_STREAM_IDLE)
    {
        return FT232_JTAG_TX_IDLE;
    }
    head_length = JTAGManager_TxPeek(jtag, 0U, &head);
    if (head_length == 0U)
    {
        /* 只有无接收事务且真实回复队列为空，才处理 FTDI 空状态包。 */
        Ft232Usbd_MpsseService(self->usb);
        return FT232_JTAG_TX_IDLE;
    }
    if (head_length > FTDI_USB_IN_DATA_SIZE)
    {
        head_length = FTDI_USB_IN_DATA_SIZE;
    }
    else if (head_length < FTDI_USB_IN_DATA_SIZE)
    {
        /* 跨环尾仍尽量凑足 62 字节；不增加中间缓存或额外 USB 短包。 */
        tail_length = JTAGManager_TxPeek(jtag, head_length, &tail);
        if (tail_length > FTDI_USB_IN_DATA_SIZE - head_length)
        {
            tail_length = (uint16_t)(FTDI_USB_IN_DATA_SIZE - head_length);
        }
    }
    result = Ft232Usbd_MpsseTxWrite(self->usb, head, head_length, tail, tail_length);
    if (result == FT232_USBD_OK)
    {
        JTAGManager_TxConsume(jtag, (uint16_t)(head_length + tail_length));
        return FT232_JTAG_TX_PROGRESS;
    }
    if ((result == FT232_USBD_TX_BUSY) || (result == FT232_USBD_NOT_CONFIGURED))
    {
        return FT232_JTAG_TX_WAIT;
    }
    __builtin_trap();
}

/* 仅在新批次首包前 32 字节内查找固定页头，决定是否继续收集 USB 包；
 * 命中返回 1，不修改 MPSSE、TAP 或 Gowin 编程状态。
 */
static uint8_t ft232_jtag_has_page_header(const uint8_t *const data, uint16_t length)
{
    static const uint8_t header[] FT232_JTAG_STREAM_FLASH = {
        0x4BU, 0x03U, 0x03U, 0x1BU, 0x06U, 0x71U
    };
    const uint16_t limit = (length < 32U) ? length : 32U;

    for (uint16_t pos = 0U; pos + sizeof(header) <= limit; pos++)
    {
        uint8_t index = 0U;

        while ((index < sizeof(header)) && (data[pos + index] == header[index]))
        {
            index++;
        }
        if (index == sizeof(header))
        {
            return 1U;
        }
    }
    return 0U;
}
