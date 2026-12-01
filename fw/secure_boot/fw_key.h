/*
 * fw_key.h -- HMAC-SHA256 key of the Normal firmware image (P-25, P-35)
 *
 * TEST KEY ONLY: the repository is public, so this key protects nothing. It is the old Boot_Verifier
 * KEY parameter, byte 0 first. A real chip keeps its key out of the source tree.
 *
 * The key is a constant of the Secure Boot firmware, so it ends up in .rodata in the Secure ROM.
 * fw/tools/rom_image.py reads the 32 bytes of the fw_key initializer below to sign the image, so
 * keep them as 0x..u literals.
 */
#ifndef FW_KEY_H
#define FW_KEY_H

#include <stdint.h>

#define FW_KEY_SIZE   32u

static const uint8_t fw_key[FW_KEY_SIZE] = {
    0x01u, 0x23u, 0x45u, 0x67u, 0x89u, 0xABu, 0xCDu, 0xEFu,
    0xFEu, 0xDCu, 0xBAu, 0x98u, 0x76u, 0x54u, 0x32u, 0x10u,
    0x0Fu, 0x1Eu, 0x2Du, 0x3Cu, 0x4Bu, 0x5Au, 0x69u, 0x78u,
    0x87u, 0x96u, 0xA5u, 0xB4u, 0xC3u, 0xD2u, 0xE1u, 0xF0u
};

#endif /* FW_KEY_H */
