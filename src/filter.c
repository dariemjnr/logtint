/* SPDX-License-Identifier: MIT */
#include "filter.h"

#include <ctype.h>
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

static int contains_any(const char **words, size_t n, const char *line,
			size_t len, int icase)
{
	size_t i;

	for (i = 0; i < n; i++) {
		if (lt_find(line, len, words[i], strlen(words[i]), icase))
			return 1;
	}
	return 0;
}

int lt_filter_match(const struct lt_filter *f, const char *line, size_t len,
		    enum lt_level level)
{
	if (f->min_level != LT_LEVEL_NONE && level < f->min_level)
		return 0;
	if (contains_any(f->exclude, f->n_exclude, line, len, f->ignore_case))
		return 0;
	if (f->n_include > 0 &&
	    !contains_any(f->include, f->n_include, line, len, f->ignore_case))
		return 0;
	return 1;
}
