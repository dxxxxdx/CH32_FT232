#ifndef CH32_FT232_JTAG_TRACE_GATE_H
#define CH32_FT232_JTAG_TRACE_GATE_H

#include "boardtype/JtagTraceConfig.h"

#if JTAG_ACM_TRACE_ENABLED
#include "../diagnostics/jtagTrace.h"
#else
/* 发布目录可以不带诊断源码；关闭时不求值参数，也不占用 RAM 或执行时间。 */
#define JtagTrace_Init(...)        ((void)0)
#define JtagTrace_Poll(...)        ((void)0)
#define JtagTrace_Fault(...)       ((void)0)
#define JtagTrace_Batch(...)       ((void)0)
#define JtagTrace_Reset(...)       ((void)0)
#define JtagTrace_Rx(...)          ((void)0)
#define JtagTrace_Shift(...)       ((void)0)
#define JtagTrace_Program(...)     ((void)0)
#define JtagTrace_EraseBegin(...)  ((void)0)
#define JtagTrace_EraseDone(...)   ((void)0)
#define JtagTrace_ProgramIdle(...) ((void)0)
#endif

#endif /* CH32_FT232_JTAG_TRACE_GATE_H */
