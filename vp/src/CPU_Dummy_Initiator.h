#ifndef CPU_DUMMY_INITIATOR_H
#define CPU_DUMMY_INITIATOR_H

// Stand-in Secure-world CPU that runs the real Secure Boot firmware (fw/secure_boot/secure_boot.c, P-13) and
// its HAL (fw/hal, -DHAL_HOST_MODEL). Every HAL register access becomes one TLM transaction on VP_Bus
// (hal_host_* hooks in main.cpp). The old built-in scenario with a golden hash in the Boot ROM is gone (02/12).
#include <systemc.h>
#include <tlm.h>
#include <tlm_utils/simple_initiator_socket.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

extern "C" {
#include "sha256_hal.h"
}
#include "secure_boot.h"

namespace vp_map {
    const uint64_t BOOT_ROM = 0x00000000;
    const uint64_t SYSCSR   = 0x40000000;
    const uint64_t UART0    = 0x40001000;
    const uint64_t WDT      = 0x40004000;
    const uint64_t SHA256   = 0x50000000;
    const uint64_t APP_ROM  = 0x60000000;
    const uint64_t IMEM     = 0x20000000;
    const uint64_t APP_RAM  = 0x20010000;
    const uint64_t SPI      = 0x20020000;
}

SC_MODULE(CPU_Dummy_Initiator) {
    tlm_utils::simple_initiator_socket<CPU_Dummy_Initiator> initiator_socket;

    int      bus_errors = 0;
    int      fw_result = -1;       // secure_boot_run() result (sb_result_t)

    SC_CTOR(CPU_Dummy_Initiator) : initiator_socket("initiator_socket") {
        SC_THREAD(run_secure_boot_sequence);
    }

    // 32-bit transactions. The delay is accumulated and waited right away (loosely timed, no quantum keeper)
    uint32_t access(bool write, uint64_t addr, uint32_t data) {
        tlm::tlm_generic_payload trans;
        sc_time delay = SC_ZERO_TIME;
        trans.set_command(write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND);
        trans.set_address(addr);
        trans.set_data_ptr(reinterpret_cast<unsigned char*>(&data));
        trans.set_data_length(4);
        trans.set_streaming_width(4);
        trans.set_byte_enable_ptr(nullptr);
        trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        initiator_socket->b_transport(trans, delay);
        if (trans.is_response_error()) {
            bus_errors++;
            std::printf("[%s] Bus error at 0x%08llx (%s)\n", sc_time_stamp().to_string().c_str(),
                        (unsigned long long)addr, trans.get_response_string().c_str());
        }
        wait(delay);
        return data;
    }
    uint32_t rd(uint64_t a)             { return access(false, a, 0); }
    void     wr(uint64_t a, uint32_t v) { access(true, a, v); }

    void run_secure_boot_sequence() {
        fw_result = secure_boot_run();
        sc_stop();
    }
};

#endif
