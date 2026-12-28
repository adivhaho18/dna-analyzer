import csv
import json
import os
import subprocess
import sys
import tempfile

BIN = "./dna_analyzer_v3"


def run_cli(*args):
    return subprocess.run(
        [BIN, *args],
        capture_output=True,
        text=True,
    )


def assert_rejected(name, args, expected_substr):
    res = run_cli(*args)
    assert res.returncode != 0, f"[{name}] Expected failure, got exit 0. stdout={res.stdout!r}"
    assert expected_substr in res.stderr, (
        f"[{name}] Expected {expected_substr!r} in stderr, got:\n{res.stderr}"
    )
    assert "Usage:" in res.stderr, f"[{name}] Missing usage guide in stderr:\n{res.stderr}"
    print(f"PASS: {name}")


def test_cli_conflicts(tmp_dir):
    dummy_in = os.path.join(tmp_dir, "dummy.txt")
    with open(dummy_in, "w") as f:
        f.write("AGGCGGA")

    assert_rejected("no args", [], "must specify an input mode")
    assert_rejected("unknown flag", ["-x"], "Unknown or unexpected argument")
    assert_rejected("missing -f value", ["-f"], "-f requires a file path")
    assert_rejected("missing -s value", ["-s"], "-s requires a DNA sequence")
    assert_rejected("missing -o value", ["-f", dummy_in, "--csv", "-o"], "-o requires an output file path")
    assert_rejected("both -f and -s", ["-f", dummy_in, "-s", "AGGCGGA"], "Cannot pass both -f and -s")
    assert_rejected("both -s and -f", ["-s", "AGGCGGA", "-f", dummy_in], "Cannot pass both -f and -s")
    assert_rejected("duplicate -f", ["-f", dummy_in, "-f", dummy_in, "--csv"], "-f specified more than once")
    assert_rejected("duplicate -s", ["-s", "AGGCGGA", "-s", "ATCG"], "-s specified more than once")
    assert_rejected("-s with --csv", ["-s", "AGGCGGA", "--csv"], "cannot be combined")
    assert_rejected("-s with --json", ["-s", "AGGCGGA", "--json"], "cannot be combined")
    assert_rejected("-s with -o", ["-s", "AGGCGGA", "-o", os.path.join(tmp_dir, "out.txt")], "cannot be combined")
    assert_rejected("-f missing format", ["-f", dummy_in], "requires either --csv or --json")
    assert_rejected("-f with both formats", ["-f", dummy_in, "--csv", "--json"], "Cannot pass both --csv and --json")


def test_invalid_bases(tmp_dir):
    res_s = run_cli("-s", "AGCTXG")
    assert res_s.returncode != 0, "Expected invalid base failure in -s mode"
    assert "Invalid base 'X'" in res_s.stderr
    print("PASS: invalid base rejected in -s mode")

    bad_file = os.path.join(tmp_dir, "bad.txt")
    with open(bad_file, "w") as f:
        f.write("AGGC\nNTTA")
    res_f = run_cli("-f", bad_file, "--csv")
    assert res_f.returncode != 0, "Expected invalid base failure in -f mode"
    assert "Invalid base 'N'" in res_f.stderr
    print("PASS: invalid base rejected in -f mode")


def test_compact_mode_and_normalization():
    res = run_cli("-s", "  ag gc\ngg a  ")
    assert res.returncode == 0, res.stderr
    expected_lines = [
        "[0..3] (len 4) quasi-palindrome: AGGC",
        "[0..6] (len 7) palindrome: AGGCGGA",
        "[1..4] (len 4) quasi-palindrome: GGCG",
        "[2..5] (len 4) quasi-palindrome: GCGG",
        "[3..6] (len 4) quasi-palindrome: CGGA",
    ]
    actual_lines = res.stdout.strip().splitlines()
    assert actual_lines == expected_lines, f"Mismatch:\nGot: {actual_lines}\nExp: {expected_lines}"
    print("PASS: compact -s output and whitespace/case normalization")


def test_csv_json_parity_and_boundary(tmp_dir):
    boundary = 65536
    planted = "AACCGGTTGGCCAA"
    prefix_len = boundary - (len(planted) // 2)
    pattern = "ACGT"
    seq_prefix = (pattern * ((prefix_len // 4) + 1))[:prefix_len]
    seq_suffix = "CTAG" * 25
    full_seq = seq_prefix + planted + seq_suffix

    in_path = os.path.join(tmp_dir, "boundary_64k.txt")
    csv_path = os.path.join(tmp_dir, "out.csv")
    json_path = os.path.join(tmp_dir, "out.json")
    with open(in_path, "w") as f:
        f.write(full_seq)

    res_csv = run_cli("-f", in_path, "--csv", "-o", csv_path)
    assert res_csv.returncode == 0, res_csv.stderr
    res_json = run_cli("-f", in_path, "--json", "-o", json_path)
    assert res_json.returncode == 0, res_json.stderr

    with open(csv_path, newline="") as f:
        reader = csv.DictReader(f)
        assert reader.fieldnames == ["start", "end", "length", "type", "sequence"], (
            f"Unexpected CSV header: {reader.fieldnames}"
        )
        csv_rows = list(reader)

    with open(json_path) as f:
        jdata = json.load(f)

    assert len(csv_rows) == jdata["total_matches"] == len(jdata["matches"])

    for row, jm in zip(csv_rows, jdata["matches"]):
        assert int(row["start"]) == jm["start"]
        assert int(row["end"]) == jm["end"]
        assert int(row["length"]) == jm["length"]
        assert row["type"] == jm["type"]
        assert row["sequence"] == jm["sequence"]
        assert row["sequence"] == full_seq[jm["start"] : jm["end"] + 1]

    p_start = prefix_len
    p_end = prefix_len + len(planted) - 1
    found = [
        r for r in csv_rows
        if int(r["start"]) == p_start and int(r["end"]) == p_end
        and r["type"] == "palindrome" and r["sequence"] == planted
    ]
    assert len(found) == 1, f"Planted boundary palindrome [{p_start}..{p_end}] not found!"
    print(f"PASS: CSV/JSON 1-to-1 parity & 64KB chunk boundary ({p_start}..{p_end}: {planted})")


def main():
    if not os.path.exists(BIN):
        print(f"Error: binary {BIN} not found. Compile dna_analyzer_v3.c first.", file=sys.stderr)
        sys.exit(1)

    with tempfile.TemporaryDirectory() as tmp_dir:
        test_cli_conflicts(tmp_dir)
        test_invalid_bases(tmp_dir)
        test_compact_mode_and_normalization()
        test_csv_json_parity_and_boundary(tmp_dir)

    print("\nAll tests passed.")


if __name__ == "__main__":
    main()
