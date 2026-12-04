#!/bin/bash
# Full regression. Run in WSL from the repo root: bash sim/regress.sh (or make test)
# RTL runs on QuestaSim (Windows, via WSL interop) and the VP builds and runs with SystemC inside WSL.
# Logs land in build/logs/. Exit code 0 means everything ran and passed.
# Every vsim reads stdin from /dev/null so Questa can never wait at a VSIM(paused)> prompt (P-22).
# A check that cannot run (no gcc, no RISC-V toolchain) is a SKIP and fails the regression, so
# make test only passes on a full run. ALLOW_SKIP=1 make test accepts skips (they are still listed).
# SEED=<n> changes the seed of the random UVM tests (default 1, the other seeds follow from it).
cd "$(dirname "$0")/.." || exit 2
QUESTA="${QUESTA:-/mnt/c/questasim64_10.2c/win64/vsim.exe}"
LOG=build/logs
mkdir -p "$LOG"
fail=0
skipped=0
SEED="${SEED:-1}"
SEED_B=$((SEED + 6))
SEED_C=$((SEED + 2))

check() {   # check <name> <log> <pass marker>
    if grep -q "$3" "$2" && ! grep -qE "\*\* (Error|Fatal)|MACRO ERROR" "$2"; then
        printf "  %-30s PASS\n" "$1"
    else
        printf "  %-30s FAIL  (see %s)\n" "$1" "$2"; fail=1
    fi
}

skip() {    # skip <name> <why>
    printf "  %-30s SKIP  (%s)\n" "$1" "$2"
    skipped=$((skipped + 1))
    [ "${ALLOW_SKIP:-0}" = 1 ] || fail=1
}

echo "== HRoT_SoC regression (QuestaSim + SystemC), UVM seeds $SEED $SEED_B $SEED_C (SEED=<n> to change) =="
: > $LOG/unit.log
for u in ALU_tb Branch_Unit_tb Control_Unit_tb Extend_tb Register_File_tb IF_Stage_tb IF_ID_tb \
         ID_Stage_tb EX_Stage_tb MEM_Stage_tb WB_Stage_tb; do
    (cd sim && "$QUESTA" -c -do "set UNIT $u; do run_unit.do" < /dev/null) >> $LOG/unit.log 2>&1
done
# A testbench that checked nothing (PASS = 0) does not count
n_ok=$(grep -cE "SUMMARY [A-Z_]+: PASS = [1-9][0-9]* \| FAIL = 0" $LOG/unit.log)
if [ "$n_ok" = 11 ] && ! grep -qE "\*\* (Error|Fatal)" $LOG/unit.log; then
    printf "  %-30s PASS\n" "Core: 11 unit testbenches"
else
    printf "  %-30s FAIL  (%s of 11 passed, see %s)\n" "Core: 11 unit testbenches" "$n_ok" $LOG/unit.log; fail=1
fi
(cd sim && "$QUESTA" -c -do "set TB RISCV_Core_prog_tb; do run_rtl.do" < /dev/null) > $LOG/core_prog.log 2>&1
check "Core: ISA program"           $LOG/core_prog.log "SUMMARY: PASS"
(cd sim && "$QUESTA" -c -do "set TB RISCV_Core_tb; do run_rtl.do" < /dev/null)      > $LOG/core_tb.log 2>&1
check "Core: RISCV_Core_tb"         $LOG/core_tb.log   "OVERALL: PASS"
(cd sim && "$QUESTA" -c -do "set TB RISCV_Core_hazard_tb; do run_rtl.do" < /dev/null) > $LOG/core_haz.log 2>&1
check "Core: hazards without NOPs"  $LOG/core_haz.log  "RESULT: PASS"
(cd sim && "$QUESTA" -c -do "set TEST axi4_lite_full_test; set SEED $SEED; set PLUSARGS {+NUM_TRANS=300}; do run_uvm.do" < /dev/null) > $LOG/uvm_full.log 2>&1
check "UVM: AXI4-Lite full"         $LOG/uvm_full.log  "TEST PASSED"
(cd sim && "$QUESTA" -c -do "set TEST axi4_lite_rand_test; set SEED $SEED_B; set PLUSARGS {+NUM_TRANS=300 +RESET_AT_NS=20000}; do run_uvm.do" < /dev/null) > $LOG/uvm_reset.log 2>&1
check "UVM: reset mid-transaction"  $LOG/uvm_reset.log "TEST PASSED"
(cd sim && "$QUESTA" -c -do "set DUT sha256; set TEST sha256_full_test; set SEED $SEED; do run_uvm.do" < /dev/null) > $LOG/uvm_sha.log 2>&1
check "UVM: SHA-256"                $LOG/uvm_sha.log   "TEST PASSED"
(cd sim && "$QUESTA" -c -do "set DUT sha256; set TEST sha256_rand_test; set SEED $SEED_C; set PLUSARGS {+NUM_MSGS=20 +RESET_AT_NS=30000}; do run_uvm.do" < /dev/null) > $LOG/uvm_sha_reset.log 2>&1
check "UVM: SHA-256 with reset"     $LOG/uvm_sha_reset.log "TEST PASSED"
(cd sim && "$QUESTA" -c -do "set DUT apb; set TEST apb_full_test; set SEED $SEED; do run_uvm.do" < /dev/null) > $LOG/uvm_apb.log 2>&1
check "UVM: APB peripherals"        $LOG/uvm_apb.log   "TEST PASSED"
if command -v gcc > /dev/null; then
    make -s -C fw/hal/test clean test                                   > $LOG/hal.log 2>&1
    check "Firmware host tests"     $LOG/hal.log       "==== PASSED"
else
    skip "Firmware host tests" "no gcc in WSL"
fi
(cd sim && "$QUESTA" -c -do run_ip.do < /dev/null)                                  > $LOG/ip.log 2>&1
check "APB peripherals"             $LOG/ip.log        "RESULT: PASS"
# SRAM macro wrappers of the ASIC build (P-21) against a reference array, with the home macro model
(cd sim && "$QUESTA" -c -do run_ram.do < /dev/null)                                 > $LOG/ram.log 2>&1
check "SRAM macro wrappers"         $LOG/ram.log       "RAM_Macro_tb RESULT: PASS"
# SPI controller and flash front-end (N-44), then the SoC tests: they need the sim/app.hex, boot.hex and labels.vh of mkhex.py
python3 dv/sw/mkhex.py sim > /dev/null
(cd sim && "$QUESTA" -c -do run_spi.do < /dev/null)                                 > $LOG/spi.log 2>&1
check "SPI and flash front-end"     $LOG/spi.log       "SPI_tb RESULT: PASS"
# Firewall of the Secure core to the App RAM (N-42)
(cd sim && "$QUESTA" -c -do run_firewall.do < /dev/null)                            > $LOG/firewall.log 2>&1
check "Firewall block"              $LOG/firewall.log  "Firewall_tb RESULT: PASS"
# Shared instruction memory of the two-world design (N-41), as RTL RAM and on the SRAM macro (N-46)
(cd sim && "$QUESTA" -c -do run_imem.do < /dev/null)                                > $LOG/imem.log 2>&1
check "IMEM block"                  $LOG/imem.log      "IMEM_tb RESULT: PASS"
(cd sim && "$QUESTA" -c -do "set DEFS +define+SRAM_MACRO; do run_imem.do" < /dev/null)  > $LOG/imem_macro.log 2>&1
check "IMEM on SRAM macro"          $LOG/imem_macro.log "IMEM_tb RESULT: PASS"
(cd sim && "$QUESTA" -c -do run_soc.do < /dev/null)                                 > $LOG/soc.log 2>&1
check "SoC: secure boot, good image" $LOG/soc.log      "RESULT: PASS"
(cd sim && "$QUESTA" -c -do "set PLUSARGS +TAMPER; do run_soc.do" < /dev/null)      > $LOG/soc_tamper.log 2>&1
check "SoC: tampered image locked"  $LOG/soc_tamper.log "RESULT: PASS"
# Same SoC test with both RAMs on the SRAM macro wrappers (P-21): App RAM zeroization, Master RAM byte writes
(cd sim && "$QUESTA" -c -do "set DEFS +define+SRAM_MACRO; do run_soc.do" < /dev/null)                   > $LOG/soc_macro.log 2>&1
check "SoC macro RAM: good image"   $LOG/soc_macro.log "RESULT: PASS"
(cd sim && "$QUESTA" -c -do "set DEFS +define+SRAM_MACRO; set PLUSARGS +TAMPER; do run_soc.do" < /dev/null) > $LOG/soc_macro_tamper.log 2>&1
check "SoC macro RAM: tampered"     $LOG/soc_macro_tamper.log "RESULT: PASS"
# Real Secure Boot firmware on the SoC (P-13): needs the RISC-V toolchain for make fw
if command -v riscv64-unknown-elf-gcc > /dev/null && make -s fw            > $LOG/fw_build.log 2>&1; then
    python3 fw/tools/rom_image.py pack-hex sim/app.hex sim/fw_app.hex > /dev/null
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; do run_fw.do" < /dev/null)             > $LOG/fw.log 2>&1
    check "SoC: firmware, good image"   $LOG/fw.log        "SoC_Fw_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set PLUSARGS +TAMPER; do run_fw.do" < /dev/null) > $LOG/fw_tamper.log 2>&1
    check "SoC: firmware, tampered"     $LOG/fw_tamper.log "SoC_Fw_tb RESULT: PASS"
    # Header changed with the tag left as built (P-25): the tag covers the header, the App is locked out
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set PLUSARGS +HEADER; do run_fw.do" < /dev/null) > $LOG/fw_header.log 2>&1
    check "SoC: firmware, header edited" $LOG/fw_header.log "SoC_Fw_tb RESULT: PASS"
    # Attacks (P-32): an old image that is still correctly signed, and a compromised App against the Secure world
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set PLUSARGS +ROLLBACK; do run_fw.do" < /dev/null) > $LOG/fw_rollback.log 2>&1
    check "SoC: firmware, old version"  $LOG/fw_rollback.log "SoC_Fw_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set PLUSARGS +BADLEN; do run_fw.do" < /dev/null) > $LOG/fw_badlen.log 2>&1
    check "SoC: firmware, bad length"   $LOG/fw_badlen.log "SoC_Fw_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Attack_tb; do run_fw.do" < /dev/null) > $LOG/attack.log 2>&1
    check "SoC: App attacks Secure"     $LOG/attack.log    "SoC_Attack_tb RESULT: PASS"
    # Access fault on the last App ROM load (P-24): the trap handler must lock the App out
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set PLUSARGS +FAULT; do run_fw.do" < /dev/null) > $LOG/fw_fault.log 2>&1
    check "SoC: firmware, access fault" $LOG/fw_fault.log "SoC_Fw_tb RESULT: PASS"
    # Both cores' real firmware, App image signed by the build (P-16, P-25)
    (cd sim && "$QUESTA" -c -do "set TB SoC_App_tb; do run_fw.do" < /dev/null)             > $LOG/app.log 2>&1
    check "SoC: App firmware, good"     $LOG/app.log       "SoC_App_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_App_tb; set PLUSARGS +TAMPER; do run_fw.do" < /dev/null) > $LOG/app_tamper.log 2>&1
    check "SoC: App firmware, tampered" $LOG/app_tamper.log "SoC_App_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_App_tb; set PLUSARGS +TAMPERDATA; do run_fw.do" < /dev/null) > $LOG/app_tamper_data.log 2>&1
    check "SoC: App data section edited" $LOG/app_tamper_data.log "SoC_App_tb RESULT: PASS"
    # Host link on UART1 and the key exchange with the Secure core (M9)
    (cd sim && "$QUESTA" -c -do "set TB SoC_Link_tb; do run_fw.do" < /dev/null)            > $LOG/link.log 2>&1
    check "SoC: Host link, key exchange" $LOG/link.log "SoC_Link_tb RESULT: PASS"
    # ASIC wrapper (N-30): reset synchronizer, then both firmwares through ASIC_Top
    (cd sim && "$QUESTA" -c -do "set TB ASIC_Top_tb; do run_fw.do" < /dev/null)            > $LOG/asic_top.log 2>&1
    check "ASIC_Top: reset sync + boot" $LOG/asic_top.log  "ASIC_Top_tb RESULT: PASS"
    # Real firmware with both RAMs on the SRAM macro wrappers (P-21)
    (cd sim && "$QUESTA" -c -do "set TB ASIC_Top_tb; set DEFS +define+SRAM_MACRO; do run_fw.do" < /dev/null) > $LOG/asic_top_macro.log 2>&1
    check "ASIC_Top macro RAM: boot"    $LOG/asic_top_macro.log "ASIC_Top_tb RESULT: PASS"
    # ROM as logic from the firmware hex (P-21): the image against the hex, then Secure Boot on it
    (cd sim && "$QUESTA" -c -do run_rom.do < /dev/null)                                     > $LOG/rom_logic.log 2>&1
    check "ROM logic = firmware hex"    $LOG/rom_logic.log "ROM_Logic_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB ASIC_Top_tb; set DEFS +define+SRAM_MACRO+ROM_LOGIC; do run_fw.do" < /dev/null) > $LOG/asic_top_rom.log 2>&1
    check "ASIC_Top RAM+ROM logic: boot" $LOG/asic_top_rom.log "ASIC_Top_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set DEFS +define+SRAM_MACRO; do run_fw.do" < /dev/null) > $LOG/fw_macro.log 2>&1
    check "FW macro RAM: good image"    $LOG/fw_macro.log  "SoC_Fw_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set DEFS +define+SRAM_MACRO; set PLUSARGS +TAMPER; do run_fw.do" < /dev/null) > $LOG/fw_macro_tamper.log 2>&1
    check "FW macro RAM: tampered"      $LOG/fw_macro_tamper.log "SoC_Fw_tb RESULT: PASS"
    (cd sim && "$QUESTA" -c -do "set TB SoC_Fw_tb; set DEFS +define+SRAM_MACRO; set PLUSARGS +FAULT; do run_fw.do" < /dev/null) > $LOG/fw_macro_fault.log 2>&1
    check "FW macro RAM: access fault"  $LOG/fw_macro_fault.log "SoC_Fw_tb RESULT: PASS"
else
    skip "SoC: firmware" "no RISC-V toolchain or make fw failed, see $LOG/fw_build.log"
fi
(cd sim && "$QUESTA" -c -do "set TB SoC_Irq_tb; do run_fw.do" < /dev/null)              > $LOG/irq.log 2>&1
check "SoC: interrupts, both cores" $LOG/irq.log       "SoC_Irq_tb RESULT: PASS"
(cd sim && bash run_vp.sh)                                              > $LOG/vp.log 2>&1
# 4 cases: good and tampered image, each with the built-in scenario and with the real firmware (P-13)
[ "$(grep -c 'VP RESULT: PASS' $LOG/vp.log)" = 2 ] && printf "  %-30s PASS\n" "VP: good and tampered image" \
    || { printf "  %-30s FAIL  (see %s)\n" "VP: good and tampered image" $LOG/vp.log; fail=1; }

[ $skipped = 0 ] || echo "== $skipped check(s) skipped =="
[ $fail = 0 ] && echo "== All checks passed ==" || echo "== Some checks failed or were skipped =="
exit $fail
