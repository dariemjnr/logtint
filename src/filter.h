/* SPDX-License-Identifier: MIT */
#ifndef LOGTINT_FILTER_H
#define LOGTINT_FILTER_H

#include <regex.h>
#include <stddef.h>
#include <stdio.h>

#include "level.h"

struct lt_filter {
	const char **include;   /* keep a line if it contains any of these */
	size_t n_include;
	const char **exclude;   /* drop a line if it contains any of these */
	size_t n_exclude;
	int ignore_case;
	enum lt_level min_level; /* LT_LEVEL_NONE keeps every level */
	int regex;
	regex_t *include_regex;
	regex_t *exclude_regex;
};

/*
 * Find needle in the first hlen bytes of hay. Bytes are compared as-is, or
 * ASCII case-insensitively when icase is set. Returns NULL when not found.
 */
const char *lt_find(const char *hay, size_t hlen, const char *needle,
		    size_t nlen, int icase);

/*
 * Compile the regex lists once, after parsing all options. Report an
 * invalid pattern or allocation error to err. Returns 0 on success.
 * The caller owns the original include/exclude word arrays.
 */
int lt_filter_compile(struct lt_filter *f, FILE *err);
void lt_filter_free_regex(struct lt_filter *f);

/*
 * Returns 1 when the line passes the filter, 0 when it should be hidden.
 * For POSIX regex implementations without REG_STARTEND, the source also
 * terminates the line with a NUL byte at len.
 */
int lt_filter_match(const struct lt_filter *f, const char *line, size_t len,
		    enum lt_level level);

/* Earliest non-empty include match, preferring the longest on a tie. */
const char *lt_filter_next_match(const struct lt_filter *f, const char *line,
				size_t len, size_t start, size_t *match_len);

#endif
