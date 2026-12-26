import{_ as s,o as n,c as t,a2 as e}from"./chunks/framework.BM5YPQmL.js";const h=JSON.parse('{"title":"Application dictionary - Kernel log (2)","description":"","frontmatter":{},"headers":[],"relativePath":"manual/dictionary/klog.md","filePath":"manual/dictionary/klog.md"}'),l={name:"manual/dictionary/klog.md"};function o(p,a,i,r,c,d){return n(),t("div",null,[...a[0]||(a[0]=[e(`<h1 id="application-dictionary-kernel-log-2" tabindex="-1">Application dictionary - Kernel log (2) <a class="header-anchor" href="#application-dictionary-kernel-log-2" aria-label="Permalink to &quot;Application dictionary - Kernel log (2)&quot;">​</a></h1><h3 id="logcat" tabindex="-1">logcat <a class="header-anchor" href="#logcat" aria-label="Permalink to &quot;logcat&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>logcat</td></tr><tr><td>Category</td><td>Kernel log</td></tr><tr><td>Function</td><td>filtered kernel log stream</td></tr><tr><td>Usage</td><td><code>logcat -l lvl -m mod -k key -t sec -n N [-f]</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr><tr><td>Source</td><td><code>ocos/services/klog/src/svc_klog_l1.c</code></td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>logcat</span></span>
<span class="line"><span>[0.388] INFO  boot: [00:00:00.384] boot chain 3/4: driver-dependent services......... OK</span></span>
<span class="line"><span>[0.403] INFO  boot: [00:00:00.400] FAT32 (R/W) + exFAT (R/W) + ext4 (RO/RW) + NTFS (R/W) drivers. OK</span></span>
<span class="line"><span>[0.411] INFO  boot: [00:00:00.407] ACPI PM timer (FADT PM_TMR_BLK)................... OK</span></span>
<span class="line"><span>[0.412] INFO  ocire: early protect: no OCIRE recovery disk present</span></span>
<span class="line"><span>[0.422] INFO  boot: partscan: 1 partition device(s) registered</span></span>
<span class="line"><span>[0.430] INFO  boot: abupdate: no disk with an A/B partition layout found</span></span>
<span class="line"><span>[0.533] INFO  boot: [00:00:00.529] root: / is a real iso9660 medium.................. OK</span></span>
<span class="line"><span>[0.576] INFO  boot: [00:00:00.572] L1 apps: 316 program(s) on disk at /l1apps........ OK</span></span>
<span class="line"><span>[0.583] INFO  boot: config: root medium is read-only, using compiled defaults</span></span>
<span class="line"><span>[0.583] INFO  boot: [00:00:00.583] system config (/config/opencube.conf, root-partition) (OK)</span></span>
<span class="line"><span>[0.587] INFO  boot: [sdhci] hotplug subscribed</span></span>
<span class="line"><span>[0.648] INFO  boot: [00:00:00.608] LAPIC (local APIC)................................ OK</span></span>
<span class="line"><span>[0.750] INFO  boot: [00:00:00.730] network stack (e1000 + TCP/IP + socket API)....... OK</span></span>
<span class="line"><span>[0.874] INFO  watchdog: slot 1 registered: kernel-health 15000 ms policy 0</span></span>
<span class="line"><span>[0.875] INFO  watchdog: slot 1 (kernel-health) ARMED, 15000 ms</span></span>
<span class="line"><span>[0.915] INFO  health: monitor started (1 s samples, alarms: mem&gt;90% tasks&gt;64 cpu&gt;=90%x10s)</span></span>
<span class="line"><span>[0.956] INFO  boot: [00:00:00.935] health monitor (cpu/mem/tasks/disk/net + alarms).. OK</span></span>
<span class="line"><span>[1.059] INFO  boot: [00:00:01.039] sound: no sound card present (probe OK)........... OK</span></span>
<span class="line"><span>[1.079] INFO  boot: block devices: 2 registered</span></span>
<span class="line"><span>[1.080] INFO  boot: disk cache: 64 slots, LRU write-back</span></span>
<span class="line"><span>[1.100] INFO  boot: [00:00:01.080] disk subsystem (block dev + cache + partition + FS). OK</span></span>
<span class="line"><span>[1.121] INFO  boot: pmm: 131040 pages, 128612 free</span></span>
<span class="line"><span>[1.161] INFO  boot: [00:00:01.121] kmalloc/kfree self-test........................... OK</span></span>
<span class="line"><span>[1.231] INFO  boot: [00:00:01.230] scheduler yield self-test (forced tick after self-pop, task rescheduled). OK</span></span>
<span class="line"><span>[1.416] INFO  boot: i18n: no external language packs (built-in en/zh only)</span></span>
<span class="line"><span>[1.477] INFO  boot: [00:00:01.456] boot complete..................................... OK</span></span>
<span class="line"><span>[1.498] INFO  boot: [00:00:01.477] boot chain 4/4: interfaces ready.................. OK</span></span>
<span class="line"><span>[1.538] INFO  boot: [00:00:01.517] crash recovery armed (panic + dump + crashlog).... OK</span></span>
<span class="line"><span>[1.557] INFO  boot: [00:00:01.538] L0 ready, waiting for L1.......................... OK</span></span>
<span class="line"><span>[1.579] INFO  boot: l1 launcher: booting &#39;ush&#39; (ring 3, 28232 bytes)</span></span>
<span class="line"><span>-- 30 lines --</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="logctl" tabindex="-1">logctl <a class="header-anchor" href="#logctl" aria-label="Permalink to &quot;logctl&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>logctl</td></tr><tr><td>Category</td><td>Kernel log</td></tr><tr><td>Function</td><td>kernel log level control</td></tr><tr><td>Usage</td><td><code>logctl status|level|...; logctl enable|disable debug|info|warn|error|fatal ; logctl filter clear | filter [level] [module] [keyword] ; logctl status|level|enable|disable|clear|flush|rotate|threshold|export|filter|test ; logctl threshold BYTES (min 512, default 1048576</code></td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>-</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr><tr><td>Source</td><td><code>ocos/services/klog/src/svc_klog_l1.c</code></td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>logctl</span></span>
<span class="line"><span>klog status:</span></span>
<span class="line"><span>  ring: 96/1024 entries, dropped 2</span></span>
<span class="line"><span>  live level (console+serial): 1 (INFO)</span></span>
<span class="line"><span>  level switches: DEBUG=on INFO=on WARN=on ERROR=on FATAL=on</span></span>
<span class="line"><span>  file: /var/log/kernel.log not open (no filesystem mounted?)</span></span>
<span class="line"><span>  filter: none</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div>`,9)])])}const b=s(l,[["render",o]]);export{h as __pageData,b as default};
