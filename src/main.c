/* SPDX-License-Identifier: MIT */
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "filter.h"
#include "level.h"
#include "source.h"

#ifndef LT_VERSION
#define LT_VERSION "unknown"
#endif

enum { OPT_COLOR = 256 };

static void usage(FILE *out)
{
	fputs(
"Usage: logtint [OPTION]... [FILE]...\n"
"Print log files with each line colored by its level, and filter them.\n"
"With no FILE, or when FILE is -, read standard input.\n"
"\n"
"  -f, --follow             keep reading as the files grow (like tail -f);\n"
"                           notices truncated and rotated files\n"
"  -n, --lines=N            start at the last N lines of each file\n"
"                           (default: the whole file, or 10 with --follow);\n"
"                           with --follow, pipes stream in full instead\n"
"  -e, --match=WORD         show only lines containing WORD; repeat to\n"
"                           show lines containing any of the words\n"
"  -x, --exclude=WORD       hide lines containing WORD; may be repeated\n"
"  -i, --ignore-case        match words or regular expressions regardless of case\n"
"  -E, --regex              treat -e and -x as POSIX extended regexes\n"
"  -l, --level=LEVEL        show only lines at LEVEL or more severe:\n"
"                           trace, debug, info, notice, warn, error, fatal\n"
"      --color[=WHEN]       color output: auto (default), always, never\n"
"  -s, --sleep-interval=S   with --follow, check files every S seconds\n"
"                           (default 0.25)\n"
"  -q, --quiet              never prefix lines with the file name\n"
"  -h, --help               show this help and exit\n"
"  -V, --version            show the version and exit\n"
"\n"
"With auto color, a non-empty NO_COLOR turns color off. Otherwise,\n"
"a non-empty FORCE_COLOR or a non-empty CLICOLOR_FORCE other than 0\n"
"turns it on, even in a pipe. By default, color needs a terminal and\n"
"TERM must not be dumb. --color=always and --color=never override this.\n", out);
}

static int parse_long(const char *s, long *out)
{
	char *end;
	long v;

	errno = 0;
	v = strtol(s, &end, 10);
	if (errno || end == s || *end != '\0' || v < 0)
		return -1;
	*out = v;
	return 0;
}

static int parse_interval(const char *s, struct timespec *ts)
{
	char *end;
	double v;

	errno = 0;
	v = strtod(s, &end);
	if (errno || end == s || *end != '\0' || !(v > 0.0) || v > 3600.0)
		return -1;
	ts->tv_sec = (time_t)v;
	ts->tv_nsec = (long)((v - (double)ts->tv_sec) * 1e9);
	return 0;
}

static int want_color(const char *when)
{
	const char *no_color, *force_color, *clicolor_force, *term;

	if (strcmp(when, "always") == 0)
		return 1;
	if (strcmp(when, "never") == 0)
		return 0;
	no_color = getenv("NO_COLOR");
	if (no_color && *no_color)
		return 0;
	force_color = getenv("FORCE_COLOR");
	clicolor_force = getenv("CLICOLOR_FORCE");
	if ((force_color && *force_color) ||
	    (clicolor_force && *clicolor_force && strcmp(clicolor_force, "0") != 0))
		return 1;
	term = getenv("TERM");
	if (term && strcmp(term, "dumb") == 0)
		return 0;
	return isatty(STDOUT_FILENO);
}

static int add_word(const char ***list, size_t *n, const char *word)
{
	const char **p = realloc(*list, (*n + 1) * sizeof(**list));

	if (!p)
		return -1;
	p[(*n)++] = word;
	*list = p;
	return 0;
}

static void sleep_for(const struct timespec *ts)
{
	struct timespec left = *ts;

	while (nanosleep(&left, &left) != 0 && errno == EINTR)
		;
}

int main(int argc, char **argv)
{
	static const struct option long_opts[] = {
		{ "follow",         no_argument,       NULL, 'f' },
		{ "lines",          required_argument, NULL, 'n' },
		{ "match",          required_argument, NULL, 'e' },
		{ "exclude",        required_argument, NULL, 'x' },
		{ "ignore-case",    no_argument,       NULL, 'i' },
		{ "regex",          no_argument,       NULL, 'E' },
		{ "level",          required_argument, NULL, 'l' },
		{ "color",          optional_argument, NULL, OPT_COLOR },
		{ "colour",         optional_argument, NULL, OPT_COLOR },
		{ "sleep-interval", required_argument, NULL, 's' },
		{ "quiet",          no_argument,       NULL, 'q' },
		{ "help",           no_argument,       NULL, 'h' },
		{ "version",        no_argument,       NULL, 'V' },
		{ NULL, 0, NULL, 0 }
	};
	struct lt_filter filter = { .min_level = LT_LEVEL_NONE };
	struct lt_output out;
	struct timespec interval = { 0, 250000000L };
	const char *color_when = "auto";
	struct lt_source *sources = NULL;
	size_t n_sources = 0, n_open = 0, i;
	int follow = 0, quiet = 0, status = 0, opt, have_stdin = 0;
	long lines = -1;

	while ((opt = getopt_long(argc, argv, "fn:e:x:iEl:s:qhV", long_opts,
				  NULL)) != -1) {
		switch (opt) {
		case 'f':
			follow = 1;
			break;
		case 'n':
			if (parse_long(optarg, &lines) != 0) {
				fprintf(stderr, "logtint: invalid number of lines: '%s'\n", optarg);
				status = 2;
				goto cleanup;
			}
			break;
		case 'e':
		case 'x':
			if (*optarg == '\0') {
				fprintf(stderr, "logtint: -%c needs a non-empty word\n", opt);
				status = 2;
				goto cleanup;
			}
			if ((opt == 'e' ? add_word(&filter.include, &filter.n_include, optarg)
					: add_word(&filter.exclude, &filter.n_exclude, optarg)) != 0) {
				perror("logtint");
				status = 2;
				goto cleanup;
			}
			break;
		case 'i':
			filter.ignore_case = 1;
			break;
		case 'E':
			filter.regex = 1;
			break;
		case 'l':
			if (lt_parse_level(optarg, &filter.min_level) != 0) {
				fprintf(stderr, "logtint: unknown level: '%s'\n", optarg);
				status = 2;
				goto cleanup;
			}
			break;
		case OPT_COLOR:
			color_when = optarg ? optarg : "always";
			if (strcmp(color_when, "auto") != 0 &&
			    strcmp(color_when, "always") != 0 &&
			    strcmp(color_when, "never") != 0) {
				fprintf(stderr, "logtint: --color must be auto, always or never\n");
				status = 2;
				goto cleanup;
			}
			break;
		case 's':
			if (parse_interval(optarg, &interval) != 0) {
				fprintf(stderr, "logtint: invalid sleep interval: '%s'\n", optarg);
				status = 2;
				goto cleanup;
			}
			break;
		case 'q':
			quiet = 1;
			break;
		case 'h':
			usage(stdout);
			goto cleanup;
		case 'V':
			printf("logtint %s\n", LT_VERSION);
			goto cleanup;
		default:
			usage(stderr);
			status = 2;
			goto cleanup;
		}
	}

	if (lt_filter_compile(&filter, stderr) != 0) {
		status = 2;
		goto cleanup;
	}

	if (follow && lines < 0)
		lines = 10;

	n_sources = optind < argc ? (size_t)(argc - optind) : 1;
	sources = calloc(n_sources, sizeof(*sources));
	if (!sources) {
		perror("logtint");
		status = 2;
		goto cleanup;
	}
	for (i = 0; i < n_sources; i++) {
		const char *path = optind < argc ? argv[optind + (int)i] : "-";

		if (strcmp(path, "-") == 0) {
			if (have_stdin) {
				fprintf(stderr, "logtint: standard input given more than once\n");
				status = 2;
				goto cleanup;
			}
			have_stdin = 1;
			path = NULL;
		}
		lt_source_init(&sources[i], path);
	}

	out.out = stdout;
	out.filter = &filter;
	out.color = want_color(color_when);
	out.show_prefix = n_sources > 1 && !quiet;

	for (i = 0; i < n_sources; i++) {
		struct lt_source *src = &sources[i];

		if (lt_source_open(src, lines) != 0) {
			fprintf(stderr, "logtint: %s: %s\n", src->label, strerror(errno));
			status = 1;
			continue;
		}
		n_open++;
		if (!follow) {
			if (lt_source_read(src, &out, 1) != 0) {
				fprintf(stderr, "logtint: %s: %s\n", src->label, strerror(errno));
				status = 1;
			}
			lt_source_flush(src, &out);
			lt_source_close(src);
		}
	}

	while (follow && n_open > 0) {
		int active = 0;

		for (i = 0; i < n_sources; i++) {
			struct lt_source *src = &sources[i];

			if (src->fd < 0)
				continue;
			if (lt_source_read(src, &out, 0) != 0) {
				fprintf(stderr, "logtint: %s: %s\n", src->label, strerror(errno));
				status = 1;
				lt_source_close(src);
				continue;
			}
			if (src->done) {
				lt_source_flush(src, &out);
				lt_source_close(src);
				continue;
			}
			lt_source_check(src, &out);
			active = 1;
		}
		if (fflush(stdout) != 0 || ferror(stdout)) {
			status = 1;
			break;
		}
		if (!active)
			break;
		sleep_for(&interval);
	}

cleanup:
	if (sources) {
		for (i = 0; i < n_sources; i++)
			lt_source_close(&sources[i]);
	}
	free(sources);
	lt_filter_free_regex(&filter);
	free(filter.include);
	free(filter.exclude);

	if (fflush(stdout) != 0 || ferror(stdout))
		return 1;
	return status;
}
