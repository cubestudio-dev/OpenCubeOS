/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10c
 * File: drivers/snd/driver_snd_ac97.c
 * Purpose: Intel 82801AA/AB AC'97 audio controller driver.
 *
 * The legacy mainstream PCI sound card: Intel AC'97 (8086:2415 i82801AA,
 * 8086:2445 i82801AB, plus common OEM ids).  QEMU exposes it as
 * `-device AC97` with the same register layout.
 *
 * Register layout (per the Intel 82801AA datasheet, verified against
 * QEMU hw/audio/ac97):
 *
 *   BAR0 = NAM  (Native Audio Mixer, I/O): codec registers
 *           0x00 reset, 0x02 master volume, 0x18 PCM out volume,
 *           0x26 powerdown, 0x28 extended audio id, 0x2C PCM front
 *           DAC rate, 0x7C/0x7E vendor id.
 *   BAR1 = NABM (Native Audio Bus Mastering, I/O): DMA engines
 *           slot 0 PI @ 0x00, slot 1 PO @ 0x10, slot 2 MC @ 0x20,
 *           GLOB_CNT 0x2C, GLOB_STA 0x30, CAS 0x34.
 *           Per slot: BDBAR +0, CIV +4, LVI +5, SR +6, PICB +8,
 *           PIV +A, CR +B.
 *
 * PCM out (slot 1) programming:
 *   - sample rate: NAM 0x2C (0xBB80 = 48000, 0xAC44 = 44100)
 *   - BDL: 32 entries x 1 KiB buffers from one PMM block; each entry
 *     is {addr, len<<16 | IOC<<31} where len counts 16-bit samples
 *     (a stereo frame = 2 samples = 4 bytes).
 *   - CR = RPBM (run) | IOCE (completion IRQ on each buffer).
 *   - Position tracking: CIV * entry_bytes + (entry_samples - PICB)*2.
 *   - IRQ: PCI interrupt line -> arch_irq framework; the handler clears
 *     SR.BCIS/LVBCI (write-1) and counts completions.
 */
#include "drv_audio_ac97.h"
#include "drv_bus_pci.h"
#include "core_mm_pmm.h"
#include "arch_irq.h"
#include "drv_time_tsc.h"   /* WP-compat-and-security-hardening B3: wall-clock bounded waits */
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "drv_audio_api.h"
#include "drv_audio_api.h"
#include "core_sched.h"
#include "core_timer.h"
#include "drv_framework.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

/* NAM (mixer) registers */
#define AC97_REG_RESET          0x00
#define AC97_REG_MASTER_VOL     0x02
#define AC97_REG_PCM_OUT_VOL    0x18
#define AC97_REG_POWERDOWN      0x26
#define AC97_REG_EXT_AUDIO_ID   0x28
#define AC97_REG_PCM_FRONT_RATE 0x2c
#define AC97_REG_VENDOR_ID1     0x7c
#define AC97_REG_VENDOR_ID2     0x7e

/* NABM (bus master) offsets */
#define AC97_PO_BASE            0x10
#define AC97_BDBAR              0x00
#define AC97_CIV                0x04
#define AC97_LVI                0x05
#define AC97_SR                 0x06
#define AC97_PICB               0x08
#define AC97_CR                 0x0b
#define AC97_GLOB_CNT           0x2c
#define AC97_GLOB_STA           0x30

/* SR / CR bits */
#define AC97_SR_DCH             0x01
#define AC97_SR_CELV            0x02
#define AC97_SR_LVBCI           0x04
#define AC97_SR_BCIS            0x08
#define AC97_SR_FIFOE           0x10
#define AC97_CR_IOCE            0x10
#define AC97_CR_RR              0x02
#define AC97_CR_RPBM            0x01

/* GLOB_STA bits */
#define AC97_GS_POINT           (1u << 6)   /* PCM out interrupt */

/* BDL geometry */
#define AC97_BDL_ENTRIES        32
#define AC97_ENTRY_BYTES        1024        /* 256 samples = 128 frames */
#define AC97_ENTRY_SAMPLES      (AC97_ENTRY_BYTES / 2)
#define AC97_RING_BYTES         (AC97_BDL_ENTRIES * AC97_ENTRY_BYTES)

typedef struct driver_snd_ac97_dev {
    u16 nam;          /* mixer I/O base (BAR0) */
    u16 nabm;         /* bus master I/O base (BAR1) */
    u8  bus, dev, func;
    u16 vid, did;
    u16 codec_id1, codec_id2;

    u64 bdl_phys;     /* 32 entries x 8 bytes */
    u64 dma_phys;     /* 32 KiB contiguous PCM ring */
    u8 *dma;

    int running;
    u64 sw_pos;
    u32 rate;
    u8  channels;

    int irq;
    u64 irq_count;
    int up;
} driver_snd_ac97_dev_t;

static driver_snd_ac97_dev_t g_ac97;

/* forward decls */
static int driver_snd_ac97_ops_play(driver_snd_device_t *sdev, const void *buf, int len);
static int driver_snd_ac97_ops_stop(driver_snd_device_t *sdev);
static int driver_snd_ac97_ops_set_rate(driver_snd_device_t *sdev, u32 rate);
static int driver_snd_ac97_ops_set_volume(driver_snd_device_t *sdev, u32 vol);
static int driver_snd_ac97_ops_get_caps(driver_snd_device_t *sdev, driver_snd_caps_t *caps);
static const driver_snd_ops_t driver_snd_ac97_snd_ops = {
    .play       = driver_snd_ac97_ops_play,
    .stop       = driver_snd_ac97_ops_stop,
    .set_rate   = driver_snd_ac97_ops_set_rate,
    .set_volume = driver_snd_ac97_ops_set_volume,
    .get_caps   = driver_snd_ac97_ops_get_caps,
};

/* ---- I/O accessors ---- */
static inline void driver_snd_ac97_outb(u16 port, u8 v)  { __asm__ volatile("outb %0, %1" :: "a"(v),  "Nd"(port)); }
static inline void driver_snd_ac97_outw(u16 port, u16 v) { __asm__ volatile("outw %0, %1" :: "a"(v),  "Nd"(port)); }
static inline void driver_snd_ac97_outl(u16 port, u32 v) { __asm__ volatile("outl %0, %1" :: "a"(v),  "Nd"(port)); }
static inline u8   driver_snd_ac97_inb(u16 port)  { u8 v;  __asm__ volatile("inb %1, %0"  : "=a"(v) : "Nd"(port)); return v; }
static inline u16  driver_snd_ac97_inw(u16 port)  { u16 v; __asm__ volatile("inw %1, %0"  : "=a"(v) : "Nd"(port)); return v; }
static inline u32  driver_snd_ac97_inl(u16 port)  { u32 v; __asm__ volatile("inl %1, %0"  : "=a"(v) : "Nd"(port)); return v; }

static void driver_snd_ac97_log(const char *s) { screen_console_puts(s); }

/* ---- codec (mixer) register access ---- */

static u16 driver_snd_ac97_codec_read(driver_snd_ac97_dev_t *d, u8 reg) {
    /* CAS (codec access semaphore) must be clear before a read.
     * B3: wall-clock bounded (TSC) - the iteration cap alone is not a
     * time bound under a hypervisor (every port read is a VM exit).
     * B-vmx1 (WP-severe-fix-and-closure): PACED - one port read per
     * ~50 us of wall clock; B3 bounded the time, the pacing bounds
     * the VM-exit count (the actual VMware crawl). */
    u64 t0 = driver_tsc_read();
    u64 hz = 0;
    (void)driver_tsc_calibrated(&hz, (const char **)0);
    u64 budget = hz ? hz / 10ull : 0;              /* 100 ms */
    for (int t = 0; t < 100000; t++) {
        if (!(driver_snd_ac97_inb(d->nabm + 0x34) & 0x01)) break;
        driver_tsc_pause_us(50);
        if (budget && driver_tsc_read() - t0 > budget) break;
    }
    return driver_snd_ac97_inw(d->nam + reg);
}

static void driver_snd_ac97_codec_write(driver_snd_ac97_dev_t *d, u8 reg, u16 val) {
    driver_snd_ac97_outw(d->nam + reg, val);
}

/* ---- IRQ ---- */
static void driver_snd_ac97_irq_handler(void *ctx, arch_irq_frame_t *f) {
    (void)ctx; (void)f;
    driver_snd_ac97_dev_t *d = &g_ac97;
    if (!d->up) return;

    u32 sta = driver_snd_ac97_inl(d->nabm + AC97_GLOB_STA);
    if (!(sta & AC97_GS_POINT)) return;

    u16 sr = driver_snd_ac97_inw(d->nabm + AC97_PO_BASE + AC97_SR);
    if (sr & (AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE)) {
        driver_snd_ac97_outw(d->nabm + AC97_PO_BASE + AC97_SR,
                  sr & (AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE));
        d->irq_count++;
    }
}

/* ---- init ---- */

static int driver_snd_ac97_setup(driver_snd_ac97_dev_t *d, u8 bus, u8 dev, u8 func) {
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    d->vid = (u16)(ids & 0xffff);
    d->did = (u16)(ids >> 16);
    d->bus = bus; d->dev = dev; d->func = func;

    u32 bar0 = driver_pci_read_config(bus, dev, func, 0x10);
    u32 bar1 = driver_pci_read_config(bus, dev, func, 0x14);
    if (!(bar0 & 1) || !(bar1 & 1)) return -1;   /* both are I/O BARs */
    d->nam  = (u16)(bar0 & 0xFFFC);
    d->nabm = (u16)(bar1 & 0xFFFC);
    if (!d->nam || !d->nabm) return -1;
    driver_pci_enable_device(bus, dev, func);

    /* codec signature (sanity: must not be all-ones) */
    d->codec_id1 = driver_snd_ac97_codec_read(d, AC97_REG_VENDOR_ID1);
    d->codec_id2 = driver_snd_ac97_codec_read(d, AC97_REG_VENDOR_ID2);
    if (d->codec_id1 == 0xFFFF && d->codec_id2 == 0xFFFF) {
        driver_snd_ac97_log("ac97: primary codec not present\n");
        return -1;
    }

    /* reset the codec (register 0x00 write), then set the sample rate */
    driver_snd_ac97_codec_write(d, AC97_REG_RESET, 0x0000);
    {   /* B3: real ~1 ms codec settle delay (TSC), not a spin count */
        u64 hz = 0;
        (void)driver_tsc_calibrated(&hz, (const char **)0);
        if (hz) {
            u64 t0 = driver_tsc_read();
            while (driver_tsc_read() - t0 < hz / 1000ull) ;
        } else {
            for (int t = 0; t < 100000; t++) { }
        }
    }
    driver_snd_ac97_codec_write(d, AC97_REG_PCM_FRONT_RATE, 48000);
    /* PCM out volume: 0 dB, unmuted */
    driver_snd_ac97_codec_write(d, AC97_REG_PCM_OUT_VOL, 0x0000);
    driver_snd_ac97_codec_write(d, AC97_REG_MASTER_VOL, 0x0000);

    /* BDL: 32 entries x 8 bytes; one PMM frame is enough */
    u64 bdl = mem_pmm_alloc_frame();
    d->dma_phys = mem_pmm_alloc_contig(AC97_RING_BYTES / PMM_PAGE_SIZE);
    if (!bdl || !d->dma_phys) return -1;
    d->bdl_phys = bdl;
    d->dma = (u8 *)(uintptr_t)d->dma_phys;
    memset(d->dma, 0, AC97_RING_BYTES);

    volatile u32 *b32 = (volatile u32 *)(uintptr_t)bdl;
    for (int i = 0; i < AC97_BDL_ENTRIES; i++) {
        u32 addr = (u32)(d->dma_phys + (u64)i * AC97_ENTRY_BYTES);
        /* len = sample count (16-bit units); stereo frame = 2 samples */
        u32 ctl = (u32)(AC97_ENTRY_SAMPLES & 0xffff) | (1u << 31) /* IOC */;
        b32[i * 2 + 0] = addr & ~3u;
        b32[i * 2 + 1] = ctl;
    }

    /* program the PCM out slot: BDL base, last index, then run */
    driver_snd_ac97_outl(d->nabm + AC97_PO_BASE + AC97_BDBAR, (u32)bdl);
    driver_snd_ac97_outb(d->nabm + AC97_PO_BASE + AC97_LVI, AC97_BDL_ENTRIES - 1);
    driver_snd_ac97_outw(d->nabm + AC97_PO_BASE + AC97_SR,
              AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);

    /* IRQ from the PCI interrupt line */
    u32 icfg = driver_pci_read_config(bus, dev, func, 0x3c);
    int irq = (int)(icfg & 0xff);
    d->irq = -1;
    if (irq < 16 && arch_irq_register_handler(irq, driver_snd_ac97_irq_handler, NULL) == 0)
        d->irq = irq;

    d->rate = 48000;
    d->channels = 2;
    d->sw_pos = 0;
    d->running = 0;
    d->up = 1;
    return 0;
}

int driver_snd_ac97_init(driver_pci_dev_t *pdev) {
    driver_snd_ac97_dev_t *d = &g_ac97;
    if (d->up) return 0;

    u8 bus = 0, dev = 0, func = 0;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
        u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
        if ((ids & 0xffff) != 0x8086) return -1;
    } else {
        int found = driver_pci_find_device(0x8086, 0x2415, &bus, &dev, &func) == 0;
        if (!found) found = driver_pci_find_device(0x8086, 0x2445, &bus, &dev, &func) == 0;
        if (!found) found = driver_pci_find_device(0x8086, 0x2485, &bus, &dev, &func) == 0;
        if (!found) found = driver_pci_find_device(0x8086, 0x24C5, &bus, &dev, &func) == 0;
        if (!found) found = driver_pci_find_device(0x8086, 0x24D5, &bus, &dev, &func) == 0;
        if (!found) return -1;
    }

    if (driver_snd_ac97_setup(d, bus, dev, func) != 0) {
        d->up = 0;
        return -1;
    }

    char line[128];
    char n[8];
    strcpy(line, l0_tr_("audio_ac97_ac"));
    u64_to_hex(d->did, n, 4); strcat(line, n);
    strcat(line, " codec ");
    u64_to_hex(d->codec_id1, n, 4); strcat(line, n);
    strcat(line, ":");
    u64_to_hex(d->codec_id2, n, 4); strcat(line, n);
    strcat(line, " nam=0x");
    u64_to_hex(d->nam, n, 4); strcat(line, n);
    strcat(line, " nabm=0x");
    u64_to_hex(d->nabm, n, 4); strcat(line, n);
    strcat(line, " irq ");
    u64_to_hex((u64)(d->irq & 0xff), n, 2); strcat(line, n);
    screen_console_puts(line);
    screen_console_puts("\n");

    driver_snd_device_t nd;
    memset(&nd, 0, sizeof(nd));
    strcpy(nd.name, "ac97");
    nd.type = SND_TYPE_AC97;
    nd.bus = d->bus; nd.dev = d->dev; nd.func = d->func;
    nd.vendor_id = d->vid; nd.device_id = d->did;
    nd.rate = d->rate; nd.channels = d->channels; nd.volume = 100;
    nd.priv = d;
    int idx = snd_dev_add(&nd, &driver_snd_ac97_snd_ops);
    return idx >= 0 ? 0 : -1;
}

/* ---- playback ---- */

/* Consumed bytes, derived from CIV (current entry) and PICB (remaining
 * samples in the current entry). */
static u32 driver_snd_ac97_hw_pos(driver_snd_ac97_dev_t *d) {
    u8 civ = driver_snd_ac97_inb(d->nabm + AC97_PO_BASE + AC97_CIV);
    u16 picb = driver_snd_ac97_inw(d->nabm + AC97_PO_BASE + AC97_PICB);
    u32 consumed_in_entry = (u32)(AC97_ENTRY_SAMPLES - picb) * 2;
    return civ * AC97_ENTRY_BYTES + consumed_in_entry;
}

static void driver_snd_ac97_stream_start(driver_snd_ac97_dev_t *d) {
    /* BUG-0340 FIX (A9-10, stop->play half): stop() halts the engine by
     * writing CR.RR, and that reset clears the WHOLE bus-master register
     * set - QEMU v10.0.2 hw/audio/ac97.c nabm_writeb routes CR_RR into
     * reset_bm_regs(), which zeroes bdbar (line ~267) and lvi (~269),
     * and the Intel 82801 datasheet defines the same semantics.  The old
     * stream_start() rewrote only SR+CR, so a stop->play cycle fetched
     * buffer descriptors from physical 0 (garbage/silence; QEMU's IVT
     * reads as zeros so its regression did not catch it) and halted
     * after the first BD because LVI=0.  Reprogram BDBAR+LVI with the
     * values setup() wrote (kept in d->bdl_phys / AC97_BDL_ENTRIES)
     * before starting the run bit - the mirror of what Linux intel8x0
     * does at every prepare(). */
    driver_snd_ac97_outl(d->nabm + AC97_PO_BASE + AC97_BDBAR,
                         (u32)d->bdl_phys);
    driver_snd_ac97_outb(d->nabm + AC97_PO_BASE + AC97_LVI,
                         AC97_BDL_ENTRIES - 1);
    driver_snd_ac97_outw(d->nabm + AC97_PO_BASE + AC97_SR,
              AC97_SR_BCIS | AC97_SR_LVBCI | AC97_SR_FIFOE);
    driver_snd_ac97_outb(d->nabm + AC97_PO_BASE + AC97_CR, AC97_CR_IOCE | AC97_CR_RPBM);
    d->running = 1;
}

static int driver_snd_ac97_ops_play(driver_snd_device_t *sdev, const void *buf, int len) {
    driver_snd_ac97_dev_t *d = (driver_snd_ac97_dev_t *)sdev->priv;
    if (!d || !d->up) return -1;
    const u8 *src = (const u8 *)buf;
    int sent = 0;

    if (!d->running) driver_snd_ac97_stream_start(d);

    while (sent < len) {
        u32 hw = driver_snd_ac97_hw_pos(d);
        u64 sw = d->sw_pos;
        u32 inflight = (u32)((sw - hw) & (AC97_RING_BYTES - 1));
        u32 free = AC97_RING_BYTES - 1 - inflight;
        if (free == 0) { core_sched_yield(); continue; }

        u32 ring_off = (u32)(sw & (AC97_RING_BYTES - 1));
        u32 chunk = (u32)(len - sent);
        if (chunk > free) chunk = free;
        if (chunk > AC97_RING_BYTES - ring_off)
            chunk = AC97_RING_BYTES - ring_off;
        if (chunk == 0) { core_sched_yield(); continue; }

        memcpy(d->dma + ring_off, src + sent, chunk);
        d->sw_pos += chunk;
        sent += (int)chunk;
    }
    return sent;
}

static int driver_snd_ac97_ops_stop(driver_snd_device_t *sdev) {
    driver_snd_ac97_dev_t *d = (driver_snd_ac97_dev_t *)sdev->priv;
    if (!d || !d->up) return -1;

    u64 deadline = core_timer_now_ms() + 2000;
    while (d->running && core_timer_now_ms() < deadline) {
        u32 hw = driver_snd_ac97_hw_pos(d);
        if (((d->sw_pos - hw) & (AC97_RING_BYTES - 1)) < 64) break;
        core_sched_yield();
    }
    driver_snd_ac97_outb(d->nabm + AC97_PO_BASE + AC97_CR, AC97_CR_IOCE);
    {   /* B3: wall-clock bounded */
        u64 t0 = driver_tsc_read();
        u64 hz = 0;
        (void)driver_tsc_calibrated(&hz, (const char **)0);
        u64 budget = hz ? hz / 10ull : 0;          /* 100 ms */
        for (int t = 0; t < 100000; t++) {
            if (driver_snd_ac97_inw(d->nabm + AC97_PO_BASE + AC97_SR) & AC97_SR_DCH) break;
            if (budget && (t & 0xFFu) == 0xFFu &&
                driver_tsc_read() - t0 > budget) break;
        }
    }
    /* BUG-0340 (A9-10, AC97 half): stop() left the engine position
     * registers (CIV/LVI/PIV/PICB) untouched while clearing the
     * software sw_pos, so the next play() computed a bogus inflight
     * count from a stale hardware position (the play loop then either
     * hung forever on a full ring or the ring tail was replayed first).
     * Writing CR.RR resets the whole bus-master register set
     * (verified against QEMU hw/audio/ac97.c nabm_writeb: CR_RR ->
     * reset_bm_regs -> civ=lvi=piv=picb=0; the Intel 82801 spec
     * defines the same reset semantics).  RR also clears RPBM/IOCE;
     * stream_start() rewrites both on the next play. */
    driver_snd_ac97_outb(d->nabm + AC97_PO_BASE + AC97_CR, AC97_CR_RR);
    {   /* B3: wall-clock bounded */
        u64 t0 = driver_tsc_read();
        u64 hz = 0;
        (void)driver_tsc_calibrated(&hz, (const char **)0);
        u64 budget = hz ? hz / 10ull : 0;          /* 100 ms */
        for (int t = 0; t < 100000; t++) {
            if (!(driver_snd_ac97_inb(d->nabm + AC97_PO_BASE + AC97_CR) & AC97_CR_RR)) break;
            if (budget && (t & 0xFFu) == 0xFFu &&
                driver_tsc_read() - t0 > budget) break;
        }
    }
    d->running = 0;
    d->sw_pos = 0;
    sdev->irqs = d->irq_count;
    return 0;
}

static int driver_snd_ac97_ops_set_rate(driver_snd_device_t *sdev, u32 rate) {
    driver_snd_ac97_dev_t *d = (driver_snd_ac97_dev_t *)sdev->priv;
    if (!d || !d->up) return -1;
    if (rate != 48000 && rate != 44100 && rate != 22050 && rate != 8000)
        return -1;
    if (d->running) return -1;
    driver_snd_ac97_codec_write(d, AC97_REG_PCM_FRONT_RATE, (u16)rate);
    d->rate = rate;
    return 0;
}

static int driver_snd_ac97_ops_set_volume(driver_snd_device_t *sdev, u32 vol) {
    driver_snd_ac97_dev_t *d = (driver_snd_ac97_dev_t *)sdev->priv;
    if (!d || !d->up) return -1;
    if (vol > 100) vol = 100;
    /* AC'97 volume: 0 = loudest, 0x1f steps of 1.5 dB, bit15 = mute.
     * Map 0..100 to the attenuation register value. */
    u32 att = ((100 - vol) * 0x1f) / 100;
    u16 v = (u16)(att | (att << 8));
    if (vol == 0) v |= 0x8080;
    driver_snd_ac97_codec_write(d, AC97_REG_PCM_OUT_VOL, v);
    return 0;
}

static int driver_snd_ac97_ops_get_caps(driver_snd_device_t *sdev, driver_snd_caps_t *caps) {
    driver_snd_ac97_dev_t *d = (driver_snd_ac97_dev_t *)sdev->priv;
    if (!d || !d->up) return -1;
    caps->rates = SND_RATE_8000 | SND_RATE_22050 | SND_RATE_44100 |
                  SND_RATE_48000;
    caps->min_channels = 1;
    caps->max_channels = 2;
    caps->bits8 = 0;
    caps->bits16 = 1;
    caps->bits32 = 0;
    caps->cur_rate = d->rate;
    caps->cur_volume = sdev->volume;
    return 0;
}

void driver_snd_ac97_print_state(void) {
    driver_snd_ac97_dev_t *d = &g_ac97;
    char line[128];
    char n[24];

    screen_console_puts(l0_tr_("audio_ac97_ac_2"));
    if (!d->up) {
        screen_console_puts(l0_tr_("audio_ac97_not_present"));
        return;
    }
    strcpy(line, "vid=0x");
    u64_to_hex(d->vid, n, 4); strcat(line, n);
    strcat(line, " did=0x");
    u64_to_hex(d->did, n, 4); strcat(line, n);
    strcat(line, " codec=");
    u64_to_hex(d->codec_id1, n, 4); strcat(line, n);
    strcat(line, ":");
    u64_to_hex(d->codec_id2, n, 4); strcat(line, n);
    screen_console_puts(line);

    u16 sr = driver_snd_ac97_inw(d->nabm + AC97_PO_BASE + AC97_SR);
    u8 civ = driver_snd_ac97_inb(d->nabm + AC97_PO_BASE + AC97_CIV);
    strcpy(line, " rate=");
    u64_to_str(d->rate, n); strcat(line, n);
    strcat(line, " stream=");
    strcat(line, d->running ? "running" : "stopped");
    strcat(line, " civ=");
    u64_to_str(civ, n); strcat(line, n);
    strcat(line, " sr=0x");
    u64_to_hex(sr, n, 2); strcat(line, n);
    strcat(line, " irqs=");
    u64_to_str(d->irq_count, n); strcat(line, n);
    screen_console_puts(line);
    screen_console_puts("\n");
}

/* ---- v2.0.0 file-local driver identity (collected at boot) ---- */
static int snd_probe_ac97(void) { return driver_snd_ac97_init(NULL); }
static const snd_drv_ops_t g_snd_probe_ac97 = { snd_probe_ac97 };
OC_DRIVER_DECL("snd", "ac97", &g_snd_probe_ac97, "AC97 audio");
