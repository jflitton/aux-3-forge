/* What kind of character a wide character is, in the C locale: libaux's. */
#ifndef _WCTYPE_H
#define _WCTYPE_H

#ifndef _WINT_T
#define _WINT_T
typedef __WINT_TYPE__ wint_t;
#endif
#ifndef WEOF
#define WEOF		((wint_t)-1)
#endif

typedef int wctype_t;	/* which of the classes below, from 1; 0 is none */
typedef int wctrans_t;

int iswalnum(wint_t c);
int iswalpha(wint_t c);
int iswblank(wint_t c);
int iswcntrl(wint_t c);
int iswdigit(wint_t c);
int iswgraph(wint_t c);
int iswlower(wint_t c);
int iswprint(wint_t c);
int iswpunct(wint_t c);
int iswspace(wint_t c);
int iswupper(wint_t c);
int iswxdigit(wint_t c);
int iswctype(wint_t c, wctype_t type);
wint_t towctrans(wint_t c, wctrans_t trans);
wint_t towlower(wint_t c);
wint_t towupper(wint_t c);
wctrans_t wctrans(const char *name);
wctype_t wctype(const char *name);

#endif
