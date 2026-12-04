# power.tcl - step 10 of the ASIC flow: post-layout power of ASIC_Top with the Voltus engine inside
# Innovus (P-33). Run from the repo root on the school server with: make asic-power
# (after make asic-innovus). Reads the routed database that run_all.tcl saved in asic/run_innovus/DBS
# (route_drcfix.enc when the DRC fix ran, else route.enc) and the SPEF it wrote.
# Two runs in one call:
#   vectorless  every primary input toggles with activity ACT per clock period, the rest is propagated
#   saif        the activity of a GLS run on the routed netlist, only when that SAIF exists. This is the
#               "per testcase" number of step 10: the testcase is ASIC_Top_tb, two boots. Zero delay is
#               enough for the activity: SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls
# Environment (all optional): ACT (default 0.2), PERIOD in ns (default 11, the layout period),
#   SAIF (default asic/out_gls_sdf/ASIC_Top.saif when it exists, else asic/out_gls/ASIC_Top.saif),
#   SAIF_SCOPE (default ASIC_Top_tb/dut)
# Writes asic/out_power/<run>/power.rpt and asic/out_power/steps.txt, ignored by git.
# IR drop (rail analysis) is not in this script: it needs power-grid views of the cells, see the
# school Lab 06. Ran on 04/12 (P-33): 2.625 mW vectorless, 1.539 mW from the SAIF of the 10 ns zero
# delay run (99.7 % of the nets annotated).

set REPO [file normalize [file dirname [info script]]/../..]
source $REPO/asic/pnr/config.tcl

set TOP   ASIC_Top
set DBS   $REPO/asic/run_innovus/DBS
set SPEF  $REPO/asic/out_innovus/${TOP}.spef
set OUT   $REPO/asic/out_power
set ACT    [expr {[info exists ::env(ACT)] && $::env(ACT) ne "" ? $::env(ACT) : 0.2}]
set PERIOD [expr {[info exists ::env(PERIOD)] && $::env(PERIOD) ne "" ? $::env(PERIOD) : 11}]
set SAIF   [expr {[info exists ::env(SAIF)] && $::env(SAIF) ne "" ? $::env(SAIF) : "$REPO/asic/out_gls_sdf/${TOP}.saif"}]
if {!([info exists ::env(SAIF)] && $::env(SAIF) ne "") && ![file exists $SAIF]} {
    set SAIF $REPO/asic/out_gls/${TOP}.saif
}
set SCOPE  [expr {[info exists ::env(SAIF_SCOPE)] && $::env(SAIF_SCOPE) ne "" ? $::env(SAIF_SCOPE) : "ASIC_Top_tb/dut"}]
file mkdir $OUT
file delete -force $OUT/steps.txt

proc plog {msg} {
    puts "PWR: $msg"
    set fp [open $::OUT/steps.txt a]
    puts $fp "PWR: $msg"
    close $fp
}
# Returns 1 when the command runs, logs the Tcl message otherwise
proc try_log {cmd} {
    if {[catch {uplevel 1 $cmd} msg]} {
        plog "FAIL $cmd : $msg"
        return 0
    }
    plog "OK   $cmd"
    return 1
}

set db $DBS/route_drcfix.enc.dat
if {![file exists $db]} {
    set db $DBS/route.enc.dat
}
plog "database $db, SPEF $SPEF, period $PERIOD ns, input activity $ACT"
if {![try_log [list restoreDesign $db $TOP]]} {
    plog "ERROR: cannot open the database, run make asic-innovus first"
    exit 1
}
if {![try_log [list spefIn -rc_corner rc_typ $SPEF]]} {
    plog "ERROR: cannot read the SPEF"
    exit 1
}
try_log [list set_power_analysis_mode -reset]
try_log [list set_power_analysis_mode -method static -analysis_view av_setup -corner max]

# Run 1: vectorless
file mkdir $OUT/vectorless
try_log [list set_default_switching_activity -reset]
try_log [list read_activity_file -reset]
try_log [list set_default_switching_activity -input_activity $ACT -period $PERIOD]
try_log [list propagate_activity]
try_log [list report_power -outfile $OUT/vectorless/power.rpt]
try_log [list report_power -hierarchy 2 -outfile $OUT/vectorless/power_hier.rpt]

# Run 2: the activity of the GLS run, when it exists
if {[file exists $SAIF]} {
    file mkdir $OUT/saif
    try_log [list set_default_switching_activity -reset]
    try_log [list read_activity_file -reset]
    if {[try_log [list read_activity_file -format SAIF -scope $SCOPE $SAIF]]} {
        try_log [list report_power -outfile $OUT/saif/power.rpt]
        try_log [list report_power -hierarchy 2 -outfile $OUT/saif/power_hier.rpt]
    }
} else {
    plog "no SAIF at $SAIF, only the vectorless run. Run SAIF=1 NETLIST=asic/out_innovus/ASIC_Top_pnr.v make asic-gls first for the per testcase number"
}
plog "done. Copy only the text reports, never the database, SPEF or SAIF"
exit
