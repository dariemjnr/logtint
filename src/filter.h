/* SPDX-License-Identifier: MIT */
#ifndef LOGTINT_FILTER_H
#define LOGTINT_FILTER_H

#include <stddef.h>

#include "level.h"

struct lt_filter {
	const char **include;   /* keep a line if it contains any of these */
	size_t n_include;
	const char **exclude;   /* drop a line if it contains any of these */
	size_t n_exclude;
	int ignore_case;
	enum lt_level min_level; /* LT_LEVEL_NONE keeps every level */
};

/*
 * Find needle in the first hlen bytes of hay. Bytes are compared as-is, or
 * ASCII case-insensitively when icase is set. Returns NULL when not found.
 */
const char *lt_find(const char *hay, size_t hlen, const char *needle,
		    size_t nlen, int icase);

/* Returns 1 when the line passes the filter, 0 when it should be hidden. */
int lt_filter_match(const struct lt_filter *f, const char *line, size_t len,
		    enum lt_level level);

#endif
