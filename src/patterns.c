#include "patterns.h"
#include "memtrack.h"
#include <string.h>

static char *dup_slice(const char *s, size_t len) {
    char *copy = (char *)mt_malloc(len + 1);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

static char *dup_cstr(const char *s) {
    return dup_slice(s ? s : "", s ? strlen(s) : 0);
}

void match_list_init(MatchList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

int match_list_push(MatchList *list, PatternMatch match) {
    if (list->count == list->capacity) {
        size_t new_cap = (list->capacity == 0) ? 16 : list->capacity * 2;
        PatternMatch *new_items = (PatternMatch *)mt_realloc(
            list->items, new_cap * sizeof(PatternMatch));
        if (!new_items) {
            return 0;
        }
        list->items = new_items;
        list->capacity = new_cap;
    }
    list->items[list->count++] = match;
    return 1;
}

void match_list_free(MatchList *list) {
    if (!list) {
        return;
    }
    for (size_t i = 0; i < list->count; ++i) {
        mt_free(list->items[i].motif);
        mt_free(list->items[i].record_header);
    }
    mt_free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

char base_complement(char c) {
    switch (c) {
        case 'A': return 'T';
        case 'T': return 'A';
        case 'C': return 'G';
        case 'G': return 'C';
        default:  return 'N';
    }
}

int find_palindromes(const char *header, const char *seq, size_t len,
                     const AnalyzerConfig *cfg, MatchList *out) {
    if (!seq || !cfg || !out || len < cfg->min_len) {
        return 0;
    }

    size_t min_l = cfg->min_len;
    size_t max_l = (cfg->max_len < len) ? cfg->max_len : len;
    int found = 0;

    for (size_t k = min_l; k <= max_l; ++k) {
        if (k % 2 != 0) {
            continue;
        }
        for (size_t i = 0; i + k <= len; ++i) {
            size_t mismatches = 0;
            for (size_t j = 0; j < k / 2; ++j) {
                char left = seq[i + j];
                char right_comp = base_complement(seq[i + k - 1 - j]);
                if (left != right_comp) {
                    mismatches++;
                    if (mismatches > cfg->max_mismatch) {
                        break;
                    }
                }
            }
            if (mismatches <= cfg->max_mismatch) {
                PatternMatch m;
                m.type = (mismatches == 0) ? MATCH_EXACT_PALINDROME : MATCH_QUASI_PALINDROME;
                m.position = i;
                m.length = k;
                m.mismatches = mismatches;
                m.motif = dup_slice(seq + i, k);
                m.record_header = dup_cstr(header);
                if (!match_list_push(out, m)) {
                    mt_free(m.motif);
                    mt_free(m.record_header);
                    return -1;
                }
                found++;
            }
        }
    }
    return found;
}

int find_permutations(const char *ref_header, const char *ref_seq, size_t ref_len,
                      const char *mut_header, const char *mut_seq, size_t mut_len,
                      MatchList *out) {
    (void)ref_header;
    if (!ref_seq || !mut_seq || !out || ref_len == 0 || ref_len != mut_len) {
        return 0;
    }
    if (memcmp(ref_seq, mut_seq, ref_len) == 0) {
        return 0;
    }

    size_t ref_counts[4] = {0};
    size_t mut_counts[4] = {0};
    for (size_t i = 0; i < ref_len; ++i) {
        switch (ref_seq[i]) {
            case 'A': ref_counts[0]++; break;
            case 'C': ref_counts[1]++; break;
            case 'G': ref_counts[2]++; break;
            case 'T': ref_counts[3]++; break;
            default: break;
        }
        switch (mut_seq[i]) {
            case 'A': mut_counts[0]++; break;
            case 'C': mut_counts[1]++; break;
            case 'G': mut_counts[2]++; break;
            case 'T': mut_counts[3]++; break;
            default: break;
        }
    }

    if (memcmp(ref_counts, mut_counts, sizeof(ref_counts)) != 0) {
        return 0;
    }

    size_t shift_pos = 0;
    for (size_t shift = 1; shift < ref_len; ++shift) {
        int is_cyclic = 1;
        for (size_t i = 0; i < ref_len; ++i) {
            if (ref_seq[(i + shift) % ref_len] != mut_seq[i]) {
                is_cyclic = 0;
                break;
            }
        }
        if (is_cyclic) {
            shift_pos = shift;
            break;
        }
    }

    PatternMatch m;
    m.type = MATCH_PERMUTATION_SHIFT;
    m.position = shift_pos;
    m.length = mut_len;
    m.mismatches = 0;
    m.motif = dup_slice(mut_seq, mut_len);
    m.record_header = dup_cstr(mut_header);
    if (!match_list_push(out, m)) {
        mt_free(m.motif);
        mt_free(m.record_header);
        return -1;
    }
    return 1;
}
