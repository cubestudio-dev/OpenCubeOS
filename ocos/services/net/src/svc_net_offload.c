/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-11b-fix1 (KI-WP11B-13)
 * File: services/net/src/svc_net_offload.c
 * Purpose: the network stack side of hardware frame offload - 802.1Q
 *          VLAN tags, transmit checksum offload (IPv4/TCP/UDP), TSO/LRO
 *          flags - as declared in interface/svc_net_offload.h.
 *
 * Three rules govern this file:
 *   1. The stack never writes a device register; it asks the driver
 *      through the driver_nic_ops_ext_t hooks what the device can do.
 *   2. Every offload the device does not take is completed in software,
 *      so an untagged, fully checksummed frame always reaches the wire.
 *   3. Software mode (no capability enabled) is byte-for-byte the
 *      behaviour the stack had before this file existed.
 */
#include "svc_net_offload.h"
#include "svc_net_drivers.h"
#include "svc_net_core.h"
#include "core_lib_string.h"

/* ---- interface configuration ---- */
static u8  g_vlan_tx_on;
static u16 g_vlan_tx_tci;
static svc_net_vlan_filter_t g_vlan_filter;
static svc_net_offload_stats_t g_stats;

/* ---- device hooks ---------------------------------------------------- */
static u32 caps_of(driver_nic_device_t *dev) {
    const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
    if (!ext || !ext->get_offload_caps) return 0;
    return ext->get_offload_caps(dev);
}

u32 svc_net_offload_caps(driver_nic_device_t *dev) {
    if (!dev) return 0;
    return caps_of(dev);
}

u32 svc_net_offload_enabled(driver_nic_device_t *dev) {
    if (!dev) return 0;
    const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
    if (!ext || !ext->get_offload) return 0;
    return ext->get_offload(dev);
}

u32 svc_net_offload_enable(driver_nic_device_t *dev, u32 enable) {
    if (!dev) return 0;
    /* under the NIC data lock: a driver may reset its chip in the hook */
    return driver_nic_set_offload(dev, enable & caps_of(dev));
}

/* ---- transmit -------------------------------------------------------- */
/* One's-complement sum of the 12-byte pseudo-header (RFC 793 3.1 / RFC
 * 768), NOT complemented: the value a checksum-offloading NIC expects in
 * the TCP/UDP checksum field and the value the software completion
 * starts from.  The addresses are u32 in network byte order (the stack's
 * IP4 representation), so shifting them apart yields the wire bytes. */
static u16 pseudo_sum(u32 src_ip, u32 dst_ip, u8 proto, int l4_len) {
    u8 ph[12];
    ph[0] = (u8)(src_ip >> 24); ph[1] = (u8)(src_ip >> 16);
    ph[2] = (u8)(src_ip >> 8);  ph[3] = (u8)src_ip;
    ph[4] = (u8)(dst_ip >> 24); ph[5] = (u8)(dst_ip >> 16);
    ph[6] = (u8)(dst_ip >> 8);  ph[7] = (u8)dst_ip;
    ph[8] = 0;
    ph[9] = proto;
    ph[10] = (u8)((l4_len >> 8) & 0xFF);
    ph[11] = (u8)(l4_len & 0xFF);
    /* internet_checksum() returns the complement of the folded sum */
    return (u16)~net_internet_checksum(ph, 12, 0);
}

int svc_net_offload_tx_prepare(u8 l4_proto, u32 src_ip, u32 dst_ip,
                               int l4_len, svc_net_offload_tx_t *req) {
    if (!req) return 0;
    memset(req, 0, sizeof(*req));
    if (l4_proto != 6 && l4_proto != 17) return 0;
    driver_nic_device_t *dev = driver_nic_active();
    if (!dev) return 0;
    u32 need = SVC_NET_OFFLOAD_TX_CSUM_IP |
               ((l4_proto == 6) ? SVC_NET_OFFLOAD_TX_CSUM_TCP
                                : SVC_NET_OFFLOAD_TX_CSUM_UDP);
    if ((svc_net_offload_enabled(dev) & need) != need) return 0;
    req->csum_ip = 1;
    req->csum_l4 = 1;
    req->l4_proto = l4_proto;
    req->l4_partial = pseudo_sum(src_ip, dst_ip, l4_proto, l4_len);
    return 1;
}

int svc_net_offload_tx_hdr_len(driver_nic_device_t *dev) {
    /* 18 bytes when the stack itself has to write the tag (an interface
     * tag is configured and the device does not insert it). */
    if (g_vlan_tx_on &&
        !(dev && (svc_net_offload_enabled(dev) & SVC_NET_OFFLOAD_TX_VLAN_TAG)))
        return 18;
    return 14;
}

int svc_net_offload_send(driver_nic_device_t *dev, u8 *frame, int total, int cap,
                         const svc_net_offload_tx_t *req) {
    if (!dev || !frame || total <= 0) return -1;
    svc_net_offload_tx_t r;
    if (req) r = *req;
    else memset(&r, 0, sizeof(r));
    /* The frame carries the tag already when the stack built it (18-byte
     * header); otherwise the interface tag is part of the request. */
    int tagged_by_stack = (total >= 18 && ((frame[12] << 8) | frame[13]) ==
                           SVC_NET_VLAN_TPID);
    if (!tagged_by_stack && g_vlan_tx_on) {
        r.vlan_tag = 1;
        r.vlan_tci = g_vlan_tx_tci;
    }
    u32 need = 0;
    if (r.vlan_tag) need |= SVC_NET_OFFLOAD_TX_VLAN_TAG;
    if (r.csum_ip) need |= SVC_NET_OFFLOAD_TX_CSUM_IP;
    if (r.csum_l4) need |= (r.l4_proto == 17) ? SVC_NET_OFFLOAD_TX_CSUM_UDP
                                              : SVC_NET_OFFLOAD_TX_CSUM_TCP;
    if (r.tso) need |= SVC_NET_OFFLOAD_TSO;
    /* Hardware: the device takes the whole request or none of it. */
    if (need != 0) {
        const driver_nic_ops_ext_t *ext = driver_nic_ext(dev);
        if (ext && ext->send_offload && (svc_net_offload_enabled(dev) & need) == need) {
            int rc = driver_nic_send_offload(dev, frame, total, &r);
            if (rc > 0) {
                if (r.vlan_tag) g_stats.tx_vlan_hw++;
                if (tagged_by_stack) g_stats.tx_vlan_sw++;   /* the stack built the tag */
                if (r.csum_ip || r.csum_l4) g_stats.tx_csum_hw++;
                if (r.tso) g_stats.tx_tso_hw++;
                return rc;
            }
        }
    }
    /* Software: there is no software segmentation - a large-send request
     * the device does not take is refused (the caller keeps its data). */
    if (r.tso) return -1;
    if (r.csum_ip || r.csum_l4) {
        if (svc_net_offload_sw_complete(frame, total, &r) != 0) return -1;
        g_stats.tx_csum_sw_complete++;
    }
    if (r.vlan_tag) {
        int n = svc_net_offload_vlan_insert(frame, total, r.vlan_tci, cap);
        if (n < 0) return -1;
        total = n;
        g_stats.tx_vlan_sw++;
    }
    int rc = driver_nic_send(dev, frame, total);
    if (rc > 0 && tagged_by_stack) g_stats.tx_vlan_sw++;   /* the stack built the tag */
    return rc;
}

/* ---- receive -------------------------------------------------------- */
int svc_net_offload_recv(driver_nic_device_t *dev, u8 *buf, int maxlen) {
    if (!dev || !buf || maxlen <= 0) return -1;
    svc_net_offload_rx_t rx;
    int len = driver_nic_recv_offload(dev, buf, maxlen, &rx);
    if (len < 18) return len;
    int tagged = rx.vlan_tagged ? 1 : 0;
    u16 tci = rx.vlan_tci;
    if (tagged) g_stats.rx_vlan_hw++;
    /* A tag the device left in the frame is removed here. */
    if (!tagged && ((buf[12] << 8) | buf[13]) == SVC_NET_VLAN_TPID) {
        if (svc_net_offload_vlan_extract(buf, len, &tci) < 0) return 0;
        len -= 4;
        tagged = 1;
        g_stats.rx_vlan_sw++;
    }
    if (tagged) {
        g_stats.rx_vlan_last_tci = tci;
        /* VID filter: with the filter on, a tagged frame is admitted only
         * when its VID is in the table (an empty table admits none - add
         * the VIDs before "filter on").  Untagged frames are never
         * filtered: they are the native LAN of the port. */
        if (g_vlan_filter.enabled) {
            int admit = 0;
            for (int i = 0; i < g_vlan_filter.count; i++)
                if (g_vlan_filter.vid[i] == SVC_NET_VLAN_VID(tci)) admit = 1;
            if (!admit) {
                g_stats.rx_vlan_filtered++;
                return 0;
            }
        }
    }
    if (rx.csum_valid && (rx.csum_ip_bad || rx.csum_l4_bad)) g_stats.rx_csum_bad++;
    return len;
}

/* ---- software helpers ------------------------------------------------ */
int svc_net_offload_vlan_insert(u8 *frame, int len, u16 tci, int cap) {
    if (!frame || len < 14) return -1;
    if (len + 4 > cap) return -1;
    /* dst|src|EtherType|payload  ->  dst|src|TPID|TCI|EtherType|payload:
     * the EtherType moves from bytes 12-13 to 16-17, the tag takes its place */
    memmove(frame + 16, frame + 12, (usize)(len - 12));
    frame[12] = (u8)(SVC_NET_VLAN_TPID >> 8);
    frame[13] = (u8)SVC_NET_VLAN_TPID;
    frame[14] = (u8)(tci >> 8);
    frame[15] = (u8)tci;
    return len + 4;
}

int svc_net_offload_vlan_extract(u8 *frame, int len, u16 *tci_out) {
    if (!frame || len < 18) return -1;
    if (((frame[12] << 8) | frame[13]) != SVC_NET_VLAN_TPID) return -1;
    u16 tci = (u16)((frame[14] << 8) | frame[15]);
    memmove(frame + 12, frame + 16, (usize)(len - 16));
    if (tci_out) *tci_out = tci;
    return len - 4;
}

int svc_net_offload_sw_complete(u8 *frame, int total,
                                const svc_net_offload_tx_t *req) {
    if (!frame || total < 34 || !req) return -1;
    int off = 14;
    int et = ((frame[12] << 8) | frame[13]);
    if (et == SVC_NET_VLAN_TPID) {         /* the tag is still in the frame */
        off = 18;
        et = ((frame[16] << 8) | frame[17]);
    }
    if (et != 0x0800) return -1;           /* IPv4 only */
    u8 *iph = frame + off;                 /* `off` is the L2 header length */
    int ihl = (iph[0] & 0x0F) * 4;
    if (ihl < 20) return -1;
    if (req->csum_ip) {
        iph[10] = 0; iph[11] = 0;
        u16 c = net_internet_checksum(iph, ihl, 0);
        /* the stack's checksums are stored in the u16's own (little-endian)
         * byte order - the same way every checksum in this stack is put
         * into a header struct */
        iph[10] = (u8)c; iph[11] = (u8)(c >> 8);
    }
    if (req->csum_l4 && iph[9] == req->l4_proto) {
        int ip_total = ((iph[2] << 8) | iph[3]);
        if (ip_total < ihl) return -1;
        u8 *l4 = iph + ihl;
        int l4_len = ip_total - ihl;
        /* The checksum field is at byte 16 of both TCP and UDP headers. */
        if (l4_len < 18) return -1;
        u16 partial = (u16)(l4[16] | (l4[17] << 8));
        l4[16] = 0; l4[17] = 0;
        u16 c = net_internet_checksum(l4, l4_len, (u32)partial);
        l4[16] = (u8)c; l4[17] = (u8)(c >> 8);
    }
    return 0;
}

/* ---- interface configuration ---------------------------------------- */
u16 svc_net_offload_vlan_tx_set(u16 vid) {
    if (vid == 0 || vid > 4094) {
        g_vlan_tx_on = 0;
        g_vlan_tx_tci = 0;
    } else {
        g_vlan_tx_on = 1;
        g_vlan_tx_tci = SVC_NET_VLAN_TCI(vid);
    }
    return g_vlan_tx_tci;
}

u16 svc_net_offload_vlan_tx_get(void) {
    return g_vlan_tx_on ? g_vlan_tx_tci : 0;
}

const svc_net_vlan_filter_t *svc_net_offload_vlan_filter_get(void) {
    return &g_vlan_filter;
}

int svc_net_offload_vlan_filter_enable(int on) {
    g_vlan_filter.enabled = on ? 1 : 0;
    return 0;
}

int svc_net_offload_vlan_filter_add(u16 vid) {
    if (vid == 0 || vid > 4094) return -1;
    for (int i = 0; i < g_vlan_filter.count; i++)
        if (g_vlan_filter.vid[i] == vid) return 0;
    if (g_vlan_filter.count >= SVC_NET_VLAN_MAX) return -1;
    g_vlan_filter.vid[g_vlan_filter.count++] = vid;
    return 0;
}

int svc_net_offload_vlan_filter_del(u16 vid) {
    for (int i = 0; i < g_vlan_filter.count; i++) {
        if (g_vlan_filter.vid[i] != vid) continue;
        for (int j = i; j + 1 < g_vlan_filter.count; j++)
            g_vlan_filter.vid[j] = g_vlan_filter.vid[j + 1];
        g_vlan_filter.count--;
        return 0;
    }
    return -1;
}

void svc_net_offload_get_stats(svc_net_offload_stats_t *out) {
    if (out) *out = g_stats;
}
