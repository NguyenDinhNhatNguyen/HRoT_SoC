#!/usr/bin/env bash
# run.sh - gate-level simulation of the Genus netlist of ASIC_Top with Xcelium (P-20).
# Run from the repo root on the school server: make asic-gls (after make asic-genus)
# The testbench is dv/tb/ASIC_Top_tb.sv built with +define+GLS, the same 8 checks as in make test.
# Zero delay (no SDF): it checks the function of the netlist and backs up LEC.
#   NETLIST   netlist (default asic/out_genus/ASIC_Top_netlist.v)
#   GLS_LIB   Verilog model of the cells. Default without SDF: ~/PDK_GPDK45/lib/slow_vdd1v0_basiccells.v, a
#             functional model with no specify block. Default with SDF: the model with timing of the full
#             library, $GSCLIB_DIR/verilog/slow_vdd1v0_basicCells.v (GSCLIB_DIR default
#             /home/eda/library/cadence/gsclib045_all_v4.7/gsclib045 on the school server). With the
#             functional model no delay is annotated and no timing check runs (found on 04/12)
#   HEX_DIR   firmware images from make fw (default fw/build): firmware_imem.hex, firmware_dmem.hex,
#             app_firmware.hex. The server has no RISC-V toolchain, so build them at home and copy
#             the three files into fw/build on the server (MobaXterm SFTP)
#   GLS_MACRO Verilog model of the SRAM macro, used only when the netlist holds sram_2k_macro
#             (default ~/PDK_GPDK45/lib/sram_2k_macro.v, else the home model dv/models/sram_macro_model.v)
#   SDF       SDF of the routed design (asic/out_innovus/ASIC_Top.sdf from make asic-innovus). When set, the
#             run uses the routed netlist (NETLIST default asic/out_innovus/ASIC_Top_pnr.v), annotates the
#             SDF on ASIC_Top_tb.dut with $sdf_annotate (MAXIMUM, the slow corner of av_setup), keeps the
#             specify blocks and the timing checks, and writes to asic/out_gls_sdf. Ran on 04/12 (P-33):
#             PASS, 0 timing violations, 19 minutes
#   GLS_HALF  half clock period in ns for the SDF run and the SAIF run (default 5.5, the 11 ns the layout
#             was closed for). The plain zero delay run keeps the 10 ns clock of ASIC_Top_tb
#   SAIF      1 = also write the switching activity of ASIC_Top_tb.dut over the whole run (both boots) to
#             <out>/ASIC_Top.saif for the power step (make asic-power). Use it on the routed netlist, so the
#             names match the database. Ran on 04/12 without SDF (zero delay is enough for the activity):
#             SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v, about an hour, 99.7 % of the nets annotated
#   TCHECKS   0 = SDF delays without timing checks. Use it only to find out whether a failure comes from
#             a check, for example on the first flop of a synchronizer (UART RX, SPI MISO), and say so
# The memories that are black boxes in the netlist are the RTL models of rtl/mem here.
# With SRAM macros, ram_powerup.v (written below) sets words 0 to 2 of the Master RAM bank 0 macro to zero at
# power-up: the Secure firmware reads its boot epoch record there before writing it (fw/linker.ld .noinit, 05/12)
# and a macro model starts at X. Check the line "boot epoch record set to zero in ..." of the first run on the
# server, a WARNING there means the path or the array name of the school model was not found.
# A netlist of make asic-genus SRAM=1 ROM=1 has no black box: the two RAMs are sram_2k_macro
# instances and the two ROMs are gates, so only the macro model is added.
# Genus may write them under a longer module name (parameters in the name), so this script writes
# one small wrapper per memory module name it finds in the netlist (asic/out_gls/mem_shim.v). If the
# netlist keeps the plain names without parameters, the image names are set with defparam instead.
set -u

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
cd "$root" || exit 1
sdf=${SDF:-}
if [ -n "$sdf" ]; then
    netlist=${NETLIST:-asic/out_innovus/ASIC_Top_pnr.v}
    out=asic/out_gls_sdf
else
    netlist=${NETLIST:-asic/out_genus/ASIC_Top_netlist.v}
    out=asic/out_gls
fi
if [ -n "$sdf" ]; then
    lib=${GLS_LIB:-${GSCLIB_DIR:-/home/eda/library/cadence/gsclib045_all_v4.7/gsclib045}/verilog/slow_vdd1v0_basicCells.v}
else
    lib=${GLS_LIB:-${PDK_DIR:-$HOME/PDK_GPDK45}/lib/slow_vdd1v0_basiccells.v}
fi
hex=${HEX_DIR:-fw/build}
xrun=${XRUN:-xrun}

command -v "$xrun" > /dev/null || { echo "ERROR: $xrun not found, asic-gls runs on the school server"; exit 1; }
[ -f "$netlist" ] || { echo "ERROR: no netlist $netlist, run make asic-genus first"; exit 1; }
[ -f "$lib" ] || { echo "ERROR: cannot find the cell model $lib (set GLS_LIB or PDK_DIR)"; exit 1; }
[ -z "$sdf" ] || [ -f "$sdf" ] || { echo "ERROR: no SDF $sdf, run make asic-innovus first"; exit 1; }
# What the netlist holds: memory black boxes (Data_Memory, Dual_Port_ROM) and SRAM macro instances
# A word boundary, not a space, after the name: Genus writes some instances as name#( or name on its own line
n_bb=$(grep -cE '^\s*(Data_Memory|Dual_Port_ROM)\w*\b' "$netlist")
n_macro=$(grep -cE '^\s*sram_2k_macro\w*\b' "$netlist")
macro=""
macro_note=""
if [ "$n_macro" -gt 0 ]; then
    macro=${GLS_MACRO:-${PDK_DIR:-$HOME/PDK_GPDK45}/lib/sram_2k_macro.v}
    macro_note="macro model: the school model"
    if [ ! -f "$macro" ]; then
        macro=$root/dv/models/sram_macro_model.v
        macro_note="macro model: the home model dv/models/sram_macro_model.v (the school model was not found)"
    fi
fi
if [ "$n_bb" -gt 0 ]; then
    for f in firmware_imem.hex firmware_dmem.hex; do
        [ -f "$hex/$f" ] || { echo "ERROR: $hex/$f not found, run make fw at home and copy the three hex files to $hex"; exit 1; }
    done
fi
# The flash outside the chip (SPI_Flash_ROM in ASIC_Top_tb) always needs the signed App image
[ -f "$hex/app_firmware.hex" ] || { echo "ERROR: $hex/app_firmware.hex not found, run make fw at home and copy it to $hex"; exit 1; }

case "$netlist" in
    /*) netlist_abs=$netlist ;;
    *)  netlist_abs=$root/$netlist ;;
esac
mkdir -p "$out"
# Zero delay by default. With SDF: delays and timing checks on, the clock at the layout period, and the checks
# of ASIC_Top_tb a little later after each edge (TB_SETTLE_NS) because of the clock tree and reset delays
timing="-nospecify -notimingchecks"
sdf_top=""
if [ -n "$sdf" ]; then
    case "$sdf" in
        /*) sdf_abs=$sdf ;;
        *)  sdf_abs=$root/$sdf ;;
    esac
    timing="-define TB_HALF_NS=${GLS_HALF:-5.5} -define TB_SETTLE_NS=3"
    [ "${TCHECKS:-1}" = 0 ] && timing="$timing -notimingchecks"
    printf '%s\n' "// Written by asic/gls/run.sh: annotates the SDF of the routed design" "\`timescale 1ns / 1ps" \
        "module gls_sdf;" \
        "    initial \$sdf_annotate(\"$sdf_abs\", ASIC_Top_tb.dut, , \"sdf_annotate.log\", \"MAXIMUM\");" \
        "endmodule" > "$out/sdf_annotate.v"
    sdf_top="sdf_annotate.v -top gls_sdf"
fi
saif_top=""
if [ "${SAIF:-0}" = 1 ]; then
    # Xcelium 24.03 rejects the $toggle_* system tasks at run time (MSSYSTF, 04/12), so the SAIF is
    # written by the dumpsaif Tcl command of xmsim. $finish of ASIC_Top_tb returns to the Tcl script
    printf '%s\n' "dumpsaif -output ASIC_Top.saif -overwrite -scope ASIC_Top_tb.dut -hierarchy -internal" \
        "run" "dumpsaif -end" "exit" > "$out/saif.tcl"
    saif_top="-access +r -input saif.tcl"
    # Without SDF the activity is still taken at the layout period, so the power is the 11 ns number
    [ -z "$sdf" ] && timing="$timing -define TB_HALF_NS=${GLS_HALF:-5.5}"
fi
# The netlist of ASIC_Top has no parameters left, the memories load these names from the run folder
for f in firmware_imem.hex firmware_dmem.hex app_firmware.hex; do
    [ -f "$hex/$f" ] && cp "$hex/$f" "$out/$f"
done

# Memory instances in the netlist: "<module name> <instance name> (" with or without "#(...)"
# The server's LD_LIBRARY_PATH (Xcelium, Calibre, XRT) loads a wrong libpython into /usr/bin/python3
# (undefined symbol _Py_LegacyLocaleDetected, 18/11), so Python runs without it
env -u LD_LIBRARY_PATH python3 - "$netlist" "$out/mem_shim.v" "$macro" "$out/ram_powerup.v" <<'PY' || { echo "ERROR: could not write the memory wrappers"; exit 1; }
import re
import sys

text = open(sys.argv[1]).read()
init = {"master_ram": "firmware_dmem.hex", "boot_rom": "firmware_imem.hex", "app_ram": ""}
# The memories of the Secure world (Boot ROM 16 KB, RAM 8 KB) need their size when the netlist lost the parameter
size = {"master_ram": ("MEM_SIZE", 2048), "boot_rom": ("WORDS", 4096)}
found = re.findall(r"^\s*((?:Data_Memory|Dual_Port_ROM)\w*)\s*(#\s*\(.*?\)\s*)?(\\?\w+)\s*\(", text, re.M | re.S)
shim = ["// Written by asic/gls/run.sh: maps the memory module names of the netlist to the RTL models", "`timescale 1ns / 1ps"]
seen = set()
params = []
for mod, par, inst in found:
    inst = inst.lstrip("\\")
    if inst not in init:
        sys.exit("unknown memory instance %s of %s" % (inst, mod))
    if mod in ("Data_Memory", "Dual_Port_ROM"):
        # Plain module name: the RTL model is used directly. Without parameters in the netlist the
        # image name is set from outside
        if not par:
            params.append('    defparam ASIC_Top_tb.dut.soc.%s.INIT_FILE = "%s";' % (inst, init[inst]))
            if inst in size:
                params.append('    defparam ASIC_Top_tb.dut.soc.%s.%s = %d;' % ((inst,) + size[inst]))
        continue
    if mod in seen:
        continue
    seen.add(mod)
    if mod.startswith("Data_Memory"):
        shim.append("module %s (input clk, input MemWrite, input MemRead, input [31:0] addr, input [31:0] write_data,"
                    " input [3:0] wstrb, output [31:0] read_data);" % mod)
        shim.append('    Data_Memory #(%s.INIT_FILE("%s")) m (.clk(clk), .MemWrite(MemWrite), .MemRead(MemRead), .addr(addr),'
                    " .write_data(write_data), .wstrb(wstrb), .read_data(read_data));"
                    % (".%s(%d), " % size[inst] if inst in size else "", init[inst]))
    else:
        shim.append("module %s (input clk, input [31:0] addrA, output [31:0] dataOutA, input [31:0] addrB,"
                    " output [31:0] dataOutB);" % mod)
        shim.append('    Dual_Port_ROM #(%s.INIT_FILE("%s")) m (.clk(clk), .addrA(addrA), .dataOutA(dataOutA), .addrB(addrB),'
                    " .dataOutB(dataOutB));" % (".%s(%d), " % size[inst] if inst in size else "", init[inst]))
    shim.append("endmodule")
shim.append("module gls_mem_params;")
shim.extend(params)
shim.append("endmodule")
open(sys.argv[2], "w").write("\n".join(shim) + "\n")
n_macro = len(re.findall(r"^\s*sram_2k_macro\w*\s+\S+\s*\(", text, re.M))

# Boot epoch record (fw/linker.ld .noinit): words 0 to 2 of bank 0 of the Master RAM. The Secure firmware reads
# them before it writes them, and a macro model starts its words at X, so they are set to zero at power-up as
# ASIC_Top_tb does in RTL (dv/tb/ram_powerup.svh). The path of the macro comes from the module tree of the netlist
pu = ["// Written by asic/gls/run.sh: power-up value of the boot epoch record in the Master RAM macro",
      "`timescale 1ns / 1ps", "module gls_ram_powerup;"]
if n_macro:
    # The PDK macro model has non-ASCII bytes in its comments and the server's Python 3.6 reads with ASCII
    model = open(sys.argv[3], errors="replace").read() if sys.argv[3] else ""
    arr = re.search(r"\breg\s*\[[^\]]+\]\s*(\w+)\s*\[[^\]]+\]", model)
    mods = {}
    for m in re.finditer(r"^\s*module\s+(\\?\S+?)\s*[(#;](.*?)^\s*endmodule", text, re.M | re.S):
        mods[m.group(1).lstrip("\\")] = re.findall(r"^\s*(\\?[\w$]+)\s+(?:#\s*\(.*?\)\s*)?(\\\S+|[\w$]+)\s*\(", m.group(2), re.M | re.S)
    def ident(name):
        return name + " " if name.startswith("\\") else name
    paths = []
    def walk(mod, path):
        for sub, inst in mods.get(mod, []):
            sub = sub.lstrip("\\")
            if sub.startswith("sram_2k_macro"):
                paths.append(path + [ident(inst)])
            elif sub in mods:
                walk(sub, path + [ident(inst)])
    walk("ASIC_Top", ["ASIC_Top_tb", "dut"])
    bank0 = [p for p in paths if "master_ram" in ".".join(p) and "macro0" in ".".join(p)]
    if arr and len(bank0) == 1:
        for w in range(3):
            pu.append("    initial #1 %s.%s[%d] = 32'h0;" % (".".join(bank0[0]), arr.group(1), w))
        print("boot epoch record set to zero in %s.%s" % (".".join(bank0[0]), arr.group(1)))
    else:
        print("WARNING: boot epoch record not set (%s, %d Master RAM bank 0 macros), the Secure firmware may read X"
              % ("no memory array in the macro model" if not arr else "array " + arr.group(1), len(bank0)))
pu.append("endmodule")
open(sys.argv[4], "w").write("\n".join(pu) + "\n")
insts = set(i.lstrip("\\") for _, _, i in found)
print("memory black boxes in the netlist: %d, SRAM macros: %d, wrappers written: %d, image names set from outside: %d"
      % (len(found), n_macro, len(seen), len(params)))
# Each RAM is a black box or a macro, never both. The Boot ROM is a black box or logic (the App ROM is the flash, outside the chip)
rams = len(insts & {"master_ram", "app_ram"})
roms = len(insts & {"boot_rom"})
# The IMEM is a black box next to the RAM black boxes, or the fourth macro. With the macro, Genus
# synthesizes the IMEM wrapper, so the netlist defines the module and the instance is not a black box
imem_bb = len(re.findall(r"^\s*IMEM\w*\s+(?:#\s*\(.*?\)\s*)?imem\s*\(", text, re.M | re.S))
if re.search(r"^\s*module\s+IMEM\w*\b", text, re.M):
    imem_bb = 0
if (rams, n_macro, imem_bb) not in ((2, 0, 1), (0, 4, 0)) or roms not in (0, 1) or len(found) != rams + roms:
    sys.exit("unexpected memories: %d RAM black boxes, %d ROM black boxes, %d SRAM macros" % (rams, roms, n_macro))
PY

# With the IMEM as a black box its RTL model is compiled, with the macro it is part of the netlist
imem=""
grep -qE '^[[:space:]]*IMEM[A-Za-z0-9_]*[[:space:]]+imem[[:space:]]*\(' "$netlist" &&
    ! grep -qE '^[[:space:]]*module[[:space:]]+IMEM' "$netlist" && imem="$root/rtl/mem/IMEM.v"

(cd "$out" && rm -rf xcelium.d xrun.log &&
    "$xrun" -64bit -sv -define GLS -timescale 1ns/1ps $timing \
        "$root/dv/tb/ASIC_Top_tb.sv" "$netlist_abs" mem_shim.v ram_powerup.v \
        "$root/rtl/mem/Data_Memory.v" "$root/rtl/mem/Dual_Port_ROM.v" "$root/rtl/mem/SPI_Flash_ROM.v" "$root/rtl/mem/SPI_Flash_Model.v" $imem $macro "$lib" \
        -top ASIC_Top_tb -top gls_mem_params -top gls_ram_powerup $sdf_top $saif_top -l xrun.log > /dev/null 2>&1)

{
    echo "netlist: $n_bb memory black boxes (RTL models), $n_macro SRAM macros${macro_note:+, $macro_note}"
    if [ -n "$sdf" ]; then
        echo "SDF: $sdf, clock period $(awk "BEGIN {print 2 * ${GLS_HALF:-5.5}}") ns, timing checks $([ "${TCHECKS:-1}" = 0 ] && echo off || echo on)"
        echo "cell model: $lib, $(grep -c '^[[:space:]]*specify' "$lib") specify blocks"
        grep -q '^[[:space:]]*specify' "$lib" || echo "WARNING: the cell model has no specify block, no delay is annotated, set GLS_LIB"
        echo "SDF annotation messages: $(grep -cE '\*(W|E),SDF' "$out/xrun.log"), timing violations: $(grep -c 'Timing violation' "$out/xrun.log")"
    fi
    if [ "${SAIF:-0}" = 1 ]; then
        [ -s "$out/ASIC_Top.saif" ] && echo "SAIF: $out/ASIC_Top.saif" || echo "SAIF: not written, see $out/xrun.log"
    fi
    grep -E '^(ok  :|FAIL:|MACRO ERROR|Boot after|ASIC_Top_tb RESULT)|\*E,|\*F,' "$out/xrun.log" | head -n 30
} | tee "$out/gls_summary.txt"
grep -q 'ASIC_Top_tb RESULT: PASS' "$out/xrun.log" || { echo "GLS did not pass, see $out/xrun.log"; exit 1; }
