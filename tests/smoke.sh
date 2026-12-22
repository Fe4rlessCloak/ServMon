#!/bin/bash
# Acceptance smoke tests for the compiled binary and real platform Source.
set -u
fail=0
case "$(uname -s)" in
    Linux) label='Linux (/proc)'; mem_warn=0; mem_crit=0.01 ;;
    Darwin) label='macOS (sysctl/Mach)'; mem_warn=5; mem_crit=10 ;;
    *) echo "FAIL: unsupported platform"; exit 1 ;;
esac
out=$(./servmon --once) || { echo "FAIL: --once exit code"; fail=1; }
printf '%s\n' "$out"
[ "$(grep -Fxc "ServMon -- Source: $label" <<< "$out")" = 1 ] || { echo "FAIL: --once Source header"; fail=1; }
grep -Eq '^CPU +: +-- \[OK\]$' <<< "$out" || { echo "FAIL: first-Sample CPU should be --"; fail=1; }
for metric in Memory Disk; do
    grep -Eq "^$metric +: +[0-9]+\.[0-9]% \[(OK|WARN|CRIT)\]$" <<< "$out" ||
        { echo "FAIL: $metric percentage or state missing"; fail=1; }
done
grep -Eq '^ *[0-9]+ .+ +-- +[0-9]+\.[0-9]%$' <<< "$out" || { echo "FAIL: first-Sample process row"; fail=1; }
if printf '%s' "$out" | grep -q "$(printf '\033')"; then echo "FAIL: ANSI in piped --once"; fail=1; fi
./servmon --once > /dev/null 2>&1 || { echo "FAIL: --once redirected"; fail=1; }
./servmon --interval -1 --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: invalid interval must exit 2"; fail=1; }
./servmon --cpu-warn 95 --cpu-crit 90 --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: warn>=crit must exit 2"; fail=1; }
# --- ticket #4: continuous loop ---
tmp=$(mktemp); trap 'rm -f "$tmp" "$tmp2"' EXIT; tmp2=$(mktemp)
./servmon --samples 3 --interval 0.2 > "$tmp" || { echo "FAIL: --samples exit"; fail=1; }
[ "$(grep -Fxc "ServMon -- Source: $label" "$tmp")" = 3 ] || { echo "FAIL: loop Source headers"; fail=1; }
grep -Eq '^ *[0-9]+ .+ +[0-9]+\.[0-9]% +[0-9]+\.[0-9]%$' "$tmp" || { echo "FAIL: process CPU delta"; fail=1; }
n=$(grep -c '^CPU' "$tmp"); [ "$n" = 3 ] || { echo "FAIL: --samples 3 printed $n Samples"; fail=1; }
cpu2=$(grep '^CPU' "$tmp" | sed -n 2p)
case "$cpu2" in *"%"*) ;; *) echo "FAIL: second Sample CPU not numeric: $cpu2"; fail=1;; esac
if grep -q "$(printf '\033')" "$tmp"; then echo "FAIL: ANSI in piped loop"; fail=1; fi
./servmon --interval 0.2 > "$tmp2" 2>&1 &
pid=$!; sleep 1; kill -INT $pid; wait $pid; rc=$?
[ $rc -eq 0 ] || { echo "FAIL: SIGINT exit code $rc (want 0)"; fail=1; }
# --- ticket #5: threshold Alerts + event log ---
tmp3=$(mktemp -d); trap 'rm -rf "$tmp" "$tmp2" "$tmp3" "$tmp4"' EXIT
# Linux only (0/0.01): a lightly loaded Linux VM can use less than 10% of its memory. Darwin keeps 5/10.
./servmon --once --mem-warn "$mem_warn" --mem-crit "$mem_crit" --log-dir "$tmp3" > "$tmp3/out.txt" || { echo "FAIL: alert --once"; fail=1; }
grep -q '\[CRIT\]' "$tmp3/out.txt" || { echo "FAIL: dashboard state text CRIT missing"; fail=1; }
logf=$(ls "$tmp3"/servmon-*.log 2>/dev/null | head -1)
[ -n "$logf" ] || { echo "FAIL: event log not created"; fail=1; }
grep -Eq '\[CRIT\] memory=.*%' "$logf" && grep -qF "threshold=$mem_crit%" "$logf" || { echo "FAIL: CRIT log line shape"; fail=1; }
touch "$tmp3/afile"
./servmon --once --log-dir "$tmp3/afile/sub" 2>/dev/null; [ $? -eq 1 ] || { echo "FAIL: unopenable log must exit 1"; fail=1; }
tmp4=$(mktemp -d)
./servmon --samples 3 --interval 0.2 --mem-warn "$mem_warn" --mem-crit "$mem_crit" --log-dir "$tmp4" > "$tmp4/out.txt" || { echo "FAIL: alert loop"; fail=1; }
logf=$(ls "$tmp4"/servmon-*.log | head -1)
[ "$(grep -c '\[CRIT\] memory=' "$logf")" = 1 ] || { echo "FAIL: repeated state must log once"; fail=1; }
# --- ticket #6: periodic Summary reports ---
tmp5=$(mktemp -d); trap 'rm -rf "$tmp" "$tmp2" "$tmp3" "$tmp4" "$tmp5"' EXIT
./servmon --samples 4 --interval 0.2 --summary-interval 60 --log-dir "$tmp5" > "$tmp5/out.txt" || { echo "FAIL: summary run"; fail=1; }
grep -q "Next summary in:" "$tmp5/out.txt" || { echo "FAIL: header countdown missing"; fail=1; }
sumf=$(ls "$tmp5"/servmon-summary-*.txt 2>/dev/null | head -1)
[ -n "$sumf" ] || { echo "FAIL: summary file not created"; fail=1; }
grep -q "(partial)" "$sumf" || { echo "FAIL: early finish must flush partial report"; fail=1; }
grep -q "Summary report written" "$tmp5/out.txt" || { echo "FAIL: terminal notice missing"; fail=1; }
./servmon --samples 6 --interval 0.3 --summary-interval 1 --log-dir "$tmp5" > "$tmp5/out2.txt" || { echo "FAIL: windowed run"; fail=1; }
sumf=$(ls -t "$tmp5"/servmon-summary-*.txt | head -1)
nfull=$(grep -c '^Summary report' "$sumf" | cat); [ "$nfull" -ge 2 ] 2>/dev/null || { echo "FAIL: expected full+partial windows, got $nfull"; fail=1; }
grep -q '^Summary report.*(partial)' "$sumf" || { echo "FAIL: final window partial"; fail=1; }
# --- ticket #7: top-processes table ---
./servmon --once > "$tmp5/once.txt" 2>/dev/null || { echo "FAIL: --once with table"; fail=1; }
grep -q "Top processes" "$tmp5/once.txt" || { echo "FAIL: Top processes header missing"; fail=1; }
rows=$(grep -cE '^ *[0-9]+ ' "$tmp5/once.txt"); [ "$rows" -ge 3 ] || { echo "FAIL: --once process rows=$rows"; fail=1; }
./servmon --once --top-n 2 > "$tmp5/once2.txt" 2>/dev/null
rows=$(grep -cE '^ *[0-9]+ ' "$tmp5/once2.txt"); [ "$rows" = 2 ] || { echo "FAIL: --top-n 2 rows=$rows"; fail=1; }
if grep -rnE 'kill\(|renice|ptrace' src/ > /dev/null; then echo "FAIL: process interaction found"; fail=1; fi
# --- code-review fixes ---
./servmon --cpu-warn nan --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: NaN threshold must exit 2"; fail=1; }
./servmon --interval nan --once 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: NaN interval must exit 2"; fail=1; }
./servmon -h 2>/dev/null; [ $? -eq 2 ] || { echo "FAIL: undocumented -h must exit 2"; fail=1; }
./servmon --once --log-dir "$tmp5/nest1/nest2" > /dev/null 2>&1 || { echo "FAIL: nested log-dir run"; fail=1; }
ls "$tmp5"/nest1/nest2/servmon-*.log > /dev/null 2>&1 || { echo "FAIL: nested log dir not created"; fail=1; }
grep -q "Press Ctrl-C to quit" "$tmp5/out.txt" || { echo "FAIL: loop footer quit hint missing"; fail=1; }
[ $fail -eq 0 ] && echo "smoke: PASS" || echo "smoke: FAIL"
exit $fail
