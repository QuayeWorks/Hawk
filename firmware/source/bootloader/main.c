/*
 * hybridlink bootloader.
 *
 * QW Hawk. Single DFU interface, no vendor updater.
 * The application is started unless
 *   - the application asked to stay here (RAM mailbox), or
 *   - the application vector table does not look valid.
 *
 * A build marker, byte count and CRC32 occupy unused exception slots.
 * SPDX-License-Identifier: MIT
 */
#include <string.h>
#include "tusb.h"
#include "hal.h"
#include "layout.h"
#include "image.h"
/* ---- image writer ------------------------------------------------------ */

#define PAGE_MAX 1024u
static uint8_t first_page[PAGE_MAX];
static bool first_page_pending;

uint32_t image_flash_end(void)
{
    return FLASH_BASE_ADDR + hal_flash_size();
}

static bool vectors_ok(const uint32_t *v)
{
    uint32_t n = v[9];
    return v[0] == BOOT_MAILBOX_ADDR && (v[1] & 1u) &&
           v[1] >= APP_BASE + 236 && n >= 236 && n <= image_flash_end()-APP_BASE &&
           v[1] < APP_BASE + n && v[7] == HL_IMAGE_MAGIC && v[8] == 0x34485751u;
}

bool image_valid(void)
{
    const uint32_t *v = (const uint32_t *)APP_BASE;
    if (!vectors_ok(v)) return false;
    /* IEEE CRC32 with the checksum slot treated as zero. Integrity only. */
    const uint8_t *p = (const uint8_t *)v;
    uint32_t crc = ~0u;
    for (uint32_t i=0; i<v[9]; ++i) {
        crc ^= (i>=40 && i<44) ? 0 : p[i];
        for (int bit=0; bit<8; ++bit)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xEDB88320u);
    }
    return ~crc == v[10];
}

/* a DFU download started and not yet manifested */
static bool dfu_partial;
static uint32_t next_block, bytes_expected, bytes_seen;

bool image_erase(uint32_t page)
{
    if (page == APP_BASE) {
        dfu_partial = false;
        memset(first_page, 0xFF, sizeof(first_page));
        first_page_pending = true;
    }
    return hal_flash_erase_page(page);
}

bool image_write(uint32_t addr, const uint8_t *data, uint32_t len)
{
    uint32_t page = hal_flash_page_size();
    if (first_page_pending && addr < APP_BASE + page && addr + len > APP_BASE) {
        uint32_t lo = addr < APP_BASE ? APP_BASE - addr : 0;
        uint32_t hi = addr + len > APP_BASE + page ? APP_BASE + page - addr : len;
        memcpy(first_page + (addr + lo - APP_BASE), data + lo, hi - lo);
        if (lo && !hal_flash_write(addr, data, lo))
            return false;
        if (hi < len && !hal_flash_write(addr + hi, data + hi, len - hi))
            return false;
        return true;
    }
    return hal_flash_write(addr, data, len);
}

bool image_commit(void)
{
    if (!first_page_pending)
        return true;
    first_page_pending = false;
    return hal_flash_write(APP_BASE, first_page, hal_flash_page_size());
}

void image_discard(void)
{
    first_page_pending = false;
}

/* ---- standard DFU (interface 0) --------------------------------------- */

static bool manifested;
static uint32_t erased_upto;
static volatile bool leave;

uint32_t tud_dfu_get_timeout_cb(uint8_t alt, uint8_t state)
{
    (void)alt;
    return state == DFU_DNBUSY ? 30 : (state == DFU_MANIFEST ? 60 : 0);
}

void tud_dfu_download_cb(uint8_t alt, uint16_t block, const uint8_t *data, uint16_t len)
{
    (void)alt;
    uint32_t addr = APP_BASE + (uint32_t)block * CFG_TUD_DFU_XFER_BUFSIZE;

    hal_led(block & 1 ? LED_BLUE : LED_RED);
    if (block == 0) {
        manifested = false;
        erased_upto = APP_BASE;
        dfu_partial = false;
        image_discard();
        uint32_t hdr[11] = {0};
        if (len >= sizeof hdr) memcpy(hdr, data, sizeof hdr);
        if (!vectors_ok(hdr)) {
            tud_dfu_finish_flashing(DFU_STATUS_ERR_FIRMWARE);
            return;
        }
        bytes_expected = hdr[9];
        bytes_seen = 0;
    }
    if (block == 0) next_block = 0;
    if (block != next_block || (!dfu_partial && block) || !len ||
        len > CFG_TUD_DFU_XFER_BUFSIZE || addr + len > image_flash_end() ||
        addr != APP_BASE + bytes_seen || len > bytes_expected - bytes_seen) {
        dfu_partial = false;
        image_discard();
        tud_dfu_finish_flashing(DFU_STATUS_ERR_ADDRESS);
        return;
    }
    while (erased_upto < addr + len) {
        if (!image_erase(erased_upto)) {
            tud_dfu_finish_flashing(DFU_STATUS_ERR_ERASE);
            return;
        }
        erased_upto += hal_flash_page_size();
    }
    if (block == 0)
        dfu_partial = true;
    bool ok = image_write(addr, data, len);
    if (ok) { ++next_block; bytes_seen += len; }
    else { dfu_partial = false; image_discard(); }
    tud_dfu_finish_flashing(ok ? DFU_STATUS_OK : DFU_STATUS_ERR_PROG);
}

void tud_dfu_manifest_cb(uint8_t alt)
{
    (void)alt;
    if (!dfu_partial || bytes_seen != bytes_expected || !image_commit()) {
        tud_dfu_finish_flashing(DFU_STATUS_ERR_VERIFY);
        return;
    }
    manifested = true;
    dfu_partial = false;
    hal_led(LED_RED);
    tud_dfu_finish_flashing(image_valid() ? DFU_STATUS_OK : DFU_STATUS_ERR_FIRMWARE);
}

uint16_t tud_dfu_upload_cb(uint8_t alt, uint16_t block, uint8_t *data, uint16_t len)
{
    (void)alt;
#if !DFU_UPLOAD_ANY
    /* only hybridlink images are read back: other firmware installed
     * through the ST protocol (ST's own) stays unreadable over USB */
    if (*(const uint32_t *)(APP_BASE + HL_IMAGE_MAGIC_OFF) != HL_IMAGE_MAGIC)
        return 0;
#endif
    uint32_t addr = APP_BASE + (uint32_t)block * CFG_TUD_DFU_XFER_BUFSIZE;
    if (addr >= image_flash_end())
        return 0;
    if (addr + len > image_flash_end())
        len = (uint16_t)(image_flash_end() - addr);
    memcpy(data, (const void *)addr, len);
    return len;
}

void tud_dfu_abort_cb(uint8_t alt)
{
    (void)alt;
    if (dfu_partial) {
        image_discard();
        dfu_partial = false;
    }
}

void tud_dfu_detach_cb(void)
{
    leave = true;
}

void tud_umount_cb(void)
{
    if (manifested)
        leave = true;
}

/* ---- main ---------------------------------------------------------------- */

static bool stay_requested(void)
{
    bool req = BOOT_MAILBOX->magic == BOOT_MAGIC_DFU &&
               BOOT_MAILBOX->magic_inv == (uint32_t)~BOOT_MAGIC_DFU;
    BOOT_MAILBOX->magic = 0;
    BOOT_MAILBOX->magic_inv = 0;
    return req;
}

static void __attribute__((noreturn)) restart(void)
{
    uint32_t t = hal_millis();
    while (hal_millis() - t < 20)
        tud_task();
    hal_usb_disconnect();
    hal_delay_ms(20);
    hal_system_reset();
}

int main(void)
{
    hawk_detach_early();
    if (!stay_requested() && image_valid())
        hal_jump(APP_BASE);

    hal_init();
    hal_usb_init();
    tusb_rhport_init_t dev_init = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO };
    tusb_init(0, &dev_init);

    uint32_t blink = 0;
    bool on = false;
    for (;;) {
        tud_task();
        if (hal_millis() - blink > 250) {
            blink = hal_millis();
            on = !on;
            hal_led(on ? LED_BLUE : LED_OFF);
        }
        if (leave) {
            /* DETACH without a startable image does nothing: it must not
             * fire later, in the middle of the next download */
            if (image_valid())
                restart();
            leave = false;
        }
    }
}
