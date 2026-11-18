#!/bin/bash
# Usage: test/device/faults.sh [seconds]   (default 10)
# GPU page faults logged by the kernel during <seconds> (read-only: fine while anyone plays).
set -euo pipefail
. "$(dirname "$0")/common.sh"
install_helpers
dev "a=\$('$DIR/bin/reliberty-faults.sh'); sleep ${1:-10}; b=\$('$DIR/bin/reliberty-faults.sh'); echo \"\$((b-a)) GPU faults in ${1:-10} s (\$b since boot)\""
