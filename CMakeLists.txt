cmake_minimum_required(VERSION 3.22)

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_ASM_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(ros_e01_baseline C ASM)

set(LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/src/link.ld")

add_executable(ros_e01.elf
    src/boot.S
    src/main.c
)

target_compile_options(ros_e01.elf PRIVATE
    -ffreestanding
    -nostdlib
    -fno-pie
    -fno-pic
    -mcpu=cortex-a72
    -mgeneral-regs-only
    -Wall
    -Wextra
    -Werror
    -O2
    -g
)

target_link_options(ros_e01.elf PRIVATE
    -nostdlib
    -no-pie
    -static
    -T "${LINKER_SCRIPT}"
    -Wl,-Map=${CMAKE_BINARY_DIR}/ros_e01.map
)

add_custom_command(TARGET ros_e01.elf POST_BUILD
    COMMAND aarch64-linux-gnu-objcopy -O binary $<TARGET_FILE:ros_e01.elf> ${CMAKE_BINARY_DIR}/ros_e01.bin
    COMMENT "Generating raw binary image ros_e01.bin"
)
