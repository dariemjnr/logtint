/* SPDX-License-Identifier: MIT */
#ifndef LOGTINT_SOURCE_H
#define LOGTINT_SOURCE_H

#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

#include "filter.h"
#include "level.h"

/* Lines longer than this are split, so one runaway line can't eat memory. */
#define LT_MAX_LINE (1024 * 1024)

/* Settings shared by every source. */
struct lt_output {
	FILE *out;
	const struct lt_filter *filter;
	int color;
	int show_prefix;
};

/* One input: a file named on the command line, or standard input. */
struct lt_source {
	const char *path;      /* NULL for standard input */
	const char *label;     /* name shown in prefixes and messages */
	int fd;                /* -1 when not open */
	int regular;           /* a regular file, so it can be seeked and polled */
	long lines;            /* requested tail length; negative for the whole input */
	int done;              /* end of a non-regular input was reached */
	dev_t dev;
	ino_t ino;
	off_t pos;             /* bytes read from the current file */
	char *buf;             /* bytes after the last newline seen */
	size_t len;
	size_t cap;
	enum lt_level last_level;
};

void lt_source_init(struct lt_source *src, const char *path);

/*
 * Open the source. When lines >= 0 and the source is a regular file, start
 * at its last `lines` lines; otherwise read it from the beginning.
 * Returns 0, or -1 with errno set.
 */
int lt_source_open(struct lt_source *src, long lines);

/*
 * Read what is available now and print every complete line.
 * With block set, keep reading until end of input. Returns -1 on a read error.
 */
int lt_source_read(struct lt_source *src, const struct lt_output *o, int block);

/* Print a final line that had no newline. */
void lt_source_flush(struct lt_source *src, const struct lt_output *o);

/*
 * In follow mode: notice a truncated file, or a file that was replaced
 * (log rotation), and reopen it from the start.
 */
void lt_source_check(struct lt_source *src, const struct lt_output *o);

void lt_source_close(struct lt_source *src);

/* Find the offset where the last n lines of a file start. Returns 0 or -1. */
int lt_last_lines_offset(int fd, off_t size, long n, off_t *offset);

#endif
