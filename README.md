# dna-analyzer

A modular C11 command-line DNA sequence analyzer built for Linux/Android (Termux). It streams FASTA records, detects exact and quasi-palindromes, checks permutation/cyclic structural shifts across records, and tracks heap allocations internally.

## Features
- **Streaming FASTA parser** (`src/fasta.c`): Handles multi-record files, lowercase/whitespace normalization, and skips invalid/ambiguous bases with warnings.
- **Motif & structural analysis** (`src/patterns.c`):
  - Exact palindromes (default length 6–12)
  - Quasi-palindromes with configurable mismatch tolerance (`--max-mismatch`)
  - Cyclic/permutation shift detection across paired records (`--detect-perm`)
- **Memory safety** (`src/memtrack.c`): Custom allocation wrapper tracking peak/current bytes, allocs, and frees.
- **Reporting** (`src/report.c`): Structured match output plus record, base, invalid-base, and memory summaries.

## Project Structure
```text
dna-analyzer/
├── include/          # Module headers (fasta.h, memtrack.h, patterns.h, report.h)
├── src/              # C11 implementation files + main.c
├── tests/
│   └── run_tests.sh  # 7 functional test cases (fixtures generated on run)
├── Makefile
└── README.md
```

## Build

Standard optimized build (`-std=c11 -Wall -Wextra -Wpedantic -O2`):
```bash
make
```

Sanitized debug build with ASan/UBSan:
```bash
make clean && make SANITIZE=1
```

Clean build artifacts:
```bash
make clean
```

## Usage
```bash
./dna_analyzer <fasta_file> [--max-mismatch N] [--detect-perm]
```

**Examples:**
```bash
./dna_analyzer tests/data/tc1_exact.fasta
./dna_analyzer tests/data/tc2_quasi.fasta --max-mismatch 1
./dna_analyzer tests/data/tc3_perm.fasta --detect-perm
```

## Tests
```bash
make test
make clean && make SANITIZE=1 test
```
