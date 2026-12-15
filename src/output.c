/* SPDX-License-Identifier: MIT */
#include "output.h"

#include <string.h>

#define SGR_RESET       "\033[0m"
#define SGR_PREFIX      "\033[35m"
#define SGR_HIGHLIGHT   "\033[7m"
#define SGR_NOHIGHLIGHT "\033[27m"

const char *lt_level_color(enum lt_level level)
{
	switch (level) {
	case LT_LEVEL_FATAL:  return "\033[1;31m";
	case LT_LEVEL_ERROR:  return "\033[31m";
	case LT_LEVEL_WARN:   return "\033[33m";
	case LT_LEVEL_NOTICE: return "\033[36m";
	case LT_LEVEL_INFO:   return "\033[32m";
	case LT_LEVEL_DEBUG:  return "\033[34m";
	case LT_LEVEL_TRACE:  return "\033[2m";
	case LT_LEVEL_NONE:   break;
	}
	return "";
}

/* Find the earliest match of any include word, so overlapping words work. */
static const char *next_match(const struct lt_filter *f, const char *s,
			      size_t len, size_t *match_len)
{
	const char *best = NULL;
	size_t i;

	for (i = 0; i < f->n_include; i++) {
		size_t nlen = strlen(f->include[i]);
		const char *m;

		if (nlen == 0)
			continue;
		m = lt_find(s, len, f->include[i], nlen, f->ignore_case);
		if (m && (!best || m < best || (m == best && nlen > *match_len))) {
			best = m;
			*match_len = nlen;
		}
	}
	return best;
}

static void write_highlighted(FILE *out, const char *line, size_t len,
			      const struct lt_filter *f)
{
	const char *p = line;
	const char *end = line + len;

	while (p < end) {
		size_t mlen = 0;
		const char *m = f ? next_match(f, p, (size_t)(end - p), &mlen) : NULL;

		if (!m) {
			fwrite(p, 1, (size_t)(end - p), out);
			break;
		}
		fwrite(p, 1, (size_t)(m - p), out);
		fputs(SGR_HIGHLIGHT, out);
		fwrite(m, 1, mlen, out);
		fputs(SGR_NOHIGHLIGHT, out);
		p = m + mlen;
	}
}

void lt_write_line(FILE *out, const char *prefix, const char *line, size_t len,
		   enum lt_level level, const struct lt_filter *f, int color)
{
	if (!color) {
		if (prefix)
			fprintf(out, "%s: ", prefix);
		fwrite(line, 1, len, out);
		fputc('\n', out);
		return;
	}

	if (prefix)
		fprintf(out, SGR_PREFIX "%s" SGR_RESET ": ", prefix);
	fputs(lt_level_color(level), out);
	write_highlighted(out, line, len, f);
	fputs(SGR_RESET "\n", out);
}
