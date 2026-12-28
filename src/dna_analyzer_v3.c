#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHUNK_SIZE 65536
#define OVERLAP_SIZE 1024
#define MIN_PALINDROME_LEN 4
#define INITIAL_MATCH_CAPACITY 64

typedef enum {
    MATCH_EXACT = 0,
    MATCH_QUASI = 1
} MatchType;

typedef enum {
    INPUT_NONE = 0,
    INPUT_FILE = 1,
    INPUT_STRING = 2
} InputMode;

typedef enum {
    FORMAT_NONE = 0,
    FORMAT_CSV = 1,
    FORMAT_JSON = 2
} OutputFormat;

typedef struct {
    size_t start;
    size_t end;
    MatchType type;
} Match;

typedef struct {
    Match *items;
    size_t count;
    size_t capacity;
} MatchList;

typedef struct {
    FILE *fp;
    char *raw;
    size_t raw_pos;
    size_t raw_len;
    size_t valid_pos;
} SeqReader;

typedef struct {
    InputMode input_mode;
    const char *input_path;
    const char *input_seq;
    OutputFormat format;
    const char *output_path;
} CliConfig;

/* Shared normalization rule:
 * Returns:  1 if valid base (stored uppercased in *out)
 *           0 if whitespace (skip)
 *          -1 if invalid character
 */
static int normalize_base(char c, char *out) {
    if (isspace((unsigned char)c)) {
        return 0;
    }
    char u = (char)toupper((unsigned char)c);
    if (u == 'A' || u == 'C' || u == 'T' || u == 'G') {
        *out = u;
        return 1;
    }
    return -1;
}

static void print_usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n"
        "  Terminal mode: %s -s <dna_sequence>\n"
        "  File mode:     %s -f <input_file> (--csv | --json) [-o <output_file>]\n\n"
        "Rules:\n"
        "  - Pass exactly one input mode: -f OR -s\n"
        "  - Terminal mode (-s) prints compact matches to stdout (cannot use --csv, --json, or -o)\n"
        "  - File mode (-f) requires exactly one format flag: --csv OR --json\n",
        prog, prog
    );
}

static bool parse_cli(int argc, char *argv[], CliConfig *cfg) {
    cfg->input_mode = INPUT_NONE;
    cfg->input_path = NULL;
    cfg->input_seq = NULL;
    cfg->format = FORMAT_NONE;
    cfg->output_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: -f requires a file path.\n\n");
                return false;
            }
            if (cfg->input_mode == INPUT_STRING) {
                fprintf(stderr, "Error: Cannot pass both -f and -s at the same time.\n\n");
                return false;
            }
            if (cfg->input_mode == INPUT_FILE) {
                fprintf(stderr, "Error: -f specified more than once.\n\n");
                return false;
            }
            cfg->input_mode = INPUT_FILE;
            cfg->input_path = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: -s requires a DNA sequence string.\n\n");
                return false;
            }
            if (cfg->input_mode == INPUT_FILE) {
                fprintf(stderr, "Error: Cannot pass both -f and -s at the same time.\n\n");
                return false;
            }
            if (cfg->input_mode == INPUT_STRING) {
                fprintf(stderr, "Error: -s specified more than once.\n\n");
                return false;
            }
            cfg->input_mode = INPUT_STRING;
            cfg->input_seq = argv[++i];
        } else if (strcmp(argv[i], "--csv") == 0) {
            if (cfg->format == FORMAT_JSON) {
                fprintf(stderr, "Error: Cannot pass both --csv and --json at the same time.\n\n");
                return false;
            }
            cfg->format = FORMAT_CSV;
        } else if (strcmp(argv[i], "--json") == 0) {
            if (cfg->format == FORMAT_CSV) {
                fprintf(stderr, "Error: Cannot pass both --csv and --json at the same time.\n\n");
                return false;
            }
            cfg->format = FORMAT_JSON;
        } else if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: -o requires an output file path.\n\n");
                return false;
            }
            if (cfg->output_path != NULL) {
                fprintf(stderr, "Error: -o specified more than once.\n\n");
                return false;
            }
            cfg->output_path = argv[++i];
        } else {
            fprintf(stderr, "Error: Unknown or unexpected argument '%s'.\n\n", argv[i]);
            return false;
        }
    }

    if (cfg->input_mode == INPUT_NONE) {
        fprintf(stderr, "Error: You must specify an input mode (-f or -s).\n\n");
        return false;
    }

    if (cfg->input_mode == INPUT_STRING) {
        if (cfg->format != FORMAT_NONE || cfg->output_path != NULL) {
            fprintf(stderr, "Error: Terminal mode (-s) cannot be combined with --csv, --json, or -o.\n\n");
            return false;
        }
    } else if (cfg->input_mode == INPUT_FILE) {
        if (cfg->format == FORMAT_NONE) {
            fprintf(stderr, "Error: File mode (-f) requires either --csv or --json.\n\n");
            return false;
        }
    }

    return true;
}

static bool match_list_init(MatchList *list) {
    list->items = malloc(INITIAL_MATCH_CAPACITY * sizeof(Match));
    if (!list->items) {
        return false;
    }
    list->count = 0;
    list->capacity = INITIAL_MATCH_CAPACITY;
    return true;
}

static bool match_list_push(MatchList *list, size_t start, size_t end, MatchType type) {
    if (list->count == list->capacity) {
        size_t new_cap = list->capacity + (list->capacity / 2);
        if (new_cap <= list->capacity) {
            new_cap = list->capacity + 1;
        }
        Match *tmp = realloc(list->items, new_cap * sizeof(Match));
        if (!tmp) {
            return false;
        }
        list->items = tmp;
        list->capacity = new_cap;
    }
    list->items[list->count].start = start;
    list->items[list->count].end = end;
    list->items[list->count].type = type;
    list->count++;
    return true;
}

static void match_list_free(MatchList *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

static int compare_matches(const void *a, const void *b) {
    const Match *ma = (const Match *)a;
    const Match *mb = (const Match *)b;
    if (ma->start < mb->start) return -1;
    if (ma->start > mb->start) return 1;
    if (ma->end < mb->end) return -1;
    if (ma->end > mb->end) return 1;
    return (int)ma->type - (int)mb->type;
}

static bool expand_from_center(
    const char *buf,
    size_t buf_len,
    size_t base_offset,
    size_t left,
    size_t right,
    size_t min_center_abs,
    MatchList *matches
) {
    int mismatches = 0;
    bool found_exact = false;
    size_t exact_l = 0, exact_r = 0;
    bool found_quasi = false;
    size_t quasi_l = 0, quasi_r = 0;

    while (left < buf_len && right < buf_len) {
        if (buf[left] != buf[right]) {
            mismatches++;
            if (mismatches > 1) {
                break;
            }
        }
        size_t len = right - left + 1;
        if (len >= MIN_PALINDROME_LEN) {
            if (mismatches == 0) {
                exact_l = left;
                exact_r = right;
                found_exact = true;
            } else {
                quasi_l = left;
                quasi_r = right;
                found_quasi = true;
            }
        }
        if (left == 0) {
            break;
        }
        left--;
        right++;
    }

    if (found_exact) {
        size_t abs_start = base_offset + exact_l;
        size_t abs_end = base_offset + exact_r;
        size_t center_abs = (abs_start + abs_end) / 2;
        if (center_abs >= min_center_abs) {
            if (!match_list_push(matches, abs_start, abs_end, MATCH_EXACT)) {
                return false;
            }
        }
    }
    if (found_quasi) {
        size_t abs_start = base_offset + quasi_l;
        size_t abs_end = base_offset + quasi_r;
        size_t center_abs = (abs_start + abs_end) / 2;
        if (center_abs >= min_center_abs) {
            if (!match_list_push(matches, abs_start, abs_end, MATCH_QUASI)) {
                return false;
            }
        }
    }
    return true;
}

static bool scan_buffer(
    const char *buf,
    size_t buf_len,
    size_t base_offset,
    size_t min_center_abs,
    MatchList *matches
) {
    for (size_t i = 0; i < buf_len; i++) {
        if (i > 0 && i + 1 < buf_len) {
            if (!expand_from_center(buf, buf_len, base_offset, i - 1, i + 1, min_center_abs, matches)) {
                return false;
            }
        }
        if (i + 1 < buf_len) {
            if (!expand_from_center(buf, buf_len, base_offset, i, i + 1, min_center_abs, matches)) {
                return false;
            }
        }
    }
    return true;
}

static int seq_reader_next(SeqReader *r) {
    while (true) {
        if (r->raw_pos >= r->raw_len) {
            r->raw_len = fread(r->raw, 1, CHUNK_SIZE, r->fp);
            r->raw_pos = 0;
            if (r->raw_len == 0) {
                return EOF;
            }
        }
        char out_c = 0;
        int status = normalize_base(r->raw[r->raw_pos++], &out_c);
        if (status == 0) {
            continue;
        }
        if (status < 0) {
            return EOF;
        }
        r->valid_pos++;
        return (unsigned char)out_c;
    }
}

static void write_compact(FILE *out, const char *norm_seq, MatchList *matches) {
    if (matches->count > 1) {
        qsort(matches->items, matches->count, sizeof(Match), compare_matches);
    }
    for (size_t i = 0; i < matches->count; i++) {
        const Match *m = &matches->items[i];
        size_t len = m->end - m->start + 1;
        const char *type_str = (m->type == MATCH_EXACT) ? "palindrome" : "quasi-palindrome";
        fprintf(out, "[%zu..%zu] (len %zu) %s: ", m->start, m->end, len, type_str);
        fwrite(norm_seq + m->start, 1, len, out);
        fputc('\n', out);
    }
}

static bool write_structured(FILE *in, FILE *out, MatchList *matches, OutputFormat format) {
    size_t exact_count = 0;
    size_t quasi_count = 0;
    size_t max_len = 0;

    for (size_t i = 0; i < matches->count; i++) {
        if (matches->items[i].type == MATCH_EXACT) {
            exact_count++;
        } else {
            quasi_count++;
        }
        size_t len = matches->items[i].end - matches->items[i].start + 1;
        if (len > max_len) {
            max_len = len;
        }
    }

    if (matches->count > 1) {
        qsort(matches->items, matches->count, sizeof(Match), compare_matches);
    }

    size_t win_cap = (max_len > 0) ? max_len * 2 : 64;
    if (win_cap < CHUNK_SIZE) {
        win_cap = CHUNK_SIZE;
    }

    char *raw = malloc(CHUNK_SIZE);
    char *win = malloc(win_cap);
    if (!raw || !win) {
        free(raw);
        free(win);
        return false;
    }

    if (fseek(in, 0, SEEK_SET) != 0) {
        free(raw);
        free(win);
        return false;
    }

    SeqReader reader = { in, raw, 0, 0, 0 };
    size_t win_start = 0;
    size_t win_len = 0;

    if (format == FORMAT_JSON) {
        fprintf(out, "{\n");
        fprintf(out, "  \"total_matches\": %zu,\n", matches->count);
        fprintf(out, "  \"palindrome_count\": %zu,\n", exact_count);
        fprintf(out, "  \"quasi_palindrome_count\": %zu,\n", quasi_count);
        fprintf(out, "  \"matches\": [\n");
    } else {
        fprintf(out, "start,end,length,type,sequence\n");
    }

    for (size_t i = 0; i < matches->count; i++) {
        const Match *m = &matches->items[i];
        size_t len = m->end - m->start + 1;

        while (win_start + win_len <= m->end) {
            if (win_len == win_cap) {
                size_t drop = win_cap / 2;
                if (m->start > win_start && drop > (m->start - win_start)) {
                    drop = m->start - win_start;
                }
                if (drop == 0) {
                    drop = 1;
                }
                memmove(win, win + drop, win_len - drop);
                win_start += drop;
                win_len -= drop;
            }
            int ch = seq_reader_next(&reader);
            if (ch == EOF) {
                break;
            }
            win[win_len++] = (char)ch;
        }

        const char *type_str = (m->type == MATCH_EXACT) ? "palindrome" : "quasi-palindrome";
        if (format == FORMAT_JSON) {
            fprintf(out, "    {\"start\": %zu, \"end\": %zu, \"length\": %zu, \"type\": \"%s\", \"sequence\": \"",
                    m->start, m->end, len, type_str);
            if (m->start >= win_start && (m->end - win_start) < win_len) {
                fwrite(win + (m->start - win_start), 1, len, out);
            }
            fprintf(out, "\"}%s\n", (i + 1 < matches->count) ? "," : "");
        } else {
            fprintf(out, "%zu,%zu,%zu,%s,", m->start, m->end, len, type_str);
            if (m->start >= win_start && (m->end - win_start) < win_len) {
                fwrite(win + (m->start - win_start), 1, len, out);
            }
            fputc('\n', out);
        }
    }

    if (format == FORMAT_JSON) {
        fprintf(out, "  ]\n");
        fprintf(out, "}\n");
    }

    free(raw);
    free(win);
    return true;
}

static int run_string_mode(const CliConfig *cfg) {
    size_t raw_len = strlen(cfg->input_seq);
    char *norm = malloc(raw_len + 1);
    if (!norm) {
        fprintf(stderr, "Out of memory\n");
        return EXIT_FAILURE;
    }

    size_t norm_len = 0;
    for (size_t i = 0; i < raw_len; i++) {
        char base = 0;
        int status = normalize_base(cfg->input_seq[i], &base);
        if (status == 0) {
            continue;
        }
        if (status < 0) {
            fprintf(stderr, "Invalid base '%c' encountered in input string\n", cfg->input_seq[i]);
            free(norm);
            return EXIT_FAILURE;
        }
        norm[norm_len++] = base;
    }
    norm[norm_len] = '\0';

    MatchList matches;
    if (!match_list_init(&matches)) {
        fprintf(stderr, "Out of memory\n");
        free(norm);
        return EXIT_FAILURE;
    }

    if (norm_len > 0 && !scan_buffer(norm, norm_len, 0, 0, &matches)) {
        fprintf(stderr, "Out of memory while recording matches\n");
        match_list_free(&matches);
        free(norm);
        return EXIT_FAILURE;
    }

    write_compact(stdout, norm, &matches);

    match_list_free(&matches);
    free(norm);
    return EXIT_SUCCESS;
}

static int run_file_mode(const CliConfig *cfg) {
    FILE *in = fopen(cfg->input_path, "r");
    if (!in) {
        perror("Failed to open input file");
        return EXIT_FAILURE;
    }

    MatchList matches;
    if (!match_list_init(&matches)) {
        fprintf(stderr, "Out of memory\n");
        fclose(in);
        return EXIT_FAILURE;
    }

    char *raw = malloc(CHUNK_SIZE);
    char *buf = malloc(CHUNK_SIZE + OVERLAP_SIZE);
    if (!raw || !buf) {
        fprintf(stderr, "Out of memory\n");
        free(raw);
        free(buf);
        match_list_free(&matches);
        fclose(in);
        return EXIT_FAILURE;
    }

    size_t buf_len = 0;
    size_t base_offset = 0;
    size_t min_center_abs = 0;
    size_t nread;

    while ((nread = fread(raw, 1, CHUNK_SIZE, in)) > 0) {
        for (size_t i = 0; i < nread; i++) {
            char base = 0;
            int status = normalize_base(raw[i], &base);
            if (status == 0) {
                continue;
            }
            if (status < 0) {
                fprintf(stderr, "Invalid base '%c' encountered in input\n", raw[i]);
                free(raw);
                free(buf);
                match_list_free(&matches);
                fclose(in);
                return EXIT_FAILURE;
            }
            buf[buf_len++] = base;

            if (buf_len == CHUNK_SIZE + OVERLAP_SIZE) {
                if (!scan_buffer(buf, buf_len, base_offset, min_center_abs, &matches)) {
                    fprintf(stderr, "Out of memory while recording matches\n");
                    free(raw);
                    free(buf);
                    match_list_free(&matches);
                    fclose(in);
                    return EXIT_FAILURE;
                }
                size_t shift = buf_len - OVERLAP_SIZE;
                memmove(buf, buf + shift, OVERLAP_SIZE);
                base_offset += shift;
                min_center_abs = base_offset + (OVERLAP_SIZE / 2);
                buf_len = OVERLAP_SIZE;
            }
        }
    }

    if (buf_len > 0) {
        if (!scan_buffer(buf, buf_len, base_offset, min_center_abs, &matches)) {
            fprintf(stderr, "Out of memory while recording matches\n");
            free(raw);
            free(buf);
            match_list_free(&matches);
            fclose(in);
            return EXIT_FAILURE;
        }
    }

    free(raw);
    free(buf);

    FILE *out = stdout;
    if (cfg->output_path) {
        out = fopen(cfg->output_path, "w");
        if (!out) {
            perror("Failed to open output file");
            fclose(in);
            match_list_free(&matches);
            return EXIT_FAILURE;
        }
    }

    bool ok = write_structured(in, out, &matches, cfg->format);

    if (cfg->output_path) {
        fclose(out);
    }

    fclose(in);
    match_list_free(&matches);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char *argv[]) {
    CliConfig cfg;
    if (!parse_cli(argc, argv, &cfg)) {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    if (cfg.input_mode == INPUT_STRING) {
        return run_string_mode(&cfg);
    }
    return run_file_mode(&cfg);
}
