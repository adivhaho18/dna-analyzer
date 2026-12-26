#ifndef REPORT_H
#define REPORT_H

#include "memtrack.h"
#include "patterns.h"
#include <stdio.h>

void report_print_matches(FILE *stream, const MatchList *matches);
void report_print_summary(FILE *stream, size_t record_count,
                          size_t total_bases, size_t total_invalid,
                          const MatchList *matches, const MemStats *mem);

#endif /* REPORT_H */
