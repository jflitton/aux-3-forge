/*
 * sscanf and vsscanf, whose code A/UX keeps outside the shared library, with C99's sizes
 * (hh h ll j z t L), widths, * and sets (%[a-z]). Floating point is read as decimal and
 * converted by the shared library's atof: no hexadecimal, infinity or NaN.
 */
#include <ctype.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum size { CHAR, SHORT, INT, LONG, LONGLONG };

static void
store(void *to, enum size size, unsigned long long n)
{
	if (size == CHAR)
		*(char *)to = n;
	else if (size == SHORT)
		*(short *)to = n;
	else if (size == INT)
		*(int *)to = n;
	else if (size == LONG)
		*(long *)to = n;
	else
		*(long long *)to = n;
}

/* The end of the integer at s, at most width long, and its value; s itself if there's none */
static const char *
integer(const char *s, int width, int base, unsigned long long *n)
{
	const char *start = s, *end = s + width, *digits;
	int neg = 0, d;

	*n = 0;
	if (s < end && (*s == '-' || *s == '+'))
		neg = *s++ == '-';
	if ((base == 0 || base == 16) && end - s > 2 && s[0] == '0' && (s[1] | 32) == 'x' &&
	    isxdigit((unsigned char)s[2])) {
		s += 2;
		base = 16;
	} else if (base == 0)
		base = s < end && *s == '0' ? 8 : 10;
	for (digits = s; s < end && isxdigit((unsigned char)*s); s++) {
		d = isdigit((unsigned char)*s) ? *s - '0' : (*s | 32) - 'a' + 10;
		if (d >= base)
			break;
		*n = *n * base + d;
	}
	if (neg)
		*n = -*n;
	return s == digits ? start : s;
}

/* The same for a floating point number */
static const char *
floating(const char *s, int width, double *x)
{
	const char *start = s, *end = s + width, *e;
	char copy[64];
	int digits = 0;

	if (s < end && (*s == '-' || *s == '+'))
		s++;
	for (; s < end && isdigit((unsigned char)*s); s++)
		digits++;
	if (s < end && *s == '.')
		for (s++; s < end && isdigit((unsigned char)*s); s++)
			digits++;
	if (!digits)
		return start;
	if (s < end && (*s | 32) == 'e') {
		e = s + 1;
		if (e < end && (*e == '-' || *e == '+'))
			e++;
		if (e < end && isdigit((unsigned char)*e))
			for (s = e; s < end && isdigit((unsigned char)*s); s++)
				;
	}
	if (s - start >= (ptrdiff_t)sizeof copy)
		return start;
	memcpy(copy, start, s - start);
	copy[s - start] = '\0';
	*x = atof(copy);
	return s;
}

/* Mark the characters of the set at f, after its [, and return its ] */
static const char *
set(const char *f, char *in)
{
	const char *first;
	int want = 1, c;

	if (*f == '^') {
		want = 0;
		f++;
	}
	memset(in, !want, 256);
	in[0] = 0;
	for (first = f; *f && (*f != ']' || f == first); f++) {
		c = (unsigned char)*f;
		if (f[1] == '-' && f[2] && f[2] != ']')
			for (f += 2; c < (unsigned char)*f; c++)
				in[c] = want;
		in[(unsigned char)*f] = want;
	}
	return f;
}

int
vsscanf(const char *input, const char *f, va_list ap)
{
	const char *s = input, *end;
	char in[256], *to;
	int done = 0, skip, width, longs, base, c;
	enum size size;
	unsigned long long n;
	double x;

	for (; *f; f++) {
		if (isspace((unsigned char)*f)) {
			while (isspace((unsigned char)*s))
				s++;
			continue;
		}
		if (*f != '%') {
			if (*s != *f)
				return !*s && !done ? EOF : done;
			s++;
			continue;
		}
		f++;
		if ((skip = *f == '*'))
			f++;
		for (width = 0; isdigit((unsigned char)*f); f++)
			width = width * 10 + *f - '0';
		size = INT;
		longs = 0;
		for (;; f++) {
			if (*f == 'h')
				size = size == SHORT ? CHAR : SHORT;
			else if (*f == 'l')
				size = ++longs > 1 ? LONGLONG : LONG;
			else if (*f == 'j')
				size = LONGLONG;
			else if (*f == 'L')
				longs = 2;
			else if (*f != 'z' && *f != 't')
				break;
		}
		if (*f == 'n') {
			if (!skip)
				store(va_arg(ap, void *), size, s - input);
			continue;
		}
		if (*f != 'c' && *f != '[')
			while (isspace((unsigned char)*s))
				s++;
		if (*f == '%') {
			if (*s != '%')
				return !*s && !done ? EOF : done;
			s++;
			continue;
		}
		if (!*s)
			return done ? done : EOF;
		c = strlen(s);
		if (*f == 'c' && !width)
			width = 1;
		if (!width || width > c) {
			if (*f == 'c' && width > c)
				return done;
			width = c;
		}
		switch (*f) {
		case 'd':
		case 'u':
		case 'i':
		case 'o':
		case 'x':
		case 'X':
		case 'p':
			base = *f == 'i' ? 0 : *f == 'o' ? 8 : *f == 'd' || *f == 'u' ? 10 : 16;
			if ((end = integer(s, width, base, &n)) == s)
				return done;
			if (!skip)
				store(va_arg(ap, void *), size, n);
			break;
		case 'e':
		case 'E':
		case 'f':
		case 'F':
		case 'g':
		case 'G':
			if ((end = floating(s, width, &x)) == s)
				return done;
			if (skip)
				;
			else if (longs > 1)
				*va_arg(ap, long double *) = x;
			else if (longs)
				*va_arg(ap, double *) = x;
			else
				*va_arg(ap, float *) = x;
			break;
		case 'c':
		case 's':
		case '[':
			end = s;
			if (*f == 'c')
				end += width;
			else if (*f == 's')
				while (end - s < width && !isspace((unsigned char)*end))
					end++;
			else {
				f = set(f + 1, in);
				while (end - s < width && in[(unsigned char)*end])
					end++;
				if (end == s || !*f)
					return done;
			}
			if (!skip) {
				to = va_arg(ap, char *);
				memcpy(to, s, end - s);
				if (*f != 'c')
					to[end - s] = '\0';
			}
			break;
		default:
			return done;
		}
		s = end;
		done += !skip;
	}
	return done;
}

int
sscanf(const char *s, const char *format, ...)
{
	va_list ap;
	int n;

	va_start(ap, format);
	n = vsscanf(s, format, ap);
	va_end(ap);
	return n;
}
