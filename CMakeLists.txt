cmake_minimum_required(VERSION 3.24)
project(Sampler LANGUAGES C ASM)
include(FetchContent)

FetchContent_Declare(hal URL https://codeload.github.com/STMicroelectronics/stm32f4xx_hal_driver/tar.gz/c2e1406d7ea4b73aa42b98ddeb75a8670b1a5a16)
FetchContent_Declare(device URL https://codeload.github.com/STMicroelectronics/cmsis_device_f4/tar.gz/5f41fb29d22773896c780052bf61e47fc924d524)
FetchContent_Declare(cmsis URL https://codeload.github.com/ARM-software/CMSIS_5/tar.gz/2b7495b8535bdcb306dac29b9ded4cfb679d7e5c)
FetchContent_Declare(freertos URL https://codeload.github.com/FreeRTOS/FreeRTOS-Kernel/tar.gz/dbf70559b27d39c1fdb68dfb9a32140b6a6777a0
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(hal device cmsis freertos)

set(SAMPLE_HZ 1000 CACHE STRING "ADC sample rate")
set(UART_BAUD 115200 CACHE STRING "USART2 baud rate")
set(STALL_AFTER_FRAMES 0 CACHE STRING "Suspend UART task after this many frames")
option(POLLING "Take samples in an RTOS task for comparison" OFF)
set(hal_modules hal hal_adc hal_adc_ex hal_dma hal_gpio hal_rcc hal_cortex hal_tim hal_tim_ex hal_uart hal_iwdg)
set(hal_sources)
foreach(module IN LISTS hal_modules)
    list(APPEND hal_sources "${hal_SOURCE_DIR}/Src/stm32f4xx_${module}.c")
endforeach()

set(port "${freertos_SOURCE_DIR}/portable/GCC/ARM_CM4F")
add_executable(sampler
    src/firmware.c src/frame.c
    ${hal_sources}
    "${device_SOURCE_DIR}/Source/Templates/system_stm32f4xx.c"
    "${device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32f446xx.s"
    "${freertos_SOURCE_DIR}/tasks.c" "${freertos_SOURCE_DIR}/queue.c"
    "${freertos_SOURCE_DIR}/list.c" "${port}/port.c"
    "${freertos_SOURCE_DIR}/portable/MemMang/heap_4.c")
target_include_directories(sampler PRIVATE
    src "${hal_SOURCE_DIR}/Inc" "${device_SOURCE_DIR}/Include"
    "${cmsis_SOURCE_DIR}/CMSIS/Core/Include" "${freertos_SOURCE_DIR}/include" "${port}")
target_compile_features(sampler PRIVATE c_std_11)
target_compile_definitions(sampler PRIVATE STM32F446xx USE_HAL_DRIVER SAMPLE_HZ=${SAMPLE_HZ}
    UART_BAUD=${UART_BAUD} STALL_AFTER_FRAMES=${STALL_AFTER_FRAMES} POLLING=$<BOOL:${POLLING}>)
set(cpu -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
target_compile_options(sampler PRIVATE ${cpu} -ffunction-sections -fdata-sections -Os)
target_link_options(sampler PRIVATE ${cpu} --specs=nano.specs --specs=nosys.specs
    "-T${CMAKE_CURRENT_SOURCE_DIR}/cmake/stm32f446re.ld" -Wl,--gc-sections -Wl,--print-memory-usage)
set_target_properties(sampler PROPERTIES SUFFIX .elf)
