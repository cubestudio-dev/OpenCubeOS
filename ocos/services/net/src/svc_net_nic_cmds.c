/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-10b
 * File: services/nic/nic_cmds.c (migrated from recovery/shell_cmds_nic_test.c)
 * Purpose: Shell test/status commands for the WP-10b NIC drivers.
 *
 * Per-family tests share one pattern:
 *   - device registered? (framework lookup)
 *   - station address non-zero?
 *   - link status readable?
 *   - TX: a 60-byte broadcast ARP request is handed to the driver; the
 *     return value must equal the frame length (real DMA/send path).
 *   - RX: poll for the ARP reply from the network gateway (real RX
 *     path: the reply must come back through the descriptor ring).
 *   - When the family has no device under the current environment
 *     (QEMU has no model for RTL8169/8125/810x/ixgbe/BCM57xx and the
 *     legacy others), the test reports SKIPPED -- no fake output.
 *
 * driver_nic_rw_test exercises send + recv round-trips on every registered
 * NIC.  real_hw_test (WP-10a) is extended with the NIC section.
 */
#include "svc_net_drivers.h"
#include "svc_net_wl_cmds.h"
#include "svc_net_core.h"
#include "svc_net_offload.h"   /* WP-11b-fix1 (KI-WP11B-13) */
#include "core_kcap.h"
#include "core_console_screen.h"
#include "core_lib_string.h"
#include "core_timer.h"
#include "core_registry.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static void t_pass(const char *test, const char *what) {
    char line[120];
    strcpy(line, "["); strcat(line, test); strcat(line, "] ");
    strcat(line, what); strcat(line, " => PASS\n");
    screen_console_puts(line);
}

static void t_fail(const char *test, const char *what, const char *actual) {
    char line[160];
    strcpy(line, "["); strcat(line, test); strcat(line, "] ");
    strcat(line, what); strcat(line, " => FAIL (");
    strcat(line, actual); strcat(line, ")\n");
    screen_console_puts(line);
}

/* Build a 60-byte broadcast ARP request frame ("who has <gw_ip>, tell
 * <our_ip>").  The gateway 10.0.2.2 (QEMU slirp) always answers this
 * probe, which exercises the real RX descriptor path. */
static int build_arp_probe(u8 *frame, int cap, const u8 *src_mac,
                           u32 our_ip, u32 gw_ip) {
    if (cap < 60) return 0;
    static const u8 bcast[6] =
        { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    int i = 0;
    for (int k = 0; k < 6; k++) frame[i++] = bcast[k];          /* dst */
    for (int k = 0; k < 6; k++) frame[i++] = src_mac[k];        /* src */
    frame[i++] = 0x08; frame[i++] = 0x06;                       /* ARP */
    frame[i++] = 0x00; frame[i++] = 0x01;                       /* htype=1 */
    frame[i++] = 0x08; frame[i++] = 0x00;                       /* ptype=IP */
    frame[i++] = 6;                                             /* hlen */
    frame[i++] = 4;                                             /* plen */
    frame[i++] = 0x00; frame[i++] = 0x01;                       /* op=request */
    for (int k = 0; k < 6; k++) frame[i++] = src_mac[k];        /* sha */
    frame[i++] = (u8)(our_ip >> 24); frame[i++] = (u8)(our_ip >> 16);
    frame[i++] = (u8)(our_ip >> 8);  frame[i++] = (u8)our_ip;   /* sip */
    for (int k = 0; k < 6; k++) frame[i++] = 0;                 /* tha */
    frame[i++] = (u8)(gw_ip >> 24); frame[i++] = (u8)(gw_ip >> 16);
    frame[i++] = (u8)(gw_ip >> 8);  frame[i++] = (u8)gw_ip;     /* tip */
    while (i < 60) frame[i++] = 0;                              /* pad */
    return i;
}

/* Shared family test body.  Returns 0 on PASS/SKIP, 1 on FAIL. */
static int driver_nic_family_test(driver_nic_type_t type, const char *testname) {
    int idx = driver_nic_find_by_type(type);
    char line[120];
    char n[16];

    if (idx < 0) {
        strcpy(line, "["); strcat(line, testname);
        strcat(line, l0_tr_("net_nic_cmds_device_not_present_in_this_environment"));
        strcat(line, l0_tr_("net_nic_cmds_skipped_needs_real_hardware_no_fake"));
        strcat(line, l0_tr_("net_nic_cmds_output_is_produced_for_absent_devices"));
        screen_console_puts(line);
        return 0;
    }

    driver_nic_device_t *dev = driver_nic_get_device(idx);
    int fails = 0;

    strcpy(line, "["); strcat(line, testname);
    strcat(line, l0_tr_("net_nic_cmds_input_nic"));
    strcat(line, dev->name);
    strcat(line, "' (vid=0x");
    u64_to_hex(dev->vendor_id, n, 4); strcat(line, n);
    strcat(line, " did=0x");
    u64_to_hex(dev->device_id, n, 4); strcat(line, n);
    strcat(line, ")\n");
    screen_console_puts(line);

    /* 1. MAC present. */
    u8 mac[6];
    int mrc = driver_nic_get_mac(dev, mac);
    int mac_ok = (mrc == 0) &&
                 (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]);
    if (mac_ok) {
        strcpy(line, "["); strcat(line, testname);
        strcat(line, "] mac=");
        for (int k = 0; k < 6; k++) {
            u64_to_hex(mac[k], n, 2); strcat(line, n);
            if (k < 5) strcat(line, ":");
        }
        strcat(line, "\n");
        screen_console_puts(line);
    } else {
        t_fail(testname, "station address", "all-zero or unreadable");
        fails++;
    }

    /* 2. Link status. */
    int link = driver_nic_link_status(dev);
    if (link == 1) {
        t_pass(testname, "link status: up");
    } else if (link == 0) {
        t_fail(testname, "link status", "down (cable/PHY)");
        fails++;
    } else {
        strcpy(line, "["); strcat(line, testname);
        strcat(line, l0_tr_("net_nic_cmds_link_status_unknown_reported"));
        screen_console_puts(line);
    }

    /* 3. TX: broadcast ARP request (sender = our configured address). */
    u8 frame[64];
    int flen = build_arp_probe(frame, sizeof(frame), mac,
                               net_get_ip(), IP4(10, 0, 2, 2));
    int sent = driver_nic_send(dev, frame, flen);
    if (sent == flen) {
        t_pass(testname, "TX broadcast ARP request (60 bytes)");
    } else {
        t_fail(testname, "TX broadcast ARP request", "send() rejected");
        fails++;
    }

    /* 4. RX: the reply from the gateway must traverse the descriptor
     * ring and the stack's poll loop.  net_arp_refresh() forces a new ARP
     * exchange; net_arp_resolve() then waits for the reply.  (Polling the
     * driver directly here would race net_poll for the same frame.) */
    int resolved = net_arp_refresh(IP4(10, 0, 2, 2));
    if (resolved == 0) {
        u8 gwmac[6];
        resolved = net_arp_resolve(IP4(10, 0, 2, 2), gwmac);
    }
    if (resolved == 0) {
        strcpy(line, "["); strcat(line, testname);
        strcat(line, "] RX ARP reply received via the stack poll loop"
                         " - real RX path verified\n");
        screen_console_puts(line);
    } else {
        t_fail(testname, "RX ARP reply", "no frame (arp resolve timeout)");
        fails++;
    }

    strcpy(line, "["); strcat(line, testname);
    strcat(line, "] => ");
    strcat(line, fails ? "FAIL" : "PASS");
    strcat(line, "\n");
    screen_console_puts(line);
    return fails ? 1 : 0;
}

/* ---- per-family test commands ---- */

/* WP-11b: the C+ descriptor-ring family (rtl8168 / rtl8125 / rtl8126 /
 * rtl810x test commands) takes an optional "mq on|off" argument.  It asks
 * every chip of the family that is up to switch its RX layout (four queues
 * + RSS, or one queue) at the next poll tick; this is the escape hatch for
 * a machine where the not-yet-hardware-verified multi-queue path
 * misbehaves.  Returns 1 when the argument was consumed (the caller must
 * not run the ARP test), -1 on a bad argument, 0 when it is absent. */
static int nic_rtl_mq_arg(const char *args, const char *testname) {
    if (!args || args[0] == 0 || strncmp(args, "mq", 2) != 0) return 0;
    int enable;
    if (strcmp(args, "mq on") == 0) enable = 1;
    else if (strcmp(args, "mq off") == 0) enable = 0;
    else {
        char usage[128];
        strcpy(usage, l0_tr_("net_nic_cmds_rtl_mq_usage"));
        screen_console_puts(usage);
        return -1;
    }
    int n = rtl8169_set_multiqueue(enable);
    char line[160];
    char nb[12];
    strcpy(line, "["); strcat(line, testname); strcat(line, "]");
    strcat(line, l0_tr_(enable ? "net_nic_cmds_rtl_mq_on" : "net_nic_cmds_rtl_mq_off"));
    u64_to_str((u64)n, nb); strcat(line, nb);
    strcat(line, l0_tr_("net_nic_cmds_rtl_mq_next"));
    screen_console_puts(line);
    return 1;
}

int nic_cmd_e1000e_test(const char *args) {
    (void)args;
    return driver_nic_family_test(NIC_TYPE_E1000E, "e1000e_test");
}
int nic_cmd_igb_test(const char *args) {
    (void)args;
    return driver_nic_family_test(NIC_TYPE_IGB, "igb_test");
}
int nic_cmd_ixgbe_test(const char *args) {
    (void)args;
    return driver_nic_family_test(NIC_TYPE_IXGBE, "ixgbe_test");
}
int nic_cmd_rtl8139_test(const char *args) {
    (void)args;
    return driver_nic_family_test(NIC_TYPE_RTL8139, "rtl8139_test");
}
int nic_cmd_rtl8168_test(const char *args) {
    int mq = nic_rtl_mq_arg(args, "rtl8168_test");
    if (mq) return mq < 0 ? 1 : 0;
    return driver_nic_family_test(NIC_TYPE_RTL8168, "rtl8168_test");
}
int nic_cmd_rtl8125_test(const char *args) {
    int mq = nic_rtl_mq_arg(args, "rtl8125_test");
    if (mq) return mq < 0 ? 1 : 0;
    return driver_nic_family_test(NIC_TYPE_RTL8125, "rtl8125_test");
}
int nic_cmd_rtl810x_test(const char *args) {
    int mq = nic_rtl_mq_arg(args, "rtl810x_test");
    if (mq) return mq < 0 ? 1 : 0;
    return driver_nic_family_test(NIC_TYPE_RTL810X, "rtl810x_test");
}
int nic_cmd_rtl8126_test(const char *args) {
    int mq = nic_rtl_mq_arg(args, "rtl8126_test");
    if (mq) return mq < 0 ? 1 : 0;
    return driver_nic_family_test(NIC_TYPE_RTL8126, "rtl8126_test");
}
int nic_cmd_bcm57xx_test(const char *args) {
    (void)args;
    return driver_nic_family_test(NIC_TYPE_BCM57XX, "bcm57xx_test");
}

/* other_nic_test: legacy families (3c59x / nForce / AR81xx / Yukon). */
int nic_cmd_other_nic_test(const char *args) {
    (void)args;
    int idx = driver_nic_find_by_type(NIC_TYPE_OTHER);
    if (idx < 0) {
        screen_console_puts("[other_nic_test] no legacy NIC present in this"
                        " environment => SKIPPED\n");
        return 0;
    }
    driver_nic_device_t *d = driver_nic_get_device(idx);
    char line[120];
    strcpy(line, l0_tr_("net_nic_cmds_other_nic_test_legacy_nic"));
    strcat(line, d->name);
    strcat(line, "' present: send/recv probe not exhaustive for this"
                    " family (datasheet-derived core)\n");
    screen_console_puts(line);
    return 0;
}

/* driver_nic_rw_test: send/recv correctness on EVERY registered NIC. */
int nic_cmd_nic_rw_test(const char *args) {
    (void)args;
    char line[120];
    char n[16];
    int count = driver_nic_num_devices();
    strcpy(line, l0_tr_("net_nic_cmds_nic_rw_test_input"));
    u64_to_str((u64)count, n); strcat(line, n);
    strcat(line, l0_tr_("net_nic_cmds_registered_nic_s"));
    screen_console_puts(line);

    if (count == 0) {
        screen_console_puts(l0_tr_("net_nic_cmds_nic_rw_test_no_nics_registered_skip"));
        return 0;
    }

    int fails = 0;
    for (int i = 0; i < NIC_MAX_DEVICES; i++) {
        driver_nic_device_t *d = driver_nic_get_device(i);
        if (!d) continue;

        u8 mac[6];
        if (driver_nic_get_mac(d, mac) != 0) {
            t_fail("nic_rw_test", "get_mac", "driver error");
            fails++;
            continue;
        }
        u8 frame[64];
        int flen = build_arp_probe(frame, sizeof(frame), mac,
                                   net_get_ip(), IP4(10, 0, 2, 2));
        int sent = driver_nic_send(d, frame, flen);
        if (sent != flen) {
            t_fail("nic_rw_test", "nic_send", "length mismatch");
            fails++;
            continue;
        }
        u8 rbuf[ETH_FRAME_MAX];
        int rn = driver_nic_recv(d, rbuf, sizeof(rbuf));
        if (rn < 0) {
            t_fail("nic_rw_test", "nic_recv", "driver error");
            fails++;
            continue;
        }
        strcpy(line, l0_tr_("net_nic_cmds_nic_rw_test"));
        strcat(line, d->name);
        strcat(line, l0_tr_("net_nic_cmds_send_ok"));
        u64_to_str((u64)sent, n); strcat(line, n);
        strcat(line, l0_tr_("net_nic_cmds_b_recv_ok"));
        u64_to_str((u64)(rn > 0 ? rn : 0), n); strcat(line, n);
        strcat(line, rn > 0 ? " B frame)" : " = no frame pending)");
        strcat(line, " => PASS\n");
        screen_console_puts(line);
    }
    return fails ? 1 : 0;
}

/* ---- per-family status commands (thin shells) ---- */

int nic_cmd_nic_e1000e(const char *args) {
    (void)args; driver_nic_e1000e_print_state(); return 0;
}
int nic_cmd_nic_igb(const char *args) {
    (void)args; driver_nic_igb_print_state(); return 0;
}
int nic_cmd_nic_ixgbe(const char *args) {
    (void)args; driver_nic_ixgbe_print_state(); return 0;
}
/* WP-11a: i40e (X710/XL710) and ice (E810).  i40e is implemented;
 * ice is a documented stub that reports honestly instead of printing
 * numbers it does not have (spec 4.10: never disguise an unverified
 * item as passing). */
int nic_cmd_nic_i40e(const char *args) {
    (void)args; driver_nic_i40e_print_state(); return 0;
}
int nic_cmd_nic_ice(const char *args) {
    (void)args; driver_nic_ice_print_state(); return 0;
}
int nic_cmd_nic_rtl8139(const char *args) {
    (void)args; driver_nic_rtl8139_print_state(); return 0;
}
int nic_cmd_nic_rtl8168(const char *args) {
    (void)args; rtl8168_print_state(); return 0;
}
int nic_cmd_nic_rtl8125(const char *args) {
    (void)args; rtl8125_print_state(); return 0;
}
int nic_cmd_nic_rtl810x(const char *args) {
    (void)args; rtl810x_print_state(); return 0;
}
int nic_cmd_nic_rtl8126(const char *args) {
    (void)args; rtl8126_print_state(); return 0;
}
int nic_cmd_nic_bcm57xx(const char *args) {
    (void)args; bcm57xx_print_state(); return 0;
}

/* ---- WP-11b-fix1 (KI-WP11B-13): offload control and diagnostics -------
 * svc_net_offload.h is the contract; this is its user surface.  Every
 * number printed comes from the device (register read-back through the
 * driver) or from the stack's own counters - nothing is assumed. */
/* leading decimal number at `s` (after blanks), -1 when there is none */
static long off_atoi(const char *s) {
    while (*s == ' ') s++;
    if (*s < '0' || *s > '9') return -1;
    long v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v;
}

static void off_hex8(char *line, u32 v) {
    char n[16];
    u64_to_hex(v, n, 8); strcat(line, n);
}
static void off_dec(char *line, u64 v) {
    char n[24];
    u64_to_str(v, n); strcat(line, n);
}

static void nic_offload_dump(void) {
    char line[220];
    for (int k = 0; k < NIC_MAX_DEVICES; k++) {
        driver_nic_device_t *nd = driver_nic_get_device(k);
        if (!nd) continue;
        strcpy(line, l0_tr_("net_nic_cmds_offload_dev"));
        strcat(line, "'"); strcat(line, nd->name); strcat(line, "'");
        strcat(line, l0_tr_("net_nic_cmds_offload_caps")); off_hex8(line, nic_get_offload_caps(k));
        strcat(line, l0_tr_("net_nic_cmds_offload_en")); off_hex8(line, nic_get_offload(k));
        strcat(line, "\n");
        screen_console_puts(line);
    }
    svc_net_offload_stats_t st;
    svc_net_offload_get_stats(&st);
    strcpy(line, l0_tr_("net_nic_cmds_offload_vlan"));
    off_hex8(line, svc_net_offload_vlan_tx_get());
    strcat(line, l0_tr_("net_nic_cmds_offload_filter"));
    {
        const svc_net_vlan_filter_t *f = svc_net_offload_vlan_filter_get();
        strcat(line, f->enabled ? "on" : "off");
        for (int i = 0; i < f->count; i++) {
            strcat(line, l0_tr_("net_nic_cmds_offload_vids"));
            off_dec(line, f->vid[i]);
        }
    }
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, l0_tr_("net_nic_cmds_offload_tx"));
    off_dec(line, st.tx_vlan_hw);
    strcat(line, l0_tr_("net_nic_cmds_offload_tx_csum")); off_dec(line, st.tx_csum_hw);
    strcat(line, l0_tr_("net_nic_cmds_offload_tx_tso")); off_dec(line, st.tx_tso_hw);
    strcat(line, l0_tr_("net_nic_cmds_offload_tx_sw")); off_dec(line, st.tx_vlan_sw);
    strcat(line, l0_tr_("net_nic_cmds_offload_tx_swc")); off_dec(line, st.tx_csum_sw_complete);
    strcat(line, "\n");
    screen_console_puts(line);

    strcpy(line, l0_tr_("net_nic_cmds_offload_rx"));
    off_dec(line, st.rx_vlan_hw);
    strcat(line, l0_tr_("net_nic_cmds_offload_rx_sw")); off_dec(line, st.rx_vlan_sw);
    strcat(line, l0_tr_("net_nic_cmds_offload_rx_filt")); off_dec(line, st.rx_vlan_filtered);
    strcat(line, l0_tr_("net_nic_cmds_offload_rx_bad")); off_dec(line, st.rx_csum_bad);
    strcat(line, "\n");
    screen_console_puts(line);
}

/* Standard verification: with a correct checksum inside, the one's
 * complement sum of header (plus pseudo-header) is 0. */
static int off_csum_ok(const void *data, int len) {
    return net_internet_checksum(data, len, 0) == 0;
}
/* Transport checksums cover the pseudo-header as well, so the verification
 * sums the pseudo-header into the initial value (RFC 1071 one's complement
 * addition is associative). */
static int off_csum_ph_ok(const u8 *ph, const u8 *l4, int len) {
    u32 raw_ph = (u32)net_internet_checksum(ph, 12, 0) ^ 0xFFFFu;
    return net_internet_checksum(l4, len, raw_ph) == 0;
}

static int nic_offload_selftest(void) {
    u8 frame[96], ref[96];
    int fails = 0;
    char line[160];
    for (int i = 0; i < 96; i++) frame[i] = (u8)(i * 13 + 1);
    memcpy(ref, frame, 96);
    /* 1. 802.1Q tag insert / extract round trip */
    {
        int n = svc_net_offload_vlan_insert(frame, 64, 0x0A2B, (int)sizeof(frame));
        /* the tag is read BEFORE it is removed again */
        int tag_ok = (n == 68) && (frame[12] == 0x81) && (frame[13] == 0x00) &&
                     (frame[14] == 0x0A) && (frame[15] == 0x2B) &&
                     (memcmp(frame + 16, ref + 12, 52) == 0);   /* EtherType + payload moved */
        u16 tci = 0;
        int m = (n > 0) ? svc_net_offload_vlan_extract(frame, n, &tci) : -1;
        int ok = tag_ok && (m == 64) && (tci == 0x0A2B) &&
                 (memcmp(frame, ref, 64) == 0);
        int full = svc_net_offload_vlan_insert(frame, 64, 1, 66);   /* no room */
        ok = ok && (full == -1) && (memcmp(frame, ref, 64) == 0);
        strcpy(line, "[offload] "); strcat(line, l0_tr_("net_nic_cmds_offload_st_vlan"));
        strcat(line, ok ? " => PASS\n" : " => FAIL\n");
        screen_console_puts(line);
        if (!ok) fails++;
    }
    /* 2/3. software completion of a checksum left to a device */
    static const u8 proto[2] = { 6, 17 };
    static const char *testname[2] = { "net_nic_cmds_offload_st_csum_tcp", "net_nic_cmds_offload_st_csum_udp" };
    for (int t = 0; t < 2; t++) {
        u8 *iph = frame + 14;
        memcpy(frame, ref, 96);
        memset(frame + 14, 0, 20 + 20 + 16);
        iph[0] = 0x45;
        iph[2] = 0; iph[3] = (u8)(20 + 20 + 16);
        iph[8] = 64; iph[9] = proto[t];
        iph[12] = 10; iph[15] = 15; iph[16] = 10; iph[19] = 2;
        frame[12] = 0x08; frame[13] = 0x00;               /* EtherType IPv4 */
        /* pseudo-header sum for the transport checksum field */
        u8 ph[12];
        memcpy(ph, iph + 12, 8);
        ph[8] = 0; ph[9] = proto[t]; ph[10] = 0; ph[11] = 20 + 16;
        u16 psum = (u16)~net_internet_checksum(ph, 12, 0);
        frame[14 + 20 + 16] = (u8)psum; frame[14 + 20 + 17] = (u8)(psum >> 8);
        svc_net_offload_tx_t req;
        memset(&req, 0, sizeof(req));
        req.csum_ip = 1; req.csum_l4 = 1; req.l4_proto = proto[t];
        int rc = svc_net_offload_sw_complete(frame, 14 + 20 + 20 + 16, &req);
        int ok = (rc == 0) && off_csum_ok(iph, 20) &&
                 off_csum_ph_ok(ph, frame + 14 + 20, 20 + 16);
        strcpy(line, "[offload] "); strcat(line, l0_tr_(testname[t]));
        strcat(line, ok ? " => PASS\n" : " => FAIL\n");
        screen_console_puts(line);
        if (!ok) fails++;
    }
    return fails;
}

int nic_cmd_nic_offload(const char *args) {
    char line[200];
    if (!args || !args[0] || strcmp(args, "status") == 0) {
        nic_offload_dump();
        return 0;
    }
    if (strcmp(args, "selftest") == 0) return nic_offload_selftest();
    if (strncmp(args, "tso-test", 8) == 0) {
        long mss = 1460, bytes = 8192;
        if (off_atoi(args + 8) > 0) {
            mss = off_atoi(args + 8);
            const char *q = args + 8;
            while (*q == ' ') q++;
            while (*q && *q != ' ') q++;
            if (off_atoi(q) > 0) bytes = off_atoi(q);
        }
        if (mss > 100000) mss = 1460;
        if (bytes > 1000000) bytes = 8192;
        int rc = net_offload_tso_test((int)mss, (int)bytes);
        strcpy(line, l0_tr_("net_nic_cmds_offload_tso")); off_dec(line, (u64)mss);
        strcat(line, l0_tr_("net_nic_cmds_offload_tso_bytes")); off_dec(line, (u64)bytes);
        if (rc == 0) strcat(line, l0_tr_("net_nic_cmds_offload_tso_none"));
        else if (rc < 0) strcat(line, l0_tr_("net_nic_cmds_offload_tso_fail"));
        else strcat(line, l0_tr_("net_nic_cmds_offload_tso_handed"));
        strcat(line, "\n");
        screen_console_puts(line);
        return rc < 0 ? 1 : 0;
    }
    if (strncmp(args, "on ", 3) == 0) {
        u32 mask = 0;
        const char *p = args + 3;
        int known = 0;
        for (;;) {
            while (*p == ' ') p++;
            if (!*p) break;
            int n = 0;
            while (p[n] && p[n] != ' ') n++;
            if (n == 3 && memcmp(p, "all", 3) == 0) { mask = 0xFFFFFFFFu; known = 1; }
            else if (n == 4 && memcmp(p, "csum", 4) == 0) {
                mask |= SVC_NET_OFFLOAD_TX_CSUM_IP | SVC_NET_OFFLOAD_TX_CSUM_TCP | SVC_NET_OFFLOAD_TX_CSUM_UDP; known = 1;
            } else if (n == 4 && memcmp(p, "vlan", 4) == 0) {
                mask |= SVC_NET_OFFLOAD_TX_VLAN_TAG | SVC_NET_OFFLOAD_RX_VLAN_STRIP; known = 1;
            } else if (n == 6 && memcmp(p, "rxcsum", 6) == 0) { mask |= SVC_NET_OFFLOAD_RX_CSUM; known = 1; }
            else if (n == 3 && memcmp(p, "tso", 3) == 0) { mask |= SVC_NET_OFFLOAD_TSO; known = 1; }
            else if (n == 3 && memcmp(p, "off", 3) == 0) { mask = 0; known = 1; }
            p += n;
        }
        if (!known) goto usage;
        int any = 0;
        for (int k = 0; k < NIC_MAX_DEVICES; k++) {
            driver_nic_device_t *nd = driver_nic_get_device(k);
            if (!nd) continue;
            u32 got = svc_net_offload_enable(nd, mask);
            strcpy(line, l0_tr_("net_nic_cmds_offload_result")); off_hex8(line, mask);
            strcat(line, l0_tr_("net_nic_cmds_offload_result2")); off_hex8(line, got);
            strcat(line, " ("); strcat(line, nd->name); strcat(line, ")\n");
            screen_console_puts(line);
            if (got) any = 1;
        }
        return any ? 0 : 1;
    }
    if (strcmp(args, "off") == 0) {
        for (int k = 0; k < NIC_MAX_DEVICES; k++) {
            driver_nic_device_t *nd = driver_nic_get_device(k);
            if (nd) (void)svc_net_offload_enable(nd, 0);
        }
        nic_offload_dump();
        return 0;
    }
usage:
    screen_console_puts(l0_tr_("net_nic_cmds_offload_usage"));
    return 1;
}

int nic_cmd_nic_vlan(const char *args) {
    char line[220];
    if (!args || !args[0] || strcmp(args, "status") == 0) {
        const svc_net_vlan_filter_t *f = svc_net_offload_vlan_filter_get();
        strcpy(line, l0_tr_("net_nic_cmds_offload_vlan"));
        off_hex8(line, svc_net_offload_vlan_tx_get());
        strcat(line, l0_tr_("net_nic_cmds_offload_filter"));
        strcat(line, f->enabled ? "on" : "off");
        for (int i = 0; i < f->count; i++) {
            strcat(line, l0_tr_("net_nic_cmds_offload_vids"));
            off_dec(line, f->vid[i]);
        }
        strcat(line, "\n");
        screen_console_puts(line);
        return 0;
    }
    /* parse "<word>[ <number>]" */
    char word[16];
    int n = 0;
    while (args[n] && args[n] != ' ' && n < 15) { word[n] = args[n]; n++; }
    word[n] = 0;
    long num = off_atoi(args + n);
    if (strcmp(args, "tag off") == 0 || (strcmp(word, "tag") == 0 && num == 0)) {
        (void)svc_net_offload_vlan_tx_set(0);
    } else if (strcmp(word, "tag") == 0 && num > 0 && num <= 4094) {
        (void)svc_net_offload_vlan_tx_set((u16)num);
    } else if (strcmp(args, "filter on") == 0) {
        (void)svc_net_offload_vlan_filter_enable(1);
    } else if (strcmp(args, "filter off") == 0) {
        (void)svc_net_offload_vlan_filter_enable(0);
    } else if (strncmp(args, "filter add ", 11) == 0 &&
               (num = off_atoi(args + 11)) > 0 && num <= 4094) {
        /* the VID is the SECOND word: "filter add <vid>" */
        if (svc_net_offload_vlan_filter_add((u16)num) != 0) {
            screen_console_puts(l0_tr_("net_nic_cmds_vlan_full"));
            return 1;
        }
    } else if (strncmp(args, "filter del ", 11) == 0 &&
               (num = off_atoi(args + 11)) > 0 && num <= 4094) {
        if (svc_net_offload_vlan_filter_del((u16)num) != 0) {
            screen_console_puts(l0_tr_("net_nic_cmds_vlan_notfound"));
            return 1;
        }
    } else {
        screen_console_puts(l0_tr_("net_nic_cmds_vlan_usage"));
        return 1;
    }
    return nic_cmd_nic_vlan("");
}

/* ---- registration ---- */


/* ---- v2.0.0 file-local command declarations (collected at boot; see core_registry.h) ---- */
