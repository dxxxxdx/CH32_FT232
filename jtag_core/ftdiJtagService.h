#ifndef CH32_FT232_FTDI_JTAG_SERVICE_H
#define CH32_FT232_FTDI_JTAG_SERVICE_H

#include <stdint.h>

#include "jtagManager.h"
#include "ft232JtagStream.h"

typedef struct
{
    const Ft232JtagStream *stream;
    const JTAGManager *jtag;
} FtdiJtagServiceConfig;

typedef struct
{
    uint8_t seen_bus_reset;
    uint8_t seen_sio_reset;
    uint8_t seen_host_rx_purge;
    uint8_t seen_host_tx_purge;
    volatile uint8_t last_result;
    volatile uint8_t sticky_fault;
    /* 解析故障阻止再次执行，直到主机 reset；USB 收集相位归 stream 所有。 */
    uint8_t parser_fault;
} FtdiJtagServiceState;

_Static_assert(sizeof(FtdiJtagServiceState) <= 12U,
               "FTDI JTAG bridge state exceeds its static RAM budget");

typedef struct
{
    const FtdiJtagServiceConfig *const config;
    FtdiJtagServiceState *const state;
} FtdiJtagService;

#define FTDI_JTAG_SERVICE_FLASH __attribute__((section(".rodata.ftdi_jtag")))

/* USB 交付完整批次后才执行解析；整批 GPIO 输出不通过预算切断。 */
#define FTDI_JTAG_SERVICE_DEFINE(name, stream_object, jtag_object)              \
    static const FtdiJtagServiceConfig name##_config FTDI_JTAG_SERVICE_FLASH = { \
        .stream = &(stream_object),                                            \
        .jtag = &(jtag_object)                                                 \
    };                                                                        \
    static FtdiJtagServiceState name##_state;                                   \
    static const FtdiJtagService name FTDI_JTAG_SERVICE_FLASH = {                \
        .config = &name##_config,                                              \
        .state = &name##_state                                                 \
    }

typedef enum
{
    FTDI_JTAG_SERVICE_IDLE = 0,
    FTDI_JTAG_SERVICE_PROGRESS,
    FTDI_JTAG_SERVICE_WAIT_CONFIGURATION,
    FTDI_JTAG_SERVICE_BACKPRESSURE,
    FTDI_JTAG_SERVICE_PORT_RX_LENGTH_FAULT,
    FTDI_JTAG_SERVICE_PORT_RX_OVERWRITE_FAULT,
    FTDI_JTAG_SERVICE_TX_OVERFLOW,
    FTDI_JTAG_SERVICE_SEQUENCE_FAULT
} FtdiJtagServiceResult;

/* 复位内核、记录事件基线并开启数据流；在 GPIO 就绪后、进入主循环前调用。 */
void FtdiJtagService_Init(const FtdiJtagService *self);
/* 执行一轮收发和整批解析，返回进展、等待原因或故障，并恢复原中断状态。 */
FtdiJtagServiceResult FtdiJtagService_Service(const FtdiJtagService *self);

/* 默认静态实例由本模块装配，main 只保留启动和轮询顺序。 */
/* 启动默认实例，初始化时序与上方 Init 接口相同。 */
void FtdiJtagService0_Init(void);
/* 轮询默认实例，记录最近结果和故障，并执行约定的异常处理。 */
void FtdiJtagService0_Poll(void);
/* 返回最近一次 Poll 的结果；仅读取，不推进服务。 */
FtdiJtagServiceResult FtdiJtagService0_LastResult(void);

#endif /* CH32_FT232_FTDI_JTAG_SERVICE_H */
