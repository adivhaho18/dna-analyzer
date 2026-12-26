#include "fasta.h"
#include "memtrack.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char *dup_str(const char *s) {
    size_t len = strlen(s);
    char *copy = (char *)mt_malloc(len + 1);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len + 1);
    return copy;
}

static void strip_eol(char *line) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        line[--len] = '\0';
    }
}

static int ensure_seq_cap(FastaRecord *rec, size_t needed) {
    if (needed <= rec->capacity) {
        return 1;
    }
    size_t new_cap = (rec->capacity == 0) ? 128 : rec->capacity * 2;
    while (new_cap < needed) {
        new_cap *= 2;
    }
    char *new_buf = (char *)mt_realloc(rec->seq, new_cap);
    if (!new_buf) {
        return 0;
    }
    rec->seq = new_buf;
    rec->capacity = new_cap;
    return 1;
}

FastaReader *fasta_open(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return NULL;
    }
    FastaReader *reader = (FastaReader *)mt_calloc(1, sizeof(FastaReader));
    if (!reader) {
        fclose(fp);
        return NULL;
    }
    reader->fp = fp;
    return reader;
}

int fasta_next(FastaReader *reader, FastaRecord *out_record) {
    if (!reader || !out_record || reader->eof_reached) {
        return 0;
    }

    memset(out_record, 0, sizeof(*out_record));
    int have_header = 0;

    if (reader->pending_header) {
        out_record->header = reader->pending_header;
        reader->pending_header = NULL;
        have_header = 1;
    }

    ssize_t nread;
    while ((nread = getline(&reader->line_buf, &reader->line_cap, reader->fp)) != -1) {
        (void)nread;
        strip_eol(reader->line_buf);
        if (reader->line_buf[0] == '\0') {
            continue;
        }
        if (reader->line_buf[0] == '>') {
            if (!have_header) {
                out_record->header = dup_str(reader->line_buf + 1);
                have_header = 1;
            } else {
                reader->pending_header = dup_str(reader->line_buf + 1);
                break;
            }
            continue;
        }
        if (!have_header) {
            continue;
        }
        for (const char *p = reader->line_buf; *p != '\0'; ++p) {
            unsigned char uc = (unsigned char)*p;
            if (isspace(uc)) {
                continue;
            }
            char c = (char)toupper(uc);
            if (c == 'A' || c == 'C' || c == 'G' || c == 'T') {
                if (!ensure_seq_cap(out_record, out_record->length + 2)) {
                    fasta_record_free(out_record);
                    return -1;
                }
                out_record->seq[out_record->length++] = c;
                out_record->seq[out_record->length] = '\0';
            } else {
                out_record->invalid_count++;
            }
        }
    }

    if (nread == -1) {
        reader->eof_reached = 1;
    }

    if (!have_header) {
        return 0;
    }
    if (!out_record->seq) {
        out_record->seq = dup_str("");
        out_record->capacity = 1;
    }
    return 1;
}

void fasta_record_free(FastaRecord *record) {
    if (!record) {
        return;
    }
    mt_free(record->header);
    mt_free(record->seq);
    memset(record, 0, sizeof(*record));
}

void fasta_close(FastaReader *reader) {
    if (!reader) {
        return;
    }
    if (reader->fp) {
        fclose(reader->fp);
    }
    free(reader->line_buf); /* allocated by POSIX getline() */
    mt_free(reader->pending_header);
    mt_free(reader);
}
