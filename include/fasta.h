#ifndef FASTA_H
#define FASTA_H

#include <stddef.h>
#include <stdio.h>

typedef struct {
    char  *header;
    char  *seq;
    size_t length;
    size_t capacity;
    size_t invalid_count;
} FastaRecord;

typedef struct {
    FILE  *fp;
    char  *line_buf;
    size_t line_cap;
    char  *pending_header;
    int    eof_reached;
} FastaReader;

FastaReader *fasta_open(const char *path);
int          fasta_next(FastaReader *reader, FastaRecord *out_record);
void         fasta_record_free(FastaRecord *record);
void         fasta_close(FastaReader *reader);

#endif /* FASTA_H */
