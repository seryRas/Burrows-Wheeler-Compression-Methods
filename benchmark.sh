#!/usr/bin/env bash
set -euo pipefail

INPUT="${1:-./test suites/enwik9}"
OUT="${2:-res.txt}"
BZIP3="./bzip3"

if [[ ! -x "$BZIP3" ]]; then
    echo "Error: $BZIP3 not found or not executable. Run 'make bzip3' first." >&2
    exit 1
fi

if [[ ! -f "$INPUT" ]]; then
    echo "Error: Input file '$INPUT' not found." >&2
    exit 1
fi

SUMMARY_TMP="$(mktemp)"
cleanup() {
    rm -f "$SUMMARY_TMP" "${INPUT}.bz3"
}
trap cleanup EXIT

: > "$OUT"
{
    echo "============================================================"
    echo "bzip3 Benchmark"
    echo "Input : $INPUT ($(stat -c%s "$INPUT") bytes)"
    echo "Date  : $(date '+%Y-%m-%d %H:%M:%S')"
    echo "============================================================"
    echo
} >> "$OUT"

RUN_IDX=0
TOTAL_RUNS=21

run_case() {
    local label="$1"
    shift
    local flags=()
    local block_kb=""

    # Optional trailing "-- <block_size_kb>" separates flags from block size arg
    while [[ $# -gt 0 ]]; do
        if [[ "$1" == "--" ]]; then
            shift
            block_kb="${1:-}"
            break
        fi
        flags+=("$1")
        shift
    done

    RUN_IDX=$((RUN_IDX + 1))

    local cmd=("$BZIP3" "${flags[@]}" "$INPUT")
    if [[ -n "$block_kb" ]]; then
        cmd+=("$block_kb")
    fi

    echo "[$RUN_IDX/$TOTAL_RUNS] Running: $label ..."
    {
        echo "------------------------------------------------------------"
        echo "[$RUN_IDX/$TOTAL_RUNS] $label"
        printf 'Command:'
        printf ' %q' "${cmd[@]}"
        echo
        echo "------------------------------------------------------------"
    } >> "$OUT"

    local run_log
    run_log="$(mktemp)"
    local time_file
    time_file="$(mktemp)"

    /usr/bin/time -f "%e %M" -o "$time_file" "${cmd[@]}" > "$run_log" 2>&1
    local total_time peak_rss_kb
    read -r total_time peak_rss_kb < "$time_file"
    rm -f "$time_file"

    cat "$run_log" >> "$OUT"
    echo "Elapsed : ${total_time} s" >> "$OUT"
    echo "Peak RSS: ${peak_rss_kb} KB" >> "$OUT"
    echo >> "$OUT"

    # Extract compressed bytes and ratio % for the summary table
    local comp_bytes ratio
    comp_bytes="$(awk '/^Compressed:/ {print $4}' "$run_log" || true)"
    ratio="$(awk -F'[()]' '/^Compressed:/ {print $2}' "$run_log" || true)"
    printf "%-36s | %12s | %7s | %9s | %10s\n" \
        "$label" "${comp_bytes:-N/A}" "${ratio:-N/A}" "${total_time:-N/A} s" "${peak_rss_kb:-N/A} KB" \
        >> "$SUMMARY_TMP"

    rm -f "$run_log" "${INPUT}.bz3"
}

# 1. Default run (16 MiB, -ls 4, -lb 20, -lr 4)
run_case "Default (16MB, -ls 4 -lb 20 -lr 4)"

# 2. Block size sweep (1, 4, 8, 32, 128, 256 MiB)
run_case "Block 1 MB (1024 KB)"     -- 1024
run_case "Block 4 MB (4096 KB)"     -- 4096
run_case "Block 8 MB (8192 KB)"     -- 8192
run_case "Block 32 MB (32768 KB)"   -- 32768
run_case "Block 128 MB (131072 KB)" -- 131072
run_case "Block 256 MB (262144 KB)" -- 262144

# 3. LZP sequence size sweep (-ls 0, 2, 8)
run_case "LZP -ls 0 (disabled)" -ls 0
run_case "LZP -ls 2"            -ls 2
run_case "LZP -ls 8"            -ls 8

# 4. LZP skip bytes sweep (-lb 12, 30, 80, 150, 250)
run_case "LZP -lb 12"  -lb 12
run_case "LZP -lb 30"  -lb 30
run_case "LZP -lb 80"  -lb 80
run_case "LZP -lb 150" -lb 150
run_case "LZP -lb 250" -lb 250

# 5. Selected combinations for best time / size trade-offs
# Fast + strong compression: L3-friendly blocks + aggressive LZP shrinks input before BWT+CM
run_case "Combo fast: 4MB -ls 4 -lb 16 -lr 4"         -ls 4 -lb 16 -lr 4 -- 4096
run_case "Combo fast-bal: 8MB -ls 4 -lb 20 -lr 4"     -ls 4 -lb 20 -lr 4 -- 8192
# Balanced default block (16 MiB): faster & smaller than default
run_case "Combo bal: 16MB -ls 4 -lb 20 -lr 4"         -ls 4 -lb 20 -lr 4 -- 16384
# Sweet spot (time + size): 32 MiB avoids 128/256M SA-IS cache-miss slowdown
run_case "Combo sweet: 32MB -ls 4 -lb 20 -lr 4"       -ls 4 -lb 20 -lr 4 -- 32768
# Max compression: wide BWT window + tuned LZP + optimal -lr 4
run_case "Combo size: 128MB -ls 5 -lb 24 -lr 4"       -ls 5 -lb 24 -lr 4 -- 131072
run_case "Combo max: 256MB -ls 4 -lb 20 -lr 4"        -ls 4 -lb 20 -lr 4 -- 262144

{
    echo "=========================================================================================="
    echo "SUMMARY TABLE"
    echo "=========================================================================================="
    printf "%-36s | %12s | %7s | %9s | %10s\n" \
        "Configuration" "Comp Bytes" "Ratio" "Time" "Peak RSS"
    echo "-------------------------------------+--------------+---------+-----------+-----------"
    cat "$SUMMARY_TMP"
    echo "=========================================================================================="
} >> "$OUT"

echo "Done! Results written to $OUT"
