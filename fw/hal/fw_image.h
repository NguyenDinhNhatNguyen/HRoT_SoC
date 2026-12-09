/*
 * fw_image.h -- layout of the Normal firmware image for the two-world design (P-35, proposal 30/11)
 *
 * The Secure core reads the image from the ROM (SPI) through the Firewall into Secure RAM, checks the
 * tag and the version there, then copies the code to IMEM and the data to the Normal RAM (Doc section 0.C).
 *
 *   offset 0                      header, 32 bytes (fw_image_hdr_t)
 *   offset 32                     code, code_len bytes, copied to IMEM at 0x0000_0000 (Normal view)
 *   offset 32 + code_len          data, data_len bytes, copied to the start of the Normal RAM (.data)
 *   offset 32 + code_len + data_len   tag, 32 bytes = HMAC-SHA256(KEY, header || code || data)
 *
 * code_len and data_len are multiples of 4. The tag covers the header, so the version and both lengths
 * cannot be changed without the key. All header words are little-endian, as the cores store them.
 *
 * Sizes: code up to the 4 KB IMEM, data up to 1 KB, so a full image is 32 + 4096 + 1024 + 32 = 5184 bytes.
 * Today the flash is the 4 KB App ROM, so header + code + data + tag must fit 4096 bytes (fw/app/app.ld and
 * rom_image.py check it). A full image fits the 8 KB Secure RAM with about 3 KB left for the Secure firmware
 * (without the image buffer its .bss, the 12-byte boot epoch record and the 1 KB stack use about 1.4 KB
 * since M9). Raising FW_IMAGE_DATA_MAX needs the Secure RAM budget checked again.
 *
 * Anti-rollback: the Secure firmware refuses an image whose version is below FW_IMAGE_MIN_VERSION, a
 * constant built into the Secure ROM. There is no one-time-programmable memory, so the floor only moves
 * with a new Secure ROM (limit noted in the Doc section 8).
 */
#ifndef FW_IMAGE_H
#define FW_IMAGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FW_IMAGE_MAGIC         0x57465248u   /* "HRFW" in memory order */
#define FW_IMAGE_FORMAT        1u            /* bump when this layout changes */
#define FW_IMAGE_HDR_SIZE      32u
#define FW_IMAGE_TAG_SIZE      32u
#define FW_IMAGE_CODE_MAX      4096u         /* IMEM size */
#define FW_IMAGE_DATA_MAX      1024u
#define FW_IMAGE_MAX           (FW_IMAGE_HDR_SIZE + FW_IMAGE_CODE_MAX + FW_IMAGE_DATA_MAX + FW_IMAGE_TAG_SIZE)

#ifndef FW_IMAGE_MIN_VERSION
#define FW_IMAGE_MIN_VERSION   1u
#endif

typedef struct {
    uint32_t magic;        /* FW_IMAGE_MAGIC                                   */
    uint32_t format;       /* FW_IMAGE_FORMAT                                  */
    uint32_t version;      /* firmware version, checked against the floor      */
    uint32_t code_len;     /* bytes, multiple of 4, 1..FW_IMAGE_CODE_MAX       */
    uint32_t data_len;     /* bytes, multiple of 4, 0..FW_IMAGE_DATA_MAX       */
    uint32_t reserved[3];  /* zero                                             */
} fw_image_hdr_t;

/* Offset of the tag inside an image with a valid header */
static inline uint32_t fw_image_tag_off(const fw_image_hdr_t *h)
{
    return FW_IMAGE_HDR_SIZE + h->code_len + h->data_len;
}

/* Header checks done before the tag is computed. Returns 1 when the header is usable */
static inline int fw_image_hdr_ok(const fw_image_hdr_t *h)
{
    if (h->magic != FW_IMAGE_MAGIC || h->format != FW_IMAGE_FORMAT)
        return 0;
    if (h->code_len == 0u || h->code_len > FW_IMAGE_CODE_MAX || (h->code_len & 3u) != 0u)
        return 0;
    if (h->data_len > FW_IMAGE_DATA_MAX || (h->data_len & 3u) != 0u)
        return 0;
    if (h->reserved[0] != 0u || h->reserved[1] != 0u || h->reserved[2] != 0u)
        return 0;
    return 1;
}

#ifdef __cplusplus
}
#endif
#endif /* FW_IMAGE_H */
