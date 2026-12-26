#ifndef PATTERNS_H
#define PATTERNS_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    MATCH_EXACT_PALINDROME = 0,
    MATCH_QUASI_PALINDROME,
    MATCH_PERMUTATION_SHIFT
} MatchType;

typedef struct {
    MatchType type;
    size_t    position;
    size_t    length;
    size_t    mismatches;
    char     *motif;
    char     *record_header;
} PatternMatch;

typedef struct {
    PatternMatch *items;
    size_t        count;
    size_t        capacity;
} MatchList;

typedef struct {
    size_t min_len;
    size_t max_len;
    size_t max_mismatch;
    int    detect_perm;
} AnalyzerConfig;

void match_list_init(MatchList *list);
int  match_list_push(MatchList *list, PatternMatch match);
void match_list_free(MatchList *list);

char base_complement(char c);
int  find_palindromes(const char *header, const char *seq, size_t len,
                      const AnalyzerConfig *cfg, MatchList *out);
int  find_permutations(const char *ref_header, const char *ref_seq, size_t ref_len,
                       const char *mut_header, const char *mut_seq, size_t mut_len,
                       MatchList *out);

#endif /* PATTERNS_H */
