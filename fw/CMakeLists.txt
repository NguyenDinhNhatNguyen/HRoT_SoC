cmake_minimum_required(VERSION 3.15)

# The toolchain must be set BEFORE project(), otherwise CMake probes the host compiler
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv)

set(TOOLCHAIN_PREFIX "riscv64-unknown-elf-" CACHE STRING "RISC-V toolchain prefix")
set(CMAKE_C_COMPILER   "${TOOLCHAIN_PREFIX}gcc")
set(CMAKE_ASM_COMPILER "${TOOLCHAIN_PREFIX}gcc")
# No default libc/crt: only try-compile a static library when probing the compiler
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(HRoT_Firmware C ASM)

set(OBJCOPY "${TOOLCHAIN_PREFIX}objcopy")
set(OBJDUMP "${TOOLCHAIN_PREFIX}objdump")

set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/linker.ld)
set(RAM_BASE 0x10000000)   # must match the RAM ORIGIN in linker.ld

# -flto: link-time optimisation keeps the Secure Boot firmware well below the Boot ROM (8 KB until M9, 16 KB since)
# (4028 bytes without it once the Boot_Verifier step was added, 3384 with it, 04/11)
add_compile_options(-march=rv32i -mabi=ilp32 -Os -flto -ffreestanding
                    -fno-tree-loop-distribute-patterns
                    -ffunction-sections -fdata-sections -Wall -Wextra)
add_link_options(-march=rv32i -mabi=ilp32 -Os -flto -nostdlib -nostartfiles -Wl,--gc-sections)

# rom_image.py signs the App image (HMAC tag, P-25) and pads the Boot ROM image
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ROM_IMAGE ${CMAKE_CURRENT_SOURCE_DIR}/tools/rom_image.py)

# SHA-256 HAL, HMAC-SHA256 (P-35) and Ascon-AEAD128 (P-36): static library of the Secure firmware.
# A static library only links what is called, so Ascon adds nothing until the Mailbox protocol uses it
add_library(hal_sha256 STATIC hal/sha256_hal.c hal/hmac_sha256.c hal/ascon_aead.c)
target_include_directories(hal_sha256 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/hal)

# UART driver (P-11): both worlds (UART0, UART1). GPIO driver (P-11): App world only since N-45 (GPIO1).
# WDT driver: Secure world only. Mailbox driver (P-16) and the Ascon mailbox frames (mbox_proto.c, I-10): both worlds.
add_library(hal_drivers STATIC hal/uart.c hal/gpio.c hal/mailbox.c hal/mbox_proto.c hal/wdt.c hal/spi.c)
target_include_directories(hal_drivers PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/hal)

# Firmware Secure Boot (Master Core)
add_executable(secure_boot.elf
    startup/crt0.S
    secure_boot/main.c
    secure_boot/secure_boot.c
    secure_boot/mbox_service.c
)
target_include_directories(secure_boot.elf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/secure_boot)
# Anti-rollback floor built into the Secure ROM (fw/hal/fw_image.h): an App image whose header version is
# below it is refused. cmake -S fw -B fw/build -DFW_MIN_VERSION=2 with the default APP_VERSION 1 locks the App
set(FW_MIN_VERSION 1 CACHE STRING "Lowest App image version the Secure Boot firmware accepts")
target_compile_definitions(secure_boot.elf PRIVATE FW_IMAGE_MIN_VERSION=${FW_MIN_VERSION}u)
# libgcc provides __mulsi3/__divsi3... when C code multiplies or divides (rv32i has no M)
target_link_libraries(secure_boot.elf PRIVATE hal_sha256 hal_drivers gcc)
target_link_options(secure_boot.elf PRIVATE -T ${LINKER_SCRIPT} -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/firmware.map)
set_target_properties(secure_boot.elf PROPERTIES LINK_DEPENDS ${LINKER_SCRIPT})

# Output files for simulation / FPGA ($readmemh into a 32-bit word array):
#   firmware.bin      : .text and .rodata
#   firmware_code.hex : .text and .rodata, word 0 = address 0x0 (input of the boot_image step below)
#   firmware_imem.hex : the Boot ROM image, firmware_code.hex padded to 4096 words (target boot_image)
#   firmware_dmem.hex : .data, word 0 = address RAM_BASE (one zero word if .data is empty, so
#                       $readmemh and the FPGA tools always get a non-empty file)
add_custom_command(TARGET secure_boot.elf POST_BUILD
    COMMAND ${OBJCOPY} -O binary -j .text -j .rodata $<TARGET_FILE:secure_boot.elf> ${CMAKE_CURRENT_BINARY_DIR}/firmware.bin
    COMMAND ${OBJCOPY} -O verilog --verilog-data-width=4 -j .text -j .rodata
            $<TARGET_FILE:secure_boot.elf> ${CMAKE_CURRENT_BINARY_DIR}/firmware_code.hex
    COMMAND ${OBJCOPY} -O verilog --verilog-data-width=4 -j .data
            --change-addresses=-${RAM_BASE}
            $<TARGET_FILE:secure_boot.elf> ${CMAKE_CURRENT_BINARY_DIR}/firmware_dmem.hex
    COMMAND ${CMAKE_COMMAND} -DFILE=${CMAKE_CURRENT_BINARY_DIR}/firmware_dmem.hex -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/nonempty_hex.cmake
    COMMAND ${OBJDUMP} -d $<TARGET_FILE:secure_boot.elf> > ${CMAKE_CURRENT_BINARY_DIR}/firmware.dis
    COMMENT "Writing firmware.bin, firmware_code.hex, firmware_dmem.hex and firmware.dis..."
)

# App Core demo firmware (P-16). Code runs from the IMEM, .rodata and .data sit at the start of the App RAM,
# where Secure Boot writes them through the Firewall (app/app.ld, P-25).
#   app_text.bin     : code of the image (.text), app_data.bin: data of the image (.data, may be empty)
#   app_firmware.bin : the whole 4 KB App ROM (the flash), holding the signed Normal firmware image of
#                      fw/hal/fw_image.h: header, code, data, HMAC tag (P-25), then zero words
#   app_firmware.hex : the same 1024 words for $readmemh (INIT_FILE of SPI_Flash_ROM, APP_HEX of the FPGA tops)
set(APP_LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/app/app.ld)
set(APP_VERSION 1 CACHE STRING "Version in the header of the App image, checked against FW_IMAGE_MIN_VERSION")
add_executable(app_firmware.elf
    startup/crt0.S
    app/main.c
    app/host_link.c
)
target_include_directories(app_firmware.elf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_link_libraries(app_firmware.elf PRIVATE hal_drivers gcc)
target_link_options(app_firmware.elf PRIVATE -T ${APP_LINKER_SCRIPT} -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/app_firmware.map)
set_target_properties(app_firmware.elf PROPERTIES LINK_DEPENDS ${APP_LINKER_SCRIPT})
add_custom_command(TARGET app_firmware.elf POST_BUILD
    COMMAND ${OBJCOPY} -O binary -j .text $<TARGET_FILE:app_firmware.elf> ${CMAKE_CURRENT_BINARY_DIR}/app_text.bin
    COMMAND ${OBJCOPY} -O binary -j .data $<TARGET_FILE:app_firmware.elf> ${CMAKE_CURRENT_BINARY_DIR}/app_data.bin
    COMMAND ${OBJDUMP} -d $<TARGET_FILE:app_firmware.elf> > ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.dis
    COMMENT "Writing app_text.bin, app_data.bin and app_firmware.dis..."
)
# Signing is its own step, so a new key (fw_key.h), version or tool signs the image again without
# relinking the App. The version is part of the command, so a new APP_VERSION reruns it too
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.hex ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.bin
    COMMAND ${Python3_EXECUTABLE} ${ROM_IMAGE} pack ${CMAKE_CURRENT_BINARY_DIR}/app_text.bin
            ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.hex ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.bin ${APP_VERSION}
            ${CMAKE_CURRENT_BINARY_DIR}/app_data.bin
    DEPENDS app_firmware.elf ${ROM_IMAGE} ${CMAKE_CURRENT_SOURCE_DIR}/secure_boot/fw_key.h
    COMMENT "Signing the App image: app_firmware.hex and app_firmware.bin..."
)
add_custom_target(app_image ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/app_firmware.hex)

# Boot ROM image: the Secure Boot code padded to the 16 KB Boot ROM, so every ROM word is defined
add_custom_target(boot_image ALL
    COMMAND ${Python3_EXECUTABLE} ${ROM_IMAGE} boot ${CMAKE_CURRENT_BINARY_DIR}/firmware_code.hex
            ${CMAKE_CURRENT_BINARY_DIR}/firmware_imem.hex
    DEPENDS secure_boot.elf ${ROM_IMAGE}
    COMMENT "Writing firmware_imem.hex..."
)
