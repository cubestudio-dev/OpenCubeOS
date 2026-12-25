<!-- SPDX-License-Identifier: Apache-2.0 -->
# Application dictionary - Kernel log (2)

### logcat

| Field | Value |
|---|---|
| Name | logcat |
| Category | Kernel log |
| Function | filtered kernel log stream |
| Usage | `logcat -l lvl -m mod -k key -t sec -n N [-f]` |
| Return codes | 0, 1 |
| Source | `ocos/services/klog/src/svc_klog_l1.c` |

**Executed example**:

```
logcat
[0.388] INFO  boot: [00:00:00.384] boot chain 3/4: driver-dependent services......... OK
[0.403] INFO  boot: [00:00:00.400] FAT32 (R/W) + exFAT (R/W) + ext4 (RO/RW) + NTFS (R/W) drivers. OK
[0.411] INFO  boot: [00:00:00.407] ACPI PM timer (FADT PM_TMR_BLK)................... OK
[0.412] INFO  ocire: early protect: no OCIRE recovery disk present
[0.422] INFO  boot: partscan: 1 partition device(s) registered
[0.430] INFO  boot: abupdate: no disk with an A/B partition layout found
[0.533] INFO  boot: [00:00:00.529] root: / is a real iso9660 medium.................. OK
[0.576] INFO  boot: [00:00:00.572] L1 apps: 316 program(s) on disk at /l1apps........ OK
[0.583] INFO  boot: config: root medium is read-only, using compiled defaults
[0.583] INFO  boot: [00:00:00.583] system config (/config/opencube.conf, root-partition) (OK)
[0.587] INFO  boot: [sdhci] hotplug subscribed
[0.648] INFO  boot: [00:00:00.608] LAPIC (local APIC)................................ OK
[0.750] INFO  boot: [00:00:00.730] network stack (e1000 + TCP/IP + socket API)....... OK
[0.874] INFO  watchdog: slot 1 registered: kernel-health 15000 ms policy 0
[0.875] INFO  watchdog: slot 1 (kernel-health) ARMED, 15000 ms
[0.915] INFO  health: monitor started (1 s samples, alarms: mem>90% tasks>64 cpu>=90%x10s)
[0.956] INFO  boot: [00:00:00.935] health monitor (cpu/mem/tasks/disk/net + alarms).. OK
[1.059] INFO  boot: [00:00:01.039] sound: no sound card present (probe OK)........... OK
[1.079] INFO  boot: block devices: 2 registered
[1.080] INFO  boot: disk cache: 64 slots, LRU write-back
[1.100] INFO  boot: [00:00:01.080] disk subsystem (block dev + cache + partition + FS). OK
[1.121] INFO  boot: pmm: 131040 pages, 128612 free
[1.161] INFO  boot: [00:00:01.121] kmalloc/kfree self-test........................... OK
[1.231] INFO  boot: [00:00:01.230] scheduler yield self-test (forced tick after self-pop, task rescheduled). OK
[1.416] INFO  boot: i18n: no external language packs (built-in en/zh only)
[1.477] INFO  boot: [00:00:01.456] boot complete..................................... OK
[1.498] INFO  boot: [00:00:01.477] boot chain 4/4: interfaces ready.................. OK
[1.538] INFO  boot: [00:00:01.517] crash recovery armed (panic + dump + crashlog).... OK
[1.557] INFO  boot: [00:00:01.538] L0 ready, waiting for L1.......................... OK
[1.579] INFO  boot: l1 launcher: booting 'ush' (ring 3, 28232 bytes)
-- 30 lines --
ush> 
```

### logctl

| Field | Value |
|---|---|
| Name | logctl |
| Category | Kernel log |
| Function | kernel log level control |
| Usage | `logctl status\|level\|...; logctl enable\|disable debug\|info\|warn\|error\|fatal ; logctl filter clear \| filter [level] [module] [keyword] ; logctl status\|level\|enable\|disable\|clear\|flush\|rotate\|threshold\|export\|filter\|test ; logctl threshold BYTES (min 512, default 1048576` |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `-` |
| Return codes | 0, 1 |
| Source | `ocos/services/klog/src/svc_klog_l1.c` |

**Executed example**:

```
logctl
klog status:
  ring: 96/1024 entries, dropped 2
  live level (console+serial): 1 (INFO)
  level switches: DEBUG=on INFO=on WARN=on ERROR=on FATAL=on
  file: /var/log/kernel.log not open (no filesystem mounted?)
  filter: none
ush> 
```
