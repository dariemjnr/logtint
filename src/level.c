/* SPDX-License-Identifier: MIT */
#include "level.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

struct level_word {
	const char *word;
	enum lt_level level;
};

static const struct level_word level_words[] = {
	{ "TRACE", LT_LEVEL_TRACE },
	{ "DEBUG", LT_LEVEL_DEBUG },
	{ "DBG", LT_LEVEL_DEBUG },
	{ "INFO", LT_LEVEL_INFO },
	{ "NOTICE", LT_LEVEL_NOTICE },
	{ "WARN", LT_LEVEL_WARN },
	{ "WARNING", LT_LEVEL_WARN },
	{ "ERR", LT_LEVEL_ERROR },
	{ "ERROR", LT_LEVEL_ERROR },
	{ "FATAL", LT_LEVEL_FATAL },
	{ "CRIT", LT_LEVEL_FATAL },
	{ "CRITICAL", LT_LEVEL_FATAL },
	{ "ALERT", LT_LEVEL_FATAL },
	{ "EMERG", LT_LEVEL_FATAL },
	{ "PANIC", LT_LEVEL_FATAL },
};

#define N_LEVEL_WORDS (sizeof(level_words) / sizeof(level_words[0]))
#define LONGEST_LEVEL_WORD 8

static int is_word_char(unsigned char c)
{
	return isalnum(c) || c == '_';
}

static enum lt_level match_word(const char *word, size_t len)
{
	size_t i;

	if (len > LONGEST_LEVEL_WORD)
		return LT_LEVEL_NONE;
	for (i = 0; i < N_LEVEL_WORDS; i++) {
		if (strlen(level_words[i].word) == len &&
		    strncasecmp(level_words[i].word, word, len) == 0)
			return level_words[i].level;
	}
	return LT_LEVEL_NONE;
}

enum lt_level lt_detect_level(const char *line, size_t len)
{
	size_t i = 0;

	while (i < len) {
		size_t start;
		enum lt_level level;

		while (i < len && !is_word_char((unsigned char)line[i]))
			i++;
		start = i;
		while (i < len && is_word_char((unsigned char)line[i]))
			i++;
		if (i == start)
			break;
		level = match_word(line + start, i - start);
		if (level != LT_LEVEL_NONE)
			return level;
	}
	return LT_LEVEL_NONE;
}

int lt_parse_level(const char *name, enum lt_level *out)
{
	enum lt_level level = match_word(name, strlen(name));

	if (level == LT_LEVEL_NONE)
		return -1;
	*out = level;
	return 0;
}

const char *lt_level_name(enum lt_level level)
{
	switch (level) {
	case LT_LEVEL_TRACE:  return "trace";
	case LT_LEVEL_DEBUG:  return "debug";
	case LT_LEVEL_INFO:   return "info";
	case LT_LEVEL_NOTICE: return "notice";
	case LT_LEVEL_WARN:   return "warn";
	case LT_LEVEL_ERROR:  return "error";
	case LT_LEVEL_FATAL:  return "fatal";
	case LT_LEVEL_NONE:   break;
	}
	return "none";
}
