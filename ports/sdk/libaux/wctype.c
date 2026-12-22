/* The classes of wide characters: ctype.h's for a byte, and none for anything else. */
#include <ctype.h>
#include <string.h>
#include <wctype.h>

#define FUNCTION(name, is)	int name(wint_t c) { return (unsigned long)c <= 0xff && is((int)c); }
FUNCTION(iswalnum, isalnum)
FUNCTION(iswalpha, isalpha)
FUNCTION(iswblank, isblank)
FUNCTION(iswcntrl, iscntrl)
FUNCTION(iswdigit, isdigit)
FUNCTION(iswgraph, isgraph)
FUNCTION(iswlower, islower)
FUNCTION(iswprint, isprint)
FUNCTION(iswpunct, ispunct)
FUNCTION(iswspace, isspace)
FUNCTION(iswupper, isupper)
FUNCTION(iswxdigit, isxdigit)

static const struct {
	const char *name;
	int (*is)(wint_t);
} classes[] = {
	{ "alnum", iswalnum }, { "alpha", iswalpha }, { "blank", iswblank },
	{ "cntrl", iswcntrl }, { "digit", iswdigit }, { "graph", iswgraph },
	{ "lower", iswlower }, { "print", iswprint }, { "punct", iswpunct },
	{ "space", iswspace }, { "upper", iswupper }, { "xdigit", iswxdigit },
};
#define NCLASSES	((int)(sizeof classes / sizeof classes[0]))

wctype_t
wctype(const char *name)
{
	int i;

	for (i = 0; i < NCLASSES; i++)
		if (!strcmp(classes[i].name, name))
			return i + 1;
	return 0;
}

int
iswctype(wint_t c, wctype_t type)
{
	return type > 0 && type <= NCLASSES && classes[type - 1].is(c);
}

wint_t
towlower(wint_t c)
{
	return iswupper(c) ? c - 'A' + 'a' : c;
}

wint_t
towupper(wint_t c)
{
	return iswlower(c) ? c - 'a' + 'A' : c;
}

wctrans_t
wctrans(const char *name)
{
	return !strcmp(name, "tolower") ? 1 : !strcmp(name, "toupper") ? 2 : 0;
}

wint_t
towctrans(wint_t c, wctrans_t trans)
{
	return trans == 1 ? towlower(c) : trans == 2 ? towupper(c) : c;
}
