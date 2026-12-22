/* strftime, in the C locale, with C99's conversions; asctime and ctime on it; and clock. */
#include <langinfo.h>
#include <string.h>
#include <sys/times.h>
#include <time.h>
#include "libaux.h"

struct out {
	char *s;
	size_t n, len;	/* room, and what's been written */
};

static void
put(struct out *o, const char *s, size_t len)
{
	if (o->len + len < o->n)
		memcpy(o->s + o->len, s, len);
	o->len += len;
}

/* v in at least width places, filled with pad */
static void
number(struct out *o, long v, int width, char pad)
{
	char buf[16], *p = buf + sizeof buf;
	unsigned long u = v < 0 ? -(unsigned long)v : (unsigned long)v;

	do
		*--p = '0' + u % 10;
	while (u /= 10);
	while (p > buf + sizeof buf - width)
		*--p = pad;
	if (v < 0)
		*--p = '-';
	put(o, p, buf + sizeof buf - p);
}

/* ISO 8601's week, which starts on Monday: week 1 has the year's first Thursday */
static int
iso_week(const struct tm *tm, long *year)
{
	int wday = (tm->tm_wday + 6) % 7;
	int week = (tm->tm_yday - wday + 10) / 7;
	long y = tm->tm_year + 1900L;
	int leap, jan1;

	if (week < 1) {		/* the last week of the year before */
		y--;
		leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		week = (tm->tm_yday + 365 + leap - wday + 10) / 7;
	} else if (week == 53) {
		leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		jan1 = ((wday - tm->tm_yday) % 7 + 7) % 7;
		if (jan1 != 3 && !(leap && jan1 == 2)) {
			week = 1;
			y++;
		}
	}
	*year = y;
	return week;
}

static void
format(struct out *o, const char *f, const struct tm *tm)
{
	long year = tm->tm_year + 1900L, v;
	const char *s;
	int hour12 = tm->tm_hour % 12 ? tm->tm_hour % 12 : 12, week;

	for (; *f; f++) {
		if (*f != '%') {
			put(o, f, 1);
			continue;
		}
		f++;
		if ((*f == 'E' || *f == 'O') && f[1])	/* the C locale has no others */
			f++;
		s = NULL;
		switch (*f) {
		case 'a': s = nl_langinfo(ABDAY_1 + tm->tm_wday); break;
		case 'A': s = nl_langinfo(DAY_1 + tm->tm_wday); break;
		case 'b':
		case 'h': s = nl_langinfo(ABMON_1 + tm->tm_mon); break;
		case 'B': s = nl_langinfo(MON_1 + tm->tm_mon); break;
		case 'c': format(o, nl_langinfo(D_T_FMT), tm); break;
		case 'C': number(o, year / 100, 2, '0'); break;
		case 'd': number(o, tm->tm_mday, 2, '0'); break;
		case 'D':
		case 'x': format(o, "%m/%d/%y", tm); break;
		case 'e': number(o, tm->tm_mday, 2, ' '); break;
		case 'F': format(o, "%Y-%m-%d", tm); break;
		case 'g':
			iso_week(tm, &v);
			number(o, v % 100, 2, '0');
			break;
		case 'G':
			iso_week(tm, &v);
			number(o, v, 1, '0');
			break;
		case 'H': number(o, tm->tm_hour, 2, '0'); break;
		case 'I': number(o, hour12, 2, '0'); break;
		case 'j': number(o, tm->tm_yday + 1, 3, '0'); break;
		case 'm': number(o, tm->tm_mon + 1, 2, '0'); break;
		case 'M': number(o, tm->tm_min, 2, '0'); break;
		case 'n': s = "\n"; break;
		case 'p': s = nl_langinfo(tm->tm_hour < 12 ? AM_STR : PM_STR); break;
		case 'r': format(o, "%I:%M:%S %p", tm); break;
		case 'R': format(o, "%H:%M", tm); break;
		case 'S': number(o, tm->tm_sec, 2, '0'); break;
		case 't': s = "\t"; break;
		case 'T':
		case 'X': format(o, "%H:%M:%S", tm); break;
		case 'u': number(o, tm->tm_wday ? tm->tm_wday : 7, 1, '0'); break;
		case 'U': number(o, (tm->tm_yday + 7 - tm->tm_wday) / 7, 2, '0'); break;
		case 'V':
			week = iso_week(tm, &v);
			number(o, week, 2, '0');
			break;
		case 'w': number(o, tm->tm_wday, 1, '0'); break;
		case 'W':
			number(o, (tm->tm_yday + 7 - (tm->tm_wday + 6) % 7) / 7, 2, '0');
			break;
		case 'y': number(o, (year % 100 + 100) % 100, 2, '0'); break;
		case 'Y': number(o, year, 1, '0'); break;
		case 'z':
			if (tm->tm_isdst < 0)
				break;
			v = __aux_gmtoff(tm) / 60;
			put(o, v < 0 ? "-" : "+", 1);
			v = v < 0 ? -v : v;
			number(o, v / 60 * 100 + v % 60, 4, '0');
			break;
		case 'Z':
			if (tm->tm_isdst < 0)
				break;
			tzset();
			s = tzname[tm->tm_isdst > 0];
			break;
		case '\0': return;
		default: put(o, f, 1);
		}
		if (s)
			put(o, s, strlen(s));
	}
}

size_t
strftime(char *s, size_t n, const char *f, const struct tm *tm)
{
	struct out o;

	o.s = s;
	o.n = n;
	o.len = 0;
	format(&o, f, tm);
	if (o.len >= n)
		return 0;
	s[o.len] = '\0';
	return o.len;
}

/* The CPU time used: times counts it in ticks. */
clock_t
clock(void)
{
	struct tms t;

	times(&t);
	return (clock_t)((t.tms_utime + t.tms_stime) * (long long)CLOCKS_PER_SEC / CLK_TCK);
}

char *
asctime(const struct tm *tm)
{
	static char buf[32];

	strftime(buf, sizeof buf, "%a %b %e %H:%M:%S %Y\n", tm);
	return buf;
}

char *
ctime(const time_t *t)
{
	return asctime(localtime(t));
}
