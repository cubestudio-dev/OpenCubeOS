/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11b-fix1 (KI-WP11B-13)
 * File: services/net/interface/svc_net_offload.h
 * Purpose: the contract between the network stack and a NIC driver for
 *          hardware frame offloads:
 *            - IEEE 802.1Q VLAN tags (insert on transmit, strip and
 *              report on receive, filter by VID),
 *            - transmit checksum computation for IPv4 / TCP / UDP,
 *            - segmentation (TSO) and receive coalescing (LRO) flags.
 *
 * NAK: svc_<net>_<offload> - the service-side interface of the net
 * stack's offload path.  This header only DECLARES; the stack side lives
 * in services/net/src/svc_net_offload.c and a device implements the
 * optional operations of driver_nic_ops_ext_t (drivers/net/drv_net_api.h).
 *
 * Layering rule: the stack never touches a device register.  It asks the
 * device what it can do (capabilities), what is switched on (enabled
 * bits) and hands each frame's request to the driver; whenever the device
 * cannot or does not take a request, the stack completes the work in
 * software (svc_net_offload_sw_*), so the frame on the wire is always
 * complete and correct.
 */
#ifndef SVC_NET_OFFLOAD_H
#define SVC_NET_OFFLOAD_H

#include "types.h"

/* The NIC registry entry (drivers/net/drv_net_api.h owns the definition). */
typedef struct driver_nic_device driver_nic_device_t;

/* ---- Capability bits: what a device can do in hardware --------------- */
#define SVC_NET_OFFLOAD_TX_VLAN_TAG    0x0001u  /* TAGC: insert the 802.1Q tag   */
#define SVC_NET_OFFLOAD_RX_VLAN_STRIP  0x0002u  /* RxVLAN: strip it, report TCI  */
#define SVC_NET_OFFLOAD_TX_CSUM_IP     0x0004u  /* IPCS: IPv4 header checksum    */
#define SVC_NET_OFFLOAD_TX_CSUM_TCP    0x0008u  /* TCPCS                           */
#define SVC_NET_OFFLOAD_TX_CSUM_UDP    0x0010u  /* UDPCS                           */
#define SVC_NET_OFFLOAD_RX_CSUM        0x0020u  /* checksum verdict per frame      */
#define SVC_NET_OFFLOAD_TSO            0x0040u  /* LGSEN + MSS: TCP large send     */
#define SVC_NET_OFFLOAD_LRO            0x0080u  /* receive coalescing              */

/* ---- Per-frame transmit request (stack -> driver) ------------------- */
typedef struct svc_net_offload_tx {
    u8   vlan_tag;     /* 1: the frame leaves the device with this tag   */
    u16  vlan_tci;     /* PRIO(15:13) CFI(12) VID(11:0)                  */
    u8   csum_ip;      /* 1: the device computes the IPv4 header checksum */
    u8   csum_l4;      /* 1: the device computes the TCP/UDP checksum;
                         the checksum field holds the PSEUDO-HEADER SUM   */
    u8   l4_proto;     /* IP protocol number of csum_l4 (6 TCP, 17 UDP)   */
    u16  l4_partial;   /* the pseudo-header sum stored in the checksum
                         field (for the software completion)              */
    u8   tso;          /* 1: segment this TCP payload (large send)        */
    u16  mss;          /* bytes of TCP payload per segment                 */
} svc_net_offload_tx_t;

/* ---- Per-frame receive report (driver -> stack) ---------------------- */
typedef struct svc_net_offload_rx {
    u8   vlan_tagged;  /* the frame arrived 802.1Q tagged (already stripped) */
    u16  vlan_tci;     /* the tag the device removed                    */
    u8   csum_valid;   /* the device produced checksum verdicts          */
    u8   csum_ip_bad;  /* IP header checksum failed                      */
    u8   csum_l4_bad;  /* TCP/UDP checksum failed                       */
    u8   coalesced;    /* LRO: one frame carries several segments        */
    u16  seg_count;    /* how many segments were coalesced                */
} svc_net_offload_rx_t;

/* ---- VLAN filter: the VIDs the interface accepts when it is on ------- */
#define SVC_NET_VLAN_MAX 8
typedef struct svc_net_vlan_filter {
    u8   enabled;
    u8   count;
    u16  vid[SVC_NET_VLAN_MAX];
} svc_net_vlan_filter_t;

#define SVC_NET_VLAN_TPID 0x8100u
#define SVC_NET_VLAN_TCI(vid) ((u16)((vid) & 0x0FFFu))
#define SVC_NET_VLAN_VID(tci) ((u16)((tci) & 0x0FFFu))

/* ---- Counters (diagnostics) ------------------------------------------ */
typedef struct svc_net_offload_stats {
    u64 tx_vlan_hw;         /* frames the device tagged in hardware       */
    u64 tx_vlan_sw;         /* frames the stack tagged in software       */
    u64 tx_csum_hw;         /* frames whose checksums the device computed */
    u64 tx_csum_sw_complete;/* offload requests completed in software     */
    u64 tx_tso_hw;          /* large-send descriptors handed to a device  */
    u64 rx_vlan_hw;         /* tagged frames reported by a device         */
    u64 rx_vlan_sw;         /* tagged frames stripped by the stack         */
    u64 rx_vlan_filtered;   /* tagged frames dropped by the VID filter    */
    u64 rx_csum_bad;        /* frames a device reported with a bad checksum*/
    u16 rx_vlan_last_tci;
} svc_net_offload_stats_t;

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Device capabilities (0 when the driver offers no offload ops) --- */
u32 svc_net_offload_caps(driver_nic_device_t *dev);
u32 svc_net_offload_enabled(driver_nic_device_t *dev);
/* Switch the given capability bits on; returns the bits actually in
 * force (the device may refuse some). */
u32 svc_net_offload_enable(driver_nic_device_t *dev, u32 enable);

/* ---- Transmit ------------------------------------------------------- */
/* Decide whether the stack must leave a transport checksum to the active
 * device (1) or compute it itself (0).  When 1 is returned `req` carries
 * the request and the pseudo-header sum for the checksum field. */
int svc_net_offload_tx_prepare(u8 l4_proto, u32 src_ip, u32 dst_ip,
                               int l4_len, svc_net_offload_tx_t *req);
/* Length of the Ethernet header the stack must build (14, or 18 when the
 * stack itself has to write the VLAN tag because the device does not). */
int svc_net_offload_tx_hdr_len(driver_nic_device_t *dev);
/* Hand one complete frame to the device.  `req` lists what was left to
 * the device; the function falls back to software for everything the
 * device does not take.  Returns the frame length or -1. */
int svc_net_offload_send(driver_nic_device_t *dev, u8 *frame, int total, int cap,
                         const svc_net_offload_tx_t *req);

/* ---- Receive -------------------------------------------------------- */
/* Poll one frame.  The frame is returned WITHOUT its VLAN tag (stripped
 * by the device or by the stack); a tagged frame whose VID the filter
 * does not admit is dropped here (returns 0). */
int svc_net_offload_recv(driver_nic_device_t *dev, u8 *buf, int maxlen);

/* ---- Software helpers (also the unit under test) -------------------- */
/* Insert the tag behind the source address: moves the payload, writes
 * TPID + TCI.  `cap` is the buffer size.  Returns the new length or -1. */
int svc_net_offload_vlan_insert(u8 *frame, int len, u16 tci, int cap);
/* Remove the tag behind the source address and report it. */
int svc_net_offload_vlan_extract(u8 *frame, int len, u16 *tci_out);
/* Compute the checksums a request left to a device. */
int svc_net_offload_sw_complete(u8 *frame, int total,
                                const svc_net_offload_tx_t *req);

/* ---- Interface configuration ---------------------------------------- */
/* Tag every transmitted frame with `vid` (0 = send untagged).  Returns
 * the TCI in force. */
u16  svc_net_offload_vlan_tx_set(u16 vid);
u16  svc_net_offload_vlan_tx_get(void);
const svc_net_vlan_filter_t *svc_net_offload_vlan_filter_get(void);
/* 0 on success, -1 when the table is full or the VID is invalid. */
int  svc_net_offload_vlan_filter_enable(int on);
int  svc_net_offload_vlan_filter_add(u16 vid);
int  svc_net_offload_vlan_filter_del(u16 vid);

void svc_net_offload_get_stats(svc_net_offload_stats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SVC_NET_OFFLOAD_H */
