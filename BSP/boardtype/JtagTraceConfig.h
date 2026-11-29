#ifndef CH32_JTAG_TRACE_CONFIG_H
#define CH32_JTAG_TRACE_CONFIG_H

/* CMake 可显式开启；独立编译时默认关闭，不依赖 GUI 目录。 */
#ifndef JTAG_ACM_TRACE_ENABLED
#define JTAG_ACM_TRACE_ENABLED (0U)
#endif

#endif
