#!/bin/sh
# Acceptance smoke tests for the compiled binary (ticket #3): real macOS
# Source, --once shape, no ANSI when piped, invalid CLI exits 2.
set -u
fail=0
out=$(./servmon --once) || { echo "FAIL: --once exit code"; fail=1; }
printf '%s\n' "$out"
case "$out" in *"macOS (sysctl/Mach)"*) ;; *) echo "FAIL: Source label missing"; fail=1;; esac
case "$out" in *"CPU    :    --"*) ;; *) echo "FAIL: first-Sample CPU should be --"; fail=1;; esac
case "$out" in *"Memory : "*"%"*) ;; *) echo "FAIL: Memory % missing"; fail=1;; esac
case "$out" in *"Disk   : "*"%"*) ;; *) echo "FAIL: Disk % missing"; fail=1;; esac
if printf '%s' "$out" | grep -q "$(printf '\033')"; then echo "FAIL: ANSI in piped --once"; fail=1; fi
./servmon --once > /dev/null 2>&1 || { echo "FAIL: --once redirected"; fail=1; }
./servmon --interval -1 --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: invalid interval must exit 2"; fail=1; }
./servmon --cpu-warn 95 --cpu-crit 90 --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: warn>=crit must exit 2"; fail=1; }
# --- ticket #4: continuous loop ---
tmp=$(mktemp); trap 'rm -f "$tmp" "$tmp2"' EXIT; tmp2=$(mktemp)
./servmon --samples 3 --interval 0.2 > "$tmp" || { echo "FAIL: --samples exit"; fail=1; }
n=$(grep -c '^CPU' "$tmp"); [ "$n" = 3 ] || { echo "FAIL: --samples 3 printed $n Samples"; fail=1; }
cpu2=$(grep '^CPU' "$tmp" | sed -n 2p)
case "$cpu2" in *"%"*) ;; *) echo "FAIL: second Sample CPU not numeric: $cpu2"; fail=1;; esac
if grep -q "$(printf '\033')" "$tmp"; then echo "FAIL: ANSI in piped loop"; fail=1; fi
./servmon --interval 0.2 > "$tmp2" 2>&1 &
pid=$!; sleep 1; kill -INT $pid; wait $pid; rc=$?
[ $rc -eq 0 ] || { echo "FAIL: SIGINT exit code $rc (want 0)"; fail=1; }
[ $fail -eq 0 ] && echo "smoke: PASS" || echo "smoke: FAIL"
exit $fail
