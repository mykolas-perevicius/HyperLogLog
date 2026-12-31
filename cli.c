#define _POSIX_C_SOURCE 200809L
#include "hll.h"
#include <getopt.h>
#include <math.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void fail(const char *message)
{
    fprintf(stderr, "hll: %s\n", message);
    exit(EXIT_FAILURE);
}

static void help(FILE *out)
{
    fputs("Count distinct lines or selected CSV/TSV fields. No data is uploaded.\n"
          "  hll count [options] [FILE|-]\n"
          "  hll overlap [options] A B             compare two inputs\n"
          "  hll overlap --column N --column-b M [FILE|-]  compare two columns\n"
          "  hll overlap --sketches A B           compare two saved sketches\n"
          "  hll merge [-o NEW] SKETCH ...        combine saved sketches\n\n"
          "Use - for stdin once. Omitted input defaults to stdin for count and two columns.\n"
          "Without --column, each line is a key. --column N selects a UTF-8 field\n"
          "starting at 1. Skip the first record and empty or absent values.\n"
          "  --no-header           count the first record too\n"
          "  --delimiter auto|comma|tab   override the first-row guess\n"
          "  --column-b M / --delimiter-b MODE    override B for two files\n"
          "  --compare             count only: compare with sort -u using temporary files\n"
          "  -p 6..16              precision for new sketches (default 12)\n"
          "  -o NEW                save sketch or union to a new file\n"
          "  -h, --help            show this help\n\n"
          "Examples: hll count --column 2 visits.csv\n"
          "          hll overlap --column 1 - yesterday.tsv\n"
          "Exit 0 success, 1 data or system error, 2 invalid usage.\n", out);
}

static void usage(void)
{
    help(stderr);
    exit(2);
}

/* Hand sort file descriptors rather than interpolating paths in a shell. */
static size_t exact_count(FILE *input)
{
    FILE *output = tmpfile();
    if (!output || fseek(input, 0, SEEK_SET)) fail("cannot prepare sort files");
    pid_t pid = fork();
    if (pid < 0) fail("cannot start sort");
    if (!pid) {
        if (dup2(fileno(input), STDIN_FILENO) < 0 ||
            dup2(fileno(output), STDOUT_FILENO) < 0 || setenv("LC_ALL", "C", 1))
            _exit(1);
        execlp("sort", "sort", "-u", (char *)NULL);
        _exit(1);
    }
    int status;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status) ||
        WEXITSTATUS(status) || fseek(output, 0, SEEK_SET)) fail("sort -u failed");
    size_t count = 0;
    int ch;
    while ((ch = fgetc(output)) != EOF) count += ch == '\n';
    if (ferror(output)) fail("cannot read sort output");
    fclose(output);
    return count;
}

static hll *count_lines(FILE *input, FILE *copy, unsigned p)
{
    hll *s = hll_create(p, 0);
    if (!s) fail("cannot allocate sketch");
    /* Match textarea newlines, including a final unterminated line. */
    bool cr = false, pending = false;
    uint64_t hash = HLL_FNV_START;
    int byte;
    while ((byte = fgetc(input)) != EOF) {
        bool skip = cr && byte == '\n';
        cr = byte == '\r';
        if (skip) continue;
        if (cr) byte = '\n';
        if (copy && fputc(byte, copy) == EOF) fail("cannot write sort input");
        pending = byte != '\n';
        if (pending) hash = hll_byte(hash, (uint8_t)byte);
        else {
            if (!hll_add_fnv(s, hash)) fail("cannot add line");
            hash = HLL_FNV_START;
        }
    }
    if (ferror(input)) fail("failed to read lines");
    if (pending) {
        if (!hll_add_fnv(s, hash)) fail("cannot add line");
        if (copy && fputc('\n', copy) == EOF) fail("cannot write sort input");
    }
    return s;
}

static hll *read_sketch(const char *path)
{
    FILE *in = fopen(path, "rb");
    if (!in) fail("cannot open sketch");
    uint8_t buf[HLL_MAX_SIZE + 1];
    size_t n = fread(buf, 1, sizeof buf, in);
    if (ferror(in)) fail("sketch read error");
    fclose(in);
    hll *s = hll_load(buf, n);
    if (!s) fail("invalid or damaged sketch");
    return s;
}

/* The first 64 KiB is the only lookahead, including on a pipe. */
static int guess(const uint8_t *bytes, size_t n)
{
    unsigned commas = 0, tabs = 0;
    bool quoted = false;
    for (size_t i = 0; i < n; ++i) {
        int c = bytes[i];
        if (c == '"') quoted = !quoted;
        if (quoted) continue;
        if (c == '\r' || c == '\n') break;
        commas += c == ',';
        tabs += c == '\t';
    }
    return tabs > commas ? '\t' : ',';
}

struct column {
    hll *sketch;
    unsigned index;
    FILE *copy;
    uint64_t hash;
    bool present, found;
};

static void emit(struct column *col, uint8_t byte)
{
    if (!col->present) col->hash = HLL_FNV_START;
    col->present = true;
    col->hash = hll_byte(col->hash, byte);
    /* Encode values so embedded newlines cannot split sort records. */
    if (col->copy && fprintf(col->copy, "%02x", (unsigned)byte) < 0)
        fail("cannot write sort input");
}

static void end_row(struct column *col, unsigned width)
{
    if (!col) return;
    if (width >= col->index) col->found = true;
    if (!col->present) return;
    if (!hll_add_fnv(col->sketch, col->hash)) fail("cannot add field");
    if (col->copy && fputc('\n', col->copy) == EOF) fail("cannot write sort input");
    col->present = false;
}

/* Reject overlong encodings, surrogate code points and values above U+10FFFF. */
struct utf8 { unsigned remaining, low, high; };

static void validate(struct utf8 *v, unsigned c)
{
    if (v->remaining) {
        if (c < v->low || c > v->high) fail("invalid UTF-8");
        --v->remaining;
        v->low = 128;
        v->high = 191;
    } else if (c >= 128) {
        if (c < 194 || c > 244) fail("invalid UTF-8");
        v->remaining = c < 224 ? 1 : c < 240 ? 2 : 3;
        v->low = c == 224 ? 160 : c == 240 ? 144 : 128;
        v->high = c == 237 ? 159 : c == 244 ? 143 : 191;
    }
}

static void columns(FILE *in, struct column *a, struct column *b, int sep, bool header)
{
    enum { START, PLAIN, QUOTED, CLOSED } state = START;
    struct utf8 utf = {0};
    uint8_t buf[65536];
    size_t n = fread(buf, 1, sizeof buf, in);
    size_t offset = n >= 3 && !memcmp(buf, "\xef\xbb\xbf", 3) ? 3 : 0;
    if (!sep) sep = guess(buf + offset, n - offset);
    unsigned field = 1;
    bool cr = false, pending = false;
    while (n) {
        for (size_t i = offset; i < n; ++i) {
            uint8_t c = buf[i];
            validate(&utf, c);
            bool skip = cr && c == '\n';
            cr = c == '\r';
            if (skip) continue;
            if (cr) c = '\n';
            pending = true;
            if (state == QUOTED) {
                if (c == '"') { state = CLOSED; continue; }
            } else if (c == sep || c == '\n') {
                if (c == sep) {
                    if (field == UINT32_MAX) fail("too many columns");
                    ++field;
                } else {
                    end_row(a, field);
                    end_row(b, field);
                    header = false;
                    field = 1;
                    pending = false;
                }
                state = START;
                continue;
            } else if (c == '"') {
                if (state == PLAIN) fail("quote inside unquoted field, check delimiter");
                bool escaped = state == CLOSED;
                state = QUOTED;
                if (!escaped) continue;
            } else {
                if (state == CLOSED) fail("unexpected text after quote, check delimiter");
                state = PLAIN;
            }
            if (!header) {
                if (field == a->index) emit(a, c);
                if (b && field == b->index) emit(b, c);
            }
        }
        offset = 0;
        n = fread(buf, 1, sizeof buf, in);
    }
    if (ferror(in)) fail("input read failed");
    if (utf.remaining) fail("truncated UTF-8");
    if (state == QUOTED) fail("unclosed quote");
    if (pending) { end_row(a, field); end_row(b, field); }
    if (!a->found || (b && !b->found)) fail("column not found, check --delimiter");
}

static int delimiter(const char *value)
{
    if (!strcmp(value, "auto")) return 0;
    if (!strcmp(value, "comma") || !strcmp(value, ",")) return ',';
    if (!strcmp(value, "tab") || !strcmp(value, "\t")) return '\t';
    usage();
    return 0;
}

static unsigned number(const char *value, unsigned min, unsigned max)
{
    char *end;
    errno = 0;
    unsigned long n = strtoul(value, &end, 10);
    if (errno || *value < '0' || *value > '9' || *end || n < min || n > max) usage();
    return (unsigned)n;
}

static hll *read_data(const char *path, unsigned p, FILE *copy, unsigned index,
                      struct column *second, int sep, bool header)
{
    FILE *in = !strcmp(path, "-") ? stdin : fopen(path, "rb");
    if (!in) fail("cannot open input");
    hll *s;
    if (index) {
        s = hll_create(p, 0);
        if (!s) fail("cannot allocate sketch");
        struct column first = {.sketch=s, .index=index, .copy=copy};
        columns(in, &first, second, sep, header);
    } else s = count_lines(in, copy, p);
    if (in != stdin) fclose(in);
    return s;
}

static void overlap(hll *a, hll *b)
{
    hll_comparison r;
    double se = hll_intersection_se(a, b);
    if (!isfinite(se) || !hll_compare(a, b, &r)) fail("incompatible or saturated sketches");
    double x = hll_estimate(a), y = hll_estimate(b);
    if (!hll_merge(a, b)) fail("cannot merge sketches");
    printf("A: %.0f\nB: %.0f\nUnion: %.0f\nIntersection: %.0f\n",
           x, y, hll_estimate(a), r.intersection);
    printf("Approximate 95%% range: %.0f to %.0f (paired jackknife)\n",
           floor(fmax(0, r.intersection - 1.96*se)), ceil(r.intersection + 1.96*se));
    if (floor(fmax(0, r.intersection - 1.96*se)) == 0)
        puts("Zero is plausible. Small overlaps can be lost in the counting error.");
    else if (r.intersection_uncertain) puts("Small overlap: relative error may be large.");
    hll_free(b);
}

int main(int argc, char **argv)
{
    if (argc < 2) usage();
    if (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) { help(stdout); return 0; }
    bool merge = !strcmp(argv[1], "merge"), pair = !strcmp(argv[1], "overlap");
    if (!merge && !pair && strcmp(argv[1], "count")) usage();
    bool compare = false, header = true, saved = false;
    const char *dest = NULL;
    unsigned p = 12, first = 0, second = 0;
    int sep = 0, sep2 = -1;
    bool has_sep = false, has_precision = false;
    const struct option options[] = {
        {"compare", no_argument, NULL, 'c'}, {"help", no_argument, NULL, 'h'},
        {"column", required_argument, NULL, 'n'}, {"column-b", required_argument, NULL, 'b'},
        {"delimiter", required_argument, NULL, 'd'}, {"delimiter-b", required_argument, NULL, 'D'},
        {"no-header", no_argument, NULL, 'H'}, {"sketches", no_argument, NULL, 's'}, {0}
    };
    optind = 2;
    int opt;
    while ((opt = getopt_long(argc, argv, "p:o:ch", options, NULL)) != -1) {
        if (opt == 'h') { help(stdout); return 0; }
        if (opt == 'o') dest = optarg;
        else if (merge) usage();
        else if (!pair && opt == 'c') compare = true;
        else if (opt == 'p') { p = number(optarg, 6, 16); has_precision = true; }
        else if (opt == 'n') first = number(optarg, 1, UINT32_MAX);
        else if (opt == 'd') { sep = delimiter(optarg); has_sep = true; }
        else if (opt == 'H') header = false;
        else if (pair && opt == 'b') second = number(optarg, 1, UINT32_MAX);
        else if (pair && opt == 'D') sep2 = delimiter(optarg);
        else if (pair && opt == 's') saved = true;
        else usage();
    }
    if (!first && (second || has_sep || !header || sep2 >= 0)) usage();
    hll *s;
    size_t exact = 0;
    int files = argc - optind;
    const char *path = files ? argv[optind] : "-";
    if (merge) {
        if (!files) usage();
        s = read_sketch(argv[optind++]);
        while (optind < argc) {
            hll *part = read_sketch(argv[optind++]);
            if (!hll_merge(s, part)) fail("merge failed: check precision and seed");
            hll_free(part);
        }
    } else if (pair) {
        hll *b;
        if (saved) {
            if (files != 2 || first || has_precision) usage();
            s = read_sketch(path);
            b = read_sketch(argv[optind+1]);
        } else if (files == 2) {
            const char *other = argv[optind+1];
            if (!strcmp(path, "-") && !strcmp(other, "-")) usage();
            s = read_data(path, p, NULL, first, NULL, sep, header);
            b = read_data(other, p, NULL, second ? second : first, NULL,
                          sep2 < 0 ? sep : sep2, header);
        } else {
            if (files > 1 || !second || sep2 >= 0) usage();
            b = hll_create(p, 0);
            if (!b) fail("cannot allocate sketch");
            struct column col = {.sketch=b, .index=second};
            s = read_data(path, p, NULL, first, &col, sep, header);
        }
        overlap(s, b);
    } else {
        if (files > 1) usage();
        FILE *copy = compare ? tmpfile() : NULL;
        if (compare && !copy) fail("cannot create sort input");
        s = read_data(path, p, copy, first, NULL, sep, header);
        if (copy) {
            exact = exact_count(copy);
            fclose(copy);
        }
    }
    if (dest) {
        uint8_t image[HLL_MAX_SIZE];
        size_t len = hll_size(s);
        FILE *out = fopen(dest, "wbx");
        if (!out) fail("cannot create new sketch (file already exists?)");
        if (!hll_save(s, image, len) || fwrite(image, 1, len, out) != len ||
            fclose(out)) fail("failed to save sketch");
    }
    double estimate = hll_estimate(s);
    if (!pair) printf("%.0f\n", estimate);
    if (compare)
        printf("sort -u: %zu, error: %+.2f%%\n", exact,
               exact ? 100 * (estimate / exact - 1) : 0.);
    hll_free(s);
    if (fflush(stdout) == EOF || ferror(stdout)) fail("cannot write output");
    return 0;
}
