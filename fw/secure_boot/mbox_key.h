/*
 * mbox_key.h -- Ascon-AEAD128 key and nonce prefix of the mailbox service (I-10, P-36)
 *
 * TEST VALUES ONLY: the repository is public, so this key protects nothing. A real chip keeps its key
 * out of the source tree. The key is separate from the HMAC key of the firmware image (fw_key.h), so one
 * key never serves two purposes. Both are constants of the Secure firmware, so they sit in the Secure ROM.
 *
 * Nonce = mbox_nonce_prefix (8 bytes) || 64-bit counter (little-endian): the lower half goes up after each
 * ENCRYPT and starts at 0 on each boot, the upper half is the boot epoch (mbox_service_boot), kept in the Secure
 * RAM through every reset with the power on. There is no memory that survives a power cycle, so after a power
 * loss on the FPGA a nonce can repeat: limit L16 of docs/spec/Security_Model.md, accepted for the demo.
 */
#ifndef MBOX_KEY_H
#define MBOX_KEY_H

#include <stdint.h>

static const uint8_t mbox_key[16] = {
    0xA0u, 0xA1u, 0xA2u, 0xA3u, 0xA4u, 0xA5u, 0xA6u, 0xA7u,
    0xA8u, 0xA9u, 0xAAu, 0xABu, 0xACu, 0xADu, 0xAEu, 0xAFu
};

static const uint8_t mbox_nonce_prefix[8] = {
    0x48u, 0x52u, 0x6Fu, 0x54u, 0x4Eu, 0x43u, 0x30u, 0x31u      /* "HRoTNC01" */
};

#endif /* MBOX_KEY_H */
