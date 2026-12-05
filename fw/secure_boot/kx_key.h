/*
 * kx_key.h -- Root key of the key exchange between an outside Host and the Secure core (M9)
 *
 * TEST KEY ONLY: the repository is public, so this key protects nothing. The Host holds the same 32 bytes.
 * It is separate from fw_key.h (image tag) and mbox_key.h (fixed mailbox key), so one key never serves two
 * purposes. The key is a constant of the Secure firmware, so it sits in the Secure ROM and never reaches the
 * Normal world. fw/tools/kx_host.py reads the 32 bytes of the kx_psk initializer below, so keep them as
 * 0x..u literals.
 *
 * Handshake: Nh = Host random (16 bytes), Ns = KX_NS_PREFIX (8 bytes) || 32-bit counter || 32-bit boot
 * epoch (little-endian, the epoch of mbox_service_boot).
 * Every label is 12 bytes. The session key is the first 16 bytes of the first HMAC:
 *   Ks = HMAC(kx_psk, "HRoT-KX1 key" || Nh || Ns)
 *   Ts = HMAC(kx_psk, "HRoT-KX1 soc" || Nh || Ns)   (the SoC proves it holds kx_psk)
 *   Th = HMAC(kx_psk, "HRoT-KX1 hst" || Nh || Ns)   (the Host proves it holds kx_psk)
 * Session ciphertexts use Ascon with Ks. Each direction has its own AD (SoC to Host "HRoT-SS1", Host to SoC
 * "HRoT-SH1"), so a frame the SoC sealed never opens as a Host frame (no reflection). Each direction has its own nonce prefix and a
 * 64-bit counter that restarts at 0 for each new Ks: SoC to Host "HRoTSN01", Host to SoC "HRoTHN01", so the
 * two directions never share a nonce. The SoC takes a Host frame only with that prefix and a counter not
 * below the next expected one (an old or repeated frame gets STATUS 7). A random Nh keeps Ks fresh only when the real Host starts the exchange, so
 * Ns must never repeat: a recorded session sent again with the same Ns would get the same Th and Ks, and its CMD
 * frames would be taken again. The boot epoch lives in the Secure RAM through every reset with the power on, so
 * Ns repeats only after a power loss on the FPGA (limit L18 of docs/spec/Security_Model.md).
 */
#ifndef KX_KEY_H
#define KX_KEY_H

#include <stdint.h>

#define KX_PSK_SIZE    32u
#define KX_LABEL_SIZE  12u
#define KX_NH_SIZE     16u
#define KX_NS_SIZE     16u
#define KX_TAG_SIZE    32u
#define KX_KEY_SIZE    16u

static const uint8_t kx_psk[KX_PSK_SIZE] = {
    0xC0u, 0xC1u, 0xC2u, 0xC3u, 0xC4u, 0xC5u, 0xC6u, 0xC7u,
    0xC8u, 0xC9u, 0xCAu, 0xCBu, 0xCCu, 0xCDu, 0xCEu, 0xCFu,
    0xD0u, 0xD1u, 0xD2u, 0xD3u, 0xD4u, 0xD5u, 0xD6u, 0xD7u,
    0xD8u, 0xD9u, 0xDAu, 0xDBu, 0xDCu, 0xDDu, 0xDEu, 0xDFu
};

static const uint8_t kx_label_key[KX_LABEL_SIZE + 1u] = "HRoT-KX1 key";
static const uint8_t kx_label_soc[KX_LABEL_SIZE + 1u] = "HRoT-KX1 soc";
static const uint8_t kx_label_hst[KX_LABEL_SIZE + 1u] = "HRoT-KX1 hst";

static const uint8_t kx_ns_prefix[8]   = { 'H', 'R', 'o', 'T', 'K', 'X', '0', '1' };
static const uint8_t kx_sess_prefix[8] = { 'H', 'R', 'o', 'T', 'S', 'N', '0', '1' };
static const uint8_t kx_host_prefix[8] = { 'H', 'R', 'o', 'T', 'H', 'N', '0', '1' };
static const uint8_t kx_sess_ad[8]     = { 'H', 'R', 'o', 'T', '-', 'S', 'S', '1' };   /* SoC to Host */
static const uint8_t kx_host_ad[8]     = { 'H', 'R', 'o', 'T', '-', 'S', 'H', '1' };   /* Host to SoC */

#endif /* KX_KEY_H */
