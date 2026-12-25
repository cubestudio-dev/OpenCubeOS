<!-- SPDX-License-Identifier: Apache-2.0 -->
# Application dictionary - System tools (42)

### boot-ui

| Field | Value |
|---|---|
| Name | boot-ui |
| Category | System tools |
| Function | switch the boot UI (log / splash), persisted for the next boot |
| Usage | `boot-ui [log\|splash]` |
| Return codes | 0, 1 |

**Executed example**:

```
boot-ui
config: boot.ui: config file missing
ush> 
```

### date

| Field | Value |
|---|---|
| Name | date |
| Category | System tools |
| Function | show date/time from the RTC |
| Return codes | 0 |

**Executed example**:

```
date
Open Cube OS uptime: 1778 ms since boot (no RTC driver)
ush> 
```

### dev

| Field | Value |
|---|---|
| Name | dev |
| Category | System tools |
| Function | device tree diagnostics (umbrella command) |

**Executed example**:

```
dev tree
device tree: 6 node(s)
[1] root  type=root  drv=-
  [2] vtest-bus0  type=vtest-bus  drv=vtest-bus  D0
    [3] vtest-ctl0  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE00000+0x1000  irq 11
    [4] vtest-ctl1  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE01000+0x1000  irq 11
  [5] vtest-fail0  type=vtest-fail  drv=-  unbound (last probe error -55)
  [6] vtest-late0  type=vtest-late  drv=vtest-late  D0
ush> 
```

### dev_debug

| Field | Value |
|---|---|
| Name | dev_debug |
| Category | System tools |
| Function | toggle device-tree debug logging (debug) |

**Executed example**:

```
dev_debug
dev: missing argument for 'debug'
usage: dev debug <on|off>
ush> 
```

### dev_help

| Field | Value |
|---|---|
| Name | dev_help |
| Category | System tools |
| Function | dev command usage |

**Executed example**:

```
dev_help
dev: driver framework diagnostics

usage: dev <subcommand> [args]

subcommands:
  dev tree - print the device tree
  dev list [type] - list device nodes (optionally by type)
  dev info <id|name> - device node details
  dev debug <on|off> - debug: framework log switch
  dev help - this usage text
ush> 
```

### dev_info

| Field | Value |
|---|---|
| Name | dev_info |
| Category | System tools |
| Function | show one device node in detail |

**Executed example**:

```
dev_info vtest-ctl0
node: vtest-ctl0
  id        3
  type      vtest-ctl
  parent    vtest-bus0 (id 2)
  children  0
  driver    vtest-ctl (meta path)
  d-state   D0
  resources 
    mmio  0xFEE00000 + 0x1000
    irq   11
  priv      0xC7
ush> 
```

### dev_list

| Field | Value |
|---|---|
| Name | dev_list |
| Category | System tools |
| Function | list device nodes by type |

**Executed example**:

```
dev_list
device nodes:
id   name           type         driver
[1] root          root        -
[2] vtest-bus0    vtest-bus   vtest-bus
[3] vtest-ctl0    vtest-ctl   vtest-ctl
[4] vtest-ctl1    vtest-ctl   vtest-ctl
[5] vtest-fail0   vtest-fail  -
[6] vtest-late0   vtest-late  vtest-late
ush> 
```

### dev_tree

| Field | Value |
|---|---|
| Name | dev_tree |
| Category | System tools |
| Function | print the device tree |

**Executed example**:

```
dev_tree
device tree: 6 node(s)
[1] root  type=root  drv=-
  [2] vtest-bus0  type=vtest-bus  drv=vtest-bus  D0
    [3] vtest-ctl0  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE00000+0x1000  irq 11
    [4] vtest-ctl1  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE01000+0x1000  irq 11
  [5] vtest-fail0  type=vtest-fail  drv=-  unbound (last probe error -55)
  [6] vtest-late0  type=vtest-late  drv=vtest-late  D0
ush> 
```

### dmesg

| Field | Value |
|---|---|
| Name | dmesg |
| Category | System tools |
| Function | show the kernel log |
| Return codes | 0, 1 |

**Executed example**:

```
dmesg
[0.303] INFO  boot: [00:00:00.302] FAT32 (R/W) + exFAT (R/W) + ext4 (RO/RW) + NTFS (R/W) drivers. OK
[0.306] INFO  boot: [00:00:00.303] ACPI PM timer (FADT PM_TMR_BLK)................... OK
[0.306] INFO  ocire: early protect: no OCIRE recovery disk present
[0.311] INFO  boot: partscan: 1 partition device(s) registered
[0.315] INFO  boot: abupdate: no disk with an A/B partition layout found
[0.392] INFO  boot: [00:00:00.389] root: / is a real iso9660 medium.................. OK
[0.423] INFO  boot: [00:00:00.420] L1 apps: 316 program(s) on disk at /l1apps........ OK
[0.424] INFO  boot: config: root medium is read-only, using compiled defaults
[0.427] INFO  boot: [00:00:00.424] system config (/config/opencube.conf, root-partition) (OK)
[0.428] INFO  boot: [sdhci] hotplug subscribed
[0.468] INFO  boot: [00:00:00.449] LAPIC (local APIC)................................ OK
[0.551] INFO  boot: [00:00:00.531] network stack (e1000 + TCP/IP + socket API)....... OK
[0.673] INFO  watchdog: slot 1 registered: kernel-health 15000 ms policy 0
[0.674] INFO  watchdog: slot 1 (kernel-health) ARMED, 15000 ms
[0.694] INFO  health: monitor started (1 s samples, alarms: mem>90% tasks>64 cpu>=90%x10s)
[0.714] INFO  boot: [00:00:00.695] health monitor (cpu/mem/tasks/disk/net + alarms).. OK
[0.817] INFO  boot: [00:00:00.797] sound: no sound card present (probe OK)........... OK
[0.818] INFO  boot: block devices: 2 registered
[0.838] INFO  boot: disk cache: 64 slots, LRU write-back
[0.858] INFO  boot: [00:00:00.838] disk subsystem (block dev + cache + partition + FS). OK
[0.878] INFO  boot: pmm: 131040 pages, 128612 free
[0.879] INFO  boot: [00:00:00.878] kmalloc/kfree self-test........................... OK
[0.950] INFO  boot: [00:00:00.929] scheduler yield self-test (forced tick after self-pop, task rescheduled). OK
[1.074] INFO  boot: i18n: no external language packs (built-in en/zh only)
[1.094] INFO  boot: [00:00:01.093] boot complete..................................... OK
[1.115] INFO  boot: [00:00:01.094] boot chain 4/4: interfaces ready.................. OK
[1.134] INFO  boot: [00:00:01.115] crash recovery armed (panic + dump + crashlog).... OK
[1.135] INFO  boot: [00:00:01.134] L0 ready, waiting for L1.......................... OK
[1.155] INFO  boot: l1 launcher: booting 'ush' (ring 3, 28232 bytes)
[10.694] ERROR health: alarm: CPU >=90% busy for 10 consecutive seconds
-- 30 lines (ring 97/1024, dropped 2) --
ush> 
```

### drv

| Field | Value |
|---|---|
| Name | drv |
| Category | System tools |
| Function | driver framework diagnostics (umbrella command) |

**Executed example**:

```
drv order
metadata driver init order (topological, deterministic:
dependencies first, then priority hint, then name - never link
order):
  1. vtest-bus
  2. vtest-ctl  <- vtest-bus
  3. vtest-fail
  4. vtest-late  <- vtest-ctl
  5. vtest-mon
cycle detection: 2 driver(s) isolated:
  vtest-cyc-b: dependency cycle (reported, never looped)
  vtest-cyc-a: dependency cycle (reported, never looped)
legacy OC_DRIVER_DECL drivers: 42 (initialized by the kmain family-manager sequence - outside
this computation by design)
ush> 
```

### drv_bind

| Field | Value |
|---|---|
| Name | drv_bind |
| Category | System tools |
| Function | manually bind a driver to a node (debug) |

**Executed example**:

```
drv_bind
drv: missing argument for 'bind'
usage: drv bind <drv> <dev>
ush> 
```

### drv_debug

| Field | Value |
|---|---|
| Name | drv_debug |
| Category | System tools |
| Function | toggle driver-framework debug logging (debug) |

**Executed example**:

```
drv_debug
drv: missing argument for 'debug'
usage: drv debug <on|off>
ush> 
```

### drv_failed

| Field | Value |
|---|---|
| Name | drv_failed |
| Category | System tools |
| Function | list probe/init failures |

**Executed example**:

```
drv_failed
failed drivers: 1 (isolated - the boot was never blocked)
name            err   count  last seen
vtest-fail      -55  1     53 ms
ush> 
```

### drv_help

| Field | Value |
|---|---|
| Name | drv_help |
| Category | System tools |
| Function | drv command usage |

**Executed example**:

```
drv_help
drv: driver framework diagnostics

usage: drv <subcommand> [args]

subcommands:
  drv list - list registered drivers (name, version, state, devices)
  drv info <name> - driver details (deps, d-states, probe result)
  drv failed - probe/init failures and their reasons
  drv bind <drv> <dev> - debug: manually bind a driver to a node
  drv unbind <drv> <dev> - debug: manually unbind a driver
  drv reload <drv> - debug: re-init and re-probe a driver
  drv debug <on|off> - debug: framework log switch
  drv order - init order (topological) + cycle report
  drv help - this usage text
ush> 
```

### drv_info

| Field | Value |
|---|---|
| Name | drv_info |
| Category | System tools |
| Function | show one driver in detail |

**Executed example**:

```
drv_info vtest-ctl
driver: vtest-ctl
  version   1.0
  author    cubestudio-dev
  license   Apache-2.0
  desc      verification virtual device (tests/drv_framework, not hw)
  path      meta (OC_DRIVER_INFO_DECL)
  state     ok
  priority  0
  depends   vtest-bus
  d-states  D0 D3
  failures  0
  hotplug   0 events received
  devices   vtest-ctl0 (id 3), vtest-ctl1 (id 4)
ush> 
```

### drv_list

| Field | Value |
|---|---|
| Name | drv_list |
| Category | System tools |
| Function | list registered drivers |

**Executed example**:

```
drv_list
driver registry: 49 drivers (7 metadata + 42 legacy)
name            version  state      devs  path    desc
vtest-bus       1.0      ok         1     meta    verification virtual bus (tests/drv_framework, not hw)
vtest-ctl       1.0      ok         2     meta    verification virtual device (tests/drv_framework, not hw)
vtest-cyc-b     1.0      cycle      0     meta    verification cycle canary B (tests/drv_framework, not hw)
vtest-cyc-a     1.0      cycle      0     meta    verification cycle canary A (tests/drv_framework, not hw)
vtest-fail      1.0      failed     0     meta    verification failure injector (tests/drv_framework, not hw)
vtest-late      1.0      ok         1     meta    verification late-addition (tests/drv_framework, not hw)
vtest-mon       1.0      ok         0     meta    verification hotplug observer (tests/drv_framework, not hw)
ac97            -        legacy     -     legacy  AC97 audio
es1370          -        legacy     -     legacy  Ensoniq ES1370 audio
hda             -        legacy     -     legacy  Intel HD Audio
sb16            -        legacy     -     legacy  Sound Blaster 16
virtio          -        legacy     -     legacy  virtio-snd audio
btusb           -        legacy     -     legacy  Bluetooth USB transport (class 0xe0)
uvc             -        legacy     -     legacy  USB video class (UVC camera)
placeholder     -        legacy     -     legacy  NAK registration-mechanism test driver (collected, never probed)
ath11k          -        legacy     -     legacy  Atheros ath11k (PCIe family)
ath10k          -        legacy     -     legacy  Atheros ath10k (PCIe family)
ath9k           -        legacy     -     legacy  Atheros ath9k (PCI family)
bcm57xx         -        legacy     -     legacy  Broadcom 57xx (tg3)
brcmfmac-sdio   -        legacy     -     legacy  brcmfmac SDIO client driver
brcmfmac        -        legacy     -     legacy  Broadcom brcmfmac (FullMAC PCI/SDIO family)
b43             -        legacy     -     legacy  Broadcom b43 (PCI family)
e1000e          -        legacy     -     legacy  Intel 82574 E1000E
e835            -        legacy     -     legacy  Intel E835 (800-series, B-grade)
i40e            -        legacy     -     legacy  Intel X710/XL710 I40E
ice             -        legacy     -     legacy  Intel E810 ICE
igb             -        legacy     -     legacy  Intel I210/I350 (igb)
iwlwifi         -        legacy     -     legacy  Intel Wireless (iwlwifi PCI family)
ixgbe           -        legacy     -     legacy  Intel 82599 (ixgbe)
other           -        legacy     -     legacy  other/virtual NICs (netfilter, loopback-bridge)
rtl8139         -        legacy     -     legacy  Realtek 8139
rtl810x         -        legacy     -     legacy  Realtek 810x Fast
rtl8126         -        legacy     -     legacy  Realtek 8126 5GbE
rtl8125         -        legacy     -     legacy  Realtek 8125 2.5GbE
rtl8168         -        legacy     -     legacy  Realtek 8168/8111
rtlwifi         -        legacy     -     legacy  Realtek wireless (rtlwifi PCI/USB family)
ahci            -        legacy     -     legacy  SATA AHCI
ata             -        legacy     -     legacy  ATA/ATAPI PIO (legacy ISA IDE)
ata_dma         -        legacy     -     legacy  ATA Bus-Master DMA (PCI IDE)
nvme            -        legacy     -     legacy  NVMe SSD
scsi            -        legacy     -     legacy  SCSI disk (virtio-scsi passthrough)
virtio_blk      -        legacy     -     legacy  virtio-blk storage
usb-audio       -        legacy     -     legacy  USB audio class (UAC hot-plug)
usbaudio        -        legacy     -     legacy  USB audio class
hid-mouse       -        legacy     -     legacy  USB HID boot-protocol mouse
hid-kbd         -        legacy     -     legacy  USB HID boot-protocol keyboard
usb-msc         -        legacy     -     legacy  USB mass-storage BOT (SCSI passthrough)
ftdi-serial     -        legacy     -     legacy  FTDI USB-serial adapter (vendor class)
cdc-acm         -        legacy     -     legacy  USB CDC-ACM serial adapter
ush> 
```

### drv_order

| Field | Value |
|---|---|
| Name | drv_order |
| Category | System tools |
| Function | show the deterministic init order |

**Executed example**:

```
drv_order
metadata driver init order (topological, deterministic:
dependencies first, then priority hint, then name - never link
order):
  1. vtest-bus
  2. vtest-ctl  <- vtest-bus
  3. vtest-fail
  4. vtest-late  <- vtest-ctl
  5. vtest-mon
cycle detection: 2 driver(s) isolated:
  vtest-cyc-b: dependency cycle (reported, never looped)
  vtest-cyc-a: dependency cycle (reported, never looped)
legacy OC_DRIVER_DECL drivers: 42 (initialized by the kmain family-manager sequence - outside
this computation by design)
ush> 
```

### drv_reload

| Field | Value |
|---|---|
| Name | drv_reload |
| Category | System tools |
| Function | re-init and re-probe a driver (debug) |

**Executed example**:

```
drv_reload
drv: missing argument for 'reload'
usage: drv reload <drv>
ush> 
```

### drv_unbind

| Field | Value |
|---|---|
| Name | drv_unbind |
| Category | System tools |
| Function | manually unbind a driver (debug) |

**Executed example**:

```
drv_unbind
drv: missing argument for 'unbind'
usage: drv unbind <drv> <dev>
ush> 
```

### echo

| Field | Value |
|---|---|
| Name | echo |
| Category | System tools |
| Function | print the arguments |
| Return codes | 0 |

**Executed example**:

```
echo hello dictionary
hello dictionary
ush> 
```

### ext4_joint_stress

| Field | Value |
|---|---|
| Name | ext4_joint_stress |
| Category | System tools |
| Function | ext4 real-filesystem joint stress: copy 300+ L1 apps to ext4 and verify every byte |
| Return codes | -9, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1 |

**Executed example**:

```
ext4_joint_stress
ext4_joint: usage: ext4_joint_stress <dstdir> [limit]
ush> 
```

### ext4_verify

| Field | Value |
|---|---|
| Name | ext4_verify |
| Category | System tools |
| Function | ext4_verify - compare two files block by block |
| Return codes | 0, 1 |

**Executed example**:

```
ext4_verify
usage: ext4_verify <src> <dst>
ush> 
```

### free

| Field | Value |
|---|---|
| Name | free |
| Category | System tools |
| Function | memory usage summary |
| Return codes | 0 |

**Executed example**:

```
free
              total        used        free
Mem:     536739840 10801152 525938688
Swap:            0           0            0
ush> 
```

### health

| Field | Value |
|---|---|
| Name | health |
| Category | System tools |
| Function | system health snapshot/watch |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `export`, `watch` |
| Return codes | 0, 1 |

**Executed example**:

```
health
system health:
  cpu:
  busy                100 % (1 s window)
  memory:
  total               524160 KiB
  used                10648 KiB
  free                513512 KiB
  tasks:
  total               5
  running             2
  ready               2
  blocked             1
  disk:
  read                129536 bytes
  written             0 bytes
  network:
  tx                  0 bytes
  rx                  0 bytes
  alarms: none
ush> 
```

### help

| Field | Value |
|---|---|
| Name | help |
| Category | System tools |
| Function | show shell built-ins and the program registry |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `--all`, `--wp`, `-a`, `-w` |
| Return codes | 0, 1 |

**Executed example**:

```
help

Open Cube OS User-space Shell (ush) - built-in commands:

cd [dir]        
change directory (shell state)

help [-a|-w]    
this text; -a = full A-Z, -w = by work package

export VAR=val  
set environment variable

alias name=val  
set command alias

unalias name    
remove alias

env             
show environment variables

set             
show a variable
[-- lines 1-23/47  PgDn:next PgUp:prev  --]
ush> 
```

### help_a_test

| Field | Value |
|---|---|
| Name | help_a_test |
| Category | System tools |
| Function | registry A-Z listing invariant test |

**Executed example**:

```
help_a_test
help_a_test: 'help -a' == default A-Z view, ordering verified: PASS
ush> 
```

### help_default_test

| Field | Value |
|---|---|
| Name | help_default_test |
| Category | System tools |
| Function | registry default listing test |
| Return codes | 0 |

**Executed example**:

```
help_default_test
help_default_test: A-Z ordering of the full command registry: PASS
help_default_test: run 'help' to see the full A-Z listing
ush> 
```

### help_wp_test

| Field | Value |
|---|---|
| Name | help_wp_test |
| Category | System tools |
| Function | registry work-package grouping test |

**Executed example**:

```
help_wp_test
help_wp_test: registry flat A-Z ordering (one group == all): PASS
help_wp_test: global listing still sorted: PASS
help_wp_test: run 'help' to see the flat A-Z listing
ush> 
```

### json_tool

| Field | Value |
|---|---|
| Name | json_tool |
| Category | System tools |
| Function | JSON parser: validate, query and self-test JSON documents |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `--selftest`, `-e`, `-q`, `-w` |
| Return codes | -1, 0, 1, 2, 3, 4 |

**Executed example**:

```
json_tool

*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000015  rip=0x0000000000000001  cs=0x0000000000000033  rflags=0x0000000000010216
  rsp=0x000000003FFFFEE8  ss=0x000000000000003B
  cr2=0x0000000000000001  (faulting address)
*** KILLING user process (pid=26) due to exception 14, kernel continues ***
[user] process killed by exception (vector=14), kernel continues
ush> 
```

### kill

| Field | Value |
|---|---|
| Name | kill |
| Category | System tools |
| Function | terminate a process |
| Return codes | 0 |

**Executed example**:

```
kill
usage: kill <pid>
ush> 
```

### p2test

| Field | Value |
|---|---|
| Name | p2test |
| Category | System tools |
| Function | WP-fix-p2-p3-cleanup live probes (utf8 chunking / read0 / pipe) |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `pipe`, `read0`, `utf8` |
| Return codes | 0, 1 |

**Executed example**:

```
p2test
usage: p2test <utf8|read0|pipe>
ush> 
```

### ps

| Field | Value |
|---|---|
| Name | ps |
| Category | System tools |
| Function | list processes |
| Return codes | 0 |

**Executed example**:

```
ps
TID  STATE  PRI  CPU(ticks)  NAME
0    RUN   31    418          idle
1    READY 31    76          usb-poll
2    READY 31    705          sdhci-poll
3    BLOCK 15    176          ush
4    RUN   15    1          ush
ush> 
```

### pwd

| Field | Value |
|---|---|
| Name | pwd |
| Category | System tools |
| Function | print the working directory |
| Return codes | 0 |

**Executed example**:

```
pwd
/
ush> 
```

### run

| Field | Value |
|---|---|
| Name | run |
| Category | System tools |
| Function | run a program with arguments |
| Return codes | 0, 1 |

**Executed example**:

```
run
usage: run <program>   (registered programs below)
ab_partition_test
abcfg
abdisk
ac97
ac97_test
acpi
acpidev
acpipow
acpitest
ahci
ahci_status
ahci_stress
ahci_test
arp
ata
ata_dma_test
audio_rw_test
awk
badapp
bcm57xx
bcm57xx_test
boot-ui
bt
cat
checkupdate
checkupdate_test
chinese
chinesetest
chmod
chown
clear
config
config_test
cp
cr3test
crashlog
crashtest
cryptotest
date
dev
dev_debug
dev_help
dev_info
dev_list
dev_tree
df
dhcp
dhtest
disk-tool
disk_rw_test
dlsym_test
dmesg
dns
dnstest
drv
drv_bind
drv_debug
drv_failed
drv_help
drv_info
drv_list
drv_order
drv_reload
drv_unbind
dskstat
du
dumpinfo
dyn_hello
e1000e
e1000e_test
echo
edit
encoding
encoding-test
es1370
es1370_test
exc
exec_test
ext4_joint_stress
ext4_verify
fatmount
fatstat
fdref_test
files
firewall
font
font-test
fork_test
frag
free
fs_mount_test
fsck
fstest
g6_exec_a
g6_exec_b
g6_oom
g6_test
g7mmap
gameport
gameporttest
grep
grub-install
halt
halt_test
hda
hda_test
head
health
heap
heapbounds
heaptest
hello
help
help_a_test
help_default_test
help_wp_test
hpet
hwinfo
i2cdetect
i2cget
i2cset
i2ctest
i40e
ice
ifconfig
igb
igb_test
ime
ime-test
install
int3_user
ip
ir
irqabitest
irtest
ixgbe
ixgbe_test
json_tool
kill
l1test
lang
ld_so
ldd
ln
logcat
logctl
loop
ls
lsblk
lspci
main_dyn
mem
memtest
mkdir
mkfs.exfat
mkfs.ext4
mkfs.fat
mkfs.fat32
mmap_multi
mmap_test
mount
mounts
mprotect_test
msitest
multi
mv
nano
net-tool
netstat
nf_test
nic_offload
nic_rw_test
nic_thru
nic_vlan
nice
nvme
nvme_conc
nvme_fault
nvme_status
nvme_stress
nvme_test
other_nic_test
p0leak
p2test
p3_test
parallel
paralleltest
parted
partition_test
pcibars
pcidump
pcie
pf_test
pftest
pie_test
ping
pipe_test
play
pmmrace
pmtimer
power
poweroff
poweroff_test
priv_test
ps
pwd
real_hw_test
real_update_test
reboot
reboot_test
reloc_test
rm
rmdir
rollback
route
rtc
rtl810x
rtl810x_test
rtl8125
rtl8125_test
rtl8126
rtl8126_test
rtl8139
rtl8139_test
rtl8168
rtl8168_test
run
sample_rate_test
sb16
sb16_test
sched
scsi
scsi_stress
scsitest
sed
select_test
select_zero_test
serial-probe
serial_encoding
shutdown
signal_test
sigsegv_test
sleep
smbus
smbustest
so_test
sort
sound
sound-tool
spawn
sse_test
ssh
sshd
stackovf
stat
stats
suspend_test
sync
syncstat
synctest
sysdiag
tail
tcpcc_test
tcpstats
tcptest
test_bss
test_min
timer
tm-vm
top
touch
touchpad
touchtest
tree
tsc
umount
uname
uniq
update
update_check_test
update_download_test
update_install_test
update_local_test
update_pkg_test
update_rollback_test
update_status_test
update_verify_test
usb
usb_audio_test
usb_core_test
usb_hotplug_test
usb_hub_test
usb_kbd_test
usb_mouse_test
usb_serial_test
usb_storage_test
usbaudio
usbdev
ush
uvc
uvctest
vi
virtio_blk_conc
virtio_blk_stress
virtio_blk_test
virtio_snd_test
virtiosnd
vmkernelpt
vmmap
vmtest
volume
watchdog
wc
wget
wifi
write
-- 316 programs registered --
ush> 
```

### sed

| Field | Value |
|---|---|
| Name | sed |
| Category | System tools |
| Function | stream editor |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `-n` |
| Return codes | 0 |

**Executed example**:

```
sed
usage: sed s/old/new/[g] [file] | sed -n Np [file] | sed Nd [file]
ush> 
```

### serial-probe

| Field | Value |
|---|---|
| Name | serial-probe |
| Category | System tools |
| Function | serial encoding wizard (pick the line that reads correctly) |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `1`, `2` |
| Return codes | 0, 1 |

**Executed example**:

```
serial-probe        (executed in the capturing session; it is an
            interactive picker that waits for keyboard input
            - the session was reset, so there is no transcript
            of a return)
```

### test_bss

| Field | Value |
|---|---|
| Name | test_bss |
| Category | System tools |
| Function | .bss zero-fill and writability test |
| Return codes | 0, 1 |

**Executed example**:

```
test_bss
test_bss: start
test_bss: bss is zero
test_bss: bss is writable
test_bss: neighbouring bss corrupted
test_bss: =FAIL=
ush> 
```

### test_min

| Field | Value |
|---|---|
| Name | test_min |
| Category | System tools |
| Function | minimal-image ELF loader test (no .data/.bss) |
| Return codes | 0, 1 |

**Executed example**:

```
test_min
test_min: start
test_min: minimal image ran
test_min: =PASS=
ush> 
```

### tm-vm

| Field | Value |
|---|---|
| Name | tm-vm |
| Category | System tools |
| Function | Time machine: really executes a historical OS kernel image |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `--help`, `-h`, `help` |
| Return codes | -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 |

**Executed example**:

```
tm-vm
== Open Cube OS time machine ==
loading real image WP-01 (12422 bytes, extracted from the release ISO)
Executing the historic kernel's own code now. Esc or Ctrl+Q returns to the shell.

[oc] Open Cube OS WP-01 kmain entered
[oc] fb: type=1 800x600x32 pitch=3200 addr=0x000000510000
  Open Cube OS  [WP-01]    Open Cube OS â L0 kernel (WP-01)
    Apache 2.0 licensed. See LICENSE.

[00:00:00.000] multiboot2 handshake.............................. OK
[00:00:00.046] long mode entry................................... OK
[00:00:00.08c] framebuffer 800x600x32............................ OK
    fb: addr=0x000000510000 pitch=3200 mask=R8G8B8
[00:00:00.0d2] console grid...................................... OK
[00:00:00.118] default 8x16 font engine.......................... OK
[00:00:00.15e] extension API: fb access.......................... OK
[00:00:00.1a4] extension API: renderer swap...................... OK
[00:00:00.1ea] extension API: font engine........................ OK
[00:00:00.230] extension API: console hook....................... OK
@[oc] halt

tm-vm: stopped: the guest halted
instructions executed: 30848338
ush> 
```

### top

| Field | Value |
|---|---|
| Name | top |
| Category | System tools |
| Function | process overview (live) |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `-n` |
| Return codes | 0 |

**Executed example**:

```
top
top - up 33647 ms
Mem: 11104256 used / 536739840 total / 525635584 free
TID  STATE  PRI  CPU(ticks)  NAME
0    RUN   31    441          idle
1    READY 31    84          usb-poll
2    READY 31    7692          sdhci-poll
3    BLOCK 15    818          ush
4    RUN   15    6          ush
ush> 
```

(Note: full-screen page; the quit key was not honored in this session - output as captured, session reset)

### ush

| Field | Value |
|---|---|
| Name | ush |
| Category | System tools |
| Function | the Open Cube OS ring-3 shell (default entry) |
| Usage | `unalias name` |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `--all`, `--wp`, `-a`, `-w`, `bg`, `cd`, `env`, `exit`, `export`, `fg`, `help`, `history`, `jobs`, `set` |
| Return codes | -1, 0, 1, 2 |

**Executed example**:

```
ush

Open Cube OS User-space Shell (3.0.0-WP-11b-realtek-wired-nic-fix3)
Type 'help' for built-in commands.

ush> 
```

### write

| Field | Value |
|---|---|
| Name | write |
| Category | System tools |
| Function | write stdin to a file |
| Return codes | 0 |

**Executed example**:

```
write
usage: write <path> <text>
ush> 
```
