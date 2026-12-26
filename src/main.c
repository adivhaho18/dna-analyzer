#include "fasta.h"
#include "memtrack.h"
#include "patterns.h"
#include "report.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *prog) {
    fprintf(stderr, "Usage: %s <fasta_file> [--max-mismatch N] [--detect-perm]\n", prog);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const char *fasta_path = argv[1];
    AnalyzerConfig cfg = {
        .min_len = 6,
        .max_len = 12,
        .max_mismatch = 0,
        .detect_perm = 0
    };

    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--max-mismatch") == 0 && i + 1 < argc) {
            cfg.max_mismatch = (size_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--detect-perm") == 0) {
            cfg.detect_perm = 1;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    FastaReader *reader = fasta_open(fasta_path);
    if (!reader) {
        fprintf(stderr, "Error: could not open FASTA file '%s'\n", fasta_path);
        return 1;
    }

    MatchList matches;
    match_list_init(&matches);

    FastaRecord rec;
    FastaRecord prev_rec = {0};
    int has_prev = 0;

    size_t record_count = 0;
    size_t total_bases = 0;
    size_t total_invalid = 0;

    while (fasta_next(reader, &rec) == 1) {
        record_count++;
        total_bases += rec.length;
        total_invalid += rec.invalid_count;

        if (rec.invalid_count > 0) {
            fprintf(stderr, "Warning: skipped %zu invalid base(s) in record '%s'\n",
                    rec.invalid_count, rec.header ? rec.header : "unknown");
        }

        find_palindromes(rec.header, rec.seq, rec.length, &cfg, &matches);

        if (cfg.detect_perm) {
            if (!has_prev) {
                prev_rec = rec;
                has_prev = 1;
                continue;
            }
            find_permutations(prev_rec.header, prev_rec.seq, prev_rec.length,
                              rec.header, rec.seq, rec.length, &matches);
        }

        fasta_record_free(&rec);
    }

    if (has_prev) {
        fasta_record_free(&prev_rec);
    }
    fasta_close(reader);

    report_print_matches(stdout, &matches);
    match_list_free(&matches);

    MemStats stats = mt_get_stats();
    report_print_summary(stdout, record_count, total_bases, total_invalid, &matches, &stats);
    return 0;
}
