<!-- SPDX-License-Identifier: Apache-2.0 -->
# Application dictionary - Watchdog (1)

### watchdog

| Field | Value |
|---|---|
| Name | watchdog |
| Category | Watchdog |
| Function | watchdog control |
| Usage | `watchdog [subcommand ...]; watchdog [status\|slots\|hw ...\|start\|stop\|feed\|timeout\|register\|test] ; watchdog hw status\|start\|stop\|feed\|timeout ; watchdog hw timeout &lt;2..63 seconds&gt; ; watchdog register &lt;name&gt; &lt;ms&gt; &lt;0=panic 1=reboot 2=kill 3=log&gt; ; watchdog start\|stop\|feed &lt;id&gt; ; watchdog timeout &lt;id&gt; &lt;ms 100..3600000&gt;` |
| Parameters | `name`, `ms`, `id` |
| Return codes | 0, 1 |
| Source | `ocos/services/watchdog/src/svc_watchdog_l1.c` |

**Executed example**:

```
watchdog
watchdog status:
  hardware: none
watchdog slots (2):
  [0] system-heartbea  15000 ms  PANIC  stopped  timeouts=0
  [1] kernel-health  15000 ms  PANIC  ARMED  timeouts=0
ush> 
```
