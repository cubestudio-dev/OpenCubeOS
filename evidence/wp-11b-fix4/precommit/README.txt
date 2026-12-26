WP-11b-fix4 - the regression chain on the working tree BEFORE the commits
=========================================================================

Harness: scripts/fix3_long_tests.sh (15 steps: l1 l1-q35 l1-rtl strict deep
deep-rtl proto udp wget thru thru4 https ssh dh tcp), the chain the fix3
release ran, on ISO images built from the working tree (HEAD df253a9be plus the
changes of this package; version string still fix3, build 680 = git rev-list
--count 659 + 21).

Four directories are kept.  Nothing was deleted and nothing was rerun "until
green": every step below passed the first time it was actually executed.

1. precommit/run1-env-fail/  (12:39 - 12:40 on 2026-12-26)
   The chain was started from a background shell whose PATH carried neither
   the virtual environment nor the toolchain's bin directory.  python3
   there was the system interpreter (3.13, not the virtual environment's
   3.12 that carries pexpect) and every runner that imports pexpect failed
   at the import line (ModuleNotFoundError: No module named 'pexpect': l1 x3,
   deep x2, proto, udp, wget, thru, thru4, https, dh; the ssh step failed on
   the cryptography import of the same interpreter).  Only `make test-strict`
   (the four-track matrix, run by make with its own interpreter) produced a
   verdict: ALL FOUR TRACKS GREEN.  The logs of that run are kept unchanged as
   the record of the failure; they are NOT counted as results.

2. precommit/*.txt  (12:43 - 13:01)
   The same chain with the interpreter of the virtual environment first in
   PATH (chain-env.txt names it).  Results:
     strict    ALL FOUR TRACKS GREEN (pc + q35 x BIOS + UEFI)   strict-four-track.log.txt
     deep      35/35   (e1000)     deep-strict-gate-pc.log
     deep-rtl  35/35   (rtl8139)   deep-strict-gate-rtl8139.log
     proto     exit=0  DHCP, ARP, DNS, ICMP, HTTP (17943 bytes saved)
               proto-arp-dhcp-dns-icmp-http-rtl8139.log.txt
     udp       12 of 12 datagrams valid each way (RFC 768)    udp-frames.txt
     wget      PASS    (the console fallback; 17943 bytes)     wget-fallback-rtl8139.verdict.txt
     thru      100% byte verification, peer served 1 stream  thru-single-64mib-rtl8139.log.txt
     thru4     100% byte verification, peer served 4 streams  thru-4x16mib-rtl8139.log.txt
     https     stopped at 13:01 before the step had finished (see 3.)
     l1 x3     passed here too (33/33 each), but on an older image: see "Two
               images" below; the counted results are those of 4.
   summary.txt is the chain's own output of that run.

   What happened to the https step: the step's three guest passes (the
   refused pass, the main pass, the close_notify observe pass) had each
   finished and written their kernel logs by 12:57:07 with the expected
   result (REFUSED; saved 24 bytes; body hello-from-opencube-tls).  The
   runner was then inside server_log_wait(srv_obs, deadline=500), a wait
   that lasts the full deadline once the test server has exited (recorded
   as WP-10-audit-p2-fix4_WP-11b-fix4-P3-51).  At 13:01 no QEMU guest was
   running and the runner was in state R; this was read as a hang and the
   chain was stopped by hand, about four minutes before the wait would
   have ended (12:57:07 + 500 s).  The step had NOT failed and it had NOT
   passed either: its verdict was never written in this run.  The four
   remaining steps were therefore rerun in a new directory (3.); the
   steps above were not rerun.

   Two images.  precommit/make-iso.txt is the `make iso` of 12:39: it linked
   the kernel and then failed at the image step (FileNotFoundError:
   'mformat' - the toolchain's bin directory was not on that shell's PATH
   either), so no new image was written and the three l1 steps booted the
   image that had been on disk since 11:12 (sha256 6d1a1b16...).  The
   `make test-strict` of the strict step rebuilt the image at 12:45:03
   (sha256 89011e6b...); every step from strict on in 2. and all of 3. and
   4. booted that one.  The two images differ in one file only,
   boot/opencube.elf, and the two ELFs differ in one symbol only: the
   embedded boot-loader core image grub_core_img (0x281f9 bytes in the
   11:12 image, 0x28971 bytes in the 12:45 one).  The 11:12 clean build
   had regenerated ocos/kernel/generated/grub_boot_data.c; the 12:39 build
   compiled the file as it is committed (no hand-written source under
   ocos/, ocbl/ or ocire/ changed between the two builds).  A clean build
   of the release regenerates that file again; the gates on the release
   ISO are in evidence/wp-11b-fix4/release-chain/.

3. precommit-r2/  (13:04:51 - 13:35:51)  steps: https ssh dh tcp
     https     exit=0   8/8 checks PASS (rtl8139)          https-e2e-rtl8139-stdout.log.txt
                         + the kernel and server logs of its four passes (https_*.log.txt)
                         + how long its parts took (https-server-log-wait-timing.txt)
     ssh       exit=0   ALL PASS (5 checks: ssh-auth, ssh-exec, sshd-listen,
                         sshd-exec, sshd-capture-log; factory-fresh
                         config volume)   ssh-g11a-e2e-rtl8139-fresh-volume.log.txt
     dh        exit=0   dhtest 5/5 correctness tests passed (Oakley Group 1
                         1024-bit modexp, group 14 2048-bit fixed vectors, a
                         scale sweep of 8..256 bytes)   dhtest-rtl8139.log.txt
     tcp       syn-drop pass: 0 failed connects, 1 PASS line; the peer dropped
                         1 SYN and answered 1 (the SYN was re-sent 962 ms
                         after the drop)
               loss pass:    1 PASS line; the peer dropped 7 segments and
                         logged 8 retransmissions (segment seq=648439023 was
                         retransmitted twice, 0 ms apart)
                         both 100% byte verification   tcp-*.txt
     chain exit=0
   The image is the 12:45 one (precommit-r2/iso-sha256.txt).

4. precommit-r3/  (13:39:29 - 13:40:50)  steps: l1 l1-q35 l1-rtl
     l1        33/33   (pc)        l1-strict-battery-pc.log.txt
     l1-q35    33/33   (q35)       l1-strict-battery-q35.log.txt
     l1-rtl    33/33   (rtl8139)   l1-strict-battery-rtl8139.log.txt
     chain exit=0; the image is the 12:45 one (precommit-r3/iso-sha256.txt).

Evidence file names: `*.log` is ignored by git, so every evidence file that
was a `.log` carries the `.txt` or `.log.txt` suffix.  Not committed because
they are ignored: the two deep gate logs (`deep-strict-gate-pc.log`,
`deep-strict-gate-rtl8139.log`) and the packet capture of the UDP step
(`udp-guest.pcap`) - the names the tools write.
