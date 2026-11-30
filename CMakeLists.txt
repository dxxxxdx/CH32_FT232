cmake_minimum_required(VERSION 3.15)

# 工具链必须在 project() 之前设置；按本机安装位置修改路径。
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# ============================= ↓↓↓ =============================
# 请修改下方路径：指定你自己的 WCH RISC-V GCC 工具链安装目录。
# 该目录下应有 bin/riscv32-wch-elf-gcc，不要填写 gcc 可执行文件本身。
set(TOOLCHAIN_PATH "/home/dxxdx/pub/RISC-V Embedded GCC15")
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================
# ============================= ↑↑↑ =============================




















set(CMAKE_C_COMPILER   "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-gcc" CACHE FILEPATH "C compiler" FORCE)
set(CMAKE_ASM_COMPILER "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-gcc" CACHE FILEPATH "ASM compiler" FORCE)

set(CMAKE_OBJCOPY "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-objcopy" CACHE FILEPATH "objcopy" FORCE)
set(CMAKE_OBJDUMP "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-objdump" CACHE FILEPATH "objdump" FORCE)
set(CMAKE_SIZE    "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-size" CACHE FILEPATH "size" FORCE)

set(CMAKE_AR     "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-gcc-ar" CACHE FILEPATH "ar" FORCE)
set(CMAKE_RANLIB "${TOOLCHAIN_PATH}/bin/riscv32-wch-elf-gcc-ranlib" CACHE FILEPATH "ranlib" FORCE)

if(NOT EXISTS "${CMAKE_C_COMPILER}")
    message(FATAL_ERROR "C compiler not found: ${CMAKE_C_COMPILER}")
endif()

if(NOT EXISTS "${CMAKE_OBJCOPY}")
    message(FATAL_ERROR "objcopy not found: ${CMAKE_OBJCOPY}")
endif()

project(CH32_FT232 C ASM)

message(STATUS "WCH toolchain = ${TOOLCHAIN_PATH}")

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# GUI 配置、生成头和链接脚本。
set(TARGET_NAME CH32_FT232)
set(LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Ld/Link.ld")
set(GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(FTDI_USB_SERIAL_HEADER "${GENERATED_INCLUDE_DIR}/ftdiUsbBuildSerial.h")

# 硬件需求只读取 GUI 保存的文件，旧板型/UART 缓存不能覆盖它。
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/loadUserConfig.cmake")
set(PINSELECT_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/userconfig.cmake")
pinselect_load_config("${PINSELECT_CONFIG_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/BSP/boardtype")
file(MAKE_DIRECTORY "${GENERATED_INCLUDE_DIR}")
set(USER_BOARD_HEADER "${GENERATED_INCLUDE_DIR}/userBoardConfig.h")
if(PINSELECT_MODE STREQUAL "CUSTOM")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/BSP/boardtype/UserBoardConfig.h.in"
            "${USER_BOARD_HEADER}" @ONLY)
else()
    # 切回预设时移除上一次的自定义头，当前引脚直接来自所选板型头。
    file(REMOVE "${USER_BOARD_HEADER}")
endif()
if(DEFINED BOARD_TYPE OR DEFINED UART_FORWARD_PORT_SELECT OR DEFINED UART_FORWARD_ENABLE)
    message(STATUS "Legacy board/UART options are ignored; hardware comes from userconfig.cmake")
endif()

option(RUN_LED_ENABLE "Enable the selected board's LED" ${PINSELECT_DEFAULT_RUN_LED_ENABLE})
option(JTAG_ACM_TRACE "Use CDC ACM exclusively for deferred JTAG diagnostics" OFF)
option(SPI_UART_SCREEN "Display UART RX on the ST7735S screen (requires UART forwarding)" ${PINSELECT_DEFAULT_SPI_UART_SCREEN})
# GUI 保存的明确选择优先于旧缓存；旧配置缺少这两项时仍兼容原命令行参数。
foreach(_feature IN ITEMS RUN_LED_ENABLE SPI_UART_SCREEN)
    if(NOT "${PINSELECT_${_feature}}" STREQUAL "")
        set(${_feature} "${PINSELECT_${_feature}}")
    endif()
endforeach()
set(UART_FORWARD_BUILD_ENABLED OFF)
if(PINSELECT_HAS_UART)
    set(UART_FORWARD_BUILD_ENABLED ON)
endif()
if(JTAG_ACM_TRACE)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/jtagTrace.c" OR
       NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/jtagTrace.h")
        message(FATAL_ERROR
                "JTAG_ACM_TRACE=ON requires diagnostics/jtagTrace.c and diagnostics/jtagTrace.h. "
                "Restore the diagnostic sources or set JTAG_ACM_TRACE=OFF.")
    endif()
    set(UART_FORWARD_BUILD_ENABLED OFF)
    message(STATUS "JTAG ACM trace = ON; CDC reserved for diagnostics")
endif()
# 屏幕依附 UART 转发；只向固件发布最终生效的 0/1，不改变用户保存的请求值。
set(SPI_UART_SCREEN_BUILD_ENABLED 0)
if(SPI_UART_SCREEN AND UART_FORWARD_BUILD_ENABLED)
    set(SPI_UART_SCREEN_BUILD_ENABLED 1)
endif()
if(RUN_LED_ENABLE AND NOT PINSELECT_HAS_RUN_LED)
    message(FATAL_ERROR "The selected configuration has no run LED; set RUN_LED_ENABLE=OFF")
endif()
message(STATUS "Final config file = ${PINSELECT_CONFIG_FILE}")
message(STATUS "Board preset = ${PINSELECT_MODE}")
message(STATUS "JTAG: TCK=${PINSELECT_TCK}, TMS=${PINSELECT_TMS}, TDI=${PINSELECT_TDI}, TDO=${PINSELECT_TDO}")
message(STATUS "UART route = ${PINSELECT_UART_DESCRIPTION}; forwarding=${UART_FORWARD_BUILD_ENABLED}; 115200 8N1")
message(STATUS "SPI_UART_SCREEN = ${SPI_UART_SCREEN_BUILD_ENABLED} (requested=${SPI_UART_SCREEN})")
message(STATUS "USB: DM=PA11, DP=PA12")
message(STATUS "Run LED = ${RUN_LED_ENABLE}; JTAG ACM trace = ${JTAG_ACM_TRACE}")
message(STATUS "FTDI USB serial timestamp = ${PINSELECT_USB_SERIAL_TIMESTAMP} (UTC); OFF uses a fixed serial")

if(NOT EXISTS "${LINKER_SCRIPT}")
    message(FATAL_ERROR "Linker script not found: ${LINKER_SCRIPT}")
endif()

# 保留原 MounRiver 工程的架构、优化和调试符号参数。
set(ARCH_FLAGS
        -march=rv32imacxw
        -mabi=ilp32
        -msmall-data-limit=8
)

set(COMMON_COMPILE_FLAGS
        ${ARCH_FLAGS}
        -msave-restore
        -fmax-errors=20
        -Og
        -fmessage-length=0
        -fsigned-char
        -ffunction-sections
        -fdata-sections
        -fno-common
        -Wunused
        -Wuninitialized
        -g3
)

set(COMMON_LINK_FLAGS
        ${COMMON_COMPILE_FLAGS}
        "-T${LINKER_SCRIPT}"
        -nostartfiles
        -Wl,--gc-sections
        "-Wl,-Map,${TARGET_NAME}.map"
        --specs=nano.specs
        --specs=nosys.specs
        -Wl,--print-memory-usage
)

# 只收集正式模块目录，新增的临时目录不会进入固件或头文件搜索路径。
file(GLOB PROJECT_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/LED/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/LED/Hook/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/boardtype/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/timebase/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/usb_bsp/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/usb_bsp/driver/src/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/jtag_core/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Core/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Debug/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Peripheral/src/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/User/*.c"
)
add_executable(${TARGET_NAME}
        main.c
        ${PROJECT_SOURCES}
        WCHLIB/Startup/startup_ch32v20x_D6.S
        BSP/boardtype/BoardConfig.h
        BSP/uart_forward/uartDma.h
)
if(UART_FORWARD_BUILD_ENABLED)
    target_sources(${TARGET_NAME} PRIVATE
            BSP/uart_forward/uartDma.c
            BSP/uart_forward/uartForwardService.c
    )
endif()
if(SPI_UART_SCREEN_BUILD_ENABLED)
    target_sources(${TARGET_NAME} PRIVATE
            BSP/SPI/ScreenBuffer.c
            BSP/SPI/ScreenBuffer.h
            BSP/SPI/st7735s.c
            BSP/SPI/st7735s_HW.c
            BSP/SPI/displayer.c
            BSP/SPI/ascii_font.c
    )
    target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/BSP/SPI")
endif()
if(JTAG_ACM_TRACE)
    target_sources(${TARGET_NAME} PRIVATE diagnostics/jtagTrace.c)
    target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics")
endif()

# 该 target 每次构建都检查串号；开启时间戳时使用秒级 UTC，关闭时使用固定值。
# descriptor object 显式依赖生成头，内容变化后必须重编并重新链接。
add_custom_target(ftdi_usb_serial_header ALL
        COMMAND "${CMAKE_COMMAND}"
        "-DOUTPUT_FILE=${FTDI_USB_SERIAL_HEADER}"
        "-DWITH_TIMESTAMP=${PINSELECT_USB_SERIAL_TIMESTAMP}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generateFtdiUsbSerial.cmake"
        BYPRODUCTS "${FTDI_USB_SERIAL_HEADER}"
        COMMENT "Generating build-time FTDI USB serial number..."
        VERBATIM
)
add_dependencies(${TARGET_NAME} ftdi_usb_serial_header)
set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/BSP/usb_bsp/ft232Descriptor.c"
        APPEND PROPERTY OBJECT_DEPENDS "${FTDI_USB_SERIAL_HEADER}")
if(JTAG_ACM_TRACE)
    set_property(SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/jtagTrace.c"
            APPEND PROPERTY OBJECT_DEPENDS "${FTDI_USB_SERIAL_HEADER}")
endif()

set_target_properties(${TARGET_NAME} PROPERTIES
        OUTPUT_NAME "${TARGET_NAME}"
        SUFFIX ".elf"
        LINK_DEPENDS "${LINKER_SCRIPT}"
)

# 头文件路径与模块目录对应，不再自动暴露整个仓库。
target_include_directories(${TARGET_NAME} PRIVATE
        "${GENERATED_INCLUDE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/LED"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/LED/Hook"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/boardtype"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/gpio_toggle"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/timebase"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/uart_forward"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/usb_bsp"
        "${CMAKE_CURRENT_SOURCE_DIR}/BSP/usb_bsp/driver/inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/jtag_core"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Peripheral/inc"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Debug"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/Core"
        "${CMAKE_CURRENT_SOURCE_DIR}/WCHLIB/User"
)

target_compile_definitions(${TARGET_NAME} PRIVATE
        CH32V20x_D6
        ${PINSELECT_BOARD_DEFINE}
        UART_FORWARD_ENABLED=$<BOOL:${UART_FORWARD_BUILD_ENABLED}>
        SPI_UART_SCREEN=${SPI_UART_SCREEN_BUILD_ENABLED}
        RUN_LED_ENABLED=$<BOOL:${RUN_LED_ENABLE}>
        JTAG_ACM_TRACE_ENABLED=$<BOOL:${JTAG_ACM_TRACE}>
)

target_compile_options(${TARGET_NAME} PRIVATE
        ${COMMON_COMPILE_FLAGS}
        $<$<COMPILE_LANGUAGE:ASM>:-x>
        $<$<COMPILE_LANGUAGE:ASM>:assembler-with-cpp>
)

target_link_options(${TARGET_NAME} PRIVATE
        ${COMMON_LINK_FLAGS}
)

# 构建产物保存在构建目录；默认额外复制 ELF 到项目根目录，供 IDE 下载。
option(COPY_ELF_TO_SOURCE "Copy built ELF back to the source directory" ON)
add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}"
        -O ihex
        "$<TARGET_FILE:${TARGET_NAME}>"
        "${TARGET_NAME}.hex"

        COMMAND /bin/sh -c
        "\"${CMAKE_OBJDUMP}\" --source --all-headers --demangle -M xw --line-numbers --wide \"$<TARGET_FILE:${TARGET_NAME}>\" > \"${TARGET_NAME}.lst\""

        COMMAND /bin/sh -c
        "\"${CMAKE_OBJDUMP}\" -S -d -M xw \"$<TARGET_FILE:${TARGET_NAME}>\" > \"${TARGET_NAME}.asm\""

        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating HEX/LST/ASM files and displaying memory usage..."
        VERBATIM
)

if(COPY_ELF_TO_SOURCE)
    add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy
            "$<TARGET_FILE:${TARGET_NAME}>"
            "${CMAKE_CURRENT_SOURCE_DIR}/${TARGET_NAME}.elf"
            COMMENT "Copying ELF to source directory..."
            VERBATIM
    )
endif()

# 链接后分析本次 ELF，报告放在构建目录；未安装 eanaly 时不影响正常构建。
find_program(EANALY_EXECUTABLE NAMES eanaly)
if(EANALY_EXECUTABLE)
    add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
            COMMAND "${EANALY_EXECUTABLE}" "$<TARGET_FILE:${TARGET_NAME}>"
            BYPRODUCTS
                "${CMAKE_CURRENT_BINARY_DIR}/elf_layout_output/sections.csv"
                "${CMAKE_CURRENT_BINARY_DIR}/elf_layout_output/symbols.csv"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            COMMENT "Analyzing ELF memory layout with eanaly..."
            VERBATIM
    )
endif()

# 保持 CH32_FT232 为 CLion 的直接构建目标，所有产物生成后再打印。
# 使用本次配置解析后的值，确保摘要与已编译宏一致，不在构建末尾重读文件。
add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E echo ""
        COMMAND "${CMAKE_COMMAND}" -E echo "========== 最终固件配置 =========="
        COMMAND "${CMAKE_COMMAND}" -E echo "板型: ${PINSELECT_MODE}"
        COMMAND "${CMAKE_COMMAND}" -E echo
            "JTAG: TCK=${PINSELECT_TCK}  TMS=${PINSELECT_TMS}  TDI=${PINSELECT_TDI}  TDO=${PINSELECT_TDO}"
        COMMAND "${CMAKE_COMMAND}" -E echo
            "UART: ${PINSELECT_UART_DESCRIPTION} | 转发=${UART_FORWARD_BUILD_ENABLED} | 115200 8N1"
        COMMAND "${CMAKE_COMMAND}" -E echo "SPI UART 屏幕: ${SPI_UART_SCREEN_BUILD_ENABLED}"
        COMMAND "${CMAKE_COMMAND}" -E echo "USB: DM=PA11  DP=PA12"
        COMMAND "${CMAKE_COMMAND}" -E echo "USB 串号时间戳=${PINSELECT_USB_SERIAL_TIMESTAMP}（UTC）"
        COMMAND "${CMAKE_COMMAND}" -E echo
            "运行灯=${RUN_LED_ENABLE}  ACM调试=${JTAG_ACM_TRACE}"
        COMMAND "${CMAKE_COMMAND}" -E echo "配置文件: ${PINSELECT_CONFIG_FILE}"
        COMMAND "${CMAKE_COMMAND}" -E echo "固件: $<TARGET_FILE:${TARGET_NAME}>"
        COMMAND "${CMAKE_COMMAND}" -E echo "=================================="
        COMMENT "Printing final firmware pin configuration..."
        VERBATIM
)
