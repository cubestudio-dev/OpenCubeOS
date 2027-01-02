/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11c-wired-nics-other
 * File: drivers/net/drv_net_bnx2x.c
 * Purpose: Broadcom NetXtreme II 10 GbE (bnx2x): BCM57710/57711/57712
 *          (E1 / E1H) and BCM57800/57810/57840 (E2), PCI 14E4:164E-166F
 *          and 168A-16AF.  DETECTION + FIRMWARE STAGE ONLY.
 *
 * Basis (B level - no official register manual is public; the A-level
 * search record is in the package verification record):
 *   Linux 6.12.124  drivers/net/ethernet/broadcom/bnx2x/
 *     bnx2x.h (chip classes, fw file names), bnx2x_fw_file_hdr.h (firmware
 *     file header), bnx2x_main.c (request_firmware path, "m:"), pci_ids.h.
 *   Only hardware facts were taken; the implementation is independent and
 *   Apache 2.0 (no GPL text copied, no firmware blob shipped).
 *
 * HONEST STATUS (documented gap - see KNOWN_ISSUES.md):
 *   This file implements what can be done without the device: the PCI id
 *   table, the E1/E1H/E2 classification, BAR0 mapping, the firmware file
 *   selection (/config/firmware/bnx2x-e1|e1h|e2-7.13.21.0.fw or the
 *   7.13.15.0 variant) with the file-header validation of the reference, and
 *   a READ-ONLY shared-memory stage: presence of the MCP bootcode, the
 *   bootcode revision, the running firmware version (XSEM PRAM), the station
 *   MAC from shmem port_hw_config and the link state from port_mb.
 *   The datapath bring-up of the reference is NOT implemented in this
 *   package: the firmware-file init-op interpreter (10 opcodes, storm-memory
 *   offsets from the file's iro table), the ILT/CDU client context, the
 *   SPQ/EQ slow path with the FUNCTION_START / CLIENT_SETUP / RSS / SET_MAC /
 *   FILTER_RULES ramrods, the eth TX BD / RX BD / CQE rings and the
 *   host-driven PHY bring-up of bnx2x_link.c (the reference refuses to touch
 *   the PHY without the bootcode and has no "MCP, bring the link up"
 *   command; the board-specific external PHY tables are several hundred
 *   register writes per board).  A detected card is therefore reported and
 *   left untouched: no card is registered, so the network stack never sees
 *   a non-functional device.  The reason is recorded in the package
 *   verification record and in KNOWN_ISSUES.md.
 */
#include "drv_net_api.h"
#include "drv_net_wp11c.h"
#include "bus_pci.h"
#include "drv_net_wireless.h"        /* wl_fw_read_file: framework firmware provider */
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_mm_heap.h"
#include "core_lib_i18n.h"
#include "drv_framework.h"

#define BNX2X_VENDOR           0x14E4
enum { B2X_E1, B2X_E1H, B2X_E2 };
static const struct { u16 did; u8 cls; } bnx2x_ids[] = {   /* pci_ids.h:2187-2244 */
    { 0x164E, B2X_E1 },                                                        /* 57710 */
    { 0x164F, B2X_E1H }, { 0x1650, B2X_E1H }, { 0x1662, B2X_E1H }, { 0x1663, B2X_E1H },
    { 0x166F, B2X_E1H },                                                       /* 57711/57711E/57712x */
    { 0x168A, B2X_E2 }, { 0x168D, B2X_E2 }, { 0x168E, B2X_E2 },               /* 57800/57840/57810 */
    { 0x16A1, B2X_E2 }, { 0x16A2, B2X_E2 }, { 0x16A4, B2X_E2 }, { 0x16A5, B2X_E2 },
    { 0x16A9, B2X_E2 }, { 0x16AD, B2X_E2 }, { 0x16AE, B2X_E2 }, { 0x16AF, B2X_E2 },
};
#define B2X_MISC_REG_CHIP_NUM  0xA408   /* bnx2x_reg.h:1501 */
#define B2X_FW_SECTIONS        13      /* bnx2x_fw_file_hdr.h: init_ops .. fw_version */

/* firmware file header: 13 big-endian (len, offset) pairs (bnx2x_fw_file_hdr.h) */
static int bnx2x_fw_validate(const u8 *img, u32 len) {
    if (len < B2X_FW_SECTIONS * 8) return -1;
    for (int i = 0; i < B2X_FW_SECTIONS; i++) {
        u32 l = ((u32)img[i * 8] << 24) | ((u32)img[i * 8 + 1] << 16) | ((u32)img[i * 8 + 2] << 8) | img[i * 8 + 3];
        u32 o = ((u32)img[i * 8 + 4] << 24) | ((u32)img[i * 8 + 5] << 16) | ((u32)img[i * 8 + 6] << 8) | img[i * 8 + 7];
        if (l == 0 || o > len || l > len - o || (o & 3)) return -1;    /* m:13423-13446 */
    }
    return 0;
}
static int bnx2x_fw_load(int cls) {
    static const char *names[3][2] = {
        { "/config/firmware/bnx2x-e1-7.13.21.0.fw",  "/config/firmware/bnx2x-e1-7.13.15.0.fw" },
        { "/config/firmware/bnx2x-e1h-7.13.21.0.fw", "/config/firmware/bnx2x-e1h-7.13.15.0.fw" },
        { "/config/firmware/bnx2x-e2-7.13.21.0.fw",  "/config/firmware/bnx2x-e2-7.13.15.0.fw" },
    };
    for (int v = 0; v < 2; v++) {
        u8 *buf = NULL;
        u32 len = 0;
        if (wl_fw_read_file(names[cls][v], &buf, &len) != 0) continue;   /* m:13413-13421 */
        int ok = bnx2x_fw_validate(buf, len);
        kfree(buf);
        if (ok == 0) return 0;
    }
    return -1;
}
/* ---- shared memory (shmem) stage: read-only facts the MCP bootcode publishes ----
 * shmem_region (hsi.h:1633-1675): validity_map[2] 0x0, dev_info 0x8 (bc_rev 0x8,
 * shared_hw_config 0xc .. 0x33, port_hw_config[port] 0x34 + port*400 with
 * mac_upper +16 / mac_lower +20 (hsi.h:360-393)), port_mb[port].link_status
 * 0x664 + port*16 (hsi.h:1194-1250), func_mb[port] 0x684 + port*0x2c. */
#define B2X_SHR_MEM_VALIDITY_MB          0x00200000u   /* hsi.h:1640 */
#define B2X_DEV_INFO                     0x8
#define B2X_PORT_HW_CFG(port)            (0x34 + (port) * 400)
#define B2X_PORT_HW_CFG_MAC_UPPER        16
#define B2X_PORT_HW_CFG_MAC_LOWER        20
#define B2X_PORT_MB_LINK_STATUS(port)    (0x664 + (port) * 16)
#define B2X_LINK_STATUS_LINK_UP          0x00000001u   /* hsi.h:1201 */
#define B2X_LINK_STATUS_SPEED_MASK       0x0000001Eu   /* hsi.h:1202 */
#define B2X_XSEM_REG_PRAM                0x2C0000      /* reg.h:5934: running firmware version */
#define B2X_MISC_REG_SHARED_MEM_ADDR     0xA2B4        /* reg.h:1838 */

static u32 b2x_sh(volatile u8 *mmio, u32 base, u32 off) { return *(volatile u32 *)(mmio + base + off); }

/* Reads the bootcode-published facts without writing to the chip.  Returns 1
 * when a valid MCP shmem was found, 0 otherwise (no bootcode: the reference
 * refuses to touch the PHY in that case, main.c:2395-2396). */
static int bnx2x_shmem_stage(volatile u8 *mmio, u8 port, char *line) {
    u32 shmem = *(volatile u32 *)(mmio + B2X_MISC_REG_SHARED_MEM_ADDR);   /* main.c:9646 */
    char n[24];
    if (shmem == 0 || shmem == 0xFFFFFFFFu) {                       /* main.c:9651-9654, 11028 */
        strcat(line, " mcp=none");
        return 0;
    }
    if (!(b2x_sh(mmio, shmem, 4 * port) & B2X_SHR_MEM_VALIDITY_MB)) { /* main.c:9657-9659 */
        strcat(line, " mcp=none");
        return 0;
    }
    strcat(line, " mcp=ok bc=");
    u64_to_hex(b2x_sh(mmio, shmem, B2X_DEV_INFO) >> 8, n, 4);      /* bc_ver (main.c:11050) */
    strcat(line, n);
    u32 fw = *(volatile u32 *)(mmio + B2X_XSEM_REG_PRAM);          /* cmn.c:2382-2387 */
    strcat(line, " fw=");
    u64_to_hex(fw & 0xFFu, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex((fw >> 8) & 0xFFu, n, 2); strcat(line, n); strcat(line, ".");
    u64_to_hex((fw >> 16) & 0xFFu, n, 2); strcat(line, n);
    u32 mu = b2x_sh(mmio, shmem, B2X_PORT_HW_CFG(port) + B2X_PORT_HW_CFG_MAC_UPPER);   /* main.c:11859 */
    u32 ml = b2x_sh(mmio, shmem, B2X_PORT_HW_CFG(port) + B2X_PORT_HW_CFG_MAC_LOWER);
    if ((mu & 0xFFFFu) != 0xFFFFu || ml != 0xFFFFFFFFu) {          /* bnx2x_set_mac_buf (main.c:11484) */
        u8 mac[6];
        mac[0] = (u8)(mu & 0xFFu); mac[1] = (u8)(mu >> 8);
        mac[2] = (u8)(ml & 0xFFu); mac[3] = (u8)((ml >> 8) & 0xFFu);
        mac[4] = (u8)((ml >> 16) & 0xFFu); mac[5] = (u8)(ml >> 24);
        strcat(line, " mac=");
        for (int k = 0; k < 6; k++) { u64_to_hex(mac[k], n, 2); strcat(line, n); if (k < 5) strcat(line, ":"); }
    } else {
        strcat(line, " mac=none");
    }
    u32 ls = b2x_sh(mmio, shmem, B2X_PORT_MB_LINK_STATUS(port));   /* port_mb[port].link_status */
    strcat(line, (ls & B2X_LINK_STATUS_LINK_UP) ? " link=up" : " link=down");
    return 1;
}

int bnx2x_init(driver_pci_dev_t *pdev) {
    u8 bus = 0, dev = 0, func = 0;
    int cls = -1;
    if (pdev) {
        bus = pdev->bus; dev = pdev->dev; func = pdev->func;
    } else {
        static u16 dids[sizeof(bnx2x_ids) / sizeof(bnx2x_ids[0])];
        for (unsigned i = 0; i < sizeof(dids) / sizeof(dids[0]); i++) dids[i] = bnx2x_ids[i].did;
        if (wp11c_find(BNX2X_VENDOR, dids, (int)(sizeof(dids) / sizeof(dids[0])), &bus, &dev, &func) != 0) return -1;
    }
    u32 ids = driver_pci_read_config(bus, dev, func, 0x00);
    u16 did = (u16)(ids >> 16);
    if ((u16)(ids & 0xFFFF) != BNX2X_VENDOR) return -1;
    for (unsigned i = 0; i < sizeof(bnx2x_ids) / sizeof(bnx2x_ids[0]); i++)
        if (bnx2x_ids[i].did == did) cls = bnx2x_ids[i].cls;
    if (cls < 0) return -1;
    volatile u8 *mmio = wp11c_map_bar0(bus, dev, func);
    if (!mmio) return -1;
    wp11c_pci_enable(bus, dev, func);                 /* memory space + bus master for the BAR0 reads */
    u32 chip = *(volatile u32 *)(mmio + B2X_MISC_REG_CHIP_NUM);    /* m:10943 */
    if (chip == 0xFFFFFFFFu) return -1;               /* main.c:11932-11936 */
    int fw = bnx2x_fw_load(cls);
    char line[160];
    char n[24];
    strcpy(line, l0_tr_("net_bnx2x_detected_at"));
    u64_to_hex(bus, n, 2);  strcat(line, n); strcat(line, ":");
    u64_to_hex(dev, n, 2);  strcat(line, n); strcat(line, ".");
    u64_to_hex(func, n, 1); strcat(line, n);
    strcat(line, " chip=");
    u64_to_hex(chip & 0xFFFF, n, 4); strcat(line, n);
    (void)bnx2x_shmem_stage(mmio, (u8)(func & 1), line);   /* BP_PORT = pfid & 1 (bnx2x.h:1361) */
    strcat(line, (fw == 0) ? " fwfile=ok" : " fwfile=missing");
    strcat(line, l0_tr_("net_bnx2x_datapath_not_implemented"));
    screen_console_puts(line);
    return -1;                      /* no card registered on purpose: see the file header */
}

/* ---- file-local driver identity, collected by the framework ---- */
static int nic_probe_bnx2x(void) { return bnx2x_init(NULL); }
static const nic_drv_ops_t g_nic_probe_bnx2x = { nic_probe_bnx2x };
OC_DRIVER_DECL("nic", "bnx2x", &g_nic_probe_bnx2x, "Broadcom NetXtreme II 10G BCM5771x/578xx (bnx2x: detection + firmware stage)");
