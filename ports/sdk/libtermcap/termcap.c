/*
 * termcap(3), from its description in A/UX's manual and termcap(4)'s of the file. The
 * entry comes from $TERMCAP or /etc/termcap, with what "tc" names put in its place, and
 * is kept whole here, however long it is; the caller's buffer, which programs of the
 * time make 1024 bytes, gets as much as fits.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termcap.h>

#define TERMCAP	"/etc/termcap"
#define BUFSIZE	1024	/* the caller's buffer */
#define DEPTH	32	/* "tc"s followed, in case they go in a circle */

char PC;
char *BC, *UP;
short ospeed;

static char *entry;

/* whether name is one of the names, separated by |, that e starts with */
static int
named(const char *e, const char *name)
{
	size_t n = strlen(name), len;

	for (;; e += len + 1) {
		len = strcspn(e, "|:");
		if (len == n && !strncmp(e, name, n))
			return 1;
		if (e[len] != '|')
			return 0;
	}
}

/* the capability after the one p is in, or NULL; a backslash hides a colon */
static const char *
next(const char *p)
{
	for (; *p && *p != ':'; p++)
		if (*p == '\\' && p[1])
			p++;
	return *p ? p + 1 : NULL;
}

/* what follows id in e's first capability of that name, or NULL */
static const char *
find(const char *e, const char *id)
{
	while (e && (e = next(e)))
		if (e[0] == id[0] && e[0] && e[1] == id[1])
			return e + 2;
	return NULL;
}

/* the next entry in f, its lines joined, in a buffer to free; NULL at the end */
static char *
readentry(FILE *f)
{
	char line[256], *e = NULL, *grown, *p;
	size_t len = 0, n;
	int more = 0;	/* the line isn't whole yet, or the entry goes on after it */

	while (fgets(line, sizeof line, f)) {
		p = line;
		if (!len && (*p == '#' || *p == '\n')) {
			while (!strchr(p, '\n') && fgets(line, sizeof line, f))
				p = line;
			continue;
		}
		if (more == '\\')
			p += strspn(p, " \t");
		n = strlen(p);
		if (!(grown = realloc(e, len + n + 1))) {
			free(e);
			return NULL;
		}
		e = grown;
		memcpy(e + len, p, n + 1);
		len += n;
		more = 0;
		if (!len || e[len - 1] != '\n') {
			more = 1;
			continue;
		}
		e[--len] = '\0';
		if (!len || e[len - 1] != '\\')
			break;
		e[--len] = '\0';
		more = '\\';
	}
	return e;
}

/* name's entry in file, to free; NULL, with *status 0 if it has none, -1 if unreadable */
static char *
lookup(const char *file, const char *name, int *status)
{
	FILE *f = fopen(file, "r");
	char *e;

	*status = f ? 0 : -1;
	if (!f)
		return NULL;
	while ((e = readentry(f)) && !named(e, name))
		free(e);
	fclose(f);
	return e;
}

int
tgetent(char *buf, const char *name)
{
	const char *env = getenv("TERMCAP"), *file = TERMCAP, *tc, *end, *caps;
	char *e = NULL, *other, *joined, id[64];
	size_t n;
	int status, i;

	if (env && *env == '/')
		file = env;
	else if (env && *env && named(env, name) && !(e = strdup(env)))
		return -1;
	if (!e && !(e = lookup(file, name, &status)))
		return status;
	for (i = 0; i < DEPTH && (tc = find(e, "tc")) && *tc == '='; i++) {
		end = next(tc);
		n = end ? (size_t)(end - 1 - ++tc) : strlen(++tc);
		if (n >= sizeof id)
			break;
		memcpy(id, tc, n);
		id[n] = '\0';
		other = lookup(file, id, &status);
		caps = other ? next(other) : NULL;
		if (!caps)
			caps = "";
		if (!end)
			end = "";
		/* the capabilities before "tc" come first, and so win */
		joined = malloc(strlen(e) + strlen(caps) + 2);
		if (joined) {
			n = tc - 3 - e;
			memcpy(joined, e, n);
			strcpy(joined + n, caps);
			n = strlen(joined);
			if (*caps && joined[n - 1] != ':')
				joined[n++] = ':';
			strcpy(joined + n, end);
		}
		free(other);
		free(e);
		if (!(e = joined))
			return -1;
	}
	free(entry);
	entry = e;
	if (buf) {
		strncpy(buf, e, BUFSIZE - 1);
		buf[BUFSIZE - 1] = '\0';
	}
	return 1;
}

int
tgetflag(const char *id)
{
	const char *p = find(entry, id);

	return p && (*p == ':' || !*p);
}

int
tgetnum(const char *id)
{
	const char *p = find(entry, id);

	return p && *p == '#' ? (int)strtol(p + 1, NULL, 0) : -1;
}

char *
tgetstr(const char *id, char **area)
{
	static const char from[] = "Enrtbf", to[] = "\033\n\r\t\b\f";
	const char *p = find(entry, id), *q;
	char *s, *start;
	int c, i;

	if (!p || *p++ != '=')
		return NULL;
	q = next(p);
	if (area)
		s = *area;
	else if (!(s = malloc(q ? (size_t)(q - p) : strlen(p) + 1)))
		return NULL;
	for (start = s; *p && *p != ':'; *s++ = c) {
		c = *p++;
		if (c == '^' && *p)
			c = *p++ & 037;
		else if (c == '\\' && *p) {
			c = *p++;
			if (c >= '0' && c <= '7') {
				c -= '0';
				for (i = 0; i < 2 && *p >= '0' && *p <= '7'; i++)
					c = c * 8 + *p++ - '0';
				if (!c)
					c = 0200;	/* a NUL, less the bit terminals drop */
			} else if ((q = strchr(from, c)))
				c = to[q - from];
		}
	}
	*s++ = '\0';
	if (area)
		*area = s;
	return start;
}

/*
 * cm with the line and column in it. A coordinate sent as a character mustn't be one the
 * terminal driver would change (NUL, control-D, tab or newline), so it goes one further and
 * comes back with BC or UP.
 */
char *
tgoto(const char *cm, int col, int line)
{
	static char out[96];
	char *o = out, back[16], tmp[16];
	const char *move;
	int arg[2], i = 0, n, digits, c;

	arg[0] = line;
	arg[1] = col;
	back[0] = '\0';
	if (!cm)
		return "OOPS";
	while ((c = *cm++)) {
		if (o - out > (int)(sizeof out - sizeof back - sizeof tmp))
			return "OOPS";
		if (c != '%') {
			*o++ = c;
			continue;
		}
		n = arg[i & 1];
		digits = 0;
		switch (c = *cm++) {
		case '%':
			*o++ = '%';
			continue;
		case 'i':
			arg[0]++;
			arg[1]++;
			continue;
		case 'r':
			n = arg[0];
			arg[0] = arg[1];
			arg[1] = n;
			i ^= 2;		/* remembers that they're the other way round */
			continue;
		case 'n':
			arg[0] ^= 0140;
			arg[1] ^= 0140;
			continue;
		case 'B':
			arg[i & 1] = n / 10 * 16 + n % 10;
			continue;
		case 'D':
			arg[i & 1] = n - 2 * (n % 16);
			continue;
		case '>':
			if (!cm[0] || !cm[1])
				return "OOPS";
			if (n > (unsigned char)cm[0])
				arg[i & 1] += (unsigned char)cm[1];
			cm += 2;
			continue;
		case '3':
			digits++;	/* fall through */
		case '2':
			digits += 2;	/* fall through */
		case 'd':
			sprintf(tmp, "%0*d", digits, n);
			strcpy(o, tmp);
			o += strlen(o);
			break;
		case '+':
			if (!*cm)
				return "OOPS";
			n += (unsigned char)*cm++;	/* fall through */
		case '.':
			/* arg 0 is the line, unless %r swapped them */
			move = ((i & 1) == 0) == !(i & 2) ? UP : BC ? BC : "\b";
			while (move && (n == 0 || n == 4 || n == '\t' || n == '\n') &&
			    strlen(back) + strlen(move) < sizeof back) {
				strcat(back, move);
				n++;
			}
			*o++ = n;
			break;
		default:
			return "OOPS";
		}
		i ^= 1;
	}
	strcpy(o, back);
	return out;
}

/* s, then the padding it starts with, in milliseconds, for each line it affects if starred */
int
tputs(const char *s, int lines, int (*out)(int))
{
	/* characters in ten seconds at each speed */
	static const int rate[] = { 0, 50, 75, 110, 134, 150, 200, 300, 600, 1200, 1800,
				    2400, 4800, 9600, 19200, 38400 };
	int tenths = 0;

	if (!s)
		return 0;
	while (*s >= '0' && *s <= '9')
		tenths = tenths * 10 + (*s++ - '0') * 10;
	if (*s == '.') {
		if (*++s >= '0' && *s <= '9')
			tenths += *s - '0';
		while (*s >= '0' && *s <= '9')
			s++;
	}
	if (*s == '*') {
		s++;
		tenths *= lines;
	}
	while (*s)
		out((unsigned char)*s++);
	if (ospeed > 0 && ospeed < (int)(sizeof rate / sizeof *rate))
		for (tenths = (tenths * rate[ospeed] + 50000) / 100000; tenths > 0; tenths--)
			out(PC);
	return 0;
}
