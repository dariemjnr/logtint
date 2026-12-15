/* SPDX-License-Identifier: MIT */
#ifndef LOGTINT_LEVEL_H
#define LOGTINT_LEVEL_H

#include <stddef.h>

/* Ordered from least to most severe, so levels can be compared with < and >. */
enum lt_level {
	LT_LEVEL_NONE = 0,
	LT_LEVEL_TRACE,
	LT_LEVEL_DEBUG,
	LT_LEVEL_INFO,
	LT_LEVEL_NOTICE,
	LT_LEVEL_WARN,
	LT_LEVEL_ERROR,
	LT_LEVEL_FATAL
};

/*
 * Find the level of a log line. The first whole word (case-insensitive) that
 * names a level wins, so "INFO retrying after error" is an info line.
 * Returns LT_LEVEL_NONE when no level word is found.
 */
enum lt_level lt_detect_level(const char *line, size_t len);

/* Parse a level name given on the command line. Returns 0 on success. */
int lt_parse_level(const char *name, enum lt_level *out);

/* Canonical lower-case name of a level ("none" for LT_LEVEL_NONE). */
const char *lt_level_name(enum lt_level level);

#endif
