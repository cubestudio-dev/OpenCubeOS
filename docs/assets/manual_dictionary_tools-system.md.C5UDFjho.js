import{_ as a,o as n,c as t,a2 as e}from"./chunks/framework.BM5YPQmL.js";const u=JSON.parse('{"title":"Application dictionary - System tools (42)","description":"","frontmatter":{},"headers":[],"relativePath":"manual/dictionary/tools-system.md","filePath":"manual/dictionary/tools-system.md"}'),p={name:"manual/dictionary/tools-system.md"};function l(i,s,d,c,r,o){return n(),t("div",null,[...s[0]||(s[0]=[e(`<h1 id="application-dictionary-system-tools-42" tabindex="-1">Application dictionary - System tools (42) <a class="header-anchor" href="#application-dictionary-system-tools-42" aria-label="Permalink to &quot;Application dictionary - System tools (42)&quot;">​</a></h1><h3 id="boot-ui" tabindex="-1">boot-ui <a class="header-anchor" href="#boot-ui" aria-label="Permalink to &quot;boot-ui&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>boot-ui</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>switch the boot UI (log / splash), persisted for the next boot</td></tr><tr><td>Usage</td><td><code>boot-ui [log|splash]</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>boot-ui</span></span>
<span class="line"><span>config: boot.ui: config file missing</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="date" tabindex="-1">date <a class="header-anchor" href="#date" aria-label="Permalink to &quot;date&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>date</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show date/time from the RTC</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>date</span></span>
<span class="line"><span>Open Cube OS uptime: 1778 ms since boot (no RTC driver)</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev" tabindex="-1">dev <a class="header-anchor" href="#dev" aria-label="Permalink to &quot;dev&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>device tree diagnostics (umbrella command)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev tree</span></span>
<span class="line"><span>device tree: 6 node(s)</span></span>
<span class="line"><span>[1] root  type=root  drv=-</span></span>
<span class="line"><span>  [2] vtest-bus0  type=vtest-bus  drv=vtest-bus  D0</span></span>
<span class="line"><span>    [3] vtest-ctl0  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE00000+0x1000  irq 11</span></span>
<span class="line"><span>    [4] vtest-ctl1  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE01000+0x1000  irq 11</span></span>
<span class="line"><span>  [5] vtest-fail0  type=vtest-fail  drv=-  unbound (last probe error -55)</span></span>
<span class="line"><span>  [6] vtest-late0  type=vtest-late  drv=vtest-late  D0</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev-debug" tabindex="-1">dev_debug <a class="header-anchor" href="#dev-debug" aria-label="Permalink to &quot;dev_debug&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev_debug</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>toggle device-tree debug logging (debug)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev_debug</span></span>
<span class="line"><span>dev: missing argument for &#39;debug&#39;</span></span>
<span class="line"><span>usage: dev debug &lt;on|off&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev-help" tabindex="-1">dev_help <a class="header-anchor" href="#dev-help" aria-label="Permalink to &quot;dev_help&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev_help</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>dev command usage</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev_help</span></span>
<span class="line"><span>dev: driver framework diagnostics</span></span>
<span class="line"><span></span></span>
<span class="line"><span>usage: dev &lt;subcommand&gt; [args]</span></span>
<span class="line"><span></span></span>
<span class="line"><span>subcommands:</span></span>
<span class="line"><span>  dev tree - print the device tree</span></span>
<span class="line"><span>  dev list [type] - list device nodes (optionally by type)</span></span>
<span class="line"><span>  dev info &lt;id|name&gt; - device node details</span></span>
<span class="line"><span>  dev debug &lt;on|off&gt; - debug: framework log switch</span></span>
<span class="line"><span>  dev help - this usage text</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev-info" tabindex="-1">dev_info <a class="header-anchor" href="#dev-info" aria-label="Permalink to &quot;dev_info&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev_info</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show one device node in detail</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev_info vtest-ctl0</span></span>
<span class="line"><span>node: vtest-ctl0</span></span>
<span class="line"><span>  id        3</span></span>
<span class="line"><span>  type      vtest-ctl</span></span>
<span class="line"><span>  parent    vtest-bus0 (id 2)</span></span>
<span class="line"><span>  children  0</span></span>
<span class="line"><span>  driver    vtest-ctl (meta path)</span></span>
<span class="line"><span>  d-state   D0</span></span>
<span class="line"><span>  resources </span></span>
<span class="line"><span>    mmio  0xFEE00000 + 0x1000</span></span>
<span class="line"><span>    irq   11</span></span>
<span class="line"><span>  priv      0xC7</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev-list" tabindex="-1">dev_list <a class="header-anchor" href="#dev-list" aria-label="Permalink to &quot;dev_list&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev_list</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>list device nodes by type</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev_list</span></span>
<span class="line"><span>device nodes:</span></span>
<span class="line"><span>id   name           type         driver</span></span>
<span class="line"><span>[1] root          root        -</span></span>
<span class="line"><span>[2] vtest-bus0    vtest-bus   vtest-bus</span></span>
<span class="line"><span>[3] vtest-ctl0    vtest-ctl   vtest-ctl</span></span>
<span class="line"><span>[4] vtest-ctl1    vtest-ctl   vtest-ctl</span></span>
<span class="line"><span>[5] vtest-fail0   vtest-fail  -</span></span>
<span class="line"><span>[6] vtest-late0   vtest-late  vtest-late</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dev-tree" tabindex="-1">dev_tree <a class="header-anchor" href="#dev-tree" aria-label="Permalink to &quot;dev_tree&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dev_tree</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>print the device tree</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dev_tree</span></span>
<span class="line"><span>device tree: 6 node(s)</span></span>
<span class="line"><span>[1] root  type=root  drv=-</span></span>
<span class="line"><span>  [2] vtest-bus0  type=vtest-bus  drv=vtest-bus  D0</span></span>
<span class="line"><span>    [3] vtest-ctl0  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE00000+0x1000  irq 11</span></span>
<span class="line"><span>    [4] vtest-ctl1  type=vtest-ctl  drv=vtest-ctl  D0  mmio 0xFEE01000+0x1000  irq 11</span></span>
<span class="line"><span>  [5] vtest-fail0  type=vtest-fail  drv=-  unbound (last probe error -55)</span></span>
<span class="line"><span>  [6] vtest-late0  type=vtest-late  drv=vtest-late  D0</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="dmesg" tabindex="-1">dmesg <a class="header-anchor" href="#dmesg" aria-label="Permalink to &quot;dmesg&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>dmesg</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show the kernel log</td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>dmesg</span></span>
<span class="line"><span>[0.303] INFO  boot: [00:00:00.302] FAT32 (R/W) + exFAT (R/W) + ext4 (RO/RW) + NTFS (R/W) drivers. OK</span></span>
<span class="line"><span>[0.306] INFO  boot: [00:00:00.303] ACPI PM timer (FADT PM_TMR_BLK)................... OK</span></span>
<span class="line"><span>[0.306] INFO  ocire: early protect: no OCIRE recovery disk present</span></span>
<span class="line"><span>[0.311] INFO  boot: partscan: 1 partition device(s) registered</span></span>
<span class="line"><span>[0.315] INFO  boot: abupdate: no disk with an A/B partition layout found</span></span>
<span class="line"><span>[0.392] INFO  boot: [00:00:00.389] root: / is a real iso9660 medium.................. OK</span></span>
<span class="line"><span>[0.423] INFO  boot: [00:00:00.420] L1 apps: 316 program(s) on disk at /l1apps........ OK</span></span>
<span class="line"><span>[0.424] INFO  boot: config: root medium is read-only, using compiled defaults</span></span>
<span class="line"><span>[0.427] INFO  boot: [00:00:00.424] system config (/config/opencube.conf, root-partition) (OK)</span></span>
<span class="line"><span>[0.428] INFO  boot: [sdhci] hotplug subscribed</span></span>
<span class="line"><span>[0.468] INFO  boot: [00:00:00.449] LAPIC (local APIC)................................ OK</span></span>
<span class="line"><span>[0.551] INFO  boot: [00:00:00.531] network stack (e1000 + TCP/IP + socket API)....... OK</span></span>
<span class="line"><span>[0.673] INFO  watchdog: slot 1 registered: kernel-health 15000 ms policy 0</span></span>
<span class="line"><span>[0.674] INFO  watchdog: slot 1 (kernel-health) ARMED, 15000 ms</span></span>
<span class="line"><span>[0.694] INFO  health: monitor started (1 s samples, alarms: mem&gt;90% tasks&gt;64 cpu&gt;=90%x10s)</span></span>
<span class="line"><span>[0.714] INFO  boot: [00:00:00.695] health monitor (cpu/mem/tasks/disk/net + alarms).. OK</span></span>
<span class="line"><span>[0.817] INFO  boot: [00:00:00.797] sound: no sound card present (probe OK)........... OK</span></span>
<span class="line"><span>[0.818] INFO  boot: block devices: 2 registered</span></span>
<span class="line"><span>[0.838] INFO  boot: disk cache: 64 slots, LRU write-back</span></span>
<span class="line"><span>[0.858] INFO  boot: [00:00:00.838] disk subsystem (block dev + cache + partition + FS). OK</span></span>
<span class="line"><span>[0.878] INFO  boot: pmm: 131040 pages, 128612 free</span></span>
<span class="line"><span>[0.879] INFO  boot: [00:00:00.878] kmalloc/kfree self-test........................... OK</span></span>
<span class="line"><span>[0.950] INFO  boot: [00:00:00.929] scheduler yield self-test (forced tick after self-pop, task rescheduled). OK</span></span>
<span class="line"><span>[1.074] INFO  boot: i18n: no external language packs (built-in en/zh only)</span></span>
<span class="line"><span>[1.094] INFO  boot: [00:00:01.093] boot complete..................................... OK</span></span>
<span class="line"><span>[1.115] INFO  boot: [00:00:01.094] boot chain 4/4: interfaces ready.................. OK</span></span>
<span class="line"><span>[1.134] INFO  boot: [00:00:01.115] crash recovery armed (panic + dump + crashlog).... OK</span></span>
<span class="line"><span>[1.135] INFO  boot: [00:00:01.134] L0 ready, waiting for L1.......................... OK</span></span>
<span class="line"><span>[1.155] INFO  boot: l1 launcher: booting &#39;ush&#39; (ring 3, 28232 bytes)</span></span>
<span class="line"><span>[10.694] ERROR health: alarm: CPU &gt;=90% busy for 10 consecutive seconds</span></span>
<span class="line"><span>-- 30 lines (ring 97/1024, dropped 2) --</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv" tabindex="-1">drv <a class="header-anchor" href="#drv" aria-label="Permalink to &quot;drv&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>driver framework diagnostics (umbrella command)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv order</span></span>
<span class="line"><span>metadata driver init order (topological, deterministic:</span></span>
<span class="line"><span>dependencies first, then priority hint, then name - never link</span></span>
<span class="line"><span>order):</span></span>
<span class="line"><span>  1. vtest-bus</span></span>
<span class="line"><span>  2. vtest-ctl  &lt;- vtest-bus</span></span>
<span class="line"><span>  3. vtest-fail</span></span>
<span class="line"><span>  4. vtest-late  &lt;- vtest-ctl</span></span>
<span class="line"><span>  5. vtest-mon</span></span>
<span class="line"><span>cycle detection: 2 driver(s) isolated:</span></span>
<span class="line"><span>  vtest-cyc-b: dependency cycle (reported, never looped)</span></span>
<span class="line"><span>  vtest-cyc-a: dependency cycle (reported, never looped)</span></span>
<span class="line"><span>legacy OC_DRIVER_DECL drivers: 42 (initialized by the kmain family-manager sequence - outside</span></span>
<span class="line"><span>this computation by design)</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-bind" tabindex="-1">drv_bind <a class="header-anchor" href="#drv-bind" aria-label="Permalink to &quot;drv_bind&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_bind</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>manually bind a driver to a node (debug)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_bind</span></span>
<span class="line"><span>drv: missing argument for &#39;bind&#39;</span></span>
<span class="line"><span>usage: drv bind &lt;drv&gt; &lt;dev&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-debug" tabindex="-1">drv_debug <a class="header-anchor" href="#drv-debug" aria-label="Permalink to &quot;drv_debug&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_debug</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>toggle driver-framework debug logging (debug)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_debug</span></span>
<span class="line"><span>drv: missing argument for &#39;debug&#39;</span></span>
<span class="line"><span>usage: drv debug &lt;on|off&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-failed" tabindex="-1">drv_failed <a class="header-anchor" href="#drv-failed" aria-label="Permalink to &quot;drv_failed&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_failed</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>list probe/init failures</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_failed</span></span>
<span class="line"><span>failed drivers: 1 (isolated - the boot was never blocked)</span></span>
<span class="line"><span>name            err   count  last seen</span></span>
<span class="line"><span>vtest-fail      -55  1     53 ms</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-help" tabindex="-1">drv_help <a class="header-anchor" href="#drv-help" aria-label="Permalink to &quot;drv_help&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_help</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>drv command usage</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_help</span></span>
<span class="line"><span>drv: driver framework diagnostics</span></span>
<span class="line"><span></span></span>
<span class="line"><span>usage: drv &lt;subcommand&gt; [args]</span></span>
<span class="line"><span></span></span>
<span class="line"><span>subcommands:</span></span>
<span class="line"><span>  drv list - list registered drivers (name, version, state, devices)</span></span>
<span class="line"><span>  drv info &lt;name&gt; - driver details (deps, d-states, probe result)</span></span>
<span class="line"><span>  drv failed - probe/init failures and their reasons</span></span>
<span class="line"><span>  drv bind &lt;drv&gt; &lt;dev&gt; - debug: manually bind a driver to a node</span></span>
<span class="line"><span>  drv unbind &lt;drv&gt; &lt;dev&gt; - debug: manually unbind a driver</span></span>
<span class="line"><span>  drv reload &lt;drv&gt; - debug: re-init and re-probe a driver</span></span>
<span class="line"><span>  drv debug &lt;on|off&gt; - debug: framework log switch</span></span>
<span class="line"><span>  drv order - init order (topological) + cycle report</span></span>
<span class="line"><span>  drv help - this usage text</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-info" tabindex="-1">drv_info <a class="header-anchor" href="#drv-info" aria-label="Permalink to &quot;drv_info&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_info</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show one driver in detail</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_info vtest-ctl</span></span>
<span class="line"><span>driver: vtest-ctl</span></span>
<span class="line"><span>  version   1.0</span></span>
<span class="line"><span>  author    cubestudio-dev</span></span>
<span class="line"><span>  license   Apache-2.0</span></span>
<span class="line"><span>  desc      verification virtual device (tests/drv_framework, not hw)</span></span>
<span class="line"><span>  path      meta (OC_DRIVER_INFO_DECL)</span></span>
<span class="line"><span>  state     ok</span></span>
<span class="line"><span>  priority  0</span></span>
<span class="line"><span>  depends   vtest-bus</span></span>
<span class="line"><span>  d-states  D0 D3</span></span>
<span class="line"><span>  failures  0</span></span>
<span class="line"><span>  hotplug   0 events received</span></span>
<span class="line"><span>  devices   vtest-ctl0 (id 3), vtest-ctl1 (id 4)</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-list" tabindex="-1">drv_list <a class="header-anchor" href="#drv-list" aria-label="Permalink to &quot;drv_list&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_list</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>list registered drivers</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_list</span></span>
<span class="line"><span>driver registry: 49 drivers (7 metadata + 42 legacy)</span></span>
<span class="line"><span>name            version  state      devs  path    desc</span></span>
<span class="line"><span>vtest-bus       1.0      ok         1     meta    verification virtual bus (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-ctl       1.0      ok         2     meta    verification virtual device (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-cyc-b     1.0      cycle      0     meta    verification cycle canary B (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-cyc-a     1.0      cycle      0     meta    verification cycle canary A (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-fail      1.0      failed     0     meta    verification failure injector (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-late      1.0      ok         1     meta    verification late-addition (tests/drv_framework, not hw)</span></span>
<span class="line"><span>vtest-mon       1.0      ok         0     meta    verification hotplug observer (tests/drv_framework, not hw)</span></span>
<span class="line"><span>ac97            -        legacy     -     legacy  AC97 audio</span></span>
<span class="line"><span>es1370          -        legacy     -     legacy  Ensoniq ES1370 audio</span></span>
<span class="line"><span>hda             -        legacy     -     legacy  Intel HD Audio</span></span>
<span class="line"><span>sb16            -        legacy     -     legacy  Sound Blaster 16</span></span>
<span class="line"><span>virtio          -        legacy     -     legacy  virtio-snd audio</span></span>
<span class="line"><span>btusb           -        legacy     -     legacy  Bluetooth USB transport (class 0xe0)</span></span>
<span class="line"><span>uvc             -        legacy     -     legacy  USB video class (UVC camera)</span></span>
<span class="line"><span>placeholder     -        legacy     -     legacy  NAK registration-mechanism test driver (collected, never probed)</span></span>
<span class="line"><span>ath11k          -        legacy     -     legacy  Atheros ath11k (PCIe family)</span></span>
<span class="line"><span>ath10k          -        legacy     -     legacy  Atheros ath10k (PCIe family)</span></span>
<span class="line"><span>ath9k           -        legacy     -     legacy  Atheros ath9k (PCI family)</span></span>
<span class="line"><span>bcm57xx         -        legacy     -     legacy  Broadcom 57xx (tg3)</span></span>
<span class="line"><span>brcmfmac-sdio   -        legacy     -     legacy  brcmfmac SDIO client driver</span></span>
<span class="line"><span>brcmfmac        -        legacy     -     legacy  Broadcom brcmfmac (FullMAC PCI/SDIO family)</span></span>
<span class="line"><span>b43             -        legacy     -     legacy  Broadcom b43 (PCI family)</span></span>
<span class="line"><span>e1000e          -        legacy     -     legacy  Intel 82574 E1000E</span></span>
<span class="line"><span>e835            -        legacy     -     legacy  Intel E835 (800-series, B-grade)</span></span>
<span class="line"><span>i40e            -        legacy     -     legacy  Intel X710/XL710 I40E</span></span>
<span class="line"><span>ice             -        legacy     -     legacy  Intel E810 ICE</span></span>
<span class="line"><span>igb             -        legacy     -     legacy  Intel I210/I350 (igb)</span></span>
<span class="line"><span>iwlwifi         -        legacy     -     legacy  Intel Wireless (iwlwifi PCI family)</span></span>
<span class="line"><span>ixgbe           -        legacy     -     legacy  Intel 82599 (ixgbe)</span></span>
<span class="line"><span>other           -        legacy     -     legacy  other/virtual NICs (netfilter, loopback-bridge)</span></span>
<span class="line"><span>rtl8139         -        legacy     -     legacy  Realtek 8139</span></span>
<span class="line"><span>rtl810x         -        legacy     -     legacy  Realtek 810x Fast</span></span>
<span class="line"><span>rtl8126         -        legacy     -     legacy  Realtek 8126 5GbE</span></span>
<span class="line"><span>rtl8125         -        legacy     -     legacy  Realtek 8125 2.5GbE</span></span>
<span class="line"><span>rtl8168         -        legacy     -     legacy  Realtek 8168/8111</span></span>
<span class="line"><span>rtlwifi         -        legacy     -     legacy  Realtek wireless (rtlwifi PCI/USB family)</span></span>
<span class="line"><span>ahci            -        legacy     -     legacy  SATA AHCI</span></span>
<span class="line"><span>ata             -        legacy     -     legacy  ATA/ATAPI PIO (legacy ISA IDE)</span></span>
<span class="line"><span>ata_dma         -        legacy     -     legacy  ATA Bus-Master DMA (PCI IDE)</span></span>
<span class="line"><span>nvme            -        legacy     -     legacy  NVMe SSD</span></span>
<span class="line"><span>scsi            -        legacy     -     legacy  SCSI disk (virtio-scsi passthrough)</span></span>
<span class="line"><span>virtio_blk      -        legacy     -     legacy  virtio-blk storage</span></span>
<span class="line"><span>usb-audio       -        legacy     -     legacy  USB audio class (UAC hot-plug)</span></span>
<span class="line"><span>usbaudio        -        legacy     -     legacy  USB audio class</span></span>
<span class="line"><span>hid-mouse       -        legacy     -     legacy  USB HID boot-protocol mouse</span></span>
<span class="line"><span>hid-kbd         -        legacy     -     legacy  USB HID boot-protocol keyboard</span></span>
<span class="line"><span>usb-msc         -        legacy     -     legacy  USB mass-storage BOT (SCSI passthrough)</span></span>
<span class="line"><span>ftdi-serial     -        legacy     -     legacy  FTDI USB-serial adapter (vendor class)</span></span>
<span class="line"><span>cdc-acm         -        legacy     -     legacy  USB CDC-ACM serial adapter</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-order" tabindex="-1">drv_order <a class="header-anchor" href="#drv-order" aria-label="Permalink to &quot;drv_order&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_order</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show the deterministic init order</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_order</span></span>
<span class="line"><span>metadata driver init order (topological, deterministic:</span></span>
<span class="line"><span>dependencies first, then priority hint, then name - never link</span></span>
<span class="line"><span>order):</span></span>
<span class="line"><span>  1. vtest-bus</span></span>
<span class="line"><span>  2. vtest-ctl  &lt;- vtest-bus</span></span>
<span class="line"><span>  3. vtest-fail</span></span>
<span class="line"><span>  4. vtest-late  &lt;- vtest-ctl</span></span>
<span class="line"><span>  5. vtest-mon</span></span>
<span class="line"><span>cycle detection: 2 driver(s) isolated:</span></span>
<span class="line"><span>  vtest-cyc-b: dependency cycle (reported, never looped)</span></span>
<span class="line"><span>  vtest-cyc-a: dependency cycle (reported, never looped)</span></span>
<span class="line"><span>legacy OC_DRIVER_DECL drivers: 42 (initialized by the kmain family-manager sequence - outside</span></span>
<span class="line"><span>this computation by design)</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-reload" tabindex="-1">drv_reload <a class="header-anchor" href="#drv-reload" aria-label="Permalink to &quot;drv_reload&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_reload</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>re-init and re-probe a driver (debug)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_reload</span></span>
<span class="line"><span>drv: missing argument for &#39;reload&#39;</span></span>
<span class="line"><span>usage: drv reload &lt;drv&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="drv-unbind" tabindex="-1">drv_unbind <a class="header-anchor" href="#drv-unbind" aria-label="Permalink to &quot;drv_unbind&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>drv_unbind</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>manually unbind a driver (debug)</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>drv_unbind</span></span>
<span class="line"><span>drv: missing argument for &#39;unbind&#39;</span></span>
<span class="line"><span>usage: drv unbind &lt;drv&gt; &lt;dev&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="echo" tabindex="-1">echo <a class="header-anchor" href="#echo" aria-label="Permalink to &quot;echo&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>echo</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>print the arguments</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>echo hello dictionary</span></span>
<span class="line"><span>hello dictionary</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="ext4-joint-stress" tabindex="-1">ext4_joint_stress <a class="header-anchor" href="#ext4-joint-stress" aria-label="Permalink to &quot;ext4_joint_stress&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>ext4_joint_stress</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>ext4 real-filesystem joint stress: copy 300+ L1 apps to ext4 and verify every byte</td></tr><tr><td>Return codes</td><td>-9, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>ext4_joint_stress</span></span>
<span class="line"><span>ext4_joint: usage: ext4_joint_stress &lt;dstdir&gt; [limit]</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="ext4-verify" tabindex="-1">ext4_verify <a class="header-anchor" href="#ext4-verify" aria-label="Permalink to &quot;ext4_verify&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>ext4_verify</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>ext4_verify - compare two files block by block</td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>ext4_verify</span></span>
<span class="line"><span>usage: ext4_verify &lt;src&gt; &lt;dst&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="free" tabindex="-1">free <a class="header-anchor" href="#free" aria-label="Permalink to &quot;free&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>free</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>memory usage summary</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>free</span></span>
<span class="line"><span>              total        used        free</span></span>
<span class="line"><span>Mem:     536739840 10801152 525938688</span></span>
<span class="line"><span>Swap:            0           0            0</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="health" tabindex="-1">health <a class="header-anchor" href="#health" aria-label="Permalink to &quot;health&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>health</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>system health snapshot/watch</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>export</code>, <code>watch</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>health</span></span>
<span class="line"><span>system health:</span></span>
<span class="line"><span>  cpu:</span></span>
<span class="line"><span>  busy                100 % (1 s window)</span></span>
<span class="line"><span>  memory:</span></span>
<span class="line"><span>  total               524160 KiB</span></span>
<span class="line"><span>  used                10648 KiB</span></span>
<span class="line"><span>  free                513512 KiB</span></span>
<span class="line"><span>  tasks:</span></span>
<span class="line"><span>  total               5</span></span>
<span class="line"><span>  running             2</span></span>
<span class="line"><span>  ready               2</span></span>
<span class="line"><span>  blocked             1</span></span>
<span class="line"><span>  disk:</span></span>
<span class="line"><span>  read                129536 bytes</span></span>
<span class="line"><span>  written             0 bytes</span></span>
<span class="line"><span>  network:</span></span>
<span class="line"><span>  tx                  0 bytes</span></span>
<span class="line"><span>  rx                  0 bytes</span></span>
<span class="line"><span>  alarms: none</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="help" tabindex="-1">help <a class="header-anchor" href="#help" aria-label="Permalink to &quot;help&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>help</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>show shell built-ins and the program registry</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>--all</code>, <code>--wp</code>, <code>-a</code>, <code>-w</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>help</span></span>
<span class="line"><span></span></span>
<span class="line"><span>Open Cube OS User-space Shell (ush) - built-in commands:</span></span>
<span class="line"><span></span></span>
<span class="line"><span>cd [dir]        </span></span>
<span class="line"><span>change directory (shell state)</span></span>
<span class="line"><span></span></span>
<span class="line"><span>help [-a|-w]    </span></span>
<span class="line"><span>this text; -a = full A-Z, -w = by work package</span></span>
<span class="line"><span></span></span>
<span class="line"><span>export VAR=val  </span></span>
<span class="line"><span>set environment variable</span></span>
<span class="line"><span></span></span>
<span class="line"><span>alias name=val  </span></span>
<span class="line"><span>set command alias</span></span>
<span class="line"><span></span></span>
<span class="line"><span>unalias name    </span></span>
<span class="line"><span>remove alias</span></span>
<span class="line"><span></span></span>
<span class="line"><span>env             </span></span>
<span class="line"><span>show environment variables</span></span>
<span class="line"><span></span></span>
<span class="line"><span>set             </span></span>
<span class="line"><span>show a variable</span></span>
<span class="line"><span>[-- lines 1-23/47  PgDn:next PgUp:prev  --]</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="help-a-test" tabindex="-1">help_a_test <a class="header-anchor" href="#help-a-test" aria-label="Permalink to &quot;help_a_test&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>help_a_test</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>registry A-Z listing invariant test</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>help_a_test</span></span>
<span class="line"><span>help_a_test: &#39;help -a&#39; == default A-Z view, ordering verified: PASS</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="help-default-test" tabindex="-1">help_default_test <a class="header-anchor" href="#help-default-test" aria-label="Permalink to &quot;help_default_test&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>help_default_test</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>registry default listing test</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>help_default_test</span></span>
<span class="line"><span>help_default_test: A-Z ordering of the full command registry: PASS</span></span>
<span class="line"><span>help_default_test: run &#39;help&#39; to see the full A-Z listing</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="help-wp-test" tabindex="-1">help_wp_test <a class="header-anchor" href="#help-wp-test" aria-label="Permalink to &quot;help_wp_test&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>help_wp_test</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>registry work-package grouping test</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>help_wp_test</span></span>
<span class="line"><span>help_wp_test: registry flat A-Z ordering (one group == all): PASS</span></span>
<span class="line"><span>help_wp_test: global listing still sorted: PASS</span></span>
<span class="line"><span>help_wp_test: run &#39;help&#39; to see the flat A-Z listing</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="json-tool" tabindex="-1">json_tool <a class="header-anchor" href="#json-tool" aria-label="Permalink to &quot;json_tool&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>json_tool</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>JSON parser: validate, query and self-test JSON documents</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>--selftest</code>, <code>-e</code>, <code>-q</code>, <code>-w</code></td></tr><tr><td>Return codes</td><td>-1, 0, 1, 2, 3, 4</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>json_tool</span></span>
<span class="line"><span></span></span>
<span class="line"><span>*** EXCEPTION 14: #PF Page Fault ***</span></span>
<span class="line"><span>  error_code=0x0000000000000015  rip=0x0000000000000001  cs=0x0000000000000033  rflags=0x0000000000010216</span></span>
<span class="line"><span>  rsp=0x000000003FFFFEE8  ss=0x000000000000003B</span></span>
<span class="line"><span>  cr2=0x0000000000000001  (faulting address)</span></span>
<span class="line"><span>*** KILLING user process (pid=26) due to exception 14, kernel continues ***</span></span>
<span class="line"><span>[user] process killed by exception (vector=14), kernel continues</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="kill" tabindex="-1">kill <a class="header-anchor" href="#kill" aria-label="Permalink to &quot;kill&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>kill</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>terminate a process</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>kill</span></span>
<span class="line"><span>usage: kill &lt;pid&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="p2test" tabindex="-1">p2test <a class="header-anchor" href="#p2test" aria-label="Permalink to &quot;p2test&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>p2test</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>WP-fix-p2-p3-cleanup live probes (utf8 chunking / read0 / pipe)</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>pipe</code>, <code>read0</code>, <code>utf8</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>p2test</span></span>
<span class="line"><span>usage: p2test &lt;utf8|read0|pipe&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="ps" tabindex="-1">ps <a class="header-anchor" href="#ps" aria-label="Permalink to &quot;ps&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>ps</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>list processes</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>ps</span></span>
<span class="line"><span>TID  STATE  PRI  CPU(ticks)  NAME</span></span>
<span class="line"><span>0    RUN   31    418          idle</span></span>
<span class="line"><span>1    READY 31    76          usb-poll</span></span>
<span class="line"><span>2    READY 31    705          sdhci-poll</span></span>
<span class="line"><span>3    BLOCK 15    176          ush</span></span>
<span class="line"><span>4    RUN   15    1          ush</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="pwd" tabindex="-1">pwd <a class="header-anchor" href="#pwd" aria-label="Permalink to &quot;pwd&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>pwd</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>print the working directory</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>pwd</span></span>
<span class="line"><span>/</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="run" tabindex="-1">run <a class="header-anchor" href="#run" aria-label="Permalink to &quot;run&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>run</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>run a program with arguments</td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>run</span></span>
<span class="line"><span>usage: run &lt;program&gt;   (registered programs below)</span></span>
<span class="line"><span>ab_partition_test</span></span>
<span class="line"><span>abcfg</span></span>
<span class="line"><span>abdisk</span></span>
<span class="line"><span>ac97</span></span>
<span class="line"><span>ac97_test</span></span>
<span class="line"><span>acpi</span></span>
<span class="line"><span>acpidev</span></span>
<span class="line"><span>acpipow</span></span>
<span class="line"><span>acpitest</span></span>
<span class="line"><span>ahci</span></span>
<span class="line"><span>ahci_status</span></span>
<span class="line"><span>ahci_stress</span></span>
<span class="line"><span>ahci_test</span></span>
<span class="line"><span>arp</span></span>
<span class="line"><span>ata</span></span>
<span class="line"><span>ata_dma_test</span></span>
<span class="line"><span>audio_rw_test</span></span>
<span class="line"><span>awk</span></span>
<span class="line"><span>badapp</span></span>
<span class="line"><span>bcm57xx</span></span>
<span class="line"><span>bcm57xx_test</span></span>
<span class="line"><span>boot-ui</span></span>
<span class="line"><span>bt</span></span>
<span class="line"><span>cat</span></span>
<span class="line"><span>checkupdate</span></span>
<span class="line"><span>checkupdate_test</span></span>
<span class="line"><span>chinese</span></span>
<span class="line"><span>chinesetest</span></span>
<span class="line"><span>chmod</span></span>
<span class="line"><span>chown</span></span>
<span class="line"><span>clear</span></span>
<span class="line"><span>config</span></span>
<span class="line"><span>config_test</span></span>
<span class="line"><span>cp</span></span>
<span class="line"><span>cr3test</span></span>
<span class="line"><span>crashlog</span></span>
<span class="line"><span>crashtest</span></span>
<span class="line"><span>cryptotest</span></span>
<span class="line"><span>date</span></span>
<span class="line"><span>dev</span></span>
<span class="line"><span>dev_debug</span></span>
<span class="line"><span>dev_help</span></span>
<span class="line"><span>dev_info</span></span>
<span class="line"><span>dev_list</span></span>
<span class="line"><span>dev_tree</span></span>
<span class="line"><span>df</span></span>
<span class="line"><span>dhcp</span></span>
<span class="line"><span>dhtest</span></span>
<span class="line"><span>disk-tool</span></span>
<span class="line"><span>disk_rw_test</span></span>
<span class="line"><span>dlsym_test</span></span>
<span class="line"><span>dmesg</span></span>
<span class="line"><span>dns</span></span>
<span class="line"><span>dnstest</span></span>
<span class="line"><span>drv</span></span>
<span class="line"><span>drv_bind</span></span>
<span class="line"><span>drv_debug</span></span>
<span class="line"><span>drv_failed</span></span>
<span class="line"><span>drv_help</span></span>
<span class="line"><span>drv_info</span></span>
<span class="line"><span>drv_list</span></span>
<span class="line"><span>drv_order</span></span>
<span class="line"><span>drv_reload</span></span>
<span class="line"><span>drv_unbind</span></span>
<span class="line"><span>dskstat</span></span>
<span class="line"><span>du</span></span>
<span class="line"><span>dumpinfo</span></span>
<span class="line"><span>dyn_hello</span></span>
<span class="line"><span>e1000e</span></span>
<span class="line"><span>e1000e_test</span></span>
<span class="line"><span>echo</span></span>
<span class="line"><span>edit</span></span>
<span class="line"><span>encoding</span></span>
<span class="line"><span>encoding-test</span></span>
<span class="line"><span>es1370</span></span>
<span class="line"><span>es1370_test</span></span>
<span class="line"><span>exc</span></span>
<span class="line"><span>exec_test</span></span>
<span class="line"><span>ext4_joint_stress</span></span>
<span class="line"><span>ext4_verify</span></span>
<span class="line"><span>fatmount</span></span>
<span class="line"><span>fatstat</span></span>
<span class="line"><span>fdref_test</span></span>
<span class="line"><span>files</span></span>
<span class="line"><span>firewall</span></span>
<span class="line"><span>font</span></span>
<span class="line"><span>font-test</span></span>
<span class="line"><span>fork_test</span></span>
<span class="line"><span>frag</span></span>
<span class="line"><span>free</span></span>
<span class="line"><span>fs_mount_test</span></span>
<span class="line"><span>fsck</span></span>
<span class="line"><span>fstest</span></span>
<span class="line"><span>g6_exec_a</span></span>
<span class="line"><span>g6_exec_b</span></span>
<span class="line"><span>g6_oom</span></span>
<span class="line"><span>g6_test</span></span>
<span class="line"><span>g7mmap</span></span>
<span class="line"><span>gameport</span></span>
<span class="line"><span>gameporttest</span></span>
<span class="line"><span>grep</span></span>
<span class="line"><span>grub-install</span></span>
<span class="line"><span>halt</span></span>
<span class="line"><span>halt_test</span></span>
<span class="line"><span>hda</span></span>
<span class="line"><span>hda_test</span></span>
<span class="line"><span>head</span></span>
<span class="line"><span>health</span></span>
<span class="line"><span>heap</span></span>
<span class="line"><span>heapbounds</span></span>
<span class="line"><span>heaptest</span></span>
<span class="line"><span>hello</span></span>
<span class="line"><span>help</span></span>
<span class="line"><span>help_a_test</span></span>
<span class="line"><span>help_default_test</span></span>
<span class="line"><span>help_wp_test</span></span>
<span class="line"><span>hpet</span></span>
<span class="line"><span>hwinfo</span></span>
<span class="line"><span>i2cdetect</span></span>
<span class="line"><span>i2cget</span></span>
<span class="line"><span>i2cset</span></span>
<span class="line"><span>i2ctest</span></span>
<span class="line"><span>i40e</span></span>
<span class="line"><span>ice</span></span>
<span class="line"><span>ifconfig</span></span>
<span class="line"><span>igb</span></span>
<span class="line"><span>igb_test</span></span>
<span class="line"><span>ime</span></span>
<span class="line"><span>ime-test</span></span>
<span class="line"><span>install</span></span>
<span class="line"><span>int3_user</span></span>
<span class="line"><span>ip</span></span>
<span class="line"><span>ir</span></span>
<span class="line"><span>irqabitest</span></span>
<span class="line"><span>irtest</span></span>
<span class="line"><span>ixgbe</span></span>
<span class="line"><span>ixgbe_test</span></span>
<span class="line"><span>json_tool</span></span>
<span class="line"><span>kill</span></span>
<span class="line"><span>l1test</span></span>
<span class="line"><span>lang</span></span>
<span class="line"><span>ld_so</span></span>
<span class="line"><span>ldd</span></span>
<span class="line"><span>ln</span></span>
<span class="line"><span>logcat</span></span>
<span class="line"><span>logctl</span></span>
<span class="line"><span>loop</span></span>
<span class="line"><span>ls</span></span>
<span class="line"><span>lsblk</span></span>
<span class="line"><span>lspci</span></span>
<span class="line"><span>main_dyn</span></span>
<span class="line"><span>mem</span></span>
<span class="line"><span>memtest</span></span>
<span class="line"><span>mkdir</span></span>
<span class="line"><span>mkfs.exfat</span></span>
<span class="line"><span>mkfs.ext4</span></span>
<span class="line"><span>mkfs.fat</span></span>
<span class="line"><span>mkfs.fat32</span></span>
<span class="line"><span>mmap_multi</span></span>
<span class="line"><span>mmap_test</span></span>
<span class="line"><span>mount</span></span>
<span class="line"><span>mounts</span></span>
<span class="line"><span>mprotect_test</span></span>
<span class="line"><span>msitest</span></span>
<span class="line"><span>multi</span></span>
<span class="line"><span>mv</span></span>
<span class="line"><span>nano</span></span>
<span class="line"><span>net-tool</span></span>
<span class="line"><span>netstat</span></span>
<span class="line"><span>nf_test</span></span>
<span class="line"><span>nic_offload</span></span>
<span class="line"><span>nic_rw_test</span></span>
<span class="line"><span>nic_thru</span></span>
<span class="line"><span>nic_vlan</span></span>
<span class="line"><span>nice</span></span>
<span class="line"><span>nvme</span></span>
<span class="line"><span>nvme_conc</span></span>
<span class="line"><span>nvme_fault</span></span>
<span class="line"><span>nvme_status</span></span>
<span class="line"><span>nvme_stress</span></span>
<span class="line"><span>nvme_test</span></span>
<span class="line"><span>other_nic_test</span></span>
<span class="line"><span>p0leak</span></span>
<span class="line"><span>p2test</span></span>
<span class="line"><span>p3_test</span></span>
<span class="line"><span>parallel</span></span>
<span class="line"><span>paralleltest</span></span>
<span class="line"><span>parted</span></span>
<span class="line"><span>partition_test</span></span>
<span class="line"><span>pcibars</span></span>
<span class="line"><span>pcidump</span></span>
<span class="line"><span>pcie</span></span>
<span class="line"><span>pf_test</span></span>
<span class="line"><span>pftest</span></span>
<span class="line"><span>pie_test</span></span>
<span class="line"><span>ping</span></span>
<span class="line"><span>pipe_test</span></span>
<span class="line"><span>play</span></span>
<span class="line"><span>pmmrace</span></span>
<span class="line"><span>pmtimer</span></span>
<span class="line"><span>power</span></span>
<span class="line"><span>poweroff</span></span>
<span class="line"><span>poweroff_test</span></span>
<span class="line"><span>priv_test</span></span>
<span class="line"><span>ps</span></span>
<span class="line"><span>pwd</span></span>
<span class="line"><span>real_hw_test</span></span>
<span class="line"><span>real_update_test</span></span>
<span class="line"><span>reboot</span></span>
<span class="line"><span>reboot_test</span></span>
<span class="line"><span>reloc_test</span></span>
<span class="line"><span>rm</span></span>
<span class="line"><span>rmdir</span></span>
<span class="line"><span>rollback</span></span>
<span class="line"><span>route</span></span>
<span class="line"><span>rtc</span></span>
<span class="line"><span>rtl810x</span></span>
<span class="line"><span>rtl810x_test</span></span>
<span class="line"><span>rtl8125</span></span>
<span class="line"><span>rtl8125_test</span></span>
<span class="line"><span>rtl8126</span></span>
<span class="line"><span>rtl8126_test</span></span>
<span class="line"><span>rtl8139</span></span>
<span class="line"><span>rtl8139_test</span></span>
<span class="line"><span>rtl8168</span></span>
<span class="line"><span>rtl8168_test</span></span>
<span class="line"><span>run</span></span>
<span class="line"><span>sample_rate_test</span></span>
<span class="line"><span>sb16</span></span>
<span class="line"><span>sb16_test</span></span>
<span class="line"><span>sched</span></span>
<span class="line"><span>scsi</span></span>
<span class="line"><span>scsi_stress</span></span>
<span class="line"><span>scsitest</span></span>
<span class="line"><span>sed</span></span>
<span class="line"><span>select_test</span></span>
<span class="line"><span>select_zero_test</span></span>
<span class="line"><span>serial-probe</span></span>
<span class="line"><span>serial_encoding</span></span>
<span class="line"><span>shutdown</span></span>
<span class="line"><span>signal_test</span></span>
<span class="line"><span>sigsegv_test</span></span>
<span class="line"><span>sleep</span></span>
<span class="line"><span>smbus</span></span>
<span class="line"><span>smbustest</span></span>
<span class="line"><span>so_test</span></span>
<span class="line"><span>sort</span></span>
<span class="line"><span>sound</span></span>
<span class="line"><span>sound-tool</span></span>
<span class="line"><span>spawn</span></span>
<span class="line"><span>sse_test</span></span>
<span class="line"><span>ssh</span></span>
<span class="line"><span>sshd</span></span>
<span class="line"><span>stackovf</span></span>
<span class="line"><span>stat</span></span>
<span class="line"><span>stats</span></span>
<span class="line"><span>suspend_test</span></span>
<span class="line"><span>sync</span></span>
<span class="line"><span>syncstat</span></span>
<span class="line"><span>synctest</span></span>
<span class="line"><span>sysdiag</span></span>
<span class="line"><span>tail</span></span>
<span class="line"><span>tcpcc_test</span></span>
<span class="line"><span>tcpstats</span></span>
<span class="line"><span>tcptest</span></span>
<span class="line"><span>test_bss</span></span>
<span class="line"><span>test_min</span></span>
<span class="line"><span>timer</span></span>
<span class="line"><span>tm-vm</span></span>
<span class="line"><span>top</span></span>
<span class="line"><span>touch</span></span>
<span class="line"><span>touchpad</span></span>
<span class="line"><span>touchtest</span></span>
<span class="line"><span>tree</span></span>
<span class="line"><span>tsc</span></span>
<span class="line"><span>umount</span></span>
<span class="line"><span>uname</span></span>
<span class="line"><span>uniq</span></span>
<span class="line"><span>update</span></span>
<span class="line"><span>update_check_test</span></span>
<span class="line"><span>update_download_test</span></span>
<span class="line"><span>update_install_test</span></span>
<span class="line"><span>update_local_test</span></span>
<span class="line"><span>update_pkg_test</span></span>
<span class="line"><span>update_rollback_test</span></span>
<span class="line"><span>update_status_test</span></span>
<span class="line"><span>update_verify_test</span></span>
<span class="line"><span>usb</span></span>
<span class="line"><span>usb_audio_test</span></span>
<span class="line"><span>usb_core_test</span></span>
<span class="line"><span>usb_hotplug_test</span></span>
<span class="line"><span>usb_hub_test</span></span>
<span class="line"><span>usb_kbd_test</span></span>
<span class="line"><span>usb_mouse_test</span></span>
<span class="line"><span>usb_serial_test</span></span>
<span class="line"><span>usb_storage_test</span></span>
<span class="line"><span>usbaudio</span></span>
<span class="line"><span>usbdev</span></span>
<span class="line"><span>ush</span></span>
<span class="line"><span>uvc</span></span>
<span class="line"><span>uvctest</span></span>
<span class="line"><span>vi</span></span>
<span class="line"><span>virtio_blk_conc</span></span>
<span class="line"><span>virtio_blk_stress</span></span>
<span class="line"><span>virtio_blk_test</span></span>
<span class="line"><span>virtio_snd_test</span></span>
<span class="line"><span>virtiosnd</span></span>
<span class="line"><span>vmkernelpt</span></span>
<span class="line"><span>vmmap</span></span>
<span class="line"><span>vmtest</span></span>
<span class="line"><span>volume</span></span>
<span class="line"><span>watchdog</span></span>
<span class="line"><span>wc</span></span>
<span class="line"><span>wget</span></span>
<span class="line"><span>wifi</span></span>
<span class="line"><span>write</span></span>
<span class="line"><span>-- 316 programs registered --</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="sed" tabindex="-1">sed <a class="header-anchor" href="#sed" aria-label="Permalink to &quot;sed&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>sed</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>stream editor</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>-n</code></td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>sed</span></span>
<span class="line"><span>usage: sed s/old/new/[g] [file] | sed -n Np [file] | sed Nd [file]</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="serial-probe" tabindex="-1">serial-probe <a class="header-anchor" href="#serial-probe" aria-label="Permalink to &quot;serial-probe&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>serial-probe</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>serial encoding wizard (pick the line that reads correctly)</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>1</code>, <code>2</code></td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>serial-probe        (executed in the capturing session; it is an</span></span>
<span class="line"><span>            interactive picker that waits for keyboard input</span></span>
<span class="line"><span>            - the session was reset, so there is no transcript</span></span>
<span class="line"><span>            of a return)</span></span></code></pre></div><h3 id="test-bss" tabindex="-1">test_bss <a class="header-anchor" href="#test-bss" aria-label="Permalink to &quot;test_bss&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>test_bss</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>.bss zero-fill and writability test</td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>test_bss</span></span>
<span class="line"><span>test_bss: start</span></span>
<span class="line"><span>test_bss: bss is zero</span></span>
<span class="line"><span>test_bss: bss is writable</span></span>
<span class="line"><span>test_bss: neighbouring bss corrupted</span></span>
<span class="line"><span>test_bss: =FAIL=</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="test-min" tabindex="-1">test_min <a class="header-anchor" href="#test-min" aria-label="Permalink to &quot;test_min&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>test_min</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>minimal-image ELF loader test (no .data/.bss)</td></tr><tr><td>Return codes</td><td>0, 1</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>test_min</span></span>
<span class="line"><span>test_min: start</span></span>
<span class="line"><span>test_min: minimal image ran</span></span>
<span class="line"><span>test_min: =PASS=</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="tm-vm" tabindex="-1">tm-vm <a class="header-anchor" href="#tm-vm" aria-label="Permalink to &quot;tm-vm&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>tm-vm</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>Time machine: really executes a historical OS kernel image</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>--help</code>, <code>-h</code>, <code>help</code></td></tr><tr><td>Return codes</td><td>-3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>tm-vm</span></span>
<span class="line"><span>== Open Cube OS time machine ==</span></span>
<span class="line"><span>loading real image WP-01 (12422 bytes, extracted from the release ISO)</span></span>
<span class="line"><span>Executing the historic kernel&#39;s own code now. Esc or Ctrl+Q returns to the shell.</span></span>
<span class="line"><span></span></span>
<span class="line"><span>[oc] Open Cube OS WP-01 kmain entered</span></span>
<span class="line"><span>[oc] fb: type=1 800x600x32 pitch=3200 addr=0x000000510000</span></span>
<span class="line"><span>  Open Cube OS  [WP-01]    Open Cube OS â L0 kernel (WP-01)</span></span>
<span class="line"><span>    Apache 2.0 licensed. See LICENSE.</span></span>
<span class="line"><span></span></span>
<span class="line"><span>[00:00:00.000] multiboot2 handshake.............................. OK</span></span>
<span class="line"><span>[00:00:00.046] long mode entry................................... OK</span></span>
<span class="line"><span>[00:00:00.08c] framebuffer 800x600x32............................ OK</span></span>
<span class="line"><span>    fb: addr=0x000000510000 pitch=3200 mask=R8G8B8</span></span>
<span class="line"><span>[00:00:00.0d2] console grid...................................... OK</span></span>
<span class="line"><span>[00:00:00.118] default 8x16 font engine.......................... OK</span></span>
<span class="line"><span>[00:00:00.15e] extension API: fb access.......................... OK</span></span>
<span class="line"><span>[00:00:00.1a4] extension API: renderer swap...................... OK</span></span>
<span class="line"><span>[00:00:00.1ea] extension API: font engine........................ OK</span></span>
<span class="line"><span>[00:00:00.230] extension API: console hook....................... OK</span></span>
<span class="line"><span>@[oc] halt</span></span>
<span class="line"><span></span></span>
<span class="line"><span>tm-vm: stopped: the guest halted</span></span>
<span class="line"><span>instructions executed: 30848338</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="top" tabindex="-1">top <a class="header-anchor" href="#top" aria-label="Permalink to &quot;top&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>top</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>process overview (live)</td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>-n</code></td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>top</span></span>
<span class="line"><span>top - up 33647 ms</span></span>
<span class="line"><span>Mem: 11104256 used / 536739840 total / 525635584 free</span></span>
<span class="line"><span>TID  STATE  PRI  CPU(ticks)  NAME</span></span>
<span class="line"><span>0    RUN   31    441          idle</span></span>
<span class="line"><span>1    READY 31    84          usb-poll</span></span>
<span class="line"><span>2    READY 31    7692          sdhci-poll</span></span>
<span class="line"><span>3    BLOCK 15    818          ush</span></span>
<span class="line"><span>4    RUN   15    6          ush</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><p>(Note: full-screen page; the quit key was not honored in this session - output as captured, session reset)</p><h3 id="ush" tabindex="-1">ush <a class="header-anchor" href="#ush" aria-label="Permalink to &quot;ush&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>ush</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>the Open Cube OS ring-3 shell (default entry)</td></tr><tr><td>Usage</td><td><code>unalias name</code></td></tr><tr><td>Hidden parameters</td><td>hidden parameter, not a public interface; compatibility is not guaranteed: <code>--all</code>, <code>--wp</code>, <code>-a</code>, <code>-w</code>, <code>bg</code>, <code>cd</code>, <code>env</code>, <code>exit</code>, <code>export</code>, <code>fg</code>, <code>help</code>, <code>history</code>, <code>jobs</code>, <code>set</code></td></tr><tr><td>Return codes</td><td>-1, 0, 1, 2</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>ush</span></span>
<span class="line"><span></span></span>
<span class="line"><span>Open Cube OS User-space Shell (3.0.0-WP-11b-realtek-wired-nic-fix3)</span></span>
<span class="line"><span>Type &#39;help&#39; for built-in commands.</span></span>
<span class="line"><span></span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div><h3 id="write" tabindex="-1">write <a class="header-anchor" href="#write" aria-label="Permalink to &quot;write&quot;">​</a></h3><table tabindex="0"><thead><tr><th>Field</th><th>Value</th></tr></thead><tbody><tr><td>Name</td><td>write</td></tr><tr><td>Category</td><td>System tools</td></tr><tr><td>Function</td><td>write stdin to a file</td></tr><tr><td>Return codes</td><td>0</td></tr></tbody></table><p><strong>Executed example</strong>:</p><div class="language- vp-adaptive-theme"><button title="Copy Code" class="copy"></button><span class="lang"></span><pre class="shiki shiki-themes github-light github-dark vp-code" tabindex="0"><code><span class="line"><span>write</span></span>
<span class="line"><span>usage: write &lt;path&gt; &lt;text&gt;</span></span>
<span class="line"><span>ush&gt;</span></span></code></pre></div>`,170)])])}const b=a(p,[["render",l]]);export{u as __pageData,b as default};
