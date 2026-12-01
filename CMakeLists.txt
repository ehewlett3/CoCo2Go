cmake_minimum_required(VERSION 3.16)

set(COCO2GO_TARGET "PICO" CACHE STRING "Build target: PICO or HOST")

if(COCO2GO_TARGET STREQUAL "PICO")
    # Default to workspace-local Pico SDK & Arm GNU Toolchain if not externally provided
    if(NOT DEFINED ENV{PICO_SDK_PATH} AND NOT DEFINED PICO_SDK_PATH)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/pico-sdk")
            set(PICO_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.deps/pico-sdk" CACHE PATH "")
        endif()
    endif()
    if(NOT DEFINED PICO_TOOLCHAIN_PATH)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.deps/arm-toolchain")
            set(PICO_TOOLCHAIN_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.deps/arm-toolchain" CACHE PATH "")
        endif()
    endif()

    set(PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/boards" CACHE PATH "")
    set(PICO_BOARD "waveshare_rp2350_touch_lcd_28" CACHE STRING "")
    set(PICO_PLATFORM "rp2350-arm-s" CACHE STRING "")

    include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)
endif()

project(coco2go C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Shared CoCo 1/2 emulator core + portrait touch UI sources
set(COCO2GO_CORE_SRCS
    third_party/xroar/mc6809.c
    third_party/xroar/font-6847.c
    third_party/xroar/font-6847t1.c
    third_party/xroar/shim/xroar_mc6809_glue.c
    src/core/key_matrix.c
    src/core/usb_hid_coco.c
    src/core/imu_orient.c
    src/core/touch_io.c
    src/core/audio_coco.c
    src/core/vdg_mc6847.c
    src/core/cassette.c
    src/core/fdc_wd1793.c
    src/core/flash_fs.c
    src/core/coco_machine.c
    src/ui/video_scaler.c
    src/ui/keyboard.c
    src/ui/osd_menu.c
)

set(COCO2GO_INC_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/hal
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/xroar/shim
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/xroar
)

if(COCO2GO_TARGET STREQUAL "HOST")
    enable_testing()

    add_library(coco2go_core STATIC
        ${COCO2GO_CORE_SRCS}
        src/platform/host/hal_host_headless.c
    )
    target_include_directories(coco2go_core PUBLIC ${COCO2GO_INC_DIRS})
    target_compile_definitions(coco2go_core PUBLIC COCO2GO_TARGET_HOST=1)
    target_compile_options(coco2go_core PRIVATE -Wall -Wextra -Werror)
    # Upstream XRoar code uses a couple of benign idiomatic patterns
    set_source_files_properties(third_party/xroar/mc6809.c PROPERTIES
        COMPILE_FLAGS "-Wno-unused-parameter -Wno-sign-compare")

    foreach(t test_6809_diag test_keyboard_matrix test_touch_viewport test_touch_e2e test_vdg_render)
        add_executable(${t} tests/${t}.c)
        target_link_libraries(${t} PRIVATE coco2go_core)
        target_compile_options(${t} PRIVATE -Wall -Wextra -Werror)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()

else()
    pico_sdk_init()

    # FatFs SDIO/SPI library (RP2350-compatible, from Waveshare official BSP)
    add_subdirectory(third_party/fatfs/src build_fatfs)

    add_executable(coco2go
        ${COCO2GO_CORE_SRCS}
        src/main.c
        src/platform/pico/hal_display_pico.c
        src/platform/pico/hal_touch_pico.c
        src/platform/pico/hal_audio_pico.c
        src/platform/pico/hal_storage_pico.c
        src/platform/pico/hal_system_pico.c
        src/platform/pico/hal_usb_pico.c
        src/platform/pico/hal_imu_pico.c
    )

    pico_generate_pio_header(coco2go ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico/i2s_out.pio)

    target_include_directories(coco2go PRIVATE
        ${COCO2GO_INC_DIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/pico
    )
    target_compile_definitions(coco2go PRIVATE
        COCO2GO_TARGET_PICO=1
        PICO_STACK_SIZE=0x1000
        PICO_CORE1_STACK_SIZE=0x1000
    )
    target_compile_options(coco2go PRIVATE -O2 -Wall -Wextra)
    set_source_files_properties(third_party/xroar/mc6809.c PROPERTIES
        COMPILE_FLAGS "-O3 -Wno-unused-parameter -Wno-sign-compare")

    target_link_libraries(coco2go PRIVATE
        pico_stdlib
        pico_multicore
        pico_unique_id
        tinyusb_device
        tinyusb_host
        hardware_adc
        hardware_spi
        hardware_dma
        hardware_i2c
        hardware_pwm
        hardware_pio
        hardware_clocks
        no-OS-FatFS-SD-SDIO-SPI-RPi-Pico
    )

    # Dual-role USB (Device CDC+picotool <-> Host HID Keyboard) is managed by hal_usb_pico.c
    pico_enable_stdio_usb(coco2go 0)
    pico_enable_stdio_uart(coco2go 0)

    pico_add_extra_outputs(coco2go)
endif()
