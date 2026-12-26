#!/usr/bin/env bash
set -u

BIN="./dna_analyzer"
TEST_DIR="tests/data"
PASS=0
FAIL=0

mkdir -p "$TEST_DIR"

if [[ ! -x "$BIN" ]]; then
    echo "ERROR: $BIN not found or not executable. Run 'make' first."
    exit 1
fi

run_test() {
    local id="$1"
    local name="$2"
    local fasta_file="$3"
    local expected_pattern="$4"
    shift 4
    local args=("$@")

    local output
    output=$("$BIN" "$fasta_file" "${args[@]}" 2>&1)
    local status=$?

    if [[ $status -eq 0 ]] && echo "$output" | grep -Eiq "$expected_pattern"; then
        echo "[PASS] TC${id}: ${name}"
        PASS=$((PASS + 1))
    else
        echo "[FAIL] TC${id}: ${name} (exit=$status)"
        echo "       Expected pattern: ${expected_pattern}"
        echo "       Actual output:    $(echo "$output" | tr '\n' ' ')"
        FAIL=$((FAIL + 1))
    fi
}

# --- Test Case Data Fixtures ---

# TC1: Exact Palindrome (GAATTC -> reverse complement is GAATTC)
cat << 'FASTA' > "$TEST_DIR/tc1_exact.fasta"
>tc1_ecori
ACGTGAATTCACGT
FASTA

# TC2: Quasi-Palindrome (1 mismatch tolerance)
# GAATTC vs GAGTTC (1 mismatch inside the 6-mer)
cat << 'FASTA' > "$TEST_DIR/tc2_quasi.fasta"
>tc2_quasi
AAAGAGTTCAAA
FASTA

# TC3: Permutation-based Structural Mutation (rearranged motif / transposition)
cat << 'FASTA' > "$TEST_DIR/tc3_perm.fasta"
>tc3_perm_ref
ACGTACGTGGGGTTTT
>tc3_perm_mut
TTTTACGTACGTGGGG
FASTA

# TC4: Streaming / Chunked Boundary Test (palindrome spanning typical chunk edge)
{
    echo ">tc4_large_stream"
    printf 'A%.0s' {1..4093}
    echo -n "GAATTC"
    printf 'C%.0s' {1..4093}
    echo ""
} > "$TEST_DIR/tc4_stream.fasta"

# TC5: Multi-record FASTA with lowercase & whitespace normalization
cat << 'FASTA' > "$TEST_DIR/tc5_multi.fasta"
>seq_one
gaattc
   GGCC
>seq_two
atcgat
FASTA

# TC6: Invalid characters / Ambiguous base handling (e.g., N, X, digits)
cat << 'FASTA' > "$TEST_DIR/tc6_invalid.fasta"
>tc6_noisy
ACGTNNX123GAATTC
FASTA

# TC7: Empty / Degenerate sequence (boundary & zero-leak check)
cat << 'FASTA' > "$TEST_DIR/tc7_empty.fasta"
>tc7_empty
FASTA

# --- Execute 7 Functional Tests ---
echo "Running DNA Sequence Analyzer Test Suite..."
echo "-------------------------------------------"

run_test 1 "Exact palindrome detection"      "$TEST_DIR/tc1_exact.fasta"   "GAATTC|palindrome"
run_test 2 "Quasi-palindrome (1 mismatch)"   "$TEST_DIR/tc2_quasi.fasta"   "GAGTTC|quasi|mismatch" --max-mismatch 1
run_test 3 "Permutation / structural shift"  "$TEST_DIR/tc3_perm.fasta"    "permutation|TTTTACGT|shift" --detect-perm
run_test 4 "Large streaming chunk boundary"  "$TEST_DIR/tc4_stream.fasta"  "GAATTC|palindrome"
run_test 5 "Multi-record & case-insensitive" "$TEST_DIR/tc5_multi.fasta"   "seq_two|ATCGAT"
run_test 6 "Invalid/ambiguous base handling" "$TEST_DIR/tc6_invalid.fasta" "GAATTC|warning|skip|invalid"
run_test 7 "Empty FASTA boundary check"      "$TEST_DIR/tc7_empty.fasta"   "0|empty|no sequences"

echo "-------------------------------------------"
echo "Summary: ${PASS} passed, ${FAIL} failed"
[[ $FAIL -eq 0 ]]
