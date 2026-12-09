# HRoT_SoC documentation

Progress, deadlines and the agreed interfaces (I-xx) of the two-zone Secure and Normal architecture are in the [Google Sheet "Tiến độ Kiến trúc hai vùng"](https://docs.google.com/spreadsheets/d/1KRVgqhBQTtMYmXy_JcUepT4pIpEweyZhe4eJqxbCPAY/edit) (Two-Zone Architecture Progress) (since 25/11). When the sheet and the files here disagree, follow the sheet. The old sheet ["HRoT_SoC — Tiến độ Đồ án 2"](https://docs.google.com/spreadsheets/d/13jJj9UP1Cxr8ZNFqzQnNTaiulD2_HaKOWAONfCnZnU4/edit) (HRoT_SoC - Project 2 Progress) keeps the history up to 25/11.

| Folder | File | Content | Owner |
| --- | --- | --- | --- |
| `spec/` | [SoC_Memory_Map.md](spec/SoC_Memory_Map.md) | Address and register map of the two worlds (bus, SYSCSR, UART, GPIO, TIMER, WDT, PLIC, Mailbox, IMEM, interrupts, boot sequence) | Nguyên |
| `diagrams/` | [README.md](diagrams/README.md) | A set of 21 architecture diagrams and operation flowcharts (overview, each block, Secure Boot, FSM, interrupts, reset, KV260 Pmod pins, VP, FPGA testbed), a multi-page `.drawio` file and PNGs for the report. The labels inside the diagrams are in Vietnamese. | Nguyên |
| `diagrams/` | `gui/` | Quartus II and Vivado screenshots as evidence for `project/PPA_FPGA.md`: PPA of DE2, DE10, Artix-7, KV260, Basys 3, Arty S7-50 and ZedBoard | Nguyên |
| `spec/` | [Security_Model.md](spec/Security_Model.md) | Assets, assumed attackers, security requirements SR-01..11 with traceability to RTL and tests, known limits | Nguyên |
| `spec/` | [SHA256_Register_Map.md](spec/SHA256_Register_Map.md) | Registers and hardware-HAL contract of the SHA-256 block | Phát |
| `spec/` | [Core_Datapath.md](spec/Core_Datapath.md) | Block diagram of the 5-stage RISC-V core datapath, mapped to RTL modules and the stall/flush/forward signals | Phát |
| `spec/` | [Mailbox_Ascon_Protocol.md](spec/Mailbox_Ascon_Protocol.md) | Mailbox protocol for Ascon-AEAD128 (I-10, P-36): message frame, ENCRYPT/DECRYPT commands, STATUS, key, nonce, AD | Phát |
| `verification/` | [SHA256_UVM_TestPlan.md](verification/SHA256_UVM_TestPlan.md) | UVM verification plan for SHA-256 | Phát |
| `guides/` | [Dev_Guide.md](guides/Dev_Guide.md) | Task split, core contracts, how to run the checks, code conventions | Phát |
| `project/` | [PPA_FPGA.md](project/PPA_FPGA.md) | FPGA PPA report of three kits (speed, resources, estimated power) for N-30 | Nguyên |
| `project/` | [ASIC_Flow.md](project/ASIC_Flow.md) | 11 steps of the ASIC flow (Genus, LEC, GLS, Innovus, Tempus, Voltus), commands and acceptance gate of each step, following the "Flow ASIC" (ASIC Flow) tab of the Sheet | Nguyên |

To change the address map or an interface between the two people: edit the file in `spec/`, update the "Mốc & Giao diện" (Milestones & Interfaces) tab in the sheet and tell the other person first.
