# Firmware unit tests on the host (WSL2/Linux): SHA-256 HAL, HMAC-SHA256 (P-35), Ascon-AEAD128 (P-36), UART/GPIO/Mailbox drivers (P-11, P-16),
# Secure Boot (P-13, P-16, P-25), signed App image and Boot ROM image (rom_image_test.py, P-25).
# No RISC-V toolchain needed except for the rv32 target.
HAL   := ..
CFLAGS := -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
          -I$(HAL) -I. -DHAL_HOST_MODEL
SRC   := hal_host_test.c sha256_mock.c sha256_ref.c $(HAL)/sha256_hal.c

hal_host_test: $(SRC) $(wildcard *.h) $(HAL)/sha256_hal.h $(HAL)/sha256_regs.h
	$(CC) $(CFLAGS) $(SRC) -o $@

DRV_SRC := drv_host_test.c drv_mock.c $(HAL)/uart.c $(HAL)/gpio.c $(HAL)/mailbox.c

drv_host_test: $(DRV_SRC) drv_mock.h $(HAL)/uart.h $(HAL)/gpio.h $(HAL)/mailbox.h $(HAL)/hal_io.h $(HAL)/soc_map.h
	$(CC) $(CFLAGS) $(DRV_SRC) -o $@

HMAC_SRC := hmac_host_test.c sha256_mock.c sha256_ref.c $(HAL)/sha256_hal.c $(HAL)/hmac_sha256.c

hmac_host_test: $(HMAC_SRC) sha256_mock.h $(HAL)/sha256_hal.h $(HAL)/hmac_sha256.h
	$(CC) $(CFLAGS) $(HMAC_SRC) -o $@

ASCON_SRC := ascon_host_test.c $(HAL)/ascon_aead.c

MBOX_SRC := mbox_host_test.c $(HAL)/mbox_proto.c $(HAL)/mailbox.c $(HAL)/ascon_aead.c ../../secure_boot/mbox_service.c \
            sha256_mock.c sha256_ref.c $(HAL)/sha256_hal.c $(HAL)/hmac_sha256.c

mbox_host_test: $(MBOX_SRC) $(HAL)/mbox_proto.h $(HAL)/mailbox.h ../../secure_boot/mbox_service.h ../../secure_boot/mbox_key.h \
                ../../secure_boot/kx_key.h kx_vectors.h
	$(CC) $(CFLAGS) -I../../secure_boot $(MBOX_SRC) -o $@

ascon_host_test: $(ASCON_SRC) $(HAL)/ascon_aead.h
	$(CC) $(CFLAGS) $(ASCON_SRC) -o $@

SB_SRC := sb_host_test.c sb_mock.c sha256_mock.c sha256_ref.c $(HAL)/sha256_hal.c $(HAL)/hmac_sha256.c $(HAL)/uart.c $(HAL)/mailbox.c $(HAL)/spi.c \
          $(HAL)/wdt.c $(HAL)/mbox_proto.c $(HAL)/ascon_aead.c ../../secure_boot/secure_boot.c \
          ../../secure_boot/mbox_service.c

sb_host_test: $(SB_SRC) sb_mock.h sha256_mock.h $(HAL)/uart.h $(HAL)/hal_io.h $(HAL)/soc_map.h \
              $(HAL)/hmac_sha256.h $(HAL)/fw_image.h ../../secure_boot/secure_boot.h ../../secure_boot/fw_key.h
	$(CC) $(CFLAGS) -I../../secure_boot $(SB_SRC) -o $@

# The driver, Secure Boot and ROM image tests run first: if one fails, make stops before hal_host_test prints
# the "==== PASSED" line that sim/regress.sh looks for
test: drv_host_test sb_host_test hmac_host_test ascon_host_test mbox_host_test hal_host_test
	./drv_host_test
	./sb_host_test
	./hmac_host_test
	./ascon_host_test
	./mbox_host_test
	python3 rom_image_test.py
	./hal_host_test

# Independent cross-check against sha256sum on the edge lengths
crosscheck: hal_host_test
	@fail=0; for n in 0 1 55 56 57 63 64 65 119 120 128 1000 4096 100003; do \
	  head -c $$n /dev/urandom > /tmp/hal_xc.bin; \
	  a=$$(./hal_host_test --file /tmp/hal_xc.bin); b=$$(sha256sum /tmp/hal_xc.bin | cut -d' ' -f1); \
	  if [ "$$a" = "$$b" ]; then echo "OK   len=$$n"; else echo "FAIL len=$$n"; fail=1; fi; done; \
	  rm -f /tmp/hal_xc.bin; exit $$fail

# Check the HAL and the drivers build for RV32I and pull in no libc/libgcc
RV32_OBJ := /tmp/sha256_hal_rv32.o /tmp/uart_rv32.o /tmp/gpio_rv32.o /tmp/mailbox_rv32.o /tmp/spi_rv32.o /tmp/wdt_rv32.o /tmp/hmac_sha256_rv32.o /tmp/ascon_aead_rv32.o /tmp/mbox_proto_rv32.o
rv32:
	@for m in sha256_hal uart gpio mailbox spi wdt hmac_sha256 ascon_aead mbox_proto; do \
	  riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -O2 -ffreestanding -nostdlib \
	    -fno-tree-loop-distribute-patterns -Wall -Wextra -Werror -c $(HAL)/$$m.c -o /tmp/$${m}_rv32.o || exit 1; \
	done
	@riscv64-unknown-elf-ld -m elf32lriscv -r -o /tmp/hal_all_rv32.o $(RV32_OBJ)
	@riscv64-unknown-elf-nm -u /tmp/hal_all_rv32.o | grep . && { echo "FAIL: undefined symbols"; exit 1; } || echo "OK: no undefined symbols"
	@riscv64-unknown-elf-size $(RV32_OBJ)

clean:
	rm -f hal_host_test drv_host_test sb_host_test hmac_host_test ascon_host_test mbox_host_test $(RV32_OBJ) /tmp/hal_all_rv32.o
.PHONY: test crosscheck rv32 clean
