# 生成 FTDI USB 序列号后缀头，按配置选择构建时间或固定值
# =============================================================================
# 被 CMakeLists.txt 的 ftdi_usb_serial_header 目标以 -P 脚本模式调用：
#
#   cmake -DOUTPUT_FILE=<...>/generated/ftdiUsbBuildSerial.h -DWITH_TIMESTAMP=ON \
#         -P cmake/generateFtdiUsbSerial.cmake
#
# 产出（供 usb_bsp/ft232Descriptor.c 使用）：
#
#   #define FTDI_USB_BUILD_SERIAL_SUFFIX_LENGTH 12
#   #define FTDI_USB_BUILD_SERIAL_SUFFIX_UTF16 \
#       0x32U, 0x00U, 0x36U, 0x00U, ... （共 24 字节）
#
# 契约（与 ft232Descriptor.h / ft232Descriptor.c 的静态断言绑定）：
#   - 描述符正文是 'BL702_FTDI_' 的 UTF-16LE（11 字符 = 22 字节）；
#   - 加上 12 字符 = 24 字节的后缀，再加 2 字节 bLength/bDescriptorType，
#     合计 FTDI_USB_SERIAL_DESC_SIZE = 48；
#   - ft232Descriptor.c 末尾的 _Static_assert 会用 SUFFIX_LENGTH 复核这个等式。
#   所以后缀**必须正好 12 字符**，两个宏必须同时发布、且长度一致。
#
# 设计取舍：
#   1. 用 UTC，不用本地时区——构建机换时区不该改变序列号。
#   2. 关闭时间戳时使用 12 个零，保持描述符长度；内容未变则不重写头文件，
#      避免固定串号也导致描述符重新编译。
#   3. 只有秒级分辨率（12 位放不下纳秒）。同一秒内连续构建两次会得到相同
#      序列号，这是刻意接受的限制；换固件时多等一秒即可。
#   4. 格式串里每一项都用固定宽度（%y/%m/%d/%H/%M/%S 都是 2 位），
#      长度在下面被断言为 12；换格式串会在这里先报错，而不是等到链接期。
# =============================================================================

if(NOT DEFINED OUTPUT_FILE OR OUTPUT_FILE STREQUAL "")
    message(FATAL_ERROR "generateFtdiUsbSerial.cmake: 必须传入 -DOUTPUT_FILE=<path>")
endif()

# 直接调用脚本且不传开关时，保留原来的时间戳行为。
if(NOT DEFINED WITH_TIMESTAMP)
    set(WITH_TIMESTAMP "ON")
endif()
if(NOT WITH_TIMESTAMP MATCHES "^(ON|OFF)$")
    message(FATAL_ERROR "generateFtdiUsbSerial.cmake: WITH_TIMESTAMP 必须是 ON 或 OFF")
endif()

set(SERIAL_CHARS 12)
if(WITH_TIMESTAMP STREQUAL "ON")
    # %y%m%d%H%M%S 正好 12 位；%Y 会变成 14 位，破坏描述符长度。
    string(TIMESTAMP SERIAL_SUFFIX "%y%m%d%H%M%S" UTC)
    if(NOT SERIAL_SUFFIX)
        message(FATAL_ERROR "generateFtdiUsbSerial.cmake: 无法生成 UTC 时间戳")
    endif()
    set(SERIAL_DESCRIPTION "构建时间（UTC）：${SERIAL_SUFFIX}")
else()
    set(SERIAL_SUFFIX "000000000000")
    set(SERIAL_DESCRIPTION "构建时间戳已关闭，使用固定 USB 串号。")
endif()
string(LENGTH "${SERIAL_SUFFIX}" SUFFIX_LENGTH)
if(NOT SUFFIX_LENGTH EQUAL SERIAL_CHARS)
    message(FATAL_ERROR
        "generateFtdiUsbSerial.cmake: 串号后缀 '${SERIAL_SUFFIX}' "
        "长度为 ${SUFFIX_LENGTH}，预期 ${SERIAL_CHARS}；"
        "长度变化会破坏 FTDI_USB_SERIAL_DESC_SIZE 契约")
endif()

# 数字字符 -> UTF-16LE 字节对，直接查表。时间戳只可能是数字，查不到即为异常。
set(DIGIT_UTF16
    "0x30U, 0x00U" "0x31U, 0x00U" "0x32U, 0x00U" "0x33U, 0x00U" "0x34U, 0x00U"
    "0x35U, 0x00U" "0x36U, 0x00U" "0x37U, 0x00U" "0x38U, 0x00U" "0x39U, 0x00U")

set(UTF16_BYTES "")
set(INDEX 0)
while(INDEX LESS SERIAL_CHARS)
    string(SUBSTRING "${SERIAL_SUFFIX}" ${INDEX} 1 CHAR)
    if(NOT CHAR MATCHES "^[0-9]$")
        message(FATAL_ERROR
            "generateFtdiUsbSerial.cmake: 时间戳里出现非数字字符 '${CHAR}'")
    endif()
    list(GET DIGIT_UTF16 ${CHAR} BYTE_PAIR)
    # 每一行都要自带续行反斜杠。少一个反斜杠，宏就会提前结束，后面几行会
    # 变成裸的十六进制常量，编译器报 "expected identifier or '('"。
    # 这里用 \\\\n 让 file(WRITE) 得到"反斜杠 + 换行"。
    string(APPEND UTF16_BYTES "    ${BYTE_PAIR},\\\n")
    math(EXPR INDEX "${INDEX} + 1")
endwhile()

set(HEADER_CONTENT
"/*
 * 本文件由 cmake/generateFtdiUsbSerial.cmake 自动生成，内容变化时更新。
 * 不要手工编辑，也不要提交进仓库。
 *
 * ${SERIAL_DESCRIPTION}
 * 用途：拼接 FtdiUsbSerialDescriptor 里 'BL702_FTDI_' 之后的 ${SERIAL_CHARS} 字符后缀。
 */
#ifndef CH32_FT232_FTDI_USB_BUILD_SERIAL_H
#define CH32_FT232_FTDI_USB_BUILD_SERIAL_H

/* 后缀字符数。ft232Descriptor.c 的静态断言用它复核描述符总长。 */
#define FTDI_USB_BUILD_SERIAL_SUFFIX_LENGTH ${SERIAL_CHARS}
#define FTDI_USB_BUILD_SERIAL_ASCII \"BL702_FTDI_${SERIAL_SUFFIX}\"

/* ${SERIAL_CHARS} 个 UTF-16LE 字符 = ${SERIAL_CHARS} * 2 字节，正好补足 FTDI_USB_SERIAL_DESC_SIZE(48)。 */
#define FTDI_USB_BUILD_SERIAL_SUFFIX_UTF16 \\
${UTF16_BYTES}
#endif /* CH32_FT232_FTDI_USB_BUILD_SERIAL_H */
")

if(EXISTS "${OUTPUT_FILE}")
    file(READ "${OUTPUT_FILE}" PREVIOUS_CONTENT)
endif()
if(NOT EXISTS "${OUTPUT_FILE}" OR NOT PREVIOUS_CONTENT STREQUAL HEADER_CONTENT)
    file(WRITE "${OUTPUT_FILE}" "${HEADER_CONTENT}")
endif()

message(STATUS "FTDI USB 序列号：BL702_FTDI_${SERIAL_SUFFIX}；时间戳=${WITH_TIMESTAMP}")
