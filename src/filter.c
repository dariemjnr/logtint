/* SPDX-License-Identifier: MIT */
#include "filter.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

const char *lt_find(const char *hay, size_t hlen, const char *needle,
		    size_t nlen, int icase)
{
	size_t i, j;

	if (nlen == 0)
		return hay;
	if (nlen > hlen)
		return NULL;
	for (i = 0; i + nlen <= hlen; i++) {
		for (j = 0; j < nlen; j++) {
			unsigned char a = (unsigned char)hay[i + j];
			unsigned char b = (unsigned char)needle[j];

			if (icase) {
				a = (unsigned char)tolower(a);
				b = (unsigned char)tolower(b);
			}
			if (a != b)
				break;
		}
		if (j == nlen)
			return hay + i;
	}
	return NULL;
}

static void free_regex_list(regex_t *regex, size_t n)
{
	if (!regex)
		return;
	while (n > 0)
		regfree(&regex[--n]);
	free(regex);
}

static int compile_list(regex_t **out, const char **words, size_t n,
			int flags, FILE *err)
{
	regex_t *regex;
	size_t i;

	if (n == 0)
		return 0;
	regex = calloc(n, sizeof(*regex));
	if (!regex) {
		fprintf(err, "logtint: %s\n", strerror(errno));
		return -1;
	}
	for (i = 0; i < n; i++) {
		int rc = regcomp(&regex[i], words[i], flags);

		if (rc != 0) {
			char message[256];

			regerror(rc, &regex[i], message, sizeof(message));
			fprintf(err, "logtint: invalid regular expression '%s': %s\n",
				words[i], message);
			free_regex_list(regex, i);
			return -1;
		}
	}
	*out = regex;
	return 0;
}

int lt_filter_compile(struct lt_filter *f, FILE *err)
{
	int flags = REG_EXTENDED | (f->ignore_case ? REG_ICASE : 0);

	if (!f->regex)
		return 0;
	if (compile_list(&f->include_regex, f->include, f->n_include, flags, err) != 0 ||
	    compile_list(&f->exclude_regex, f->exclude, f->n_exclude, flags, err) != 0) {
		lt_filter_free_regex(f);
		return -1;
	}
	return 0;
}

void lt_filter_free_regex(struct lt_filter *f)
{
	free_regex_list(f->include_regex, f->n_include);
	free_regex_list(f->exclude_regex, f->n_exclude);
	f->include_regex = NULL;
	f->exclude_regex = NULL;
}

/*
 * The search begins at start, but ^ only matches at the actual start of
 * the line. A zero-width match satisfies a filter; for highlighting, skip
 * it and keep looking for a non-empty match without stalling.
 */
static const char *regex_find(const regex_t *regex, const char *line,
			     size_t len, size_t start, size_t *match_len,
			     int nonempty)
{
#ifndef REG_STARTEND
	/* POSIX regexec accepts a NUL-terminated string, not a byte span. */
	len = strnlen(line, len);
#endif
	while (start <= len) {
		regmatch_t match;
		int flags = start ? REG_NOTBOL : 0;

#ifdef REG_STARTEND
		/* Available on Linux and macOS: also handles embedded NULs. */
		match.rm_so = 0;
		match.rm_eo = (regoff_t)(len - start);
		flags |= REG_STARTEND;
#endif
		if (regexec(regex, line + start, 1, &match, flags) != 0)
			return NULL;
		if (match.rm_so < 0 || match.rm_eo < match.rm_so ||
		    (size_t)match.rm_eo > len - start)
			return NULL;
		*match_len = (size_t)(match.rm_eo - match.rm_so);
		if (!nonempty || *match_len > 0)
			return line + start + match.rm_so;
		if ((size_t)match.rm_eo == len - start)
			break;
		start += (size_t)match.rm_eo + 1;
	}
	return NULL;
}

static int contains_any(const char **words, const regex_t *regex, size_t n,
			const char *line, size_t len, int icase)
{
	size_t i, match_len;

	for (i = 0; i < n; i++) {
		if (regex ? regex_find(&regex[i], line, len, 0, &match_len, 0)
			  : lt_find(line, len, words[i], strlen(words[i]), icase))
			return 1;
	}
	return 0;
}

int lt_filter_match(const struct lt_filter *f, const char *line, size_t len,
		    enum lt_level level)
{
	if (f->min_level != LT_LEVEL_NONE && level < f->min_level)
		return 0;
	if (contains_any(f->exclude, f->exclude_regex, f->n_exclude, line, len,
			 f->ignore_case))
		return 0;
	if (f->n_include > 0 &&
	    !contains_any(f->include, f->include_regex, f->n_include, line, len,
			  f->ignore_case))
		return 0;
	return 1;
}

const char *lt_filter_next_match(const struct lt_filter *f, const char *line,
				size_t len, size_t start, size_t *match_len)
{
	const char *best = NULL;
	size_t i;

	for (i = 0; i < f->n_include; i++) {
		size_t nlen;
		const char *m;

		if (f->include_regex) {
			m = regex_find(&f->include_regex[i], line, len, start,
				       &nlen, 1);
		} else {
			nlen = strlen(f->include[i]);
			if (nlen == 0)
				continue;
			m = lt_find(line + start, len - start, f->include[i],
				    nlen, f->ignore_case);
		}
		if (m && (!best || m < best || (m == best && nlen > *match_len))) {
			best = m;
			*match_len = nlen;
		}
	}
	return best;
}
