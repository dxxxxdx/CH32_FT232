#include "ftdiJtagService.h"
#include "JtagGpioInterrupt.h"
#include "jtagTrace.h"

static FtdiJtagServiceResult ftdi_jtag_handle_events(const FtdiJtagService *self);
static FtdiJtagServiceResult ftdi_jtag_service_locked(const FtdiJtagService *self);

FTDI_JTAG_SERVICE_DEFINE(ftdi_jtag_service, Ft232JtagStream0, JTAGManager0);

/* 初始化编译期绑定的默认实例，供 main 在 GPIO 和 USB 初始化后启动服务。 */
void FtdiJtagService0_Init(void)
{
    FtdiJtagService_Init(&ftdi_jtag_service);
}

/* 推进默认实例并保存本轮结果、锁存故障；解析错误等待主机复位，
 * 不可能合法发生的 USB 邮箱错误按构建配置保留诊断或触发异常。
 */
void FtdiJtagService0_Poll(void)
{
    const FtdiJtagServiceResult result =
        FtdiJtagService_Service(&ftdi_jtag_service);

    ftdi_jtag_service.state->last_result = (uint8_t)result;
    if (result >= FTDI_JTAG_SERVICE_PORT_RX_LENGTH_FAULT)
    {
        ftdi_jtag_service.state->sticky_fault = (uint8_t)result;
        JtagTrace_Fault(&JtagTrace0, (uint8_t)result);
    }

    switch (result)
    {
    case FTDI_JTAG_SERVICE_IDLE:
    case FTDI_JTAG_SERVICE_PROGRESS:
    case FTDI_JTAG_SERVICE_WAIT_CONFIGURATION:
    case FTDI_JTAG_SERVICE_BACKPRESSURE:
    case FTDI_JTAG_SERVICE_TX_OVERFLOW:
    case FTDI_JTAG_SERVICE_SEQUENCE_FAULT:
        /* 外部 MPSSE/transfer 错误保持明确状态，等待主机 reset 重新同步。 */
        break;
    case FTDI_JTAG_SERVICE_PORT_RX_LENGTH_FAULT:
    case FTDI_JTAG_SERVICE_PORT_RX_OVERWRITE_FAULT:
#if JTAG_ACM_TRACE_ENABLED
        /* 诊断构建保留故障且停止本轮服务，让主循环有机会输出故障日志。 */
        break;
#endif
    default:
        /* 64 字节 USB 邮箱不可能合法地产生这两种结果。 */
        __builtin_trap();
    }
}

/* 读取最近一次 Poll 保存的结果，不执行收发，也不刷新实时状态。 */
FtdiJtagServiceResult FtdiJtagService0_LastResult(void)
{
    return (FtdiJtagServiceResult)ftdi_jtag_service.state->last_result;
}

/* 复位解析器和队列，记录当前 reset/purge 序号，再启动 USB 数据流；
 * 对象连接已静态装配，这里只初始化运行状态，不重新绑定外设。
 */
void FtdiJtagService_Init(const FtdiJtagService *const self)
{
    Ft232UsbdEvents events;

    JTAGManager_Init(self->config->jtag);
    Ft232Usbd_GetEvents(self->config->stream->usb, &events);
    self->state->seen_bus_reset = events.bus_reset;
    self->state->seen_sio_reset = events.sio_reset;
    self->state->seen_host_rx_purge = events.host_rx_purge;
    self->state->seen_host_tx_purge = events.host_tx_purge;
    self->state->last_result = FTDI_JTAG_SERVICE_IDLE;
    self->state->sticky_fault = FTDI_JTAG_SERVICE_IDLE;
    self->state->parser_fault = JTAG_SERVICE_IDLE;
    Ft232JtagStream_Init(self->config->stream);
}

/* 在保存、恢复原中断状态的临界区内执行一轮服务，返回进展或明确故障；
 * 整批解析和 GPIO 输出都在同一临界区内，避免 USB 事件插入事务中间。
 */
FtdiJtagServiceResult FtdiJtagService_Service(const FtdiJtagService *const self)
{
    const uint32_t irq_token = JtagGpioInterrupt_Save();
    const FtdiJtagServiceResult result = ftdi_jtag_service_locked(self);

    JtagGpioInterrupt_Restore(irq_token);
    return result;
}

/* 已进入临界区后，依次处理事件、接收批次、执行解析和发送回复；
 * 批次仍在收集时不调用解析器，解析故障锁存后只等待主机复位恢复。
 */
static FtdiJtagServiceResult ftdi_jtag_service_locked(const FtdiJtagService *const self)
{
    FtdiJtagServiceResult result = ftdi_jtag_handle_events(self);
    Ft232JtagRxResult rx_result;
    Ft232JtagTxResult tx_result;

    if (result != FTDI_JTAG_SERVICE_IDLE)
    {
        return result;
    }
    if (Ft232Usbd_IsConfigured(self->config->stream->usb) == 0U)
    {
        return FTDI_JTAG_SERVICE_WAIT_CONFIGURATION;
    }
    if (self->state->parser_fault == JTAG_SERVICE_TX_OVERFLOW)
    {
        return FTDI_JTAG_SERVICE_TX_OVERFLOW;
    }
    if (self->state->parser_fault == JTAG_SERVICE_SEQUENCE_FAULT)
    {
        return FTDI_JTAG_SERVICE_SEQUENCE_FAULT;
    }

    /* BL702 收到 OUT 后先执行，received 为真时连真实回复也不向 IN 提交。
     * 锁覆盖事件检查、邮箱搬运、整批 GPIO 和发送决策，避免 reset/新 OUT
     * 在判断与提交之间插入。收集等待时每次只搬一个包，立即恢复中断。
     */
    rx_result = Ft232JtagStream_Receive(self->config->stream, self->config->jtag);
    if (rx_result == FT232_JTAG_RX_PROGRESS)
    {
        return FTDI_JTAG_SERVICE_PROGRESS;
    }
    if ((rx_result == FT232_JTAG_RX_READY) || (rx_result == FT232_JTAG_RX_BATCH_FULL))
    {
#if JTAG_ACM_TRACE_ENABLED
        const uint16_t batch_length = JTAGManager_RxUsed(self->config->jtag);
#endif
        const JtagServiceResult manager_result = JTAGManager_Service(self->config->jtag);
        JtagTrace_Batch(&JtagTrace0, batch_length, (uint8_t)manager_result);

        if (manager_result == JTAG_SERVICE_TX_OVERFLOW)
        {
            self->state->parser_fault = (uint8_t)manager_result;
            return FTDI_JTAG_SERVICE_TX_OVERFLOW;
        }
        if (manager_result == JTAG_SERVICE_SEQUENCE_FAULT)
        {
            self->state->parser_fault = (uint8_t)manager_result;
            return FTDI_JTAG_SERVICE_SEQUENCE_FAULT;
        }
        /* 包内没有预算让出。最后一个邮箱直到整个批次执行完才释放并重开
         * EP2；中途缺命令后缀只保留解析相位，与 BL702 的跨包状态一致。
         */
        Ft232JtagStream_BatchComplete(self->config->stream, rx_result);
        if (rx_result == FT232_JTAG_RX_BATCH_FULL)
        {
            /* 与 BL702 容量分支一样，触发执行的下一包尚未并入当前批次。
             * 保留这个 USB 邮箱，下一轮从新批次接收它，不能当旧包丢掉。
             */
            return FTDI_JTAG_SERVICE_PROGRESS;
        }
    }

    tx_result = Ft232JtagStream_Transmit(self->config->stream, self->config->jtag);
    if ((rx_result == FT232_JTAG_RX_READY) || (tx_result == FT232_JTAG_TX_PROGRESS))
    {
        return FTDI_JTAG_SERVICE_PROGRESS;
    }
    return (tx_result == FT232_JTAG_TX_WAIT)
               ? FTDI_JTAG_SERVICE_BACKPRESSURE : FTDI_JTAG_SERVICE_IDLE;
}

/* 优先转换 USB 邮箱故障；发现 reset/purge 序号变化时清除旧队列、
 * 解析进度和 USB 收集相位，再确认事件，避免旧半条命令混入新事务。
 */
static FtdiJtagServiceResult ftdi_jtag_handle_events(const FtdiJtagService *const self)
{
    Ft232UsbdEvents events;

    Ft232Usbd_GetEvents(self->config->stream->usb, &events);
    if (events.fault == FT232_USBD_FAULT_OUT_LENGTH)
    {
        return FTDI_JTAG_SERVICE_PORT_RX_LENGTH_FAULT;
    }
    if (events.fault == FT232_USBD_FAULT_OUT_OVERWRITE)
    {
        return FTDI_JTAG_SERVICE_PORT_RX_OVERWRITE_FAULT;
    }
    if (events.fault != FT232_USBD_FAULT_NONE)
    {
        __builtin_trap();
    }

    /* BL702 对通道 A 的 SIO_RESET、PURGE_RX、PURGE_TX 均执行
     * jtag_mpsse_reset，清 RX/TX、半条命令与 DR32 暂存。
     */
    if ((events.bus_reset != self->state->seen_bus_reset) ||
        (events.sio_reset != self->state->seen_sio_reset) ||
        (events.host_rx_purge != self->state->seen_host_rx_purge) ||
        (events.host_tx_purge != self->state->seen_host_tx_purge))
    {
        JTAGManager_Reset(self->config->jtag);
        JtagTrace_Reset(&JtagTrace0, ((uint32_t)events.bus_reset << 24U) |
                        ((uint32_t)events.sio_reset << 16U) |
                        ((uint32_t)events.host_rx_purge << 8U) | events.host_tx_purge);
        self->state->parser_fault = JTAG_SERVICE_IDLE;
        Ft232JtagStream_Reset(self->config->stream);
        self->state->seen_bus_reset = events.bus_reset;
        self->state->seen_sio_reset = events.sio_reset;
        self->state->seen_host_rx_purge = events.host_rx_purge;
        self->state->seen_host_tx_purge = events.host_tx_purge;
        return FTDI_JTAG_SERVICE_PROGRESS;
    }
    return FTDI_JTAG_SERVICE_IDLE;
}
