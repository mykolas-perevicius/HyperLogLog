#define _POSIX_C_SOURCE 200809L
#include "hll.h"
#include <getopt.h>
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

static void usage(void)
{
    fail("usage: hll count [-p 6..16] [--compare] [-o NEW] [FILE|-]\n"
         "       hll merge [-o NEW] SKETCH [SKETCH ...]");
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
    char *line = NULL;
    size_t capacity = 0;
    ssize_t n;
    while ((n = getline(&line, &capacity, input)) >= 0) {
        if (line[n-1] == '\n') --n;
        if (!hll_add(s, line, (size_t)n)) fail("cannot add line");
        if (copy && (fwrite(line, 1, (size_t)n, copy) != (size_t)n ||
                     fputc('\n', copy) == EOF)) fail("cannot write sort input");
    }
    if (!feof(input) || ferror(input)) fail("failed to read lines");
    free(line);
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

int main(int argc, char **argv)
{
    if (argc < 2) usage();
    bool merge = !strcmp(argv[1], "merge"), compare = false;
    if (!merge && strcmp(argv[1], "count")) usage();
    const char *dest = NULL;
    unsigned p = 12;
    const struct option options[] = {{"compare", no_argument, NULL, 'c'}, {0}};
    optind = 2;
    int opt;
    while ((opt = getopt_long(argc, argv, "p:o:c", options, NULL)) != -1) {
        if (opt == 'o') dest = optarg;
        else if (!merge && opt == 'c') compare = true;
        else if (!merge && opt == 'p') {
            char *end;
            long value = strtol(optarg, &end, 10);
            if (*end || value < 6 || value > 16) usage();
            p = (unsigned)value;
        } else usage();
    }
    hll *s;
    size_t exact = 0;
    if (merge) {
        if (optind == argc) usage();
        s = read_sketch(argv[optind++]);
        while (optind < argc) {
            hll *part = read_sketch(argv[optind++]);
            if (!hll_merge(s, part)) fail("merge failed: check precision and seed");
            hll_free(part);
        }
    } else {
        if (argc - optind > 1) usage();
        FILE *input = optind == argc || !strcmp(argv[optind], "-")
            ? stdin : fopen(argv[optind], "rb");
        if (!input) fail("cannot open input");
        FILE *copy = compare ? tmpfile() : NULL;
        if (compare && !copy) fail("cannot create sort input");
        s = count_lines(input, copy, p);
        if (input != stdin) fclose(input);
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
    printf("%.0f\n", estimate);
    if (compare)
        printf("sort -u: %zu, error: %+.2f%%\n", exact,
               exact ? 100 * (estimate / exact - 1) : 0.);
    hll_free(s);
    return 0;
}
