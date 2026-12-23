/*
 * gzip decompression: RFC 1952's wrapper around RFC 1951's deflate. The structure
 * follows Mark Adler's puff.c, and the decoding tables his inflate (zlib license): a
 * Huffman code is looked up by the next LENROOT or DISTROOT bits, which find the symbol
 * or, for a longer code, a second table for the bits after them. Output goes to a 32KB
 * ring, the deflate window, which is handed to the sink each time it fills.
 *
 * On A/UX most of the work is done by inflate_fast() and crc32_bytes(), in gunzip-68k.S.
 * The C here does what they leave, near the ends of the input buffer and the window, and
 * everything on a machine without them.
 */
#include "gunzip.h"

#define MAXBITS		15
#define WSIZE		32768
#define MAXMATCH	258

/* A table's entry: gunzip-68k.S has the same numbers. */
#define LITERAL		0x80000000UL	/* the value is a literal */
#define VALUE(e)	((e) >> 16 & 0x7fff)
#define EXTRA(e)	((e) >> 8 & 15)	/* extra bits to add to the value, or with... */
#define LINK		0x1000		/* ...bits a second table, at the value, is for */
#define END		0x2000		/* the block's end code */
#define BAD		0x4000		/* no code */
#define LENGTH(e)	((int)((e) & 0xff))	/* the code's own bits */

#define LENROOT		9
#define DISTROOT	8
#define TABLEMAX	2048		/* entries, second tables included */

struct table {
	int root;
	uint32_t e[TABLEMAX];
};

struct state {
	int fd;
	unsigned char in[8192];
	size_t inpos, inlen;
	uint32_t bitbuf;
	int bitcnt;
	const char *err;
	unsigned char win[WSIZE];
	size_t wpos, flushed;
	int full;		/* the window has been filled, so all of it can be copied from */
	uint32_t total, crc;
	gz_sink sink;
	void *arg;
	int stop;
};

#ifdef AUX
/* gunzip-68k.S, which knows where these are */
struct fast {
	const unsigned char *in, *inlim;
	unsigned char *out, *outlim, *win;
	uint32_t hold, bits;
	const uint32_t *len, *dist;
	int full;
};
enum { FAST_MORE, FAST_END, FAST_BADCODE, FAST_BADDIST };

int inflate_fast(struct fast *f);
uint32_t crc32_bytes(uint32_t crc, const unsigned char *p, size_t n, const uint32_t *table);
#endif

static int
getbyte(struct state *s)
{
	if (s->inpos == s->inlen) {
		ssize_t n = read(s->fd, s->in, sizeof(s->in));

		if (n <= 0) {
			if (!s->err)
				s->err = n < 0 ? strerror(errno) : "file ends too soon";
			return -1;
		}
		s->inpos = 0;
		s->inlen = n;
	}
	return s->in[s->inpos++];
}

/* the next n bits (n <= 24), or 0 and s->err set */
static uint32_t
bits(struct state *s, int n)
{
	uint32_t v;

	while (s->bitcnt < n) {
		int b = getbyte(s);

		if (b < 0)
			return 0;
		s->bitbuf |= (uint32_t)b << s->bitcnt;
		s->bitcnt += 8;
	}
	v = s->bitbuf & ((1UL << n) - 1);
	s->bitbuf >>= n;
	s->bitcnt -= n;
	return v;
}

uint32_t
crc32(uint32_t crc, const unsigned char *p, size_t n)
{
	static uint32_t table[256];
	uint32_t c;
	int i, k;

	if (!table[1])
		for (i = 0; i < 256; i++) {
			for (c = i, k = 0; k < 8; k++)
				c = c & 1 ? 0xedb88320 ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
#ifdef AUX
	return ~crc32_bytes(~crc, p, n, table);
#else
	crc = ~crc;
	while (n--)
		crc = table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
	return ~crc;
#endif
}

static void
flush(struct state *s)
{
	size_t n = s->wpos - s->flushed;

	if (n > 0 && !s->stop) {
		s->crc = crc32(s->crc, s->win + s->flushed, n);
		s->total += n;
		s->stop = s->sink(s->arg, s->win + s->flushed, n);
	}
	s->flushed = s->wpos;
	if (s->wpos == WSIZE) {
		s->wpos = s->flushed = 0;
		s->full = 1;
	}
}

static void
out(struct state *s, int c)
{
	s->win[s->wpos++] = c;
	if (s->wpos == WSIZE)
		flush(s);
}

static const short lbase[29] = {
	3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99,
	115, 131, 163, 195, 227, 258,
};
static const short lext[29] = {
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
};
static const unsigned short dbase[30] = {
	1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
	1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
};
static const short dext[30] = {
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12,
	12, 13, 13,
};

/* What a table is for: the lengths of the codes that follow, literals and lengths, or
   distances */
enum { CODELENS, LITLENS, DISTS };

/* sym's entry, but for the length of its code */
static uint32_t
symbol(int kind, int sym)
{
	if (kind == CODELENS || (kind == LITLENS && sym < 256))
		return LITERAL | (uint32_t)sym << 16;
	if (kind == LITLENS)
		return sym == 256 ? END : sym - 257 >= 29 ? BAD :
			(uint32_t)lbase[sym - 257] << 16 | lext[sym - 257] << 8;
	return sym >= 30 ? BAD : (uint32_t)dbase[sym] << 16 | dext[sym] << 8;
}

/* Builds t from the code lengths of n symbols. -1 if they're more than a code can have
   (incomplete codes are allowed: a missing code is an error only if it turns up). */
static int
construct(struct table *t, int kind, int root, const short *length, int n)
{
	short count[MAXBITS + 1], offs[MAXBITS + 1], order[288];
	int sym, len, left, code = 0, i, used = 1 << root, prefix = -1, sub = 0, subbits = 0;

	t->root = root;
	for (i = 0; i < used; i++)
		t->e[i] = BAD | root;
	memset(count, 0, sizeof(count));
	for (sym = 0; sym < n; sym++)
		count[length[sym]]++;
	if (count[0] == n)
		return 0;
	left = 1;
	for (len = 1; len <= MAXBITS; len++) {
		left = 2 * left - count[len];
		if (left < 0)
			return -1;
	}
	offs[1] = 0;
	for (len = 1; len < MAXBITS; len++)
		offs[len + 1] = offs[len] + count[len];
	for (sym = 0; sym < n; sym++)
		if (length[sym])
			order[offs[length[sym]]++] = sym;

	/* Codes are given out in this order, each the one before plus 1. Deflate sends them
	   from their top bit, so in a table's index they're reversed, and each is at every
	   index whose low bits are the code. count[] is of those still to come. */
	n -= count[0];
	len = length[order[0]];
	for (i = 0; i < n; i++, code++) {
		uint32_t e = symbol(kind, order[i]);
		int rev = 0, b, k;

		code <<= length[order[i]] - len;
		len = length[order[i]];
		for (b = 0; b < len; b++)
			rev |= ((code >> b) & 1) << (len - 1 - b);
		if (len <= root) {
			for (k = rev; k < (1 << root); k += 1 << len)
				t->e[k] = e | len;
		} else {
			if ((rev & ((1 << root) - 1)) != prefix) {
				/* a second table, big enough for the codes that start so */
				prefix = rev & ((1 << root) - 1);
				subbits = len - root;
				for (left = 1 << subbits; subbits + root < MAXBITS; left <<= 1) {
					left -= count[subbits + root];
					if (left <= 0)
						break;
					subbits++;
				}
				sub = used;
				used += 1 << subbits;
				if (used > TABLEMAX)
					return -1;
				for (k = sub; k < used; k++)
					t->e[k] = BAD | subbits;
				t->e[prefix] = (uint32_t)sub << 16 | LINK | subbits << 8 | root;
			}
			for (k = rev >> root; k < (1 << subbits); k += 1 << (len - root))
				t->e[sub + k] = e | (len - root);
		}
		count[len]--;
	}
	return 0;
}

/* the next code's entry, or 0 and s->err set */
static uint32_t
decode(struct state *s, const struct table *t)
{
	const uint32_t *tab = t->e;
	int n = t->root;

	for (;;) {
		uint32_t e = tab[s->bitbuf & ((1UL << n) - 1)];

		if (LENGTH(e) > s->bitcnt) {
			int b = getbyte(s);

			if (b < 0)
				return 0;
			s->bitbuf |= (uint32_t)b << s->bitcnt;
			s->bitcnt += 8;
			continue;
		}
		s->bitbuf >>= LENGTH(e);
		s->bitcnt -= LENGTH(e);
		if (e & LITERAL)
			return e;
		if (e & BAD) {
			s->err = "bad Huffman code";
			return 0;
		}
		if (!(e & LINK))
			return e;
		tab = t->e + VALUE(e);
		n = EXTRA(e);
	}
}

#ifdef AUX
/* Runs inflate_fast() if there's enough input and room for it: 1 at the block's end, -1
   on an error, 0 if it's for the C to go on */
static int
fast(struct state *s, const struct table *lencode, const struct table *distcode)
{
	struct fast f;
	int r;

	if (s->inlen - s->inpos < 8 || s->wpos > WSIZE - MAXMATCH)
		return 0;
	f.in = s->in + s->inpos;
	f.inlim = s->in + s->inlen - 8;
	f.win = s->win;
	f.out = s->win + s->wpos;
	f.outlim = s->win + WSIZE - MAXMATCH;
	f.hold = s->bitbuf;
	f.bits = s->bitcnt;
	f.len = lencode->e;
	f.dist = distcode->e;
	f.full = s->full;
	r = inflate_fast(&f);
	s->inpos = f.in - s->in;
	s->bitbuf = f.hold;
	s->bitcnt = f.bits;
	s->wpos = f.out - s->win;
	if (s->wpos == WSIZE)
		flush(s);
	if (r == FAST_BADCODE)
		s->err = "bad Huffman code";
	else if (r == FAST_BADDIST)
		s->err = "distance too far back";
	return s->err ? -1 : r == FAST_END;
}
#endif

/* a block's compressed data, up to its end code */
static int
codes(struct state *s, const struct table *lencode, const struct table *distcode)
{
	for (;;) {
		uint32_t e;
		unsigned len, dist;

#ifdef AUX
		int r = fast(s, lencode, distcode);

		if (r)
			return r < 0 ? -1 : 0;
		if (s->stop)
			return -1;
#endif
		if (!(e = decode(s, lencode)))
			return -1;
		if (e & LITERAL) {
			out(s, VALUE(e));
		} else if (e & END) {
			return 0;
		} else {
			len = VALUE(e) + bits(s, EXTRA(e));
			if (!(e = decode(s, distcode)))
				return -1;
			dist = VALUE(e) + bits(s, EXTRA(e));
			if (s->err)
				return -1;
			if (dist > s->wpos && !s->full) {
				s->err = "distance too far back";
				return -1;
			}
			while (len--)
				out(s, s->win[(s->wpos - dist) & (WSIZE - 1)]);
		}
		if (s->stop)
			return -1;
	}
}

static int
stored(struct state *s)
{
	unsigned len, nlen;

	s->bitbuf >>= s->bitcnt & 7;
	s->bitcnt -= s->bitcnt & 7;
	len = bits(s, 16);
	nlen = bits(s, 16);
	if (s->err)
		return -1;
	if (len != (~nlen & 0xffff)) {
		s->err = "bad stored block";
		return -1;
	}
	while (len--) {
		int c = s->bitcnt ? (int)bits(s, 8) : getbyte(s);

		if (c < 0 || s->err)
			return -1;
		out(s, c);
		if (s->stop)
			return -1;
	}
	return 0;
}

static int
fixed(struct state *s)
{
	static struct table lencode, distcode;
	static int built;

	if (!built) {
		short lengths[288];
		int i;

		for (i = 0; i < 144; i++)
			lengths[i] = 8;
		for (; i < 256; i++)
			lengths[i] = 9;
		for (; i < 280; i++)
			lengths[i] = 7;
		for (; i < 288; i++)
			lengths[i] = 8;
		construct(&lencode, LITLENS, LENROOT, lengths, 288);
		for (i = 0; i < 30; i++)
			lengths[i] = 5;
		construct(&distcode, DISTS, DISTROOT, lengths, 30);
		built = 1;
	}
	return codes(s, &lencode, &distcode);
}

static int
dynamic(struct state *s)
{
	static const short order[19] = {
		16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
	};
	static struct table lencode, distcode;
	short lengths[288 + 32];
	int nlen, ndist, ncode, index;

	nlen = bits(s, 5) + 257;
	ndist = bits(s, 5) + 1;
	ncode = bits(s, 4) + 4;
	if (s->err)
		return -1;
	if (nlen > 286 || ndist > 30) {
		s->err = "bad block header";
		return -1;
	}
	for (index = 0; index < ncode; index++)
		lengths[order[index]] = bits(s, 3);
	for (; index < 19; index++)
		lengths[order[index]] = 0;
	if (s->err || construct(&lencode, CODELENS, 7, lengths, 19) < 0) {
		if (!s->err)
			s->err = "bad code lengths";
		return -1;
	}
	for (index = 0; index < nlen + ndist;) {
		uint32_t e = decode(s, &lencode);
		int sym = VALUE(e), len = 0, rep;

		if (!e)
			return -1;
		if (sym < 16) {
			lengths[index++] = sym;
			continue;
		}
		if (sym == 16) {
			if (index == 0) {
				s->err = "repeat with no length";
				return -1;
			}
			len = lengths[index - 1];
			rep = 3 + bits(s, 2);
		} else if (sym == 17)
			rep = 3 + bits(s, 3);
		else
			rep = 11 + bits(s, 7);
		if (s->err)
			return -1;
		if (index + rep > nlen + ndist) {
			s->err = "too many lengths";
			return -1;
		}
		while (rep--)
			lengths[index++] = len;
	}
	if (lengths[256] == 0) {
		s->err = "no end code";
		return -1;
	}
	if (construct(&lencode, LITLENS, LENROOT, lengths, nlen) < 0 ||
	    construct(&distcode, DISTS, DISTROOT, lengths + nlen, ndist) < 0) {
		s->err = "bad code lengths";
		return -1;
	}
	return codes(s, &lencode, &distcode);
}

static int
skipstring(struct state *s)
{
	int c;

	while ((c = getbyte(s)) > 0)
		;
	return c;
}

int
gunzip(int fd, gz_sink sink, void *arg, const char **err)
{
	static struct state st;
	struct state *s = &st;
	int flags, last, type, i, r = 0;
	uint32_t crc, isize;

	memset(s, 0, sizeof(*s));
	s->fd = fd;
	s->sink = sink;
	s->arg = arg;
	if (getbyte(s) != 0x1f || getbyte(s) != 0x8b || getbyte(s) != 8) {
		*err = s->err ? s->err : "not a gzip file";
		return -1;
	}
	flags = getbyte(s);
	for (i = 0; i < 6; i++)
		getbyte(s);
	if (flags & 0xe0) {
		*err = "unknown gzip flags";
		return -1;
	}
	if (flags & 4) {
		int xlen = getbyte(s);

		xlen |= getbyte(s) << 8;
		while (xlen-- > 0)
			getbyte(s);
	}
	if (flags & 8)
		skipstring(s);
	if (flags & 16)
		skipstring(s);
	if (flags & 2) {
		getbyte(s);
		getbyte(s);
	}
	if (s->err) {
		*err = s->err;
		return -1;
	}
	do {
		last = bits(s, 1);
		type = bits(s, 2);
		if (s->err)
			r = -1;
		else if (type == 0)
			r = stored(s);
		else if (type == 1)
			r = fixed(s);
		else if (type == 2)
			r = dynamic(s);
		else {
			s->err = "bad block type";
			r = -1;
		}
	} while (!last && !r);
	if (!r)
		flush(s);
	if (s->stop)
		return s->stop;
	if (r) {
		*err = s->err;
		return -1;
	}
	s->bitbuf >>= s->bitcnt & 7;
	s->bitcnt -= s->bitcnt & 7;
	crc = bits(s, 16);
	crc |= bits(s, 16) << 16;
	isize = bits(s, 16);
	isize |= bits(s, 16) << 16;
	if (s->err) {
		*err = s->err;
		return -1;
	}
	if (crc != s->crc || isize != s->total) {
		*err = "CRC or length doesn't match: the file is damaged";
		return -1;
	}
	return 0;
}
