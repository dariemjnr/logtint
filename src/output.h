/* SPDX-License-Identifier: MIT */
#ifndef LOGTINT_OUTPUT_H
#define LOGTINT_OUTPUT_H

#include <stddef.h>
#include <stdio.h>

#include "filter.h"
#include "level.h"

/* ANSI color sequence for a level, or "" when the level has no color. */
const char *lt_level_color(enum lt_level level);

/*
 * Write one line (without its newline) and a trailing newline.
 * prefix, when not NULL, is printed first as "prefix: ".
 * With color on, the line is colored by level and every match of the
 * filter's include patterns is shown in reverse video.
 */
void lt_write_line(FILE *out, const char *prefix, const char *line, size_t len,
		   enum lt_level level, const struct lt_filter *f, int color);

#endif
