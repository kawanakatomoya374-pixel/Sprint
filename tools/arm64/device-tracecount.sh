#!/bin/sh
# Counts the traces the TraceJIT compiles over the jit and lang test cases and lists the most common rejection reasons.
# Compare with qemu / x86 (519 / 528 on the reference run): a much lower number on a device means the recorder behaves differently there.
# usage: sh device-tracecount.sh SPRINT_BINARY CASES_DIR
S=$1; C=$2; n=0
T=$(mktemp -d 2>/dev/null || echo "${TMPDIR:-.}/sp_tc.$$"); mkdir -p "$T"
: > $T/reasons.txt
for f in "$C"/jit/*.sp "$C"/lang/*.sp; do
    SPRINT_TRACE_JIT_DEBUG=1 timeout 60 "$S" run "$f" 2>&1 | grep -E "trace-jit: (compiled|path builder rejected|rejected|emission rejected)" > $T/one.txt
    c=$(grep -c "trace-jit: compiled" $T/one.txt); n=$((n + c))
    grep "rejected" $T/one.txt | sed 's/.*rejected [^:]*: //' >> $T/reasons.txt
done
echo "compiled traces: $n"
echo "top rejection reasons:"
sort $T/reasons.txt | uniq -c | sort -rn | head -12
rm -rf "$T"
echo "page size: $(getconf PAGESIZE)  kernel: $(uname -r)"
