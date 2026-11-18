#!/bin/bash
# On the device: total GPU page faults the kernel logged since boot (printed + rate-limited).
# Turnip/msm prints "gpu fault" lines and "adreno_fault_handler: N callbacks suppressed".
journalctl -k -b --no-pager 2>/dev/null | awk '/gpu fault/ {n++} /adreno_fault_handler: [0-9]+ callbacks suppressed/ {for(i=1;i<=NF;i++) if($i=="callbacks") n+=$(i-1)} END {print n+0}'
