/* SPDX-License-Identifier: MIT */
#include "source.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "output.h"

#define READ_CHUNK 65536

void lt_source_init(struct lt_source *src, const char *path)
{
	memset(src, 0, sizeof(*src));
	src->path = path;
	src->label = path ? path : "stdin";
	src->fd = -1;
	src->last_level = LT_LEVEL_NONE;
}

int lt_last_lines_offset(int fd, off_t size, long n, off_t *offset)
{
	char block[4096];
	off_t end = size;
	long seen = 0;

	*offset = 0;
	if (n == 0) {
		*offset = size;
		return 0;
	}
	while (end > 0) {
		off_t start = end > (off_t)sizeof(block) ? end - (off_t)sizeof(block) : 0;
		size_t want = (size_t)(end - start);
		ssize_t got = pread(fd, block, want, start);
		size_t i;

		if (got < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if ((size_t)got != want) {
			errno = EIO;
			return -1;
		}
		for (i = want; i-- > 0;) {
			/* The newline that ends the file closes the last line. */
			if (block[i] != '\n' || start + (off_t)i == size - 1)
				continue;
			if (++seen == n) {
				*offset = start + (off_t)i + 1;
				return 0;
			}
		}
		end = start;
	}
	return 0;
}

static int remember_identity(struct lt_source *src)
{
	struct stat st;

	if (fstat(src->fd, &st) != 0)
		return -1;
	src->regular = S_ISREG(st.st_mode);
	src->dev = st.st_dev;
	src->ino = st.st_ino;
	return 0;
}

int lt_source_open(struct lt_source *src, long lines)
{
	if (!src->path) {
		src->fd = STDIN_FILENO;
	} else {
		src->fd = open(src->path, O_RDONLY);
		if (src->fd < 0)
			return -1;
	}
	if (remember_identity(src) != 0)
		goto fail;
	src->pos = 0;
	src->lines = lines;
	if (src->regular && lines >= 0) {
		struct stat st;
		off_t off;

		if (fstat(src->fd, &st) != 0 ||
		    lt_last_lines_offset(src->fd, st.st_size, lines, &off) != 0 ||
		    lseek(src->fd, off, SEEK_SET) < 0)
			goto fail;
		src->pos = off;
	}
	return 0;
fail:
	{
		int saved = errno;

		lt_source_close(src);
		errno = saved;
	}
	return -1;
}

static void emit_line(struct lt_source *src, const struct lt_output *o,
		      char *line, size_t len)
{
	enum lt_level level;
	char delimiter;

	if (len > 0 && line[len - 1] == '\r')
		len--;

	/* A POSIX regex must not read past the end of this line. */
	delimiter = line[len];
	line[len] = '\0';

	level = lt_detect_level(line, len);
	if (level == LT_LEVEL_NONE) {
		/* Indented lines without a level, like stack trace frames,
		 * belong to the entry above them. */
		if (len > 0 && (line[0] == ' ' || line[0] == '\t'))
			level = src->last_level;
		else
			src->last_level = LT_LEVEL_NONE;
	} else {
		src->last_level = level;
	}

	if (lt_filter_match(o->filter, line, len, level))
		lt_write_line(o->out, o->show_prefix ? src->label : NULL, line,
			      len, level, o->filter, o->color);
	line[len] = delimiter;
}

static int append(struct lt_source *src, const char *data, size_t n)
{
	if (src->len + n + 1 > src->cap) {
		size_t cap = src->cap ? src->cap : 4096;
		char *p;

		while (cap < src->len + n + 1)
			cap *= 2;
		p = realloc(src->buf, cap);
		if (!p)
			return -1;
		src->buf = p;
		src->cap = cap;
	}
	memcpy(src->buf + src->len, data, n);
	src->len += n;
	src->buf[src->len] = '\0';
	return 0;
}

static int consume(struct lt_source *src, const struct lt_output *o,
		   const char *data, size_t n)
{
	size_t start = 0;

	if (append(src, data, n) != 0)
		return -1;

	for (;;) {
		char *nl = memchr(src->buf + start, '\n', src->len - start);

		if (!nl) {
			if (src->len - start >= LT_MAX_LINE) {
				emit_line(src, o, src->buf + start, src->len - start);
				start = src->len;
			}
			break;
		}
		emit_line(src, o, src->buf + start, (size_t)(nl - (src->buf + start)));
		start = (size_t)(nl - src->buf) + 1;
	}

	if (start > 0) {
		memmove(src->buf, src->buf + start, src->len - start);
		src->len -= start;
		src->buf[src->len] = '\0';
	}
	return 0;
}

/* A non-followed pipe cannot seek back at EOF. Keep its last N raw lines
 * in read-sized chunks; only then pass them through the normal filters. */
struct tail_block {
	struct tail_block *next;
	size_t len;
	char bytes[];
};

struct pipe_tail {
	struct tail_block *first, *last;
	size_t start; /* first live byte in the first block */
	unsigned long limit, newlines;
};

static void drop_block(struct pipe_tail *t)
{
	struct tail_block *b = t->first;

	t->first = b->next;
	if (!t->first)
		t->last = NULL;
	t->start = 0;
	free(b);
}

static int keep_block(struct pipe_tail *t, const char *buf, size_t len)
{
	struct tail_block *b;
	size_t i;

	if (!t->limit)
		return 0;
	b = malloc(sizeof(*b) + len);
	if (!b)
		return -1;
	b->len = len;
	b->next = NULL;
	memcpy(b->bytes, buf, len);
	for (i = 0; i < len; i++)
		if (buf[i] == '\n')
			t->newlines++;
	if (t->last)
		t->last->next = b;
	else
		t->first = b;
	t->last = b;
	/* A nonempty line after the last newline already counts toward N. */
	while (t->newlines + (buf[len - 1] != '\n') > t->limit) {
		const char *nl;

		b = t->first;
		nl = memchr(b->bytes + t->start, '\n', b->len - t->start);
		if (nl) {
			t->start = (size_t)(nl - b->bytes) + 1;
			t->newlines--;
		} else {
			t->start = b->len;
		}
		if (t->start == b->len)
			drop_block(t);
	}
	return 0;
}

/* For pipes and terminals in follow mode: is there something to read? */
static int ready(int fd)
{
	struct pollfd p;
	int r;

	p.fd = fd;
	p.events = POLLIN;
	p.revents = 0;
	do {
		r = poll(&p, 1, 0);
	} while (r < 0 && errno == EINTR);
	return r > 0;
}

static int read_source(struct lt_source *src, const struct lt_output *o, int block,
		       struct pipe_tail *tail)
{
	static char chunk[READ_CHUNK];

	if (src->fd < 0 || src->done)
		return 0;

	for (;;) {
		ssize_t n;

		if (!block && !src->regular && !ready(src->fd))
			return 0;
		n = read(src->fd, chunk, sizeof(chunk));
		if (n < 0) {
			if (errno == EINTR)
				continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
				struct pollfd p;

				/* Standard input may have been left non-blocking. */
				if (!block)
					return 0;
				p.fd = src->fd;
				p.events = POLLIN;
				p.revents = 0;
				poll(&p, 1, -1);
				continue;
			}
			return -1;
		}
		if (n == 0) {
			if (!src->regular)
				src->done = 1;
			return 0;
		}
		src->pos += n;
		if (tail ? keep_block(tail, chunk, (size_t)n) != 0
			 : consume(src, o, chunk, (size_t)n) != 0)
			return -1;
	}
}

int lt_source_read(struct lt_source *src, const struct lt_output *o, int block)
{
	struct pipe_tail tail = { 0 };
	int ret, saved;

	if (!block || src->regular || src->lines < 0)
		return read_source(src, o, block, NULL);

	tail.limit = (unsigned long)src->lines;
	ret = read_source(src, o, block, &tail);
	while (tail.first) {
		struct tail_block *b = tail.first;

		if (ret == 0)
			ret = consume(src, o, b->bytes + tail.start, b->len - tail.start);
		saved = errno;
		drop_block(&tail);
		errno = saved;
	}
	return ret;
}

void lt_source_flush(struct lt_source *src, const struct lt_output *o)
{
	if (src->len > 0) {
		emit_line(src, o, src->buf, src->len);
		src->len = 0;
	}
}

void lt_source_check(struct lt_source *src, const struct lt_output *o)
{
	struct stat st;
	int fd;

	if (!src->path || !src->regular || src->fd < 0)
		return;

	if (fstat(src->fd, &st) == 0 && st.st_size < src->pos) {
		fprintf(stderr, "logtint: %s: file truncated\n", src->label);
		if (lseek(src->fd, 0, SEEK_SET) == 0) {
			src->pos = 0;
			src->len = 0;
		}
		return;
	}

	/* A missing path is normal for a moment during rotation. */
	if (stat(src->path, &st) != 0)
		return;
	if (st.st_dev == src->dev && st.st_ino == src->ino)
		return;

	fd = open(src->path, O_RDONLY);
	if (fd < 0)
		return;

	/* Finish whatever was written to the old file before it moved. */
	lt_source_read(src, o, 0);
	lt_source_flush(src, o);
	close(src->fd);

	src->fd = fd;
	src->pos = 0;
	src->last_level = LT_LEVEL_NONE;
	if (remember_identity(src) != 0) {
		close(fd);
		src->fd = -1;
		return;
	}
	fprintf(stderr, "logtint: %s: file replaced, following the new file\n",
		src->label);
}

void lt_source_close(struct lt_source *src)
{
	if (src->fd >= 0 && src->fd != STDIN_FILENO)
		close(src->fd);
	src->fd = -1;
	free(src->buf);
	src->buf = NULL;
	src->len = 0;
	src->cap = 0;
}
