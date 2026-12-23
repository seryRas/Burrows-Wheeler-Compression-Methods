#!/usr/bin/env bash
set -euo pipefail

INPUT="${1:-./test suites/enwik9}"
OUT="${2:-res.txt}"
BZIP2="./bzip2"
BZIP3="./bzip3"

if [[ ! -x "$BZIP2" || ! -x "$BZIP3" ]]; then
    echo "Error: $BZIP2 or $BZIP3 not found or not executable. Run 'make all' first." >&2
    exit 1
fi

if [[ ! -f "$INPUT" ]]; then
    echo "Error: Input file '$INPUT' not found." >&2
    exit 1
fi

SUMMARY_TMP="$(mktemp)"
RUN_LOG=""
TIME_FILE=""

cleanup() {
    rm -f "$SUMMARY_TMP" "$RUN_LOG" "$TIME_FILE" \
          "${INPUT}.bz2" "${INPUT}.bz3" "${INPUT}.out"
}
trap cleanup EXIT

THREADS=(1 2 4 8)

# (label:block_kb) -> 1 small, 1 medium (default), 1 big per tool
BZIP2_BLOCKS=("small:100KB:100" "med:900KB:900" "big:4MB:4096")
BZIP3_BLOCKS=("small:4MB:4096" "med:16MB:16384" "big:64MB:65536")

TOTAL_RUNS=$(( (${#BZIP2_BLOCKS[@]} + ${#BZIP3_BLOCKS[@]}) * ${#THREADS[@]} ))
RUN_IDX=0

: > "$OUT"
{
    echo "======================================================================================================"
    echo "bzip2 & bzip3 Multi-Threaded Benchmark"
    echo "Input : $INPUT ($(stat -c%s "$INPUT") bytes)"
    echo "Date  : $(date '+%Y-%m-%d %H:%M:%S')"
    echo "======================================================================================================"
    echo
} >> "$OUT"

run_case() {
    local tool_name="$1"
    local tool_bin="$2"
    local ext="$3"
    local size_label="$4"
    local block_kb="$5"
    local threads="$6"

    RUN_IDX=$((RUN_IDX + 1))

    local comp_file="${INPUT}.${ext}"
    local dec_file="${INPUT}.out"
    rm -f "$comp_file" "$dec_file"

    local comp_cmd=("$tool_bin" "-j" "$threads" "$INPUT" "$block_kb")
    local dec_cmd=("$tool_bin" "-d" "-j" "$threads" "$comp_file")

    echo "[$RUN_IDX/$TOTAL_RUNS] $tool_name | $size_label (${block_kb} KB) | -j $threads ..."
    {
        echo "------------------------------------------------------------------------------------------------------"
        echo "[$RUN_IDX/$TOTAL_RUNS] $tool_name | $size_label (${block_kb} KB) | threads=$threads"
        printf 'Compress  :'
        printf ' %q' "${comp_cmd[@]}"
        echo
        printf 'Decompress:'
        printf ' %q' "${dec_cmd[@]}"
        echo
        echo "------------------------------------------------------------------------------------------------------"
    } >> "$OUT"

    RUN_LOG="$(mktemp)"
    TIME_FILE="$(mktemp)"

    # 1. Compress
    /usr/bin/time -f "%e %M" -o "$TIME_FILE" "${comp_cmd[@]}" > "$RUN_LOG" 2>&1
    local comp_time comp_rss
    read -r comp_time comp_rss < "$TIME_FILE"

    local comp_bytes ratio
    comp_bytes="$(awk '/^Compressed:/ {print $4}' "$RUN_LOG" || true)"
    ratio="$(awk -F'[()]' '/^Compressed:/ {print $2}' "$RUN_LOG" || true)"

    {
        cat "$RUN_LOG"
        echo "Compress Elapsed  : ${comp_time} s | Peak RSS: ${comp_rss} KB"
    } >> "$OUT"

    # 2. Decompress
    /usr/bin/time -f "%e %M" -o "$TIME_FILE" "${dec_cmd[@]}" > "$RUN_LOG" 2>&1
    local dec_time dec_rss
    read -r dec_time dec_rss < "$TIME_FILE"

    # Verify bit-exact round-trip
    local verify="OK"
    if ! cmp -s "$INPUT" "$dec_file"; then
        verify="FAIL"
        echo "  WARNING: Decompressed output did NOT match original!" >&2
    fi

    {
        cat "$RUN_LOG"
        echo "Decompress Elapsed: ${dec_time} s | Peak RSS: ${dec_rss} KB | Verify: ${verify}"
        echo
    } >> "$OUT"

    printf "%-6s | %-12s | %3s | %12s | %7s | %9s | %10s | %9s | %10s | %s\n" \
        "$tool_name" "$size_label" "$threads" "${comp_bytes:-N/A}" "${ratio:-N/A}" \
        "${comp_time:-N/A} s" "${comp_rss:-N/A} KB" \
        "${dec_time:-N/A} s" "${dec_rss:-N/A} KB" "$verify" \
        >> "$SUMMARY_TMP"

    rm -f "$RUN_LOG" "$TIME_FILE" "$comp_file" "$dec_file"
    RUN_LOG=""
    TIME_FILE=""
}

for spec in "${BZIP2_BLOCKS[@]}"; do
    IFS=':' read -r tier label kb <<< "$spec"
    for t in "${THREADS[@]}"; do
        run_case "bzip2" "$BZIP2" "bz2" "${tier}(${label})" "$kb" "$t"
    done
done

for spec in "${BZIP3_BLOCKS[@]}"; do
    IFS=':' read -r tier label kb <<< "$spec"
    for t in "${THREADS[@]}"; do
        run_case "bzip3" "$BZIP3" "bz3" "${tier}(${label})" "$kb" "$t"
    done
done

{
    echo "======================================================================================================="
    echo "SUMMARY TABLE"
    echo "======================================================================================================="
    printf "%-6s | %-12s | %3s | %12s | %7s | %9s | %10s | %9s | %10s | %s\n" \
        "Tool" "Block Size" "Thr" "Comp Bytes" "Ratio" "Comp Time" "Comp RSS" "Dec Time" "Dec RSS" "Check"
    echo "-------+--------------+-----+--------------+---------+-----------+------------+-----------+------------+------"
    cat "$SUMMARY_TMP"
    echo "======================================================================================================="
} >> "$OUT"

echo "Done! Results written to $OUT"
