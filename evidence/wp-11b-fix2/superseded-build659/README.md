# Evidence of the first release candidate (build 659) - superseded

The first release candidate of 3.0.0-WP-11b-realtek-wired-nic-fix2 was built from commit
`17b9f7c42` (`tools/build_release.sh --deep`, 2026-12-25 13:55-14:09 on the sandbox clock, UTC+8: ALL GATES PASSED,
banner "build 659"). Its single-loop acceptance run - 200 consecutive boots on a quiet host -
had **one boot (no. 54) come up with `root: NO MEDIUM`**; the other 199 boots and the 200
boots of the 8-loop parallel run were normal. The cause (a drive select the emulator
dropped while the channel's reset was pending) was found after that run and fixed in
commit `8f8d3c2b1` (`evidence/wp-11b-fix2/boot/injection/README.md`). Its commit was pushed to `main` (CI run
51737104922, success), but the candidate was never tagged and no Release was made from
it; everything in this directory was measured
on the candidate's ISO (sha256 `b3394b34...`) and is kept as the record of what was seen
then. The release is build 660; its own measurements are in the directories next to this
one (`release-chain/`, `boot/`, `env-limit/`, `release/`).

| here | what it is | status |
|---|---|---|
| `release-chain/` | the full regression and protocol chain of build 659: all green (L1 battery 33/33 on pc, q35, rtl8139; full gate 35/35 on e1000 and rtl8139; strict four-track matrix; throughput 64 MiB and 4 x 16 MiB 100 %; HTTPS 8/8; SSH 5/5; dhtest 5/5; UDP checksum 12/12 each way; wget body 13685 of 13685 bytes) | superseded by the same chain on build 660 |
| `boot/acceptance-200boots-parallel/` | 200 boots under 8 parallel loops: 200 NORMAL, every serial log | superseded by the same run on build 660 |
| `env-limit/` | the three environment-limit records, re-measured on the candidate's ISO | re-measured again on the release ISO |
| `release/release-build-summary.txt` | head and result of the candidate's `tools/build_release.sh` log (the full 1.7 MB transcript is not kept) | historical |
| `release/release-content-scan.txt`, `release/release-names-scan.txt` | the token / manual / private-name scans as they stood before the candidate | superseded by the final scans |

Not in this directory, because it is no longer available: the census file and the 200
serial logs of the candidate's single-loop run, and with them the serial log of boot 54
itself. They were kept in a scratch directory outside the working area, which the sandbox
deleted on 2026-12-25 at about 17:19 (UTC+8), before they were copied into the evidence tree.
What survived is the last part of that run's stdout:
`../boot/acceptance-200boots-sequential-build659.stdout-tail.txt` (totals: NO-MEDIUM 1,
NORMAL 199, ISO digest, start and end time, the line of boot 54).
