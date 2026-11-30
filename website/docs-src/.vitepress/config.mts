// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 cubestudio-dev <cubestudio@qq.com>
// Open Cube OS docs center - VitePress config (bilingual: EN root + zh).
// srcDir points at the repository's docs/ tree (single source of truth);
// docs/zh/ holds the Simplified Chinese translation of the same tree.
// The facade (index.html / architecture.html / ...) lives in website/.
import { defineConfig } from 'vitepress'

// CJK-aware tokenizer shared by index build and query side (VitePress
// serializes themeConfig functions to the client, so one definition
// serves both). Strategy: CJK runs -> bigrams (+ isolated single chars);
// everything else -> lowercased word runs. Queries combine with AND,
// which gives precise results for words like 看门狗 / 文件系统.
function ocTokenize(text: string): string[] {
  const tokens: string[] = []
  const runs = String(text).split(/([\u4e00-\u9fff\u3400-\u4dbf]+)/)
  for (const run of runs) {
    if (!run) continue
    if (/^[\u4e00-\u9fff\u3400-\u4dbf]+$/.test(run)) {
      if (run.length === 1) {
        tokens.push(run)
      } else {
        for (let j = 0; j + 1 < run.length; j++) tokens.push(run.slice(j, j + 2))
      }
    } else {
      const words = run.toLowerCase().split(/[^\p{L}\p{N}_]+/u)
      for (const w of words) if (w) tokens.push(w)
    }
  }
  return tokens
}

const SITE = 'https://ocos.cubestudio.cn'

export default defineConfig({
  // The site serves from the custom domain https://ocos.cubestudio.cn/ (the
  // gh-pages root carries the CNAME): the facade sits at / and the docs
  // center lives at /docs/ - base MUST match or every asset URL 404s in
  // production. (WP06d-site_fix: was '/OpenCubeOS/docs/', the project-pages
  // subpath - correct for cubestudio-dev.github.io, all 404 under the
  // custom domain.)
  base: '/docs/',
  title: 'Open Cube OS',
  description: 'Documentation center for Open Cube OS - the from-scratch x86_64 kernel that boots into ring 3, with the 8 merged mega-apps under ocos/l1apps/.',
  // docs-src/docs/ is a BUILD-TIME copy of the repository's docs/ tree
  // (synced by the build script: single source of truth stays docs/).
  srcDir: 'docs',
  srcExclude: ['docs/archive/**', 'docs/data/**'],
  outDir: '../out/docs',
  // cleanUrls would emit extensionless links; GitHub Pages does NOT
  // rewrite them (404). Keep the .html suffix - works everywhere.
  cleanUrls: false,
  cacheDir: './.vitepress/cache',
  // WP06d-site_fix: pin the PostCSS config to EMPTY. Vite's postcss
  // loader walks UP the directory tree, and a parent-directory
  // postcss.config.* (e.g. an unrelated Next.js workspace root on the
  // build host) breaks the VitePress CSS pipeline with
  // "Invalid PostCSS Plugin found at: plugins[0]". The docs center has
  // no PostCSS processing of its own - an empty config is exact.
  vite: {
    css: { postcss: {} }
  },

  locales: {
    root: {
      label: 'English',
      lang: 'en-US'
    },
    zh: {
      label: '简体中文',
      lang: 'zh-CN',
      link: '/zh/',
      title: 'Open Cube OS',
      description: 'Open Cube OS 文档中心 —— 从零写起的 x86_64 内核，引导进入 ring 3，用户面是 ocos/l1apps/ 下的 8 个融合大应用。',
      themeConfig: {
        nav: [
          { text: '官网', link: `${SITE}/?lang=zh` },
          { text: '架构', link: `${SITE}/architecture.html?lang=zh` },
          { text: '下载', link: `${SITE}/download.html?lang=zh` },
          { text: '关于', link: `${SITE}/about.html?lang=zh` },
          { text: 'GitHub', link: 'https://github.com/cubestudio-dev/OpenCubeOS' }
        ],
        outlineTitle: '本页目录',
        docFooter: { prev: '上一页', next: '下一页' },
        darkModeSwitchLabel: '外观',
        lightModeSwitchTitle: '切换到浅色模式',
        darkModeSwitchTitle: '切换到深色模式',
        sidebarMenuLabel: '菜单',
        returnToTopLabel: '回到顶部',
        footer: {
          message: '基于 Apache 2.0 协议发布。',
          copyright: '版权所有 2026 cubestudio-dev'
        }
      }
    }
  },

  head: [
    ['link', { rel: 'icon', href: 'data:image/svg+xml,%3Csvg xmlns=%22http://www.w3.org/2000/svg%22 viewBox=%220 0 32 32%22%3E%3Crect width=%2232%22 height=%2232%22 rx=%226%22 fill=%22%230b0f0c%22/%3E%3Ctext x=%2216%22 y=%2222%22 font-family=%22monospace%22 font-size=%2214%22 fill=%22%2346d977%22 text-anchor=%22middle%22%3Eoc%3E%3C/text%3E%3C/svg%3E' }]
  ],

  themeConfig: {
    // Facade links are absolute: the docs center lives at /OpenCubeOS/docs/
    // and pages exist at several depths, so '../' would resolve wrongly on
    // deep pages (pre-existing defect on gh-pages, fixed here).
    nav: [
      { text: 'Website', link: `${SITE}/` },
      { text: 'Architecture', link: `${SITE}/architecture.html` },
      { text: 'Download', link: `${SITE}/download.html` },
      { text: 'About', link: `${SITE}/about.html` },
      { text: 'GitHub', link: 'https://github.com/cubestudio-dev/OpenCubeOS' }
    ],

    outline: { level: [2, 3] },

    search: {
      provider: 'local',
      options: {
        translations: {
          button: { buttonText: 'Search docs', buttonAriaLabel: 'Search' },
          modal: {
            noResultsText: 'No results',
            resetButtonTitle: 'Clear query',
            footer: { selectText: 'Select', navigateText: 'Navigate', closeText: 'Close' }
          }
        },
        locales: {
          zh: {
            translations: {
              button: { buttonText: '搜索文档', buttonAriaLabel: '搜索' },
              modal: {
                noResultsText: '无结果',
                resetButtonTitle: '清空查询',
                footer: { selectText: '选择', navigateText: '切换', closeText: '关闭' }
              }
            }
          }
        },
        miniSearch: {
          options: {
            tokenize: ocTokenize
          },
          searchOptions: {
            fuzzy: 0.2,
            prefix: true,
            combineWith: 'AND',
            boost: { title: 4, text: 2, titles: 1 }
          }
        }
      }
    },

    sidebar: {
      '/': [
        { text: 'Overview', link: '/' },
        {
          text: 'History',
          collapsed: false,
          items: [
            { text: 'The complete version archive', link: '/history/' },
            { text: 'CURRENT — regression-bisect-and-system-stability-fix', link: '/history/current-release' },
            {
              text: 'Deep pages (WP-01 … WP-08a)',
              collapsed: false,
              items: [
                { text: "WP-01 — Boot, framebuffer, text", link: '/history/WP-01' },
                { text: "WP-02 — Interrupts, timer, keyboard", link: '/history/WP-02' },
                { text: "WP-03 — PMM, VMM, kernel heap", link: '/history/WP-03' },
                { text: "WP-04 — Scheduler, sync, ring 3", link: '/history/WP-04' },
                { text: "WP-05 — ATA, FAT32, VFS, ramfs", link: '/history/WP-05' },
                { text: "WP-06 — Network stack, PCI", link: '/history/WP-06' },
                { text: "WP-07 — Block cache, exFAT, ext4, NVMe", link: '/history/WP-07' },
                { text: 'WP-08a — Complete syscall set (first public release)', link: '/history/WP-08a' }
              ]
            },
            {
              text: "November 2026 (20)",
              collapsed: true,
              items: [
                { text: "3.0.0-WP-regression-bisect-and-system-s...", link: '/history/current-release' },
                { text: "v3.0.0-WP-severe-fix-and-closure", link: '/history/3-0-0-wp-severe-fix-and-closure' },
                { text: "v3.0.0-WP-boot-stack-vmware-and-nak-rebase", link: '/history/3-0-0-wp-boot-stack-vmware-and-nak-rebase' },
                { text: "v3.0.0-WP-runtime-hardening-and-experie...", link: '/history/3-0-0-wp-runtime-hardening-and-experience-rebase' },
                { text: "v3.0.0-WP-tui-input-encoding-hardening", link: '/history/3-0-0-wp-tui-input-encoding-hardening' },
                { text: "v3.0.0-WP08-driver-framework", link: '/history/3-0-0-wp08-driver-framework' },
                { text: "v3.0.0-WP-fix-residual-defects", link: '/history/3-0-0-wp-fix-residual-defects' },
                { text: "v3.0.0-WP-l1apps-merge", link: '/history/3-0-0-wp-l1apps-merge' },
                { text: "v3.0.0-WP-07-ocire-loop-perfect", link: '/history/3-0-0-wp-07-ocire-loop-perfect' },
                { text: "v3.0.0-WP-fix-p2-p3-cleanup", link: '/history/3-0-0-wp-fix-p2-p3-cleanup' },
                { text: "v3.0.0-NAK", link: '/history/3-0-0-nak' },
                { text: "v3.0.0-WP-fix-critical-security", link: '/history/3-0-0-wp-fix-critical-security' },
                { text: "wp-02-ocbl", link: '/history/wp-02-ocbl' },
                { text: "nak-01-tree", link: '/history/nak-01-tree' },
                { text: "v3.0.0-WP06g3", link: '/history/3-0-0-wp06g3' },
                { text: "v3.0.0-WP06g2", link: '/history/3-0-0-wp06g2' },
                { text: "v3.0.0-WP06g1", link: '/history/3-0-0-wp06g1' },
                { text: "v3.0.0-WP06f", link: '/history/3-0-0-wp06f' },
                { text: "v3.0.0-WP-07a", link: '/history/3-0-0-wp-07a' },
                { text: "v3.0.0-WP-06c", link: '/history/3-0-0-wp-06c' }
              ]
            },
            {
              text: "October 2026 (59)",
              collapsed: true,
              items: [
                { text: "v3.0.0-WP-04", link: '/history/3-0-0-wp-04' },
                { text: "v3.0.0-WP-01", link: '/history/3-0-0-wp-01' },
                { text: "v2.2.0", link: '/history/2-2-0' },
                { text: "v2.1.0", link: '/history/2-1-0' },
                { text: "v2.0.0", link: '/history/2-0-0' },
                { text: "v1.0.0", link: '/history/1-0-0' },
                { text: "WP-14-docs_release", link: '/history/wp-14-docs-release' },
                { text: "WP-13-build_system", link: '/history/wp-13-build-system' },
                { text: "WP-12-watchdog_logging", link: '/history/wp-12-watchdog-logging' },
                { text: "WP-11-crash_recovery", link: '/history/wp-11-crash-recovery' },
                { text: "WP-10-tui-native", link: '/history/wp-10-tui-native' },
                { text: "WP-10-tui-qa", link: '/history/wp-10-tui-qa' },
                { text: "WP-10-tui-unified", link: '/history/wp-10-tui-unified' },
                { text: "WP-10-chinese_support-fix4", link: '/history/wp-10-chinese-support-fix4' },
                { text: "WP-10-chinese_support-fix3", link: '/history/wp-10-chinese-support-fix3' },
                { text: "WP-10-chinese_support-fix2", link: '/history/wp-10-chinese-support-fix2' },
                { text: "WP-10-chinese_support-fix1", link: '/history/wp-10-chinese-support-fix1' },
                { text: "WP-10-chinese_support", link: '/history/wp-10-chinese-support' },
                { text: "WP-10-tui", link: '/history/wp-10-tui' },
                { text: "WP-10-camera_misc", link: '/history/wp-10-camera-misc' },
                { text: "WP-10-wireless_bluetooth", link: '/history/wp-10-wireless-bluetooth' },
                { text: "WP-10-timer_rtc", link: '/history/wp-10-timer-rtc' },
                { text: "WP-10-input_chipset", link: '/history/wp-10-input-chipset' },
                { text: "WP-10-AUDIT_P2-fix4", link: '/history/wp-10-audit-p2-fix4' },
                { text: "WP-10-AUDIT_P2-fix3", link: '/history/wp-10-audit-p2-fix3' },
                { text: "WP-10-AUDIT_P2-fix2b", link: '/history/wp-10-audit-p2-fix2b' },
                { text: "WP-10-AUDIT_P2-fix2", link: '/history/wp-10-audit-p2-fix2' },
                { text: "wp-audit-01-p1fix4", link: '/history/wp-audit-01-p1fix4' },
                { text: "WP-10-AUDIT_P2-fix1", link: '/history/wp-10-audit-p2-fix1' },
                { text: "wp-audit-01-p1fix3", link: '/history/wp-audit-01-p1fix3' },
                { text: "wp-audit-01-p1fix2", link: '/history/wp-audit-01-p1fix2' },
                { text: "wp-audit-01-p1fix1", link: '/history/wp-audit-01-p1fix1' },
                { text: "wp-audit-01-p0fix1", link: '/history/wp-audit-01-p0fix1' },
                { text: "wp10d-fix2", link: '/history/wp10d-fix2' },
                { text: "wp10d-fix1", link: '/history/wp10d-fix1' },
                { text: "wp10d", link: '/history/wp10d' },
                { text: "wp10-wp08-shell-and-tools-completion-fi...", link: '/history/wp10-wp08-shell-and-tools-completion-fix1-r2' },
                { text: "wp10-wp08-shell-and-tools-completion-fix1", link: '/history/wp10-wp08-shell-and-tools-completion-fix1' },
                { text: "wp10-project-restructure-fix1", link: '/history/wp10-project-restructure-fix1' },
                { text: "WP-10d", link: '/history/wp-10d' },
                { text: "WP-10c-usability-audit", link: '/history/wp-10c-usability-audit' },
                { text: "WP-10c-update-compat-fix", link: '/history/wp-10c-update-compat-fix' },
                { text: "WP-10c-selfhost", link: '/history/wp-10c-selfhost' },
                { text: "WP-10u", link: '/history/wp-10u' },
                { text: "WP-10c", link: '/history/wp-10c' },
                { text: "WP-10b", link: '/history/wp-10b' },
                { text: "WP-10a-checkupdate-fix", link: '/history/wp-10a-checkupdate-fix' },
                { text: "WP-10a", link: '/history/wp-10a' },
                { text: "WP-09-mainstream-final", link: '/history/wp-09-mainstream-final' },
                { text: "WP-09-docs-comments", link: '/history/wp-09-docs-comments' },
                { text: "WP-09-checkupdate-fix", link: '/history/wp-09-checkupdate-fix' },
                { text: "WP-09-mainstream-tls", link: '/history/wp-09-mainstream-tls' },
                { text: "WP-09-mainstream-tcpopt", link: '/history/wp-09-mainstream-tcpopt' },
                { text: "WP-09-mainstream-tcp", link: '/history/wp-09-mainstream-tcp' },
                { text: "WP-09-mainstream-ssh", link: '/history/wp-09-mainstream-ssh' },
                { text: "WP-09-mainstream-nf", link: '/history/wp-09-mainstream-nf' },
                { text: "WP-09-mainstream-dns", link: '/history/wp-09-mainstream-dns' },
                { text: "WP-09-fix5", link: '/history/wp-09-fix5' },
                { text: "WP-09-fix4", link: '/history/wp-09-fix4' }
              ]
            },
            {
              text: "September 2026 (27)",
              collapsed: true,
              items: [
                { text: "WP-09-fix3", link: '/history/wp-09-fix3' },
                { text: "WP-09-fix2", link: '/history/wp-09-fix2' },
                { text: "WP-09-fix1", link: '/history/wp-09-fix1' },
                { text: "WP-09-batch-14", link: '/history/wp-09-batch-14' },
                { text: "WP-09", link: '/history/wp-09' },
                { text: "WP-09-progress", link: '/history/wp-09-progress' },
                { text: "WP-08-p7", link: '/history/wp-08-p7' },
                { text: "WP-08-p6", link: '/history/wp-08-p6' },
                { text: "WP-08-p5", link: '/history/wp-08-p5' },
                { text: "WP-08-p4", link: '/history/wp-08-p4' },
                { text: "WP-08-p3", link: '/history/wp-08-p3' },
                { text: "WP-08-p2-2", link: '/history/wp-08-p2-2' },
                { text: "WP-08-p2-1", link: '/history/wp-08-p2-1' },
                { text: "WP-08-final", link: '/history/wp-08-final' },
                { text: "WP-08-p2", link: '/history/wp-08-p2' },
                { text: "WP-08-p1-2", link: '/history/wp-08-p1-2' },
                { text: "WP-08-p1-1", link: '/history/wp-08-p1-1' },
                { text: "WP-08-p0", link: '/history/wp-08-p0' },
                { text: "WP-08b", link: '/history/wp-08b' },
                { text: "WP-08a — Complete syscall set (first pu...", link: '/history/WP-08a' },
                { text: "WP-07 — Block cache, exFAT, ext4, NVMe", link: '/history/WP-07' },
                { text: "WP-06 — Network stack, PCI", link: '/history/WP-06' },
                { text: "WP-05 — ATA, FAT32, VFS, ramfs", link: '/history/WP-05' },
                { text: "WP-04 — Scheduler, sync, ring 3", link: '/history/WP-04' },
                { text: "WP-03 — PMM, VMM, kernel heap", link: '/history/WP-03' },
                { text: "WP-02 — Interrupts, timer, keyboard", link: '/history/WP-02' },
                { text: "WP-01 — Boot, framebuffer, text", link: '/history/WP-01' }
              ]
            },
          ]
        },
        {
          text: 'User manual',
          collapsed: false,
          items: [
            { text: 'Getting started', link: '/manual/getting-started' },
            { text: 'The 8 merged mega-apps', link: '/manual/mega-apps' },
            { text: 'Boot modes & A/B', link: '/manual/boot-modes' },
            { text: 'Shell basics', link: '/manual/shell-basics' },
            { text: 'Filesystems & storage', link: '/manual/filesystems' },
            { text: 'Networking', link: '/manual/network' },
            { text: 'A/B slots & OTA', link: '/manual/update-ota' },
            { text: 'TUI guide', link: '/manual/tui-guide' },
            { text: 'Chinese console', link: '/manual/chinese-console' },
            { text: 'Recovery workflow', link: '/manual/recovery' },
            { text: 'Function dictionary (296 cmds)', link: '/manual/function-dictionary' },
            { text: 'Hidden commands & test stubs (93)', link: '/manual/hidden-commands' },
            { text: 'The ush shell reference', link: '/manual/ush-reference' },
            { text: 'All 292 commands', link: '/manual/commands/' },
            { text: 'Application dictionary (292, with executed examples)', link: '/manual/dictionary/' }
          ]
        },
        {
          text: 'Developer handbook',
          collapsed: false,
          items: [
            { text: 'Environment', link: '/dev/environment' },
            { text: 'Building & packaging', link: '/dev/build' },
            { text: 'L1SVC interface dictionary (208 ops)', link: '/dev/interface-dictionary' },
            { text: 'Syscall reference (54)', link: '/dev/syscall-reference' },
            { text: 'Kernel data structures', link: '/dev/data-structures' },
            { text: 'Internal call chains', link: '/dev/call-chains' },
            { text: 'Debug & crash handbook', link: '/dev/debug-handbook' },
            { text: 'Hidden debug interfaces', link: '/dev/debug-interfaces' },
            { text: 'Writing a background service', link: '/dev/writing-services' },
            { text: 'QEMU testing', link: '/dev/qemu-testing' },
            { text: 'Debugging', link: '/dev/debugging' },
            { text: 'Host unit tests', link: '/dev/host-tests' },
            { text: 'E2E suites', link: '/dev/e2e-suites' },
            { text: 'The PR bar', link: '/dev/pr-workflow' },
            { text: 'Portability', link: '/dev/portability' },
            { text: 'Coding style', link: '/dev/coding-style' },
            { text: 'The recovery kernel (OCIRE)', link: '/dev/ocire' },
            { text: 'QEMU coupling inventory (audit)', link: '/reference/qemu-coupling-inventory' }
          ]
        },
        {
          text: 'Architecture',
          collapsed: true,
          items: [
            { text: 'System map (4 components)', link: '/arch/system-map' },
            { text: 'Repository tree map', link: '/arch/tree-map' },
            { text: 'Hidden mechanisms', link: '/arch/hidden-mechanisms' },
            { text: 'Private headers (interface/)', link: '/arch/private-headers' },
            { text: 'Boot flow', link: '/arch/boot-flow' },
            { text: 'Memory', link: '/arch/memory' },
            { text: 'Scheduler', link: '/arch/scheduler' },
            { text: 'Interrupts & exceptions', link: '/arch/interrupts' },
            { text: 'Ring 3 & syscalls', link: '/arch/syscall-ring3' },
            { text: 'VFS & filesystems', link: '/arch/vfs' },
            { text: 'Network stack', link: '/arch/network-stack' },
            { text: 'Driver model', link: '/arch/driver-model' },
            { text: 'TUI engine', link: '/arch/tui-engine' },
            { text: 'Chinese layer', link: '/arch/chinese-layer' },
            { text: 'Crash recovery', link: '/arch/crash-recovery' },
            { text: 'OTA & A/B', link: '/arch/ota-ab' }
          ]
        },
        {
          text: 'Boot & install components',
          collapsed: true,
          items: [
            { text: 'OCSE - the setup environment', link: '/components/ocse/' },
            { text: 'OCSE: architecture', link: '/components/ocse/ocse-architecture' },
            { text: 'OCSE: wizard & OCSECL dictionary', link: '/components/ocse/ocse-wizard' },
            { text: 'OCSE: failures & recovery', link: '/components/ocse/ocse-recovery' },
            { text: 'OCBL - the boot loader', link: '/components/ocbl/' },
            { text: 'OCBL: architecture', link: '/components/ocbl/ocbl-architecture' },
            { text: 'OCBL: dual firmware & A/B slots', link: '/components/ocbl/ocbl-ab' },
            { text: 'OCBL: troubleshooting & status codes', link: '/components/ocbl/ocbl-troubleshooting' }
          ]
        },
        {
          text: 'Ring-3 app guide',
          collapsed: true,
          items: [
            { text: 'Overview', link: '/l1/overview' },
            { text: 'The surface map (20 cats / 208 ops)', link: '/l1/surface-map' },
            { text: 'App anatomy', link: '/l1/app-anatomy' },
            { text: 'The wizard library', link: '/l1/wizard-library' },
            { text: 'Writing apps', link: '/l1/writing-apps' },
            { text: 'Block drivers', link: '/l1/driver-block' },
            { text: 'NIC drivers', link: '/l1/driver-nic' },
            { text: 'Sound drivers', link: '/l1/driver-snd' },
            { text: 'OTA & A/B', link: '/l1/ota' },
            { text: 'Watchdog & health', link: '/l1/watchdog-health' },
            { text: 'TUI extensions', link: '/l1/tui-ext' },
            { text: 'The solib loader', link: '/l1/solib-loader' }
          ]
        },
        {
          text: 'Driver manuals',
          collapsed: true,
          items: [
            { text: 'Storage', link: '/drivers/storage' },
            { text: 'Network cards', link: '/drivers/network' },
            { text: 'USB', link: '/drivers/usb' },
            { text: 'Sound', link: '/drivers/sound' },
            { text: 'Input', link: '/drivers/input' },
            { text: 'Display', link: '/drivers/display' },
            { text: 'PCI / PCIe', link: '/drivers/pci-pcie' },
            { text: 'ACPI', link: '/drivers/acpi' },
            { text: 'I2C / SMBus', link: '/drivers/i2c-smbus' },
            { text: 'Time sources', link: '/drivers/time' },
            { text: 'Wireless', link: '/drivers/wireless' },
            { text: 'Bluetooth', link: '/drivers/bluetooth' },
            { text: 'SD & cameras', link: '/drivers/sd-camera' },
            { text: 'Misc & SCSI', link: '/drivers/misc-scsi' }
          ]
        },
        {
          text: 'Internals',
          collapsed: true,
          items: [
            { text: 'Watchdog', link: '/internals/watchdog' },
            { text: 'Kernel log', link: '/internals/klog' },
            { text: 'Health monitor', link: '/internals/health' },
            { text: 'Crash dumps', link: '/internals/crash-dump' },
            { text: 'Entropy & crypto', link: '/internals/drbg-crypto' },
            { text: 'OTA/A-B mechanics', link: '/internals/ota-ab' },
            { text: 'OCIRE guard channel', link: '/internals/ocembed-guard' }
          ]
        },
        {
          text: 'Troubleshooting',
          collapsed: true,
          items: [
            { text: 'Error codes (61 errno + panics)', link: '/troubleshooting/error-codes' },
            { text: 'Error catalog (all subsystems)', link: '/troubleshooting/error-catalog' },
            { text: 'Silent failures', link: '/troubleshooting/silent-failures' },
            { text: 'Common errors', link: '/troubleshooting/common-errors' },
            { text: 'QEMU debugging', link: '/troubleshooting/qemu-debugging' },
            { text: 'Boot failures', link: '/troubleshooting/boot-failures' },
            { text: 'Network issues', link: '/troubleshooting/network-issues' },
            { text: 'Storage issues', link: '/troubleshooting/storage-issues' }
          ]
        },
        {
          text: 'Release engineering',
          collapsed: true,
          items: [
            { text: 'Release notes', link: '/release/' },
            { text: 'Build system reference', link: '/release/build-reference' },
            { text: 'Guard scripts', link: '/release/guard-scripts' },
            { text: 'CI gates & release chain', link: '/release/ci-gates' },
            { text: 'Tool inventory (117)', link: '/release/tool-inventory' },
            { text: 'The release SOP', link: '/release/process' },
            { text: 'Versioning', link: '/release/versioning' },
            { text: 'Release note template', link: '/release/release-notes-template' },
            { text: 'Website update', link: '/release/website-update' },
            { text: 'Wiki sync', link: '/release/wiki-sync' }
          ]
        }
      ],

      '/zh/': [
        { text: '总览', link: '/zh/' },
        {
          text: '用户手册',
          collapsed: false,
          items: [
            { text: '快速上手', link: '/zh/manual/getting-started' },
            { text: '8 个融合大应用', link: '/zh/manual/mega-apps' },
            { text: '启动模式与 A/B', link: '/zh/manual/boot-modes' },
            { text: 'Shell 基础', link: '/zh/manual/shell-basics' },
            { text: '文件系统与存储', link: '/zh/manual/filesystems' },
            { text: '网络', link: '/zh/manual/network' },
            { text: 'A/B 槽位与 OTA 升级', link: '/zh/manual/update-ota' },
            { text: 'TUI 指南', link: '/zh/manual/tui-guide' },
            { text: '中文控制台', link: '/zh/manual/chinese-console' },
            { text: '恢复工作流', link: '/zh/manual/recovery' },
            { text: '全量功能字典（296 条命令）', link: '/zh/manual/function-dictionary' },
            { text: '隐藏命令与测试桩（93 个）', link: '/zh/manual/hidden-commands' },
            { text: 'ush shell 完全参考', link: '/zh/manual/ush-reference' },
            { text: '全部 292 条命令', link: '/zh/manual/commands/' },
            { text: '应用字典（292 条，含真实执行示例）', link: '/zh/manual/dictionary/' }
          ]
        },
        {
          text: '开发者手册',
          collapsed: false,
          items: [
            { text: '开发环境', link: '/zh/dev/environment' },
            { text: '构建与打包', link: '/zh/dev/build' },
            { text: 'L1SVC 接口字典（208 操作）', link: '/zh/dev/interface-dictionary' },
            { text: '系统调用参考（54 个）', link: '/zh/dev/syscall-reference' },
            { text: '内核数据结构', link: '/zh/dev/data-structures' },
            { text: '内部调用链', link: '/zh/dev/call-chains' },
            { text: '调试与崩溃手册', link: '/zh/dev/debug-handbook' },
            { text: '隐藏调试接口', link: '/zh/dev/debug-interfaces' },
            { text: '编写后台服务', link: '/zh/dev/writing-services' },
            { text: 'QEMU 测试', link: '/zh/dev/qemu-testing' },
            { text: '调试', link: '/zh/dev/debugging' },
            { text: '宿主侧单元测试', link: '/zh/dev/host-tests' },
            { text: '端到端测试套件', link: '/zh/dev/e2e-suites' },
            { text: '合入门槛（PR 规范）', link: '/zh/dev/pr-workflow' },
            { text: '可移植性', link: '/zh/dev/portability' },
            { text: '代码风格', link: '/zh/dev/coding-style' },
            { text: '恢复内核（OCIRE）', link: '/zh/dev/ocire' },
            { text: 'QEMU 耦合审计清单', link: '/reference/qemu-coupling-inventory' }
          ]
        },
        {
          text: '架构深度解析',
          collapsed: true,
          items: [
            { text: '系统全景（四组件）', link: '/zh/arch/system-map' },
            { text: '仓库目录全景图', link: '/zh/arch/tree-map' },
            { text: '隐藏机制全集', link: '/zh/arch/hidden-mechanisms' },
            { text: '私有头文件（interface/）', link: '/zh/arch/private-headers' },
            { text: '启动流程', link: '/zh/arch/boot-flow' },
            { text: '内存管理', link: '/zh/arch/memory' },
            { text: '进程调度', link: '/zh/arch/scheduler' },
            { text: '中断与异常', link: '/zh/arch/interrupts' },
            { text: 'Ring 3 与系统调用', link: '/zh/arch/syscall-ring3' },
            { text: 'VFS 与文件系统', link: '/zh/arch/vfs' },
            { text: '网络协议栈', link: '/zh/arch/network-stack' },
            { text: '驱动模型', link: '/zh/arch/driver-model' },
            { text: 'TUI 引擎', link: '/zh/arch/tui-engine' },
            { text: '中文支持层', link: '/zh/arch/chinese-layer' },
            { text: '崩溃恢复', link: '/zh/arch/crash-recovery' },
            { text: 'OTA 与 A/B', link: '/zh/arch/ota-ab' }
          ]
        },
        {
          text: '引导与安装组件',
          collapsed: true,
          items: [
            { text: 'OCSE——安装环境', link: '/zh/components/ocse/' },
            { text: 'OCSE：架构与职责', link: '/zh/components/ocse/ocse-architecture' },
            { text: 'OCSE：向导与 OCSECL 字典', link: '/zh/components/ocse/ocse-wizard' },
            { text: 'OCSE：失败与恢复', link: '/zh/components/ocse/ocse-recovery' },
            { text: 'OCBL——引导加载器', link: '/zh/components/ocbl/' },
            { text: 'OCBL：架构与职责', link: '/zh/components/ocbl/ocbl-architecture' },
            { text: 'OCBL：双固件与 A/B 槽', link: '/zh/components/ocbl/ocbl-ab' },
            { text: 'OCBL：故障排查与状态码', link: '/zh/components/ocbl/ocbl-troubleshooting' }
          ]
        },
        {
          text: 'Ring-3 应用指南',
          collapsed: true,
          items: [
            { text: '总览', link: '/zh/l1/overview' },
            { text: '接口面全图（20 类 / 208 操作）', link: '/zh/l1/surface-map' },
            { text: '应用解剖', link: '/zh/l1/app-anatomy' },
            { text: '向导库', link: '/zh/l1/wizard-library' },
            { text: '编写应用', link: '/zh/l1/writing-apps' },
            { text: '块设备驱动', link: '/zh/l1/driver-block' },
            { text: '网卡驱动', link: '/zh/l1/driver-nic' },
            { text: '声卡驱动', link: '/zh/l1/driver-snd' },
            { text: 'OTA 与 A/B', link: '/zh/l1/ota' },
            { text: '看门狗与健康监控', link: '/zh/l1/watchdog-health' },
            { text: 'TUI 扩展', link: '/zh/l1/tui-ext' },
            { text: '共享对象加载器', link: '/zh/l1/solib-loader' }
          ]
        },
        {
          text: '驱动点亮手册',
          collapsed: true,
          items: [
            { text: '存储', link: '/zh/drivers/storage' },
            { text: '网卡', link: '/zh/drivers/network' },
            { text: 'USB', link: '/zh/drivers/usb' },
            { text: '声卡', link: '/zh/drivers/sound' },
            { text: '输入设备', link: '/zh/drivers/input' },
            { text: '显示', link: '/zh/drivers/display' },
            { text: 'PCI / PCIe', link: '/zh/drivers/pci-pcie' },
            { text: 'ACPI', link: '/zh/drivers/acpi' },
            { text: 'I2C / SMBus', link: '/zh/drivers/i2c-smbus' },
            { text: '时钟源', link: '/zh/drivers/time' },
            { text: '无线（Wi-Fi）', link: '/zh/drivers/wireless' },
            { text: '蓝牙', link: '/zh/drivers/bluetooth' },
            { text: 'SD 卡与摄像头', link: '/zh/drivers/sd-camera' },
            { text: '杂项与 SCSI', link: '/zh/drivers/misc-scsi' }
          ]
        },
        {
          text: '内部机制',
          collapsed: true,
          items: [
            { text: '看门狗', link: '/zh/internals/watchdog' },
            { text: '内核日志', link: '/zh/internals/klog' },
            { text: '健康监控', link: '/zh/internals/health' },
            { text: '崩溃转储', link: '/zh/internals/crash-dump' },
            { text: '熵与加密核心', link: '/zh/internals/drbg-crypto' },
            { text: 'OTA/A-B 运作原理', link: '/zh/internals/ota-ab' },
            { text: 'OCIRE 守卫通道', link: '/zh/internals/ocembed-guard' }
          ]
        },
        {
          text: '故障排查',
          collapsed: true,
          items: [
            { text: '错误码全表（61 errno + panic）', link: '/zh/troubleshooting/error-codes' },
            { text: '全场景报错库（按子系统）', link: '/zh/troubleshooting/error-catalog' },
            { text: '静默失败专题', link: '/zh/troubleshooting/silent-failures' },
            { text: '常见错误与修复', link: '/zh/troubleshooting/common-errors' },
            { text: 'QEMU 调试', link: '/zh/troubleshooting/qemu-debugging' },
            { text: '启动故障', link: '/zh/troubleshooting/boot-failures' },
            { text: '网络问题', link: '/zh/troubleshooting/network-issues' },
            { text: '存储问题', link: '/zh/troubleshooting/storage-issues' }
          ]
        },
        {
          text: '发布工程',
          collapsed: true,
          items: [
            { text: '发布说明', link: '/zh/release/' },
            { text: '构建系统全量参考', link: '/zh/release/build-reference' },
            { text: '架构守护脚本', link: '/zh/release/guard-scripts' },
            { text: 'CI 门禁与发布链', link: '/zh/release/ci-gates' },
            { text: '工具清单（117 个）', link: '/zh/release/tool-inventory' },
            { text: '发布流程（SOP）', link: '/zh/release/process' },
            { text: '版本号规则', link: '/zh/release/versioning' },
            { text: '发布说明模板', link: '/zh/release/release-notes-template' },
            { text: '官网更新机制', link: '/zh/release/website-update' },
            { text: 'Wiki 同步机制', link: '/zh/release/wiki-sync' }
          ]
        }
      ]
    },

    footer: {
      message: 'Released under the Apache 2.0 License.',
      copyright: 'Copyright 2026 cubestudio-dev'
    },

    docFooter: { prev: 'Previous', next: 'Next' },

    externalLinkIcon: true
  }
})
