/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 2.0.0 - services/nic: driver-internal interface.
 *
 * Kernel-internal ONLY: NIC drivers (the NIC driver files, the wireless
 * bridge and the netfilter/netmap virtual cards) include this header
 * to add a probed card to the NIC service table.  NOT part of the L1
 * surface: the register-class entry was removed in v2.0.0; drivers
 * declare identity with OC_DRIVER_DECL("nic", ...) and call
 * nic_dev_add() from inside their probe.
 */
#ifndef OC_NIC_DRV_INTERNAL_H
#define OC_NIC_DRV_INTERNAL_H

#include "types.h"
#include "drv_bus_pci.h"
/* WP-11b-fix1 (KI-WP11B-13): the offload request/report types of the
 * optional operations below. */
#include "svc_net_offload.h"

/* ---- Registry limits ---- */
#define NIC_MAX_DEVICES  8
#define NIC_NAME_LEN     16
/* WP-11a: the widest Intel queue array we track per device.  igb/82576
 * documents up to 16 RX queues (IGB_NUM_QUEUES in the QEMU model), so
 * 16 is the ceiling; drivers report their real count through
 * nic_queue_info_t and never exceed this. */
#define NIC_MAX_QUEUES   16

/* ---- Driver families ----
 *
 * WP-11a adds the 10 GbE / 40 GbE / 100 GbE Intel families that were
 * missing from the v2.0.0 table.  Values are APPENDED (never renumbered)
 * so that the L1SVC op table in ocos/interface/l1_svc_ops.h and the
 * sysapi mirror keep their numbering. */
typedef enum {
    NIC_TYPE_E1000E  = 1,
    NIC_TYPE_IGB     = 2,
    NIC_TYPE_IXGBE   = 3,
    NIC_TYPE_RTL8139 = 4,
    NIC_TYPE_RTL8168 = 5,
    NIC_TYPE_RTL8125 = 6,
    NIC_TYPE_RTL810X = 7,
    NIC_TYPE_BCM57XX = 8,
    NIC_TYPE_OTHER   = 9,
    NIC_TYPE_E1000   = 10,   /* 8254x legacy (82540EM/82545GM/82541/82571) */
    NIC_TYPE_I40E    = 11,   /* X710 / XL710 / XXV710 */
    NIC_TYPE_ICE     = 12,   /* E810 */
    NIC_TYPE_E835    = 13,   /* E835 (800-series, PCI id 1248/1249/124a/1256) */
    NIC_TYPE_RTL8126 = 14,   /* WP-11b: RTL8126A 5GbE (PCI id 10EC:8126) */
    /* WP-11c-wired-nics-other: the Broadcom / Qualcomm Atheros / Marvell /
     * Aquantia / ASIX wired families (appended, never renumbered). */
    NIC_TYPE_ALX     = 15,   /* Atheros AR816x/AR817x (1969:1090..10A1, E0x1) */
    NIC_TYPE_ATL1    = 16,   /* Atheros L1 AR8151 (1969:1048)                 */
    NIC_TYPE_ATL1C   = 17,   /* Atheros L1C AR8131/8132/8151(v1)/8152 (1969:1062..) */
    NIC_TYPE_ATL1E   = 18,   /* Atheros L1E/L2E AR8121/AR8113 (1969:1026/1066) */
    NIC_TYPE_BNX2    = 19,   /* Broadcom NetXtreme II BCM5706/5708/5709     */
    NIC_TYPE_BNX2X   = 20,   /* Broadcom NetXtreme II 10G BCM5771x         */
    NIC_TYPE_SKY2    = 21,   /* Marvell Yukon-2 88E80xx (11AB:4340..436C)   */
    NIC_TYPE_ATLANTIC = 22,  /* Aquantia/Marvell AQC1xx (1D6A:0001..)      */
    NIC_TYPE_ASIX    = 23,   /* ASIX AX88772/AX88179 USB (USB stack pending - WP-14) */
    /* Bound for registration checks: the real last enumerator.  A new
     * family must be APPENDED above this line (never renumbered), so
     * NIC_TYPE_LAST always names the end of the list. */
    NIC_TYPE_LAST    = NIC_TYPE_ASIX
} driver_nic_type_t;

/* Per-driver operations.  send/recv are mandatory; link_status/get_mac
 * may be NULL (the framework then reports -1 / returns the MAC captured
 * at registration time).  set_mac is optional too (WP-11b): NULL when the
 * silicon has no writable station address; it must return 0 only after
 * reading the new address back from the device. */
typedef struct driver_nic_device driver_nic_device_t;

typedef struct driver_nic_ops {
    int (*send)(driver_nic_device_t *dev, const void *buf, int len);
    int (*recv)(driver_nic_device_t *dev, void *buf, int maxlen);
    int (*link_status)(driver_nic_device_t *dev);
    int (*get_mac)(driver_nic_device_t *dev, u8 mac[6]);
    int (*set_mac)(driver_nic_device_t *dev, const u8 mac[6]);
} driver_nic_ops_t;

/* One registered NIC.  name/type/mac/pci ids describe the hardware;
 * ops/priv bind the driver implementation. */
struct driver_nic_device {
    char     name[NIC_NAME_LEN];
    driver_nic_type_t type;
    u8       mac[6];
    u8       present;
    u8       bus, dev, func;
    u16      vendor_id, device_id;
    const driver_nic_ops_t *ops;
    void    *priv;
    int      index;
    const struct driver_nic_ops_ext *ext;   /* WP-11a optional getters */
};

/* Per-driver init entry points (see file-header documentation). */
int driver_nic_e1000e_init(driver_pci_dev_t *pdev);
void driver_nic_e1000e_resume(void);
/* WP-11a spec 4.4: S3 resume replay hooks.  Each family replays the
 * device-visible state against the rings that survived in RAM; i40e/ice
 * additionally re-establish firmware/AQ-owned queue enable state. */
void driver_nic_igb_resume(void);
void driver_nic_ixgbe_resume(void);
void driver_nic_i40e_resume(void);
void driver_nic_ice_resume(void);
int driver_nic_igb_init(driver_pci_dev_t *pdev);
int driver_nic_ixgbe_init(driver_pci_dev_t *pdev);
int driver_nic_rtl8139_init(driver_pci_dev_t *pdev);
int rtl8168_init(driver_pci_dev_t *pdev);
int rtl8125_init(driver_pci_dev_t *pdev);
int rtl810x_init(driver_pci_dev_t *pdev);
int rtl8126_init(driver_pci_dev_t *pdev);   /* WP-11b: RTL8126A 5GbE */
int bcm57xx_init(driver_pci_dev_t *pdev);

/* Best-effort probe for the remaining legacy families: 3Com 3c59x,
 * NVIDIA nForce.  Returns 0 when one of them initialised, -1 otherwise.
 * (The Atheros AR81xx and Marvell Yukon-2 BAR-only stubs that used to
 * live here were replaced by the real atl1 / atl1c / atl1e / alx and
 * sky2 drivers of WP-11c-wired-nics-other.) */
int other_nics_init(driver_pci_dev_t *pdev);
void other_nics_print_state(void);

/* WP-10-chinese_support-fix2: replay the active NIC's register
 * programming after an ACPI S3 resume (platform reset wiped the
 * device's register state; rings/buffers in RAM survived). */
void driver_nic_resume(void);

/* WP-11b spec 4.4: S3 resume replay hooks for the Realtek wired families
 * (same shape as the Intel hooks above). */
void driver_nic_rtl8139_resume(void);
void driver_nic_rtl8168_resume(void);
void driver_nic_rtl8125_resume(void);
void driver_nic_rtl810x_resume(void);
void driver_nic_rtl8126_resume(void);


#ifdef __cplusplus
extern "C" {
#endif

/* ---- WP-11a extension interfaces (spec 七) ----
 *
 * The specification requires three query interfaces on top of the
 * v2.0.0 send/recv/link/mac contract:
 *
 *   1. queue + RSS state  -> diagnostics and the throughput stress test
 *      need to know how many queues the device really runs and whether
 *      RSS is actually distributing across them;
 *   2. MSI/MSI-X state    -> the interrupt-routing audit must be able to
 *      report the mode the device ended up in (MSI-X / MSI / INTx /
 *      polling) and which vector was bound;
 *   3. per-queue counters -> the stress test needs per-queue RX counts to
 *      prove distribution instead of assuming it.
 *
 * Drivers that do not implement a getter leave the pointer NULL; the
 * generic accessors below then report "unsupported" (-1) so that the
 * upper layer never has to guess. */
typedef struct nic_queue_info {
    u16 num_tx_queues;      /* queues actually programmed and enabled  */
    u16 num_rx_queues;      /* queues actually programmed and enabled  */
    u16 num_msix_vectors;   /* MSI-X table entries the device exposes  */
    u8  rss_enabled;        /* RSS active in hardware                  */
    u8  rss_table_size;     /* RETA entries (0 when RSS is off)        */
    u8  rss_key_len;        /* RSSRK bytes programmed                  */
    u32 rss_type;           /* MRQC RSS Field Enable bits in force     */
    u64 queue_rx[NIC_MAX_QUEUES];   /* per-queue RX frame counters     */
    u64 queue_tx[NIC_MAX_QUEUES];   /* per-queue TX frame counters     */
} nic_queue_info_t;

typedef struct nic_irq_info {
    u8  mode;               /* bus_pci_irq_mode_t value as programmed  */
    u8  vector;             /* LAPIC vector bound (0 = none)           */
    u8  num_vectors;        /* MSI-X vectors actually mapped           */
    char mode_name[16];     /* "msix" / "msi" / "intx" / "polling"     */
} nic_irq_info_t;

/* Getters a driver may provide.  Both fill the caller's struct and
 * return 0 on success, -1 when the device cannot report it. */
typedef struct driver_nic_ops_ext {
    int (*get_queue_info)(driver_nic_device_t *dev, nic_queue_info_t *out);
    int (*get_irq_info)(driver_nic_device_t *dev, nic_irq_info_t *out);
    /* WP-11b-fix1 (KI-WP11B-13): hardware offload of VLAN tags, transmit
     * checksums and segmentation (contract: svc_net_offload.h).
     *   get_offload_caps - the SVC_NET_OFFLOAD_* bits the silicon and
     *                      this driver support, independent of state;
     *   get_offload      - the bits currently in force;
     *   set_offload      - switch `enable` on (other bits off) and
     *                      return the bits in force after a register
     *                      read-back; a device may refuse bits, 0 = none;
     *   send_offload     - transmit one frame applying `req`, return the
     *                      frame length, or -1 when the request cannot be
     *                      honoured in hardware (the stack then completes
     *                      it in software);
     *   recv_offload     - poll one frame and fill `rx` with the tag and
     *                      checksum information the device reported
     *                      (the frame itself is returned de-tagged).
     * Drivers without the hooks leave them NULL: the accessors in
     * services/net report no capability and the stack works in software. */
    u32  (*get_offload_caps)(driver_nic_device_t *dev);
    u32  (*get_offload)(driver_nic_device_t *dev);
    u32  (*set_offload)(driver_nic_device_t *dev, u32 enable);
    int  (*send_offload)(driver_nic_device_t *dev, const void *buf, int len,
                         const svc_net_offload_tx_t *req);
    int  (*recv_offload)(driver_nic_device_t *dev, void *buf, int maxlen,
                         svc_net_offload_rx_t *rx);
} driver_nic_ops_ext_t;

/* Probe descriptor each nic driver declares in its own file:
 *   static const nic_drv_ops_t g_probe = { my_probe };
 *   OC_DRIVER_DECL("nic", "e1000e", &g_probe, "Intel E1000E");
 * my_probe() scans the bus, inits the first match and adds the card
 * via nic_dev_add().  Returns 0 when a card was added. */
typedef struct {
    int (*probe)(void);   /* 0 = a card was found and added */
} nic_drv_ops_t;

/* Add a probed card to the NIC service table (was the L1-surface
 * driver_nic_register(); internal since v2.0.0). */
int nic_dev_add(driver_nic_device_t *dev, const driver_nic_ops_t *ops);

/* Register the optional WP-11a extension getters for a device.  Called
 * by a driver right after nic_dev_add(); `ext` must stay valid for the
 * device lifetime (drivers pass a static struct). */
int nic_dev_set_ext(int index, const driver_nic_ops_ext_t *ext);

/* Generic WP-11a accessors: resolve the active (or indexed) device and
 * call its getter.  Return -1 when the driver has no getter so callers
 * can print "unsupported" instead of fabricating values. */
int nic_get_queue_info(int index, nic_queue_info_t *out);
int nic_get_irq_info(int index, nic_irq_info_t *out);
/* WP-11b-fix1 (KI-WP11B-13): offload accessors, same convention (-1 /
 * 0 = "unsupported" instead of invented values). */
u32  nic_get_offload_caps(int index);
u32  nic_get_offload(int index);
u32  nic_set_offload(int index, u32 enable);

#ifdef __cplusplus
}
#endif

#endif /* OC_NIC_DRV_INTERNAL_H */
