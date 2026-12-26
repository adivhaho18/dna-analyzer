#include "report.h"

static const char *match_type_label(MatchType t) {
    switch (t) {
        case MATCH_EXACT_PALINDROME:  return "EXACT_PALINDROME";
        case MATCH_QUASI_PALINDROME:  return "QUASI_PALINDROME";
        case MATCH_PERMUTATION_SHIFT: return "PERMUTATION_SHIFT";
        default:                      return "UNKNOWN";
    }
}

void report_print_matches(FILE *stream, const MatchList *matches) {
    if (!stream || !matches) {
        return;
    }
    for (size_t i = 0; i < matches->count; ++i) {
        const PatternMatch *m = &matches->items[i];
        fprintf(stream, "[%s] record=%s pos=%zu len=%zu mismatches=%zu motif=%s\n",
                match_type_label(m->type),
                m->record_header ? m->record_header : "unknown",
                m->position, m->length, m->mismatches,
                m->motif ? m->motif : "");
    }
}

void report_print_summary(FILE *stream, size_t record_count,
                          size_t total_bases, size_t total_invalid,
                          const MatchList *matches, const MemStats *mem) {
    if (!stream) {
        return;
    }
    fprintf(stream, "Summary: records=%zu bases=%zu invalid_skipped=%zu matches=%zu\n",
            record_count, total_bases, total_invalid, matches ? matches->count : 0);
    if (total_bases == 0) {
        fprintf(stream, "Note: empty sequence (0 valid bases)\n");
    }
    if (mem) {
        fprintf(stream, "Memory: peak=%zu bytes current=%zu bytes allocs=%zu frees=%zu\n",
                mem->peak_bytes, mem->current_bytes, mem->alloc_count, mem->free_count);
    }
}
