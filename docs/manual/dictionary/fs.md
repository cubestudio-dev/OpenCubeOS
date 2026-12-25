<!-- SPDX-License-Identifier: Apache-2.0 -->
# Application dictionary - File systems (6)

### fatmount

| Field | Value |
|---|---|
| Name | fatmount |
| Category | File systems |
| Function | mount a FAT32 volume |
| Usage | `fatmount [dev p]   : mount FAT32` |
| Return codes | 0, 1 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
fatmount
[vfs] mounting ata0 -> /mnt (fat32)
fat32: invalid device string
vfs_mount: fs mount failed
fatmount: ata0 -> /mnt FAILED - no FAT32 partition on device or drive not present
(the mount point was NOT created - `ls /mnt` will report 'no such path' until a real mount succeeds)
ush> 
```

### fatstat

| Field | Value |
|---|---|
| Name | fatstat |
| Category | File systems |
| Function | FAT32 volume statistics |
| Usage | `fatstat            : FAT32 stats` |
| Return codes | -1, 0 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
fatstat
fat32: sectors=0 free_clusters=0 cluster_size=0
ush> 
```

### mount

| Field | Value |
|---|---|
| Name | mount |
| Category | File systems |
| Function | mount a filesystem / list mounts |
| Usage | `mount [type dev p] : list or mount; mount &lt;type&gt; &lt;device&gt; &lt;path&gt;` |
| Parameters | `type`, `device`, `path` |
| Return codes | 0, 1 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
mount
VFS mount table:
  /  iso9660  (dev=cd0)
  /tmp  ramfs
ush> 
```

### mounts

| Field | Value |
|---|---|
| Name | mounts |
| Category | File systems |
| Function | list mounted filesystems |
| Usage | `mounts             : list (alias` |
| Return codes | 0 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
mounts
VFS mount table:
  /  iso9660  (dev=cd0)
  /tmp  ramfs
ush> 
```

### tree

| Field | Value |
|---|---|
| Name | tree |
| Category | File systems |
| Function | show a directory tree |
| Usage | `tree [path]        : directory tree` |
| Return codes | 0, 1 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
tree
/
+ tmp/
  OCRMECL.BIN
  OCBL.EFI
+ lib/
  + tmvm/
      wp09.json
      wp09.bin
      wp06.json
      wp06.bin
      wp04.json
      wp04.bin
      wp02.json
      wp02.bin
      wp01.json
      wp01.bin
      v100.json
      v100.bin
+ l1apps/
    write.elf
    wifi.elf
    wget.elf
    wc.elf
    watchdog.elf
    volume.elf
    vmtest.elf
    vmmap.elf
    vmkernelpt.elf
    virtio_snd_test.elf
    virtio_blk_test.elf
    virtio_blk_stress.elf
    virtio_blk_conc.elf
    virtiosnd.elf
    vi.elf
    uvctest.elf
    uvc.elf
    ush.elf
    usb_storage_test.elf
    usb_serial_test.elf
    usb_mouse_test.elf
    usb_kbd_test.elf
    usb_hub_test.elf
    usb_hotplug_test.elf
    usb_core_test.elf
    usb_audio_test.elf
    usbdev.elf
    usbaudio.elf
    usb.elf
    update_verify_test.elf
    update_status_test.elf
    update_rollback_test.elf
    update_pkg_test.elf
    update_local_test.elf
    update_install_test.elf
    update_download_test.elf
    update_check_test.elf
    update.elf
    uniq.elf
    uname.elf
    umount.elf
    tsc.elf
    tree.elf
    touchtest.elf
    touchpad.elf
    touch.elf
    top.elf
    tm-vm.elf
    timer.elf
    test_min.elf
    test_bss.elf
    tcptest.elf
    tcpstats.elf
    tcpcc_test.elf
    tail.elf
    sysdiag.elf
    synctest.elf
    syncstat.elf
    sync.elf
    suspend_test.elf
    stats.elf
    stat.elf
    stackovf.elf
    sshd.elf
    ssh.elf
    sse_test.elf
    spawn.elf
    so_test.elf
    sound-tool.elf
    sound.elf
    sort.elf
    smbustest.elf
    smbus.elf
    sleep.elf
    sigsegv_test.elf
    signal_test.elf
    shutdown.elf
    serial-probe.elf
    serial_encoding.elf
    select_zero_test.elf
    select_test.elf
    sed.elf
    scsi_stress.elf
    scsitest.elf
    scsi.elf
    sched.elf
    sb16_test.elf
    sb16.elf
    sample_rate_test.elf
    run.elf
    rtl8168_test.elf
    rtl8168.elf
    rtl8139_test.elf
    rtl8139.elf
    rtl8126_test.elf
    rtl8126.elf
    rtl8125_test.elf
    rtl8125.elf
    rtl810x_test.elf
    rtl810x.elf
    rtc.elf
    route.elf
    rollback.elf
    rmdir.elf
    rm.elf
    reloc_test.elf
    reboot_test.elf
    reboot.elf
    real_update_test.elf
    real_hw_test.elf
    pwd.elf
    ps.elf
    priv_test.elf
    poweroff_test.elf
    poweroff.elf
    power.elf
    pmtimer.elf
    pmmrace.elf
    play.elf
    pipe_test.elf
    ping.elf
    pie_test.elf
    pf_test.elf
    pftest.elf
    pcie.elf
    pcidump.elf
    pcibars.elf
    partition_test.elf
    parted.elf
    paralleltest.elf
    parallel.elf
    p3_test.elf
    p2test.elf
    p0leak.elf
    other_nic_test.elf
    nvme_test.elf
    nvme_stress.elf
    nvme_status.elf
    nvme_fault.elf
    nvme_conc.elf
    nvme.elf
    nic_vlan.elf
    nic_thru.elf
    nic_rw_test.elf
    nic_offload.elf
    nice.elf
    nf_test.elf
    net-tool.elf
    netstat.elf
    nano.elf
    mv.elf
    multi.elf
    msitest.elf
    mprotect_test.elf
    mounts.elf
    mount.elf
    mmap_test.elf
    mmap_multi.elf
    mkfs.fat32.elf
    mkfs.fat.elf
    mkfs.ext4.elf
    mkfs.exfat.elf
    mkdir.elf
    memtest.elf
    mem.elf
    main_dyn.elf
    lspci.elf
    lsblk.elf
    ls.elf
    loop.elf
    logctl.elf
    logcat.elf
    ln.elf
    ld_so.elf
    ldd.elf
    lang.elf
    l1test.elf
    kill.elf
    json_tool.elf
    ixgbe_test.elf
    ixgbe.elf
    irtest.elf
    irqabitest.elf
    ir.elf
    ip.elf
    int3_user.elf
    install.elf
    ime-test.elf
    ime.elf
    igb_test.elf
    igb.elf
    ifconfig.elf
    ice.elf
    i40e.elf
    i2ctest.elf
    i2cset.elf
    i2cget.elf
    i2cdetect.elf
    hwinfo.elf
    hpet.elf
    help_wp_test.elf
    help_default_test.elf
    help_a_test.elf
    help.elf
    hello.elf
    heaptest.elf
    heapbounds.elf
    heap.elf
    health.elf
    head.elf
    hda_test.elf
    hda.elf
    halt_test.elf
    halt.elf
    grub-install.elf
    grep.elf
    gameporttest.elf
    gameport.elf
    g7mmap.elf
    g6_test.elf
    g6_oom.elf
    g6_exec_b.elf
    g6_exec_a.elf
    fs_mount_test.elf
    fstest.elf
    fsck.elf
    free.elf
    frag.elf
    fork_test.elf
    font-test.elf
    font.elf
    firewall.elf
    files.elf
    fdref_test.elf
    fatstat.elf
    fatmount.elf
    ext4_verify.elf
    ext4_joint_stress.elf
    exec_test.elf
    exc.elf
    es1370_test.elf
    es1370.elf
    encoding.elf
    encoding-test.elf
    edit.elf
    echo.elf
    e1000e_test.elf
    e1000e.elf
    dyn_hello.elf
    dumpinfo.elf
    du.elf
    dskstat.elf
    drv_unbind.elf
    drv_reload.elf
    drv_order.elf
    drv_list.elf
    drv_info.elf
    drv_help.elf
    drv_failed.elf
    drv_debug.elf
    drv_bind.elf
    drv.elf
    dnstest.elf
    dns.elf
    dmesg.elf
    dlsym_test.elf
    disk-tool.elf
    disk_rw_test.elf
    dhtest.elf
    dhcp.elf
    df.elf
    dev_tree.elf
    dev_list.elf
    dev_info.elf
    dev_help.elf
    dev_debug.elf
    dev.elf
    date.elf
    cryptotest.elf
    crashtest.elf
    crashlog.elf
    cr3test.elf
    cp.elf
    config_test.elf
    config.elf
    clear.elf
    chown.elf
    chmod.elf
    chinesetest.elf
    chinese.elf
    checkupdate_test.elf
    checkupdate.elf
    cat.elf
    bt.elf
    boot-ui.elf
    bcm57xx_test.elf
    bcm57xx.elf
    badapp.elf
    awk.elf
    audio_rw_test.elf
    ata_dma_test.elf
    ata.elf
    arp.elf
    ahci_test.elf
    ahci_stress.elf
    ahci_status.elf
    ahci.elf
    acpitest.elf
    acpipow.elf
    acpidev.elf
    acpi.elf
    ac97_test.elf
    ac97.elf
    ab_partition_test.elf
    abdisk.elf
    abcfg.elf
  efi.img
  BOOTX64.EFI
  boot.catalog
+ boot/
    opencube.elf
    ocire.elf

5 directories, 335 files
ush> 
```

### umount

| Field | Value |
|---|---|
| Name | umount |
| Category | File systems |
| Function | unmount a filesystem |
| Usage | `umount &lt;path&gt;      : unmount; umount &lt;path&gt;` |
| Parameters | `path` |
| Return codes | 0, 1 |
| Source | `ocos/services/fs/src/svc_fs_l1.c` |

**Executed example**:

```
umount
usage: umount <path>
ush> 
```
