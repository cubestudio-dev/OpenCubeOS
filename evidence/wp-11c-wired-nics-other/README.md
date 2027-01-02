# WP-11c-wired-nics-other - public records

Records of the package (facts and figures only).  The full logs, the captured frames, the
console captures, the manuals and the internal records are kept outside the public repository;
nothing in this directory carries a credential value, a home path or a non-public name.

| File | Content |
|---|---|
| `release-build.txt` | the release commit and its build id, the gates of the release build, the four components rebuilt from scratch, version consistency |
| `release-regression.txt` | the regression chain on the release ISO: L1 battery, strict boot matrix, protocols, throughput, HTTPS, SSH, DHCP test, the full gate, the update loop of the ISO |
| `release-chain.txt` | pushes and workflow runs, the tag, the Release, the site, the download area, the online checks, the wiki, the credential trace scan, the boundary scans, the closing |
| `release-boundary-scan.txt` | the boundary scans of the release tree and of the closing tree, the built site, and the rules the records of this directory follow |

The reports of the package are in `docs/reports/` (the driver inventory, the manual / B-grade
verification record, the source-compliance proof, the Linux comparison, the closing report).
