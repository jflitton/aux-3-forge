/* Wide characters in the C locale: each is a byte, 0 to 255. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

wint_t
btowc(int c)
{
	return c == EOF ? WEOF : (wint_t)(unsigned char)c;
}

int
wctob(wint_t c)
{
	return (unsigned long)c > 0xff ? EOF : (int)c;
}

int
mbsinit(const mbstate_t *ps)
{
	return 1;
}

size_t
mbrtowc(wchar_t *wc, const char *s, size_t n, mbstate_t *ps)
{
	if (!s)
		return 0;
	if (!n)
		return (size_t)-2;
	if (wc)
		*wc = (unsigned char)*s;
	return *s != '\0';
}

size_t
mbrlen(const char *s, size_t n, mbstate_t *ps)
{
	return mbrtowc(NULL, s, n, ps);
}

size_t
wcrtomb(char *s, wchar_t wc, mbstate_t *ps)
{
	if (!s)
		return 1;
	if ((unsigned long)wc > 0xff) {
		errno = EINVAL;	/* A/UX has no EILSEQ */
		return (size_t)-1;
	}
	*s = (char)wc;
	return 1;
}

size_t
mbsrtowcs(wchar_t *wcs, const char **sp, size_t n, mbstate_t *ps)
{
	const char *s = *sp;
	size_t i;

	if (!wcs)
		return strlen(s);
	for (i = 0; i < n; i++)
		if (!(wcs[i] = (unsigned char)s[i])) {
			*sp = NULL;
			return i;
		}
	*sp = s + i;
	return i;
}

size_t
wcsrtombs(char *s, const wchar_t **wcsp, size_t n, mbstate_t *ps)
{
	const wchar_t *wcs = *wcsp;
	size_t i;

	for (i = 0; !s || i < n; i++) {
		if ((unsigned long)wcs[i] > 0xff) {
			if (s)
				*wcsp = wcs + i;
			errno = EINVAL;	/* A/UX has no EILSEQ */
			return (size_t)-1;
		}
		if (s)
			s[i] = (char)wcs[i];
		if (!wcs[i]) {
			if (s)
				*wcsp = NULL;
			return i;
		}
	}
	*wcsp = wcs + i;
	return i;
}

size_t
wcslen(const wchar_t *s)
{
	size_t n = 0;

	while (s[n])
		n++;
	return n;
}

wchar_t *
wcscpy(wchar_t *d, const wchar_t *s)
{
	return wmemcpy(d, s, wcslen(s) + 1);
}

wchar_t *
wcscat(wchar_t *d, const wchar_t *s)
{
	wcscpy(d + wcslen(d), s);
	return d;
}

int
wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
	for (; n; n--, a++, b++)
		if (*a != *b)
			return *a < *b ? -1 : 1;
		else if (!*a)
			break;
	return 0;
}

int
wcscmp(const wchar_t *a, const wchar_t *b)
{
	return wcsncmp(a, b, (size_t)-1);
}

int
wcscoll(const wchar_t *a, const wchar_t *b)
{
	return wcscmp(a, b);
}

wchar_t *
wcschr(const wchar_t *s, wchar_t c)
{
	return wmemchr(s, c, wcslen(s) + 1);
}

/* Columns on the screen: one for what prints, none for NUL, -1 for control characters */
int
wcwidth(wchar_t c)
{
	return c == 0 ? 0 : c >= ' ' && c < 0177 ? 1 : -1;
}

int
wcswidth(const wchar_t *s, size_t n)
{
	size_t i;

	for (i = 0; i < n && s[i]; i++)
		if (wcwidth(s[i]) < 0)
			return -1;
	return (int)i;
}

wchar_t *
wmemchr(const wchar_t *s, wchar_t c, size_t n)
{
	for (; n; n--, s++)
		if (*s == c)
			return (wchar_t *)s;
	return NULL;
}

int
wmemcmp(const wchar_t *a, const wchar_t *b, size_t n)
{
	for (; n; n--, a++, b++)
		if (*a != *b)
			return *a < *b ? -1 : 1;
	return 0;
}

wchar_t *
wmemcpy(wchar_t *d, const wchar_t *s, size_t n)
{
	return memcpy(d, s, n * sizeof *d);
}

wchar_t *
wmemmove(wchar_t *d, const wchar_t *s, size_t n)
{
	return memmove(d, s, n * sizeof *d);
}

wchar_t *
wmemset(wchar_t *d, wchar_t c, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		d[i] = c;
	return d;
}
