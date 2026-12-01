#!/bin/bash
# Secure boot on the SystemC/TLM-2.0 virtual platform. Run in WSL from sim/:
#   bash run_vp.sh [app.hex]
# Builds vp/src/*.cpp together with the firmware's real HAL (fw/hal, HAL_HOST_MODEL) and the
# reference SHA-256, then runs two cases: a good image (App released) and a tampered one
# (--tamper, App kept in reset). Cases 3 and 4 repeat them with the real Secure Boot firmware
# (fw/secure_boot, --fw, P-13) on the same App signed by fw/tools/rom_image.py pack-hex (P-25).
# The firmware's HMAC (fw/hal/hmac_sha256.c) is built with the HAL.
set -e
SYSTEMC_HOME="${SYSTEMC_HOME:-/usr/local/systemc-2.3.3}"
# 2.3.3 builds install into lib-linux64, 2.3.4 into lib
SC_LIB="$SYSTEMC_HOME/lib-linux64"
[ -d "$SC_LIB" ] || SC_LIB="$SYSTEMC_HOME/lib"
B=../vp/build
mkdir -p "$B"

gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal -I../fw/hal/test -c ../fw/hal/sha256_hal.c      -o "$B/sha256_hal.o"
gcc -std=c11 -O1 -Wall                  -I../fw/hal/test             -c ../fw/hal/test/sha256_ref.c -o "$B/sha256_ref.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/hmac_sha256.c     -o "$B/hmac_sha256.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/uart.c            -o "$B/uart.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/gpio.c            -o "$B/gpio.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/mailbox.c         -o "$B/mailbox.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/wdt.c             -o "$B/wdt.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/spi.c             -o "$B/spi.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/mbox_proto.c      -o "$B/mbox_proto.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal                  -c ../fw/hal/ascon_aead.c      -o "$B/ascon_aead.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal -I../fw/secure_boot -c ../fw/secure_boot/secure_boot.c -o "$B/secure_boot.o"
gcc -std=c11 -O1 -Wall -DHAL_HOST_MODEL -I../fw/hal -I../fw/secure_boot -c ../fw/secure_boot/mbox_service.c -o "$B/mbox_service.o"
g++ -std=c++17 -O1 -Wall -Wno-overloaded-virtual -DHAL_HOST_MODEL -I"$SYSTEMC_HOME/include" -I../fw/hal -I../fw/hal/test -I../fw/secure_boot \
    ../vp/src/*.cpp "$B/sha256_hal.o" "$B/hmac_sha256.o" "$B/sha256_ref.o" "$B/uart.o" "$B/gpio.o" "$B/mailbox.o" "$B/spi.o" "$B/wdt.o" "$B/secure_boot.o" \
    "$B/mbox_proto.o" "$B/ascon_aead.o" "$B/mbox_service.o" \
    -L"$SC_LIB" -lsystemc -lm -o "$B/vp_sim"

APP_HEX="${1:-$B/app.hex}"
[ -f "$APP_HEX" ] || python3 ../dv/sw/mkhex.py "$B"
FW_HEX="$B/fw_app.hex"
python3 ../fw/tools/rom_image.py pack-hex "$APP_HEX" "$FW_HEX" > /dev/null

export LD_LIBRARY_PATH="$SC_LIB:$LD_LIBRARY_PATH"
export SC_COPYRIGHT_MESSAGE=DISABLE
echo "===== Case 1: good image ====="
"$B/vp_sim" "$APP_HEX"
echo "===== Case 2: tampered image ====="
"$B/vp_sim" "$APP_HEX" --tamper
echo "===== Case 3: good image, Secure Boot firmware (P-13) ====="
"$B/vp_sim" "$FW_HEX" --fw
echo "===== Case 4: tampered image, Secure Boot firmware (P-13) ====="
"$B/vp_sim" "$FW_HEX" --tamper --fw
