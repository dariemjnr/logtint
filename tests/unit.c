/* SPDX-License-Identifier: MIT */
/* Unit tests for logtint. Run with `make test`. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "filter.h"
#include "level.h"
#include "output.h"
#include "source.h"

static int failures;
static int checks;

#define CHECK(cond)                                                          \
	do {                                                                 \
		checks++;                                                    \
		if (!(cond)) {                                               \
			failures++;                                          \
			fprintf(stderr, "%s:%d: check failed: %s\n",         \
				__FILE__, __LINE__, #cond);                  \
		}                                                            \
	} while (0)

static enum lt_level level_of(const char *s)
{
	return lt_detect_level(s, strlen(s));
}

static void test_detect_level(void)
{
	CHECK(level_of("2026-12-15 09:00:01 ERROR disk full") == LT_LEVEL_ERROR);
	CHECK(level_of("[WARN] slow query") == LT_LEVEL_WARN);
	CHECK(level_of("level=warning msg=\"retrying\"") == LT_LEVEL_WARN);
	CHECK(level_of("I: info: starting") == LT_LEVEL_INFO);
	CHECK(level_of("<debug> cache miss") == LT_LEVEL_DEBUG);
	CHECK(level_of("TRACE enter foo()") == LT_LEVEL_TRACE);
	CHECK(level_of("nginx: [notice] signal process started") == LT_LEVEL_NOTICE);
	CHECK(level_of("FATAL: out of memory") == LT_LEVEL_FATAL);
	CHECK(level_of("kernel: crit: thermal event") == LT_LEVEL_FATAL);
	CHECK(level_of("Error: could not open file") == LT_LEVEL_ERROR);

	/* The first level word wins. */
	CHECK(level_of("INFO recovered from error") == LT_LEVEL_INFO);

	/* Only whole words count. */
	CHECK(level_of("information about errors") == LT_LEVEL_NONE);
	CHECK(level_of("ValueError raised") == LT_LEVEL_NONE);
	CHECK(level_of("error_count=0") == LT_LEVEL_NONE);
	CHECK(level_of("") == LT_LEVEL_NONE);
	CHECK(level_of("   ") == LT_LEVEL_NONE);
	CHECK(level_of("plain line") == LT_LEVEL_NONE);

	/* Length is respected: the level word is past the end. */
	CHECK(lt_detect_level("abc ERROR", 4) == LT_LEVEL_NONE);
}

static void test_parse_level(void)
{
	enum lt_level l = LT_LEVEL_NONE;

	CHECK(lt_parse_level("warn", &l) == 0 && l == LT_LEVEL_WARN);
	CHECK(lt_parse_level("WARNING", &l) == 0 && l == LT_LEVEL_WARN);
	CHECK(lt_parse_level("error", &l) == 0 && l == LT_LEVEL_ERROR);
	CHECK(lt_parse_level("fatal", &l) == 0 && l == LT_LEVEL_FATAL);
	CHECK(lt_parse_level("loud", &l) != 0);
	CHECK(lt_parse_level("", &l) != 0);
	CHECK(strcmp(lt_level_name(LT_LEVEL_NOTICE), "notice") == 0);
	CHECK(strcmp(lt_level_name(LT_LEVEL_NONE), "none") == 0);
}

static void test_find(void)
{
	const char *s = "Connection to DB lost";

	CHECK(lt_find(s, strlen(s), "DB", 2, 0) == s + 14);
	CHECK(lt_find(s, strlen(s), "db", 2, 0) == NULL);
	CHECK(lt_find(s, strlen(s), "db", 2, 1) == s + 14);
	CHECK(lt_find(s, strlen(s), "lost", 4, 0) == s + 17);
	CHECK(lt_find(s, strlen(s), "lost!", 5, 0) == NULL);
	CHECK(lt_find(s, 3, "Connection", 10, 0) == NULL);
	CHECK(lt_find(s, strlen(s), "", 0, 0) == s);
}

static void test_filter(void)
{
	const char *inc[] = { "db", "cache" };
	const char *exc[] = { "healthcheck" };
	struct lt_filter f = { .include = inc, .n_include = 2, .exclude = exc,
				.n_exclude = 1, .ignore_case = 1, .min_level = LT_LEVEL_NONE };
	struct lt_filter none = { .min_level = LT_LEVEL_NONE };
	const char *a = "ERROR DB timeout";
	const char *b = "INFO cache warm";
	const char *c = "INFO healthcheck db ok";
	const char *d = "INFO http 200";

	CHECK(lt_filter_match(&none, d, strlen(d), LT_LEVEL_INFO));
	CHECK(lt_filter_match(&f, a, strlen(a), LT_LEVEL_ERROR));
	CHECK(lt_filter_match(&f, b, strlen(b), LT_LEVEL_INFO));
	CHECK(!lt_filter_match(&f, c, strlen(c), LT_LEVEL_INFO));
	CHECK(!lt_filter_match(&f, d, strlen(d), LT_LEVEL_INFO));

	f.ignore_case = 0;
	CHECK(!lt_filter_match(&f, a, strlen(a), LT_LEVEL_ERROR));

	none.min_level = LT_LEVEL_WARN;
	CHECK(lt_filter_match(&none, a, strlen(a), LT_LEVEL_ERROR));
	CHECK(!lt_filter_match(&none, b, strlen(b), LT_LEVEL_INFO));
	CHECK(!lt_filter_match(&none, d, strlen(d), LT_LEVEL_NONE));
}

static void test_regex_filter(void)
{
	const char *inc[] = { "user=[0-9]+", "^keep$" };
	const char *exc[] = { "ignore|skip" };
	struct lt_filter f = { .include = inc, .n_include = 2, .exclude = exc,
			       .n_exclude = 1, .ignore_case = 1,
			       .min_level = LT_LEVEL_NONE, .regex = 1 };
	const char *line = "USER=123 USER=4";
	const char *excluded = "skip user=123";
	size_t len = 0;
	FILE *err = tmpfile();

	CHECK(err != NULL);
	if (!err)
		return;
	if (lt_filter_compile(&f, err) != 0) {
		CHECK(0);
		fclose(err);
		return;
	}
	CHECK(lt_filter_match(&f, line, strlen(line), LT_LEVEL_NONE));
	CHECK(lt_filter_match(&f, "KEEP", 4, LT_LEVEL_NONE));
	CHECK(!lt_filter_match(&f, excluded, strlen(excluded), LT_LEVEL_NONE));
	CHECK(!lt_filter_match(&f, "USER=abc", 8, LT_LEVEL_NONE));
	CHECK(lt_filter_next_match(&f, line, strlen(line), 0, &len) == line);
	CHECK(len == 8);
	CHECK(lt_filter_next_match(&f, line, strlen(line), 8, &len) == line + 9);
	CHECK(len == 6);
	/* A compiled pattern is not parsed again for each line. */
	inc[0] = "(";
	CHECK(lt_filter_match(&f, line, strlen(line), LT_LEVEL_NONE));
	lt_filter_free_regex(&f);
	CHECK(f.include_regex == NULL && f.exclude_regex == NULL);
	/* Failing to compile a later pattern releases previously compiled ones. */
	inc[0] = "valid";
	exc[0] = "(";
	CHECK(lt_filter_compile(&f, err) != 0);
	CHECK(f.include_regex == NULL && f.exclude_regex == NULL);
	lt_filter_free_regex(&f);
	fclose(err);
}

/* Render a line into a string with open_memstream. */
static char *render(const char *prefix, const char *line, enum lt_level level,
		    const struct lt_filter *f, int color)
{
	char *buf = NULL;
	size_t size = 0;
	FILE *out = open_memstream(&buf, &size);

	if (!out)
		return NULL;
	lt_write_line(out, prefix, line, strlen(line), level, f, color);
	fclose(out);
	return buf;
}

static void check_render(int line, const char *got, const char *want)
{
	checks++;
	if (!got || strcmp(got, want) != 0) {
		failures++;
		fprintf(stderr, "%s:%d: rendered \"%s\", want \"%s\"\n", __FILE__,
			line, got ? got : "(null)", want);
	}
}

static void test_output(void)
{
	const char *inc[] = { "disk", "full disk" };
	struct lt_filter f = { .include = inc, .n_include = 2, .ignore_case = 1,
				.min_level = LT_LEVEL_NONE };
	struct lt_filter none = { .min_level = LT_LEVEL_NONE };
	char *s;

	s = render(NULL, "ERROR disk full", LT_LEVEL_ERROR, &none, 0);
	check_render(__LINE__, s, "ERROR disk full\n");
	free(s);

	s = render("app.log", "hello", LT_LEVEL_NONE, &none, 0);
	check_render(__LINE__, s, "app.log: hello\n");
	free(s);

	s = render(NULL, "WARN low", LT_LEVEL_WARN, &none, 1);
	check_render(__LINE__, s, "\033[33mWARN low\033[0m\n");
	free(s);

	s = render("a", "x", LT_LEVEL_NONE, &none, 1);
	check_render(__LINE__, s, "\033[35ma\033[0m: x\033[0m\n");
	free(s);

	/* Every match is highlighted, case-insensitively here. */
	s = render(NULL, "Disk ok, disk bad", LT_LEVEL_NONE, &f, 1);
	check_render(__LINE__, s,
		     "\033[7mDisk\033[27m ok, \033[7mdisk\033[27m bad\033[0m\n");
	free(s);

	/* At the same position the longer word wins. */
	inc[0] = "full";
	s = render(NULL, "a full disk", LT_LEVEL_NONE, &f, 1);
	check_render(__LINE__, s, "a \033[7mfull disk\033[27m\033[0m\n");
	free(s);
}

static char *write_temp(const char *content, int *fd_out)
{
	static char path[] = "/tmp/logtint-unit-XXXXXX";
	int fd;

	strcpy(path, "/tmp/logtint-unit-XXXXXX");
	fd = mkstemp(path);
	if (fd < 0)
		return NULL;
	if (write(fd, content, strlen(content)) != (ssize_t)strlen(content)) {
		close(fd);
		return NULL;
	}
	*fd_out = fd;
	return path;
}

static long tail_offset(const char *content, long n)
{
	int fd = -1;
	char *path = write_temp(content, &fd);
	off_t off = -1;

	if (!path)
		return -2;
	if (lt_last_lines_offset(fd, (off_t)strlen(content), n, &off) != 0)
		off = -3;
	close(fd);
	unlink(path);
	return (long)off;
}

static void test_last_lines(void)
{
	const char *three = "one\ntwo\nthree\n";
	const char *partial = "one\ntwo\nthree";
	char big[20000];
	size_t i;

	CHECK(tail_offset(three, 0) == 14);
	CHECK(tail_offset(three, 1) == 8);
	CHECK(tail_offset(three, 2) == 4);
	CHECK(tail_offset(three, 3) == 0);
	CHECK(tail_offset(three, 10) == 0);
	CHECK(tail_offset(partial, 1) == 8);
	CHECK(tail_offset(partial, 2) == 4);
	CHECK(tail_offset("", 5) == 0);
	CHECK(tail_offset("\n\n\n", 2) == 1);

	/* Lines that cross the 4096-byte block boundary. */
	for (i = 0; i < sizeof(big) - 1; i++)
		big[i] = (i % 1000 == 999) ? '\n' : 'a';
	big[sizeof(big) - 1] = '\0';
	/* Newlines at 999, 1999, ..., 18999; the file ends without one. */
	CHECK(tail_offset(big, 1) == 19000);
	CHECK(tail_offset(big, 6) == 14000);
}

int main(void)
{
	test_detect_level();
	test_parse_level();
	test_find();
	test_filter();
	test_regex_filter();
	test_output();
	test_last_lines();

	if (failures) {
		fprintf(stderr, "unit: %d of %d checks failed\n", failures, checks);
		return 1;
	}
	printf("unit: all %d checks passed\n", checks);
	return 0;
}
