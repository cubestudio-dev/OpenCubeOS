#!/usr/bin/env python3
"""WP-11b-fix1 (spec 4.7 / 4.4): source compliance check for what QEMU cannot
exercise.  For every clause below the script looks up the line of THIS tree
that implements a hardware fact and the line of the reference it stands on,
and prints both line numbers with MATCH / MISSING.  Nothing is concluded
from memory: a clause whose code or reference anchor is not found is
reported MISSING and makes the exit code non-zero.

Grades: A = Realtek datasheet text (local, never copied into a repository -
only section + text line number is printed); B = Linux mainline or vendor
driver source (GPL; only register-level facts were taken, no code).

Usage: fix1_compliance_check.py <repo-root> <refs-root> <manuals-txt-dir> <out-file>
"""
import re
import sys

repo, refs, manuals, out = sys.argv[1:5]

MAIN = refs + "/linux-v6.12/drivers/net/ethernet/realtek/r8169_main.c"
CP = refs + "/linux-v6.12/drivers/net/ethernet/realtek/8139cp.c"
R8168H = refs + "/vendor/r8168/src/r8168.h"
R8168N = refs + "/vendor/r8168/src/r8168_n.c"
R8125H = refs + "/vendor/r8125/src/r8125.h"
R8125N = refs + "/vendor/r8125/src/r8125_n.c"
R8126H = refs + "/vendor/r8126/src/r8126.h"
R8126N = refs + "/vendor/r8126/src/r8126_n.c"
DS8169 = manuals + "/RTL8169_DS_v1.21_mirror-people.freebsd.org.txt"
DS8111B = manuals + "/RTL8111B_8168B_Registers_DS_v1.0_mirror-people.freebsd.org.txt"
DS8139 = manuals + "/RTL8139C+_DS_v1.6_mirror-people.freebsd.org.txt"
QEMU8139 = refs + "/qemu/rtl8139.c"

D16 = "ocos/drivers/net/drv_net_rtl8169.c"
D13 = "ocos/drivers/net/drv_net_rtl8139.c"
DAPI = "ocos/drivers/net/drv_net_api.h"
SOFF = "ocos/services/net/interface/svc_net_offload.h"

lines = {}


def read(path):
    if path not in lines:
        lines[path] = open(path, encoding="utf-8", errors="replace").read().split("\n")
    return lines[path]


def find(path, pattern):
    rx = re.compile(pattern)
    for i, l in enumerate(read(path), 1):
        if rx.search(l):
            return i
    return None


clauses = []


def clause(cid, grade, topic, text, code, ref, extra=None):
    """code / ref: list of (path, pattern); extra: callable -> list of strings."""
    clauses.append((cid, grade, topic, text, code, ref, extra))


# ---------------------------------------------------------------- RTL8169 family offload
clause("K01", "A", "TX large send", "LGSEN is descriptor word 0 bit 27",
       [(D16, r"^#define R8169_TX0_LGSEN   \(1u << 27\)")], [(DS8169, r"^\s+0\s+27\s+LGSEN")])
clause("K02", "A", "TX large send", "MSS is word 0 bits 26:16, 11 bits",
       [(D16, r"^#define R8169_TX0_MSS_SHIFT 16"), (D16, r"^#define R8169_TX_MSS_MAX  0x07FF")],
       [(DS8169, r"^\s+0\s+26:16\s+MSS")])
clause("K03", "A", "TX checksum", "IPCS is word 0 bit 18",
       [(D16, r"^#define R8169_TX0_IP_CS   \(1u << 18\)")], [(DS8169, r"^\s+0\s+18\s+IPCS")])
clause("K04", "A", "TX checksum", "UDPCS is word 0 bit 17",
       [(D16, r"^#define R8169_TX0_UDP_CS  \(1u << 17\)")], [(DS8169, r"^\s+0\s+17\s+UDPCS")])
clause("K05", "A", "TX checksum", "TCPCS is word 0 bit 16",
       [(D16, r"^#define R8169_TX0_TCP_CS  \(1u << 16\)")], [(DS8169, r"^\s+0\s+16\s+TCPCS")])
clause("K06", "A", "TX VLAN", "TAGC is word 1 bit 17",
       [(D16, r"^#define R8169_TX_VLANTAG  \(1u << 17\)")], [(DS8169, r"^\s+4\s+17\s+TAGC")])
clause("K07", "A", "TX VLAN", "VLAN_TAG is word 1 bits 15:0 (written big endian)",
       [(D16, r"R8169_TX_VLANTAG \| \(u32\)rtl_swap16\(req->vlan_tci\)")],
       [(DS8169, r"^\s+4\s+15:0\s+VLAN_TAG"), (MAIN, r"TxVlanTag \| swab16\(skb_vlan_tag_get\(skb\)\)")])
clause("K08", "A", "RX VLAN", "C+CR bit 6 is receive VLAN de-tagging",
       [(D16, r"^#define R8169_CP_RXVLAN    0x0040")], [(DS8169, r"^\s+6\s+R/W\s+RxVLAN")])
clause("K09", "A", "RX checksum", "C+CR bit 5 is receive checksum offload",
       [(D16, r"^#define R8169_CP_RXCSUM    0x0020")], [(DS8169, r"^\s+5\s+R/W\s+RxChkSum")])
clause("K10", "A", "C+CR", "C+CR lives at 0xE0 (word access)",
       [(D16, r"^#define R8169_CPLUSCMD      0xE0")],
       [(DS8169, r"^6\.24 C\+CR: C\+ Command"), (DS8169, r"\(Offset 00E0h-00E1h, R/W\)")])
clause("K11", "A", "RX VLAN", "TAVA is the status descriptor word 1 bit 16",
       [(D16, r"^#define R8169_RX_VLANTAG \(1u << 16\)"), (D16, r"opts2 & R8169_RX_VLANTAG")],
       [(DS8111B, r"^\s+4\s+16\s+TAVA")])
clause("K12", "A", "RX checksum", "PID1 / PID0 are status word bits 18 / 17",
       [(D16, r"^#define R8169_RX_PID1  \(1u << 18\)"), (D16, r"^#define R8169_RX_PID0  \(1u << 17\)")],
       [(DS8111B, r"^\s+0\s+18, 17\s+PID1, PID0")])
clause("K13", "A", "RX checksum", "IPF / UDPF / TCPF are status bits 16 / 15 / 14",
       [(D16, r"^#define R8169_RX_IPF   \(1u << 16\)"), (D16, r"^#define R8169_RX_UDPF  \(1u << 15\)"),
        (D16, r"^#define R8169_RX_TCPF  \(1u << 14\)")],
       [(DS8111B, r"^\s+0\s+16\s+IPF"), (DS8111B, r"^\s+0\s+15\s+UDPF"), (DS8111B, r"^\s+0\s+14\s+TCPF")])
clause("K14", "B", "TX large send v2", "'giant send IPv4' is word 0 bit 26 (8102E, 8168C and later)",
       [(D16, r"^#define R8169_TX1_GTSENV4 \(1u << 26\)")], [(MAIN, r"TD1_GTSENV4\s+= \(1 << 26\)")])
clause("K15", "B", "TX large send v2", "MSS sits in word 1 at bit 18",
       [(D16, r"^#define R8169_TX1_MSS_SHIFT 18")], [(MAIN, r"#define TD1_MSS_SHIFT\s+18")])
clause("K16", "B", "TX checksum v2", "IPv4 / TCP / UDP CS are word 1 bits 29 / 30 / 31",
       [(D16, r"^#define R8169_TX1_IPV4_CS \(1u << 29\)"), (D16, r"^#define R8169_TX1_TCP_CS  \(1u << 30\)"),
        (D16, r"^#define R8169_TX1_UDP_CS  \(1u << 31\)")],
       [(MAIN, r"TD1_IPv4_CS\s+= \(1 << 29\)"), (MAIN, r"TD1_TCP_CS\s+= \(1 << 30\)"),
        (MAIN, r"TD1_UDP_CS\s+= \(1 << 31\)"), (MAIN, r"opts\[1\] \|= TD1_TCP_CS;")])
clause("K17", "B", "TX checksum v2", "the transport header offset is written at bit 18 of word 1",
       [(D16, r"^#define R8169_TX1_TCPHO_SHIFT 18"), (D16, r"opts2 \|= \(u32\)th << R8169_TX1_TCPHO_SHIFT;")],
       [(MAIN, r"#define TCPHO_SHIFT\s+18"), (MAIN, r"opts\[1\] \|= skb_transport_offset\(skb\) << TCPHO_SHIFT;")])
clause("K18", "B", "TX layout", "layout v2 applies to 8102E and 8168C onward, not to 02..06 and 10..17",
       [(D16, r"d->csum_v2 = !\(d->ver >= RTLV_8169S && d->ver <= RTLV_8169SC_B\) &&")],
       [(MAIN, r"^static bool rtl_chip_supports_csum_v2"), (MAIN, r"^\s+case RTL_GIGA_MAC_VER_10 \.\.\. RTL_GIGA_MAC_VER_17:")])
clause("K19", "B", "TX layout", "v1 checksum/large-send: IP CS with TCP or UDP CS in word 0",
       [(D16, r"opts1 = R8169_TX0_LGSEN \| \(\(u32\)mss << R8169_TX0_MSS_SHIFT\);"),
        (D16, r"opts1 \|= R8169_TX0_IP_CS;")],
       [(MAIN, r"^static void rtl8169_tso_csum_v1"), (MAIN, r"opts\[0\] \|= TD0_IP_CS \| TD0_TCP_CS;"),
        (MAIN, r"opts\[0\] \|= TD_LSO;")])
clause("K20", "A+B", "MaxTxPacketSize", "0xEC, 128-byte units - bounds one large-send descriptor",
       [(D16, r"^#define R8169_MTPS          0xEC"), (D16, r"d->offload_tx_max = \(u32\)\(d->evl_up \? 0x27 : 0x3f\) \* 128u;")],
       [(DS8111B, r"^2\.21\.\s+MTPS: Max Transmit Packet Size \(Offset 00ECh"),
        (MAIN, r"MaxTxPacketSize\s+= 0xec,\s+/\* 8101/8168\. Unit of 128 bytes\. \*/")])


def lro_none():
    caps = " ".join(l for l in read(D16) if "R8169_OFFLOAD_CAPS" in l or "SVC_NET_OFFLOAD_" in l)
    caps = caps[caps.index("#define R8169_OFFLOAD_CAPS"):caps.index("#define R8169_OFFLOAD_TX_BITS")]
    linux_lro = sum(1 for l in read(MAIN) if re.search(r"\bLRO\b|\blro\b", l))
    manual_lro = sum(1 for p in (DS8169, DS8111B) for l in read(p) if re.search(r"[Ll]arge[ -]?Receive|[Ll]RO\b", l))
    return [("capability bits carry no LRO: %s" % ("yes" if "LRO" not in caps else "NO - LRO IS ADVERTISED")),
            ("Linux r8169 lines mentioning LRO: %d" % linux_lro),
            ("RTL8169 / RTL8111B datasheet lines mentioning receive coalescing: %d" % manual_lro)]


clause("K21", "A+B", "LRO", "no receive coalescing exists in this family: the capability is not advertised",
       [(D16, r"LRO: none - no chip of this family coalesces"), (D16, r"^#define R8169_OFFLOAD_CAPS \(")],
       [], lro_none)


def vid_filter():
    hits = sum(1 for p in (DS8169, DS8111B, DS8139) for l in read(p)
               if re.search(r"VLAN ?[Ff]ilter|VID ?[Ff]ilter|[Ff]ilter.{0,40}VLAN", l))
    return [("datasheet lines naming a VLAN / VID filter register: %d" % hits)]


clause("K22", "A", "VLAN filter", "no VID filter register in the datasheets - the filter is done by the stack",
       [(SOFF, r"^int\s+svc_net_offload_vlan_filter_enable"), (SOFF, r"^int\s+svc_net_offload_vlan_filter_add")],
       [], vid_filter)

# ---------------------------------------------------------------- RTL8139 C+ (A grade, verified on QEMU)
clause("K30", "A", "8139C+ TX", "LGSEN bit 27, MSS bits 26:16 of the Tx descriptor",
       [(D13, r"^#define R8139_TX_LGSEN"), (D13, r"^#define R8139_TX_MSS_SHIFT")],
       [(DS8139, r"^\s+0\s+27\s+LGSEN"), (DS8139, r"^\s+0\s+26-16\s+MSS")])
clause("K31", "A", "8139C+ TX", "IPCS / UDPCS / TCPCS are bits 18 / 17 / 16",
       [(D13, r"^#define R8139_TX_IPCS"), (D13, r"^#define R8139_TX_UDPCS"), (D13, r"^#define R8139_TX_TCPCS")],
       [(DS8139, r"^\s+0\s+18\s+IPCS"), (DS8139, r"^\s+0\s+17\s+UDPCS"), (DS8139, r"^\s+0\s+16\s+TCPCS")])
clause("K32", "A", "8139C+ TX VLAN", "TAGC is word 1 bit 17, VLAN_TAG word 1 bits 15:0",
       [(D13, r"^#define R8139_TX_TAGC")], [(DS8139, r"^\s+4\s+17\s+TAGC"), (DS8139, r"^\s+4\s+15-0\s+VLAN_TAG")])
clause("K33", "A", "8139C+ C+CR", "RxVLAN bit 6 and RxChkSum bit 5 of C+CR at 0xE0",
       [(D13, r"^#define R8139_CPLUSCMD  0xE0"), (D13, r"^#define R8139_CP_RXVLAN"), (D13, r"^#define R8139_CP_RXCSUM")],
       [(DS8139, r"^6\.33 C\+ Command Register \(C\+CR\)"), (DS8139, r"^\s+6\s+R/W\s+RxVLAN"), (DS8139, r"^\s+5\s+R/W\s+RxChkSum")])
clause("K34", "A", "8139C+ rings", "RDSAR at 0xE4, ETThR at 0xEC",
       [(D13, r"^#define R8139_RDSAR     0xE4"), (D13, r"^#define R8139_ETTHR     0xEC")],
       [(DS8139, r"00E4h-00EBh\s+R/W\s+RDSAR"), (DS8139, r"00ECh\s+R/W\s+ETThR")])
clause("K35", "A", "8139C+ RX status", "OWN/EOR/FS/LS 31/30/29/28, RES 20, RUNT 19, PID 17:16, IPF/UDPF/TCPF 15/14/13, length 12:0",
       [(D13, r"^#define R8139_DSC_OWN   0x80000000"), (D13, r"^#define R8139_RX_RES    0x00100000"),
        (D13, r"^#define R8139_RX_PID1   0x00020000"), (D13, r"^#define R8139_RX_IPF    0x00008000"),
        (D13, r"^#define R8139_RX_TCPF   0x00002000"), (D13, r"^#define R8139_RX_LEN    0x00001FFF")],
       [(DS8139, r"^\s+0\s+31\s+OWN\s+Ownership: When set, indicates that the descriptor is owned by the NIC"),
        (DS8139, r"^\s+0\s+20\s+RES\s+Receive Error Summary"),
        (DS8139, r"^\s+0\s+19\s+RUNT"), (DS8139, r"^\s+0\s+17, 16\s+PID1"),
        (DS8139, r"^\s+0\s+15\s+IPF\s+When set, indicates IP checksum failure"),
        (DS8139, r"^\s+0\s+13\s+TCPF"), (DS8139, r"^\s+0\s+12-0\s+Frame_Length")])
clause("K36", "A", "8139C+ RX status", "TAVA bit 16 of the second status word carries the tag",
       [(D13, r"^#define R8139_RX_TAVA   0x00010000")], [(DS8139, r"^\s+4\s+16\s+TAVA\s+Tag Available")])
clause("K37", "B", "8139C+ binding", "revision 0x20 and up is the C+ (the 8139cp binding rule; QEMU reports 0x20)",
       [(D13, r"return \(d->revision >= 0x20\) \? R8139_CP_CAPS : 0;")],
       [(CP, r"pdev->revision < 0x20")])
clause("K38", "B", "QEMU model", "the model writes the status word before the tag word (reason for the second read)",
       [(D13, r"dw1 = desc\[1\];")],
       [(QEMU8139, r"pci_dma_write\(d, cplus_rx_ring_desc, \(uint8_t \*\)&val, 4\);")])

# ---------------------------------------------------------------- MSI / MSI-X
clause("M01", "B", "early revisions", "8169S..SC: MSIEnable (Config2 bit 5) cleared under config unlock",
       [(D16, r"rtl_mod8\(d, R8169_CONFIG2, 0, R8169_CFG2_MSIEN\)"), (D16, r"^#define R8169_CFG2_MSIEN    0x20"),
        (D16, r"^#define R8169_CONFIG2       0x53")],
       [(MAIN, r"RTL_W8\(tp, Config2, RTL_R8\(tp, Config2\) & ~MSIEnable\)"), (MAIN, r"MSIEnable\s+= \(1 << 5\)"),
        (DS8169, r"0053h\s+R/W\s+CONFIG2")])
clause("M02", "B", "early revisions", "02..06 and 07..17 are INTx only",
       [(D16, r"if \(d->ver <= RTLV_8168B_B\) \{")],
       [(MAIN, r"case RTL_GIGA_MAC_VER_07 \.\.\. RTL_GIGA_MAC_VER_17:"), (MAIN, r"flags = PCI_IRQ_INTX;")])
clause("M03", "B", "8168C and later", "every interrupt type allowed, exactly one vector",
       [(D16, r"int vec = bus_pci_irq_alloc\(bdev, bdev->cap_msix \? 0 : -1, handler, ctx, \"rtl8169\"\);")],
       [(MAIN, r"flags = PCI_IRQ_ALL_TYPES;"), (MAIN, r"return pci_alloc_irq_vectors\(tp->pci_dev, 1, 1, flags\);")])
clause("M04", "B", "fallback", "INTx is shared when MSI is not enabled",
       [(D16, r"return bus_pci_irq_alloc_intx\(bdev, handler, ctx, \"rtl8169\"\);")],
       [(MAIN, r"irqflags = pci_dev_msi_enabled\(pdev\) \? IRQF_NO_THREAD : IRQF_SHARED;")])
clause("M05", "A", "registers", "IntrMask at 0x3C, IntrStatus at 0x3E",
       [(D16, r"^#define R8169_IMR           0x3C"), (D16, r"^#define R8169_ISR           0x3E")],
       [(DS8169, r"\(Offset 003Ch-003Dh, R/W\)"), (DS8169, r"\(Offset 003Eh-003Fh, R/W\)")])
clause("M06", "A", "mask bits", "SERR 15, TDU 7, FOVW 6, LinkChg 5, RDU 4, TER 3, TOK 2, RER 1, ROK 0",
       [(D16, r"^#define R8169_ISR_SYSE\s+0x8000u"), (D16, r"^#define R8169_ISR_TDU\s+0x0080u"),
        (D16, r"^#define R8169_ISR_RXFIFO\s+0x0040u"), (D16, r"^#define R8169_ISR_LINKCHG\s+0x0020u"),
        (D16, r"^#define R8169_ISR_RXOVF\s+0x0010u"), (D16, r"^#define R8169_ISR_TXERR\s+0x0008u"),
        (D16, r"^#define R8169_ISR_TXOK\s+0x0004u"), (D16, r"^#define R8169_ISR_RXERR\s+0x0002u"),
        (D16, r"^#define R8169_ISR_RXOK\s+0x0001u")],
       [(DS8169, r"^\s+15\s+R/W\s+SERR"), (DS8169, r"^\s+7\s+R/W\s+TDU"), (DS8169, r"^\s+6\s+R/W\s+FOVW"),
        (DS8169, r"^\s+5\s+R/W\s+PUN/LinkChg"), (DS8169, r"^\s+4\s+R/W\s+RDU"),
        (DS8169, r"^\s+3\s+R/W\s+TER"), (DS8169, r"^\s+2\s+R/W\s+TOK"),
        (DS8169, r"^\s+1\s+R/W\s+RER"), (DS8169, r"^\s+0\s+R/W\s+ROK")])
clause("M07", "B", "per-queue status", "queue ISR/IMR registers of 8168H (0x84/0x86/0xC0/0xC1) and 8125 (0x800 + 4 q)",
       [(D16, r"^#define R8169H_IMR1        0x84"), (D16, r"^#define R8169H_ISR1        0x86"),
        (D16, r"^#define R8169H_IMR3        0xC0"), (D16, r"^#define R8169H_ISR3        0xC1"),
        (D16, r"^#define R8125_IMR1         0x800"), (D16, r"^#define R8125_ISR1         0x802")],
       [(R8168H, r"IntrMask1\s+= 0x84,"), (R8168H, r"IntrStatus1\s+= 0x86,"), (R8168H, r"IntrMask3\s+= 0xC0,"),
        (R8168H, r"IntrStatus3\s+= 0xC1,"), (R8125H, r"IMR1_8125\s+= 0x800,"), (R8125H, r"ISR1_8125\s+= 0x802,")])

# ---------------------------------------------------------------- multi-queue / RSS
clause("Q01", "B", "queue-capable chips", "RTL8168H, 8125B/BP/D and 8126A have four RX queues in silicon",
       [(D16, r"^    case RTLV_8168H:"), (D16, r"^    case RTLV_8125B:"), (D16, r"^    case RTLV_8126A:"),
        (D16, r"d->mq_capable = 1;")],
       [(R8168N, r"tp->HwSuppNumRxQueues = 4;"), (R8125N, r"tp->HwSuppNumRxQueues = 4;"),
        (R8126N, r"tp->HwSuppNumRxQueues = 4;")])
clause("Q02", "B", "8168H registers", "RSS key / control / queue count through ERI 0x90/0xB8/0xC0, table at 0x90",
       [(D16, r"^#define R8169H_RSS_INDIR\s+0x90"), (D16, r"^#define R8169H_ERI_RSS_KEY\s+0x90"),
        (D16, r"^#define R8169H_ERI_RSS_CTRL\s+0xB8"), (D16, r"^#define R8169H_ERI_QNUM\s+0xC0")],
       [(R8168H, r"RSS_KEY_8168\s+= 0x90,"), (R8168H, r"RSS_CTRL_8168\s+= 0xB8,"),
        (R8168H, r"Q_NUM_CTRL_8168 = 0xC0,"), (R8168H, r"Rss_indir_tbl\s+= 0x90,")])
clause("Q03", "B", "8125 registers", "RSS control / key / table / queue count at 0x4500 / 0x4600 / 0x4700 / 0x4800",
       [(D16, r"^#define R8125_RSS_CTRL    0x4500"), (D16, r"^#define R8125_RSS_KEY     0x4600"),
        (D16, r"^#define R8125_RSS_RETA    0x4700"), (D16, r"^#define R8125_QNUM        0x4800")],
       [(R8125H, r"RSS_CTRL_8125\s+= 0x4500,"), (R8125H, r"RSS_KEY_8125\s+= 0x4600,"),
        (R8125H, r"RSS_INDIRECTION_TBL_8125_V2 = 0x4700,"),
        (R8125H, r"Q_NUM_CTRL_8125\s+= 0x4800,")])
clause("Q04", "B", "8126", "RTL8126A uses the 8125 RSS / queue register addresses",
       [(D16, r"return d->is8125 \? rtl_rd32\(d, R8125_RSS_CTRL\) : rtl_eri_read\(d, R8169H_ERI_RSS_CTRL\);")],
       [(R8126H, r"RSS_CTRL_8125\s+= 0x4500,"), (R8126H, r"Q_NUM_CTRL_8125\s+= 0x4800,")])
clause("Q05", "B", "RSS key", "40-byte Toeplitz hash key",
       [(D16, r"^#define R8169_RSS_KEY_LEN    40")],
       [(R8125H, r"u8 rss_key\[RTL8125_RSS_KEY_SIZE\];"), (R8126H, r"u8 rss_key\[RTL8126_RSS_KEY_SIZE\];")])


def xid_table():
    src = "\n".join(read(D16))
    block = src[src.index("enum {"):src.index("typedef u8 rtl8169_ver_t;")]
    block = re.sub(r"/\*.*?\*/", " ", block, flags=re.S)
    block = block[block.index("{") + 1:block.rindex("}")]
    enum = {}
    val = 0
    for item in block.split(","):
        item = item.strip()
        if not item:
            continue
        if "=" in item:
            name, v = item.split("=")
            val = int(v.strip(), 0)
        else:
            name = item
        enum[name.strip()] = val
        val += 1
    tbl = []
    for l in read(D16):
        m = re.match(r"\s*\{ (0x[0-9a-f]+), (0x[0-9a-f]+), (RTLV_\w+),", l)
        if m:
            tbl.append((m.group(1), m.group(2), m.group(3)))
    main = []
    for l in read(MAIN):
        if re.match(r"\s*\{ 0x[0-9a-f]+, 0x[0-9a-f]+,\s+RTL_GIGA_MAC_VER_\d+ \},?\s*$", l):
            m = re.match(r"\s*\{ (0x[0-9a-f]+), (0x[0-9a-f]+),\s+RTL_GIGA_MAC_VER_(\d+) \}", l)
            main.append((m.group(1), m.group(2), int(m.group(3))))
    disabled = []
    for l in read(MAIN):
        m = re.search(r"^\s*\* \{ (0x[0-9a-f]+), (0x[0-9a-f]+),\s+RTL_GIGA_MAC_VER_\d+ \}", l)
        if m:
            disabled.append((m.group(1), m.group(2)))
    code_ver = {(a, b): enum.get(c) for a, b, c in tbl}
    ok = 0
    bad = []
    for a, b, v in main:
        cv = code_ver.get((a, b))
        if cv == v:
            ok += 1
        else:
            bad.append("%s/%s mainline %d tree %s" % (a, b, v, cv))
    tree_pairs = [(a, b) for a, b, c in tbl]
    main_pairs = [(a, b) for a, b, v in main]
    # "first match wins" needs the same relative row order for all entries
    # that are in both tables; the tree lists its vendor-only rows last.
    tree_main = [p for p in tree_pairs if p in set(main_pairs)]
    stray = [d for d in disabled if d in code_ver]
    return [("tree XID entries: %d; mainline active entries: %d; identical (mask, val, version): %d; different: %d"
             % (len(tbl), len(main), ok, len(bad))),
            ("row order of the mainline entries inside the tree table (first match wins): %s"
             % ("preserved" if tree_main == main_pairs else "CHANGED")),
            ("mainline entries disabled by comments: %d; of them present in the tree table: %d"
             % (len(disabled), len(stray)))] + \
           ["DIFFERS: " + b for b in bad]


clause("G01", "B", "chip identification", "the XID table carries every mainline entry with the same version number",
       [(D16, r"^static const rtl8169_xid_t g_rtl8169_xid_tbl\[\] = \{")], [(MAIN, r"\} mac_info\[\] = \{")], xid_table)
clause("G02", "B", "8126A", "the 5000M link bits of PHYstatus (vendor header only)",
       [(D16, r"^#define R8125_PHY_5000F    0x1000u"), (D16, r"^#define R8125_PHY_5000L    0x0800u")],
       [(R8126H, r"_5000bpsF = 0x1000,"), (R8126H, r"_5000bpsL = 0x800,")])
clause("G03", "A", "descriptor", "Rx status bits: RWT 22, RES 21, RUNT 20, CRC 19; Frame_Length 12:0 (with FCS)",
       [(D16, r"^#define R8169_RX_RWT   \(1u << 22\)"), (D16, r"^#define R8169_RX_RES   \(1u << 21\)"),
        (D16, r"^#define R8169_RX_CRC   \(1u << 19\)")],
       [(DS8111B, r"^\s+0\s+22\s+RWT"), (DS8111B, r"^\s+0\s+21\s+RES"), (DS8111B, r"^\s+0\s+19\s+CRC")])
clause("G04", "A", "registers", "CR 0x37 (RxEN bit 3, TxEN bit 2, Reset bit 4), TPPoll 0x38, TCR 0x40, RCR 0x44",
       [(D16, r"^#define R8169_CHIPCMD       0x37"), (D16, r"^#define R8169_CMD_RXEN     0x08"),
        (D16, r"^#define R8169_CMD_TXEN     0x04"), (D16, r"^#define R8169_CMD_RESET    0x10"),
        (D16, r"^#define R8169_TXPOLL        0x38"), (D16, r"^#define R8169_TXCONFIG      0x40"),
        (D16, r"^#define R8169_RXCONFIG      0x44")],
       [(DS8111B, r"0037h\s+CR\s+RW\s+Command Register"), (DS8169, r"^\s+3\s+R/W\s+RE\s+Receiver Enable"),
        (DS8169, r"^\s+2\s+R/W\s+TE\s+Transmit Enable"),
        (DS8169, r"^\s+4\s+R/W\s+RST\s+Reset"), (DS8111B, r"0038h\s+TPPoll\s+W\s+Transmit Priority Polling"),
        (DS8111B, r"0040h-0043h\s+TCR\s+RW"), (DS8111B, r"0044h-0047h\s+RCR\s+RW")])
clause("G05", "A", "registers", "RDSAR 0xE4, C+CR 0xE0, RMS 0xDA",
       [(D16, r"^#define R8169_RXADDR_LO     0xE4"), (D16, r"^#define R8169_RXMAXSIZE     0xDA")],
       [(DS8111B, r"00E4h-00EBh\s+RDSAR\s+RW\s+Receive Descriptor Start Address"), (DS8111B, r"00DAh-00DBh\s+RMS\s+RW\s+Rx packet Maximum Size")])

rows = []
missing = 0
for cid, grade, topic, text, code, ref, extra in clauses:
    hits = []
    for path, pat in code:
        n = find(repo + "/" + path, pat)
        hits.append("%s:%s" % (path.rsplit("/", 1)[1], n if n else "MISSING"))
        if n is None:
            missing += 1
    rhits = []
    for path, pat in ref:
        n = find(path, pat)
        label = ("A " if "manuals" in path else "B ") + path.rsplit("/", 1)[1]
        rhits.append("%s:text-line %s" % (label, n if n else "MISSING"))
        if n is None:
            missing += 1
    rows.append("%s | %s | %s | %s | %s | %s" % (cid, grade, topic, text, "; ".join(hits), "; ".join(rhits) or "-"))
    if extra:
        for e in extra():
            rows.append("      - " + e)
            if e.startswith("DIFFERS") or "NO -" in e or "CHANGED" in e:
                missing += 1

with open(out, "w", encoding="utf-8") as f:
    f.write("WP-11b-fix1 source compliance check (generated by scripts/fix1_compliance_check.py)\n")
    f.write("tree: %s | date: see run log | grades: A = Realtek datasheet (line number only, text never copied), B = Linux mainline / vendor source\n" % repo)
    f.write("clause | grade | topic | hardware fact | implementing line(s) | reference line(s)\n")
    f.write("\n".join(rows) + "\n")
    f.write("MISSING anchors: %d\n" % missing)
print("\n".join(rows))
print("MISSING anchors: %d" % missing)
sys.exit(1 if missing else 0)
