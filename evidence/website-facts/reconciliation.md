# Website and docs fact reconciliation (tools/audit/verify_website_facts.sh)

Fact source: `build/fact-source.json` (built by `tools/audit/build_fact_source.sh`); commands 327, programs 316, ush built-ins 12, hidden 0, L1SVC ops 239, syscalls 54, services 20, drivers 42.

| Check | Result | Detail |
|---|---|---|
| A stats block == fact source (16 keys) | PASS |  |
| A l1svc list == docs/data/interfaces.json (20 services, sum 239) | PASS |  |
| B one version everywhere (Makefile, update.json, site-data) and README states it | PASS |  |
| B update.json build == site-data build == derived build (688) | PASS |  |
| C facade phrases | PASS |  |
| D no unresolved {stats.*}/{svc.*} placeholder | PASS |  |
| D out/assets/site-data.js == the source | PASS |  |
| D index.html stat strip carries the fact numbers | PASS |  |
| D facade phrases in the build | PASS |  |
| E Markdown phrases on 175 surfaces | PASS |  |
| F tools/gen_manifest.py --check | PASS |  |
| F tools/gen_history_index.py --check | PASS |  |
| F tools/gen_history_data.py --check | PASS |  |
| F every Docs sidebar history link has a page (258 links) | PASS |  |
| F every history URL is a Release in docs/data/releases.json (128 rows) | PASS |  |
| F first history row == update.json version | PASS |  |
| H four assets reachable | PASS |  |
| S docs/data/stats.json == the tree's enumeration (195,834 lines, 896 files) | PASS |  |

| Surface | Claim | Found | Expected | Result | Note |
|---|---|---|---|---|---|
| site-data.js stats | appDirs | 283 | 283 | PASS |  |
| site-data.js stats | builtins | 12 | 12 | PASS |  |
| site-data.js stats | commands | 327 | 327 | PASS |  |
| site-data.js stats | driverFamilies | 7 | 7 | PASS |  |
| site-data.js stats | driverFramework | 7 | 7 | PASS |  |
| site-data.js stats | drivers | 42 | 42 | PASS |  |
| site-data.js stats | files | 896 | 896 | PASS |  |
| site-data.js stats | flatAsm | 26 | 26 | PASS |  |
| site-data.js stats | flatC | 7 | 7 | PASS |  |
| site-data.js stats | hidden | 0 | 0 | PASS |  |
| site-data.js stats | interfaces | 239 | 239 | PASS |  |
| site-data.js stats | lines | 195,834 | 195,834 | PASS |  |
| site-data.js stats | notBuilt | 9 | 9 | PASS |  |
| site-data.js stats | programs | 316 | 316 | PASS |  |
| site-data.js stats | services | 20 | 20 | PASS |  |
| site-data.js stats | syscalls | 54 | 54 | PASS |  |
| site-data.js l1svc | per-service op counts | [('block', 32), ('camera', 10), ('crypto', 2), ('diag', 51), ('display', 19), ('fs', 6), ('health', 3), ('input', 2), ('klog', 3), ('l1', 3), ('net', 15), ('nic', 26), ('ocembed', 2), ('ota', 16), ('power', 9), ('snd', 17), ('time', 4), ('tui', 9), ('usb', 9), ('watchdog', 1)] | interfaces.json | PASS |  |
| version | Makefile OC_RELEASE_VERSION | 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS |  |
| version | website/update.json version | 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS |  |
| version | site-data.js version | 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS |  |
| version | README.md mentions the version | yes | yes | PASS |  |
| build | update.json build | 688 | 688 | PASS |  |
| build | site-data.js build | 688 | 688 | PASS |  |
| build | git rev-list --count v3.0.0-WP-11b-realtek-wired-nic-fix4 + offset | 667 + 21 = 688 | the derivation | PASS | > 660 required for WP-11b-fix3: yes |
| website/out/about.html | commands stated | 327 | 327 | PASS |  |
| website/out/about.html | lines stated | 195834 | 195,834 | PASS |  |
| website/out/about.html | ops stated | 239 | 239 | PASS |  |
| website/out/about.html | syscalls stated | 54 | 54 | PASS |  |
| website/out/architecture.html | appdirs stated | 283 | 283 | PASS |  |
| website/out/architecture.html | builtins stated | 12 | 12 | PASS |  |
| website/out/architecture.html | commands stated | 327 | 327 | PASS |  |
| website/out/architecture.html | drivers stated | 42 | 42 | PASS |  |
| website/out/architecture.html | lines stated | 195834 | 195,834 | PASS |  |
| website/out/architecture.html | ops stated | 239 | 239 | PASS |  |
| website/out/architecture.html | programs stated | 316 | 316 | PASS |  |
| website/out/architecture.html | services stated | 20 | 20 | PASS |  |
| website/out/architecture.html | syscalls stated | 54 | 54 | PASS |  |
| website/out/index.html | builtins stated | 12 | 12 | PASS |  |
| website/out/index.html | commands stated | 327 | 327 | PASS |  |
| website/out/index.html | drivers stated | 42 | 42 | PASS |  |
| website/out/index.html | hidden stated | 0 | 0 | PASS |  |
| website/out/index.html | ops stated | 239 | 239 | PASS |  |
| website/out/index.html | programs stated | 316 | 316 | PASS |  |
| website/out/index.html | syscalls stated | 54 | 54 | PASS |  |
| docs/index.md | builtins stated | 12 | 12 | PASS |  |
| docs/index.md | commands stated | 327 | 327 | PASS |  |
| docs/index.md | drivers stated | 42 | 42 | PASS |  |
| docs/index.md | lines stated | 195834 | 195,834 | PASS |  |
| docs/index.md | ops stated | 239 | 239 | PASS |  |
| docs/index.md | syscalls stated | 54 | 54 | PASS |  |
| docs/zh/index.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/index.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/index.md | drivers stated | 42 | 42 | PASS |  |
| docs/zh/index.md | ops stated | 239 | 239 | PASS |  |
| docs/manual/function-dictionary.md | builtins stated | 12 | 12 | PASS |  |
| docs/manual/function-dictionary.md | commands stated | 327 | 327 | PASS |  |
| docs/manual/function-dictionary.md | programs stated | 316 | 316 | PASS |  |
| docs/manual/function-dictionary.md | commands (allowed) | 292 | 327 | PASS | the regression-gate floor of tools/run_fix4_regression.py (a lower bound, not the surface) |
| docs/manual/function-dictionary.md | programs (allowed) | 119 | 316 | PASS | the test-stub subset (86 *test*-named folder apps + 33 flat programs), not the registry total |
| docs/manual/getting-started.md | programs stated | 316 | 316 | PASS |  |
| docs/manual/hidden-commands.md | commands stated | 327 | 327 | PASS |  |
| docs/manual/hidden-commands.md | flat stated | 33 | 33 | PASS |  |
| docs/manual/hidden-commands.md | programs stated | 316 | 316 | PASS |  |
| docs/manual/index.md | programs stated | 316 | 316 | PASS |  |
| docs/manual/ush-reference.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/function-dictionary.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/manual/function-dictionary.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/function-dictionary.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/manual/function-dictionary.md | commands (allowed) | 292 | 327 | PASS | the regression-gate floor of tools/run_fix4_regression.py (a lower bound, not the surface) |
| docs/zh/manual/function-dictionary.md | commands (allowed) | 292 | 327 | PASS | the regression-gate floor of tools/run_fix4_regression.py (a lower bound, not the surface) |
| docs/zh/manual/function-dictionary.md | programs (allowed) | 119 | 316 | PASS | the test-stub subset (86 *test*-named folder apps + 33 flat programs), not the registry total |
| docs/zh/manual/getting-started.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/manual/hidden-commands.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/hidden-commands.md | flat stated | 33 | 33 | PASS |  |
| docs/zh/manual/hidden-commands.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/manual/index.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/ush-reference.md | commands stated | 327 | 327 | PASS |  |
| docs/dev/call-chains.md | ops stated | 239 | 239 | PASS |  |
| docs/dev/debug-interfaces.md | programs stated | 316 | 316 | PASS |  |
| docs/dev/debug-interfaces.md | commands (allowed) | 292 | 327 | PASS | the regression-gate floor of tools/run_fix4_regression.py |
| docs/dev/index.md | ops stated | 239 | 239 | PASS |  |
| docs/dev/index.md | programs stated | 316 | 316 | PASS |  |
| docs/dev/index.md | services stated | 20 | 20 | PASS |  |
| docs/dev/index.md | syscalls stated | 54 | 54 | PASS |  |
| docs/dev/interface-dictionary.md | ops stated | 239 | 239 | PASS |  |
| docs/dev/interface-dictionary.md | programs stated | 316 | 316 | PASS |  |
| docs/dev/interface-dictionary.md | services stated | 20 | 20 | PASS |  |
| docs/dev/syscall-reference.md | ops stated | 239 | 239 | PASS |  |
| docs/dev/syscall-reference.md | services stated | 20 | 20 | PASS |  |
| docs/zh/dev/debug-interfaces.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/dev/debug-interfaces.md | commands (allowed) | 292 | 327 | PASS | the regression-gate floor of tools/run_fix4_regression.py |
| docs/zh/dev/interface-dictionary.md | programs stated | 316 | 316 | PASS |  |
| docs/arch/hidden-mechanisms.md | appdirs stated | 283 | 283 | PASS |  |
| docs/arch/hidden-mechanisms.md | ops stated | 239 | 239 | PASS |  |
| docs/arch/private-headers.md | ops stated | 239 | 239 | PASS |  |
| docs/arch/private-headers.md | services stated | 20 | 20 | PASS |  |
| docs/arch/syscall-ring3.md | ops stated | 239 | 239 | PASS |  |
| docs/arch/syscall-ring3.md | services stated | 20 | 20 | PASS |  |
| docs/arch/system-map.md | svc_folders stated | 24 | 24 | PASS |  |
| docs/arch/tree-map.md | ops stated | 239 | 239 | PASS |  |
| docs/arch/tree-map.md | programs stated | 316 | 316 | PASS |  |
| docs/arch/tree-map.md | services stated | 20 | 20 | PASS |  |
| docs/zh/arch/hidden-mechanisms.md | appdirs stated | 283 | 283 | PASS |  |
| docs/zh/arch/hidden-mechanisms.md | flat stated | 33 | 33 | PASS |  |
| docs/zh/arch/system-map.md | svc_folders stated | 24 | 24 | PASS |  |
| docs/zh/arch/tree-map.md | flat stated | 33 | 33 | PASS |  |
| docs/l1/index.md | programs stated | 316 | 316 | PASS |  |
| docs/l1/overview.md | appdirs stated | 283 | 283 | PASS |  |
| docs/l1/overview.md | flat stated | 33 | 33 | PASS |  |
| docs/l1/overview.md | ops stated | 239 | 239 | PASS |  |
| docs/l1/overview.md | programs stated | 316 | 316 | PASS |  |
| docs/l1/overview.md | services stated | 20 | 20 | PASS |  |
| docs/zh/l1/index.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/l1/overview.md | appdirs stated | 283 | 283 | PASS |  |
| docs/zh/l1/overview.md | flat stated | 33 | 33 | PASS |  |
| docs/zh/l1/overview.md | ops stated | 239 | 239 | PASS |  |
| docs/zh/l1/overview.md | programs stated | 316 | 316 | PASS |  |
| docs/release/ci-gates.md | programs stated | 316 | 316 | PASS |  |
| docs/release/guard-scripts.md | commands (allowed) | 233 | 327 | PASS | the frozen literal of the v2 registry gate (tools/v2_registry_gate.py), a tool of the 2.x line |
| docs/release/process.md | builtins stated | 12 | 12 | PASS |  |
| docs/release/process.md | commands stated | 327 | 327 | PASS |  |
| docs/release/process.md | ops stated | 239 | 239 | PASS |  |
| docs/release/process.md | programs stated | 316 | 316 | PASS |  |
| docs/release/process.md | services stated | 20 | 20 | PASS |  |
| docs/release/process.md | syscalls stated | 54 | 54 | PASS |  |
| docs/release/versioning.md | ops (allowed) | 158 | 239 | PASS | a versioned historical fact (the 2.1.0 surface) |
| docs/zh/release/process.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/release/process.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/release/versioning.md | commands (allowed) | 233 | 327 | PASS | the v1.0.0 baseline |
| docs/zh/release/versioning.md | ops (allowed) | 158 | 239 | PASS | a versioned historical fact (the 2.1.0 surface) |
| docs/root/ARCHITECTURE.md | builtins stated | 12 | 12 | PASS |  |
| docs/root/ARCHITECTURE.md | commands stated | 327 | 327 | PASS |  |
| docs/root/ARCHITECTURE.md | programs stated | 316 | 316 | PASS |  |
| docs/root/ARCHITECTURE.md | services stated | 20 | 20 | PASS |  |
| docs/root/ARCHITECTURE.md | syscalls stated | 54 | 54 | PASS |  |
| docs/root/FAQ.md | commands stated | 327 | 327 | PASS |  |
| docs/root/FAQ.md | lines stated | 195834 | 195,834 | PASS |  |
| docs/root/FAQ.md | ops stated | 239 | 239 | PASS |  |
| docs/root/FAQ.md | services stated | 20 | 20 | PASS |  |
| docs/root/FAQ.md | commands (allowed) | 233 | 327 | PASS | the v1.0.0 baseline (a frozen compatibility mapping, not the current surface) |
| docs/root/INTERFACES.md | ops stated | 239 | 239 | PASS |  |
| docs/root/INTERFACES.md | services stated | 20 | 20 | PASS |  |
| docs/root/INTERFACES.md | builtins (allowed) | 11 | 12 | PASS | the registry caliber: help is a registry program and is counted there (12 words including it) |
| docs/root/MANIFEST.md | builtins stated | 12 | 12 | PASS |  |
| docs/root/MANIFEST.md | lines stated | 195834 | 195,834 | PASS |  |
| docs/root/MANIFEST.md | ops stated | 239 | 239 | PASS |  |
| docs/root/MANIFEST.md | programs stated | 316 | 316 | PASS |  |
| docs/root/MANIFEST.md | services stated | 20 | 20 | PASS |  |
| docs/root/README.md | builtins stated | 12 | 12 | PASS |  |
| docs/root/README.md | commands stated | 327 | 327 | PASS |  |
| docs/root/README.md | drivers stated | 42 | 42 | PASS |  |
| docs/root/README.md | lines stated | 195834 | 195,834 | PASS |  |
| docs/root/README.md | ops stated | 239 | 239 | PASS |  |
| docs/root/README.md | programs stated | 316 | 316 | PASS |  |
| docs/root/README.md | services stated | 20 | 20 | PASS |  |
| docs/root/README.md | syscalls stated | 54 | 54 | PASS |  |
| docs/zh/root/ARCHITECTURE.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/root/ARCHITECTURE.md | ops stated | 239 | 239 | PASS |  |
| docs/zh/root/ARCHITECTURE.md | programs stated | 316 | 316 | PASS |  |
| docs/zh/root/FAQ.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/root/FAQ.md | commands (allowed) | 233 | 327 | PASS | the v1.0.0 baseline (a frozen compatibility mapping, not the current surface) |
| docs/zh/root/INTERFACES.md | ops stated | 239 | 239 | PASS |  |
| docs/zh/root/INTERFACES.md | services stated | 20 | 20 | PASS |  |
| docs/zh/root/INTERFACES.md | builtins (allowed) | 11 | 12 | PASS | the registry caliber: help is a registry program and is counted there (12 words including it) |
| docs/zh/root/README.md | builtins stated | 12 | 12 | PASS |  |
| docs/zh/root/README.md | drivers stated | 42 | 42 | PASS |  |
| docs/zh/root/README.md | ops stated | 239 | 239 | PASS |  |
| docs/manual/commands/index.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/commands/index.md | commands stated | 327 | 327 | PASS |  |
| docs/manual/dictionary/index.md | commands stated | 327 | 327 | PASS |  |
| docs/zh/manual/dictionary/index.md | commands stated | 327 | 327 | PASS |  |
| ARCHITECTURE.md | builtins stated | 12 | 12 | PASS |  |
| ARCHITECTURE.md | commands stated | 327 | 327 | PASS |  |
| ARCHITECTURE.md | programs stated | 316 | 316 | PASS |  |
| ARCHITECTURE.md | services stated | 20 | 20 | PASS |  |
| ARCHITECTURE.md | syscalls stated | 54 | 54 | PASS |  |
| FAQ.md | commands stated | 327 | 327 | PASS |  |
| FAQ.md | lines stated | 195834 | 195,834 | PASS |  |
| FAQ.md | ops stated | 239 | 239 | PASS |  |
| FAQ.md | services stated | 20 | 20 | PASS |  |
| FAQ.md | commands (allowed) | 233 | 327 | PASS | the v1.0.0 baseline (a frozen compatibility mapping, not the current surface) |
| INTERFACES.md | ops stated | 239 | 239 | PASS |  |
| INTERFACES.md | services stated | 20 | 20 | PASS |  |
| INTERFACES.md | builtins (allowed) | 11 | 12 | PASS | the registry caliber: help is a registry program and is counted there (12 words including it) |
| MANIFEST.md | builtins stated | 12 | 12 | PASS |  |
| MANIFEST.md | lines stated | 195834 | 195,834 | PASS |  |
| MANIFEST.md | ops stated | 239 | 239 | PASS |  |
| MANIFEST.md | programs stated | 316 | 316 | PASS |  |
| MANIFEST.md | services stated | 20 | 20 | PASS |  |
| README.md | builtins stated | 12 | 12 | PASS |  |
| README.md | commands stated | 327 | 327 | PASS |  |
| README.md | drivers stated | 42 | 42 | PASS |  |
| README.md | lines stated | 195834 | 195,834 | PASS |  |
| README.md | ops stated | 239 | 239 | PASS |  |
| README.md | programs stated | 316 | 316 | PASS |  |
| README.md | services stated | 20 | 20 | PASS |  |
| README.md | syscalls stated | 54 | 54 | PASS |  |
| docs/manual/dictionary | entries == enumeration | 327 (missing 0, extra 0) | 327 | PASS | regenerate with tools/docs/cap_examples.py + tools/docs/gen_dictionary.py |
| docs/zh/manual/dictionary | entries == enumeration | 327 (missing 0, extra 0) | 327 | PASS | regenerate with tools/docs/cap_examples.py + tools/docs/gen_dictionary.py |
| docs/manual/commands | pages == enumeration (+ the marked tui* pages) | 327 pages | 327 built + 9 tui* | PASS | missing: [] |
| docs/zh/manual/commands | pages == enumeration (+ the marked tui* pages) | 327 pages | 327 built + 9 tui* | PASS | missing: [] |
| online / | HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data) | 200, referenced | 200, referenced | PASS |  |
| online /download.html | HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data) | 200, referenced | 200, referenced | PASS | old version text: ['3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1', '3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-src.zip', '3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1-update.tar.gz', '3.0.0-WP-10c-storage-scsi-sas-virtio-blk-fix1.img'] |
| online /architecture.html | HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data) | 200, referenced | 200, referenced | PASS |  |
| online /history.html | HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data) | 200, referenced | 200, referenced | PASS |  |
| online /about.html | HTTP 200 and assets/site-data.js referenced (the figures and the version are run-time data) | 200, referenced | 200, referenced | PASS |  |
| online /docs/ | HTTP 200 with the current version | 200, 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS | old version text: ['3.0.0-WP-01', '3.0.0-WP-04', '3.0.0-WP-06c', '3.0.0-WP-07-ocire-loop-perfect'] |
| online /docs/history/ | HTTP 200 with the current version | 200, 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS | old version text: ['3.0.0-WP-01', '3.0.0-WP-04', '3.0.0-WP-06c', '3.0.0-WP-07-ocire-loop-perfect'] |
| online /docs/zh/history/ | HTTP 200 with the current version | 200, 3.0.0-WP-11b-realtek-wired-nic-fix4 | 3.0.0-WP-11b-realtek-wired-nic-fix4 | PASS | old version text: ['3.0.0-WP-01', '3.0.0-WP-04', '3.0.0-WP-06c', '3.0.0-WP-07-ocire-loop-perfect'] |
| online asset | opencube-3.0.0-WP-11b-realtek-wired-nic-fix4.iso | HTTP 200 | 200 | PASS |  |
| online asset | opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-src.zip | HTTP 200 | 200 | PASS |  |
| online asset | opencube-3.0.0-WP-11b-realtek-wired-nic-fix4-update.tar.gz | HTTP 200 | 200 | PASS |  |
| online asset | ISO .sha256 | HTTP 200 | 200 | PASS |  |
| online | ISO sha256 == site-data.js | 3247cee3bf4d3e69… | 3247cee3bf4d3e69… | PASS |  |

Allowed exceptions (tools/audit/website_facts_allow.json): 10
