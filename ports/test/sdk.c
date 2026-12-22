/*
 * Checks of libaux and the headers against A/UX: each line is "ok" or "FAIL" and what
 * was checked, and the exit status is the number of failures.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <langinfo.h>
#include <limits.h>
#include <pwd.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <termcap.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

static int failures;
static volatile int caught;

static void
check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) {
		printf("     errno %d: %s\n", errno, strerror(errno));
		failures++;
	}
}

static void
handler(int sig)
{
	caught = sig;
}

static jmp_buf jb;
static sigjmp_buf sjb;

/* longjmp from here leaves fp2 as this left it, unless longjmp restores it */
static void
clobber_and_jump(void)
{
	__asm__ volatile ("fmove.l #9, %%fp2" : : : "fp2");
	longjmp(jb, 7);
}

static int
fp2_kept(void)
{
	double before = 2.5, after = 0;

	__asm__ volatile ("fmove.x %0, %%fp2" : : "f"(before) : "fp2");
	if (setjmp(jb) == 0)
		clobber_and_jump();
	__asm__ volatile ("fmove.x %%fp2, %0" : "=f"(after));
	return after == 2.5;
}

/* strftime of a time given as Greenwich's, in TZ */
static int
formats(time_t t, const char *format, const char *want)
{
	char buf[160];
	size_t n = strftime(buf, sizeof buf, format, localtime(&t));

	if (n == strlen(want) && !strcmp(buf, want))
		return 1;
	printf("     %s: got \"%s\", not \"%s\"\n", format, n ? buf : "", want);
	return 0;
}

static void
times_and_names(void)
{
	char buf[8];
	clock_t start;
	time_t t = 1009843199;	/* 2001-12-31 23:59:59 UTC, a Monday, in ISO week 1 of 2002 */
	volatile long n;

	setenv("TZ", "GMT0", 1);
	check(formats(t, "%Y-%m-%d %H:%M:%S %y %C %e", "2001-12-31 23:59:59 01 20 31") &&
	      formats(t, "%a %A %b %B %h", "Mon Monday Dec December Dec") &&
	      formats(t, "%I %p %j %u %w %%%n%t", "11 PM 365 1 1 %\n\t"), "strftime");
	check(formats(t, "%c|%x|%X|%D|%F|%T|%R|%r",
		      "Mon Dec 31 23:59:59 2001|12/31/01|23:59:59|12/31/01|2001-12-31|"
		      "23:59:59|23:59|11:59:59 PM"), "  its combinations");
	check(formats(t, "%G-W%V %g %U %W", "2002-W01 02 52 53") &&
	      formats(1104537600, "%G-W%V %U %W", "2004-W53 00 00") &&	/* Saturday 2005-01-01 */
	      formats(1230768000, "%G-W%V", "2009-W01") &&		/* Thursday 2009-01-01 */
	      formats(1262304000, "%G-W%V", "2009-W53"), "  week numbers");
	check(formats(t, "%z %Z", "+0000 GMT"), "  %z and %Z in Greenwich");
	setenv("TZ", "PST8PDT", 1);
	check(formats(646790400, "%H %z %Z", "17 -0700 PDT") &&
	      formats(631152000, "%H %z %Z", "16 -0800 PST"), "  in California, summer and winter");
	setenv("TZ", "IST-5:30", 1);
	check(formats(0, "%H:%M %z", "05:30 +0530"), "  east of Greenwich, by half an hour");
	check(!strcmp(asctime(gmtime(&t)), "Mon Dec 31 23:59:59 2001\n") &&
	      !strcmp(ctime(&(time_t){ 0 }), "Thu Jan  1 05:30:00 1970\n"),
	      "asctime, and ctime in local time");
	check(strftime(buf, 5, "%Y", gmtime(&t)) == 4 && strftime(buf, 4, "%Y", gmtime(&t)) == 0,
	      "  0 when it doesn't fit");
	check(!strcmp(nl_langinfo(MON_12), "December") && !strcmp(nl_langinfo(ABDAY_1), "Sun") &&
	      !strcmp(nl_langinfo(999), ""), "nl_langinfo: names of months and days");

	start = clock();
	for (n = 0; n < 20000000; n++)
		;
	check(start >= 0 && clock() > start, "clock counts CPU time");
	check(strtoimax("-9000000000", NULL, 10) == -9000000000LL &&
	      strtoumax("18446744073709551615", NULL, 10) == UINTMAX_MAX, "strtoimax, strtoumax");
}

static int
list(const char *path, char *const *argv)
{
	return execl(path, argv[0], argv[1], argv[2], NULL);
}

/* What a child that runs this name says, and its exit status */
static int
runs(int (*exec)(const char *, char *const *), const char *name, const char *want, int code)
{
	char *argv[] = { "zero", "one two", "three", NULL }, buf[80];
	int fds[2], status, n = 0, r;
	pid_t pid;

	pipe(fds);
	if ((pid = fork()) == 0) {
		dup2(fds[1], 1);
		close(fds[0]);
		close(fds[1]);
		exec(name, argv);
		_exit(errno == ENOENT ? 100 : errno == EACCES ? 101 : 102);
	}
	close(fds[1]);
	while ((r = read(fds[0], buf + n, sizeof buf - 1 - n)) > 0)
		n += r;
	close(fds[0]);
	buf[n] = '\0';
	waitpid(pid, &status, 0);
	if (!strcmp(buf, want) && WIFEXITED(status) && WEXITSTATUS(status) == code)
		return 1;
	printf("     %s: said \"%s\", status %x\n", name, buf, status & 0xffff);
	return 0;
}

static void
script(const char *path, const char *text, int mode)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

	write(fd, text, strlen(text));
	close(fd);
	chmod(path, mode);
}

static void
programs(void)
{
	char *path = strdup(getenv("PATH"));
	struct rlimit limit;

	mkdir("/tmp/sdk1", 0755);
	mkdir("/tmp/sdk2", 0755);
	script("/tmp/sdk1/both", "echo not to be run\n", 0644);
	script("/tmp/sdk2/both", "echo $1/$2/$#; exit 5\n", 0755);
	script("/tmp/sdk1/no", "echo not to be run\n", 0644);
	check(runs(execv, "/bin/echo", "one two three\n", 0), "execv");
	check(runs(execv, "echo", "", 100), "  doesn't look in PATH");
	check(runs(list, "/bin/echo", "one two three\n", 0), "execl");
	setenv("PATH", "/no/such/dir:/tmp/sdk1:/tmp/sdk2:/bin", 1);
	check(runs(execvp, "echo", "one two three\n", 0), "execvp looks in PATH");
	check(runs(execvp, "both", "one two/three/2\n", 5),
	      "  passes over a file it may not run, and gives a script to sh");
	check(runs(execvp, "/tmp/sdk2/both", "one two/three/2\n", 5), "  a whole path");
	check(runs(execvp, "nosuch", "", 100), "  ENOENT if there's none");
	check(runs(execvp, "no", "", 101), "  EACCES if there's only one it may not run");
	setenv("PATH", path, 1);
	free(path);
	remove("/tmp/sdk1/both");
	remove("/tmp/sdk1/no");
	remove("/tmp/sdk2/both");
	rmdir("/tmp/sdk1");
	rmdir("/tmp/sdk2");

	check(getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_cur == getdtablesize() &&
	      limit.rlim_cur >= 20, "getrlimit: open files");
	check(getrlimit(RLIMIT_FSIZE, &limit) == 0 && limit.rlim_cur >= 1024 * 1024,
	      "  a file's size");
	check(getrlimit(99, &limit) == -1 && errno == EINVAL, "  EINVAL for what there isn't");
}

/* open(path, flags) gives errno want, or 0 if it opens; a file it makes is removed */
static int
opens(const char *path, int flags, int want)
{
	int fd = open(path, flags, 0644), got = fd < 0 ? errno : 0;

	if (fd >= 0) {
		if (fcntl(fd, F_GETFL, 0) & O_NOFOLLOW)
			printf("     the kernel was given O_NOFOLLOW\n");
		close(fd);
	}
	if (got != want)
		printf("     %s: errno %d, not %d\n", path, got, want);
	return got == want;
}

static void
links(void)
{
	mkdir("/tmp/sdkd", 0755);
	script("/tmp/sdkd/file", "text", 0644);
	symlink("file", "/tmp/sdkd/link");
	symlink("nowhere", "/tmp/sdkd/dangling");
	symlink("sdkd", "/tmp/sdkl");
	check(opens("/tmp/sdkd/link", O_RDONLY, 0) &&
	      opens("/tmp/sdkd/link", O_RDONLY | O_NOFOLLOW, ELOOP), "O_NOFOLLOW refuses a link");
	check(opens("/tmp/sdkl", O_RDONLY | O_NOFOLLOW, ELOOP), "  and one to a directory");
	check(opens("/tmp/sdkd/dangling", O_WRONLY | O_CREAT | O_NOFOLLOW, ELOOP) &&
	      access("/tmp/sdkd/nowhere", F_OK) == -1, "  and makes no file through one");
	check(opens("/tmp/sdkd/file", O_RDONLY | O_NOFOLLOW, 0) &&
	      opens("/tmp/sdkl/file", O_RDONLY | O_NOFOLLOW, 0) &&
	      opens("/tmp/sdkd/new", O_WRONLY | O_CREAT | O_NOFOLLOW, 0) &&
	      opens("/tmp/sdkd/none", O_RDONLY | O_NOFOLLOW, ENOENT),
	      "  but opens a file, through a linked directory too, and makes one");
	remove("/tmp/sdkl");
	remove("/tmp/sdkd/link");
	remove("/tmp/sdkd/dangling");
	remove("/tmp/sdkd/file");
	remove("/tmp/sdkd/new");
	check(rmdir("/tmp/sdkd") == 0, "  and nothing else was made");
}

static void
wide(void)
{
	static const wchar_t abc[] = { 'a', 'b', 'c', 0 };
	const wchar_t *from = abc;
	const char *s = "a\351c";
	wchar_t w[8];
	mbstate_t state;
	char buf[8];

	memset(&state, 0, sizeof state);
	check(mbrtowc(w, s + 1, 2, &state) == 1 && w[0] == 0351 && mbsinit(&state),
	      "mbrtowc: a byte is a character");
	check(mbrtowc(w, "", 1, &state) == 0 && mbrtowc(w, s, 0, &state) == (size_t)-2,
	      "  a NUL, and nothing");
	check(mbsrtowcs(w, &s, 8, &state) == 3 && !s && w[1] == 0351 && w[3] == 0, "mbsrtowcs");
	check(wcsrtombs(buf, &from, 8, &state) == 3 && !from && !strcmp(buf, "abc"), "wcsrtombs");
	check(wcrtomb(buf, 0x20ac, &state) == (size_t)-1, "wcrtomb refuses what isn't a byte");
	check(wcslen(wcscat(wcscpy(w, abc), abc)) == 6 && !wcsncmp(w + 3, abc, 3) &&
	      wcscmp(w, abc) > 0 && wcschr(w, 'c') == w + 2 && !wcschr(w, 'z'),
	      "wcslen, wcscpy, wcscat, wcscmp, wcschr");
	check(wcwidth('a') == 1 && wcwidth('\n') == -1 && wcswidth(abc, 9) == 3, "wcwidth");
	check(btowc(0351) == 0351 && btowc(EOF) == WEOF && wctob(0x20ac) == EOF, "btowc, wctob");
	check(iswalpha('q') && !iswalpha('1') && !iswalpha(0x20ac) && !iswalpha(WEOF) &&
	      towupper('q') == 'Q' && towlower('Q') == 'q', "iswalpha, towupper, towlower");
	check(iswctype('7', wctype("digit")) && !iswctype('x', wctype("digit")) &&
	      wctype("nosuch") == 0 && !iswctype('x', 0), "wctype, iswctype");
}

static void
scanning(void)
{
	char s[16], c[4] = "", name[256];
	signed char hh;
	short h;
	int i = 0, j = 0, n = 0;
	unsigned u = 0;
	long l;
	long long ll;
	float f;
	double d;
	FILE *file;

	check(sscanf("'a 12 7", "'%c %ld %u", c, &l, &u) == 3 && c[0] == 'a' && l == 12 && u == 7,
	      "sscanf: %c %ld %u");
	check(sscanf("0xFf -1a 017 0x1F", "%x %x %i %i", &u, &i, &j, &n) == 4 && u == 255 &&
	      i == -26 && j == 15 && n == 31, "  %x and %i");
	check(sscanf("300 70000 -9000000000", "%hhd %hd %lld", &hh, &h, &ll) == 3 && hh == 44 &&
	      h == 4464 && ll == -9000000000LL, "  %hhd %hd %lld");
	check(sscanf("12345 skip rest", "%2d%*d %*s %15s%n", &i, s, &n) == 2 && i == 12 &&
	      !strcmp(s, "rest") && n == 15, "  widths, * and %n");
	check(sscanf("key-1=a]b", "%15[a-z0-9-]=%3[]a]%c", s, name, c) == 3 &&
	      !strcmp(s, "key-1") && !strcmp(name, "a]") && c[0] == 'b' &&
	      sscanf("one,two", "%15[^,]", s) == 1 && !strcmp(s, "one"), "  sets");
	check(sscanf("-1.5e2 .25 3x", "%f %lf %lf%c", &f, &d, &d, c) == 4 && f == -150 && d == 3 &&
	      c[0] == 'x', "  %f and %lf");
	check(sscanf("", "%d", &i) == EOF && sscanf("  ", "%s", s) == EOF && sscanf("x", "%d", &i) == 0 &&
	      sscanf("5 x", "%d %d", &i, &j) == 1 && sscanf("5%", "%d%%", &i) == 1 &&
	      sscanf("0x", "%x", &u) == 1 && u == 0, "  what it returns when it can't go on");

	memset(name, '#', sizeof name);
	check(gethostname(name, sizeof name) == 0 && memchr(name, 0, sizeof name) && name[0],
	      "gethostname");
	printf("     host %s\n", name);
	memset(s, '#', sizeof s);
	check(gethostname(s, 2) == 0 && !strncmp(s, name, 2) && s[2] == '#',
	      "  writes no more than there's room for");

	file = fopen("/etc/passwd", "r");
	fread(s, 1, 4, file);
	while (fgetc(file) != EOF)
		;
	rewind(file);
	check(!feof(file) && fread(name, 1, 4, file) == 4 && !memcmp(s, name, 4), "rewind");
	fclose(file);
}

/* tputs's output, which put collects */
static char sent[256];
static int nsent;

static int
put(int c)
{
	if (nsent < (int)sizeof sent)
		sent[nsent++] = c;
	return c;
}

static int
goes(const char *cm, int col, int line, const char *want)
{
	return !strcmp(tgoto(cm, col, line), want);
}

static void
processes(void)
{
	char line[80], name[] = "/tmp/sdkXXXXXX";
	struct sigaction sa, now;
	FILE *f, *g;
	int status;

	check(system(NULL) != 0, "system(NULL): there's a shell");
	status = system("exit 3");
	check(WIFEXITED(status) && WEXITSTATUS(status) == 3, "system: exit status");
	status = system("exit 200");
	check(status > 0 && WEXITSTATUS(status) == 200, "  one over 127 isn't negative");
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = handler;
	sigaction(SIGINT, &sa, NULL);
	caught = 0;
	status = system("kill -9 $$");
	check(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL,
	      "  a command that a signal ended");
	status = system("kill -2 $$; exit 0");
	check(status != 0, "  an interrupt reaches the command");
	status = system("kill -2 $PPID");
	sigaction(SIGINT, NULL, &now);
	check(caught == 0 && now.sa_handler == handler,
	      "  an interrupt is ignored meanwhile, and handled again after");
	signal(SIGINT, SIG_DFL);

	f = popen("echo one; echo two; exit 4", "r");
	check(f && fgets(line, sizeof line, f) && !strcmp(line, "one\n") &&
	      fgets(line, sizeof line, f) && !strcmp(line, "two\n") &&
	      !fgets(line, sizeof line, f), "popen: reads a command's output");
	status = pclose(f);
	check(WIFEXITED(status) && WEXITSTATUS(status) == 4, "pclose: exit status");
	close(mkstemp(name));
	sprintf(line, "sort >%s", name);
	f = popen(line, "w");
	g = popen("cat >/dev/null", "w");
	check(f && g && fputs("b\na\n", f) >= 0 && pclose(f) == 0,
	      "popen: writes to a command, with another open");
	pclose(g);
	f = fopen(name, "r");
	check(f && fgets(line, sizeof line, f) && !strcmp(line, "a\n"), "  which read it");
	if (f)
		fclose(f);
	remove(name);
	errno = 0;
	check(pclose(stdin) == -1 && errno == ECHILD, "pclose of a stream popen didn't open");
}

static void
terminal(void)
{
	char buf[1024], area[1024], *p = area, *s;

	unsetenv("TERMCAP");
	check(tgetent(buf, "no such terminal") == 0, "tgetent: 0 for an unknown terminal");
	check(tgetent(buf, "mac2cs") == 1 && !strncmp(buf, "m3|mac2cs", 9),
	      "tgetent finds mac2cs in /etc/termcap");
	check(tgetflag("km") && !tgetflag("hc"), "  tgetflag");
	check(tgetnum("co") == 80 && tgetnum("li") == 24 && tgetnum("sg") == -1,
	      "  tgetnum, from vt100, which it names with tc");
	s = tgetstr("ku", &p);
	check(s == area && !strcmp(s, "\033OA") && p == area + 4, "  tgetstr");
	check(tgetstr("zz", &p) == NULL, "  tgetstr of what it hasn't got");
	check((s = tgetstr("cm", &p)) && goes(s, 4, 9, "5\033[10;5H"), "  tgoto with its cm");
	ospeed = 0;
	nsent = 0;
	tputs(tgetstr("cl", &p), 1, put);
	check(nsent == 8 && !memcmp(sent, "\033[;H\033[2J", 8), "  tputs leaves out the padding");

	setenv("TERMCAP", "xx|mine|my own:am:co#0120:k1=^A\\072\\E\\\\\\0:li@:tc=vt100:", 1);
	check(tgetent(buf, "mine") == 1 && tgetflag("am") && tgetnum("co") == 80,
	      "tgetent takes an entry from TERMCAP");
	check((s = tgetstr("k1", NULL)) && !strcmp(s, "\001:\033\\\200"), "  its escapes");
	check(tgetnum("li") == -1 && tgetstr("ce", &p) != NULL,
	      "  li@ hides vt100's lines, but not the rest");
	check(tgetent(NULL, "vt100") == 1 && tgetnum("li") == 24,
	      "  and other terminals still come from the file");
	setenv("TERMCAP", "/no/such/file", 1);
	check(tgetent(buf, "vt100") == -1, "tgetent: -1 if the file can't be read");
	unsetenv("TERMCAP");

	check(goes("%r%d,%2,%%", 7, 3, "7,03,%") && goes("%3%3", 7, 123, "123007"), "tgoto: %r %d %2 %3 %%");
	check(goes("%+ %+ ", 1, 2, "\"!") && goes("%i%.%.", 64, 65, "BA"), "tgoto: %+ %i %.");
	UP = "U";
	BC = NULL;
	check(goes("%.%.", 10, 4, "\005\013U\b"), "  avoiding control-D and newline");
	check(goes("%q", 1, 1, "OOPS"), "  OOPS for what it doesn't know");

	ospeed = 13;	/* B9600 */
	PC = '*';
	nsent = 0;
	tputs("5x", 1, put);
	check(nsent == 6 && !memcmp(sent, "x*****", 6), "tputs pads for the speed");
	nsent = 0;
	tputs("2.5*x", 4, put);
	check(nsent == 11, "  and for the lines affected");
}

int
main(void)
{
	char cwd[PATH_MAX], name[] = "/tmp/sdkXXXXXX", *end;
	struct stat st, st2;
	struct dirent *de;
	struct timeval tv;
	struct sigaction sa;
	struct tm *tm, copy;
	sigset_t set, pending;
	time_t t, back;
	DIR *d;
	FILE *f;
	int fd, found;

	setbuf(stdout, NULL);
	check(getcwd(cwd, sizeof cwd) && cwd[0] == '/', "getcwd");
	printf("     cwd %s\n", cwd);
	check(getcwd(cwd, 2) == NULL && errno == ERANGE, "getcwd too small: ERANGE");

	check(stat("/etc", &st) == 0 && S_ISDIR(st.st_mode), "stat /etc is a directory");
	fd = open("/etc", O_RDONLY);
	check(fd >= 0 && fstat(fd, &st2) == 0 && S_ISDIR(st2.st_mode), "fstat of open /etc");
	check(st.st_ino == st2.st_ino && st.st_dev == st2.st_dev, "  same inode as stat");
	printf("     /etc: dev %d ino %lu mode %o nlink %d uid %d mtime %ld size %ld\n",
	       st.st_dev, st.st_ino, st.st_mode, st.st_nlink, st.st_uid, (long)st.st_mtime,
	       (long)st.st_size);
	close(fd);

	found = 0;
	check((d = opendir("/etc")) != NULL, "opendir /etc");
	while (d && (de = readdir(d)))
		if (!strcmp(de->d_name, "inittab")) {
			check(stat("/etc/inittab", &st) == 0 && st.st_ino == de->d_ino,
			      "readdir's d_ino matches stat's st_ino");
			found = 1;
		}
	check(found, "readdir found inittab");
	if (d)
		check(closedir(d) == 0, "closedir");

	check(gettimeofday(&tv, NULL) == 0 && tv.tv_sec > 600000000, "gettimeofday");
	t = time(NULL);
	check(t >= tv.tv_sec && t - tv.tv_sec < 5, "time agrees with gettimeofday");
	tm = gmtime(&(time_t){ 946684800 });
	check(tm->tm_year == 100 && tm->tm_mon == 0 && tm->tm_mday == 1 && tm->tm_wday == 6 &&
	      tm->tm_yday == 0, "gmtime 2000-01-01 was a Saturday");
	putenv("TZ=PST8PDT");
	tm = localtime(&(time_t){ 646790400 });	/* 1990-07-01 00:00 UTC */
	printf("     localtime: %d-%02d-%02d %02d:%02d dst %d %s/%s\n", tm->tm_year + 1900,
	       tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_isdst, tzname[0],
	       tzname[1]);
	check(tm->tm_hour == 17 && tm->tm_isdst == 1 && !strcmp(tzname[0], "PST") &&
	      !strcmp(tzname[1], "PDT") && timezone == 8 * 3600L, "localtime: PDT in July 1990");
	copy = *tm;
	back = mktime(&copy);
	check(back == 646790400, "mktime inverts localtime");

	check(strtol("  -0x1F", &end, 0) == -31 && *end == '\0', "strtol hex");
	check(strtoul("4294967295", NULL, 10) == 4294967295UL, "strtoul max");
	errno = 0;
	check(strtol("99999999999", NULL, 10) == LONG_MAX && errno == ERANGE, "strtol overflow");

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = handler;
	check(sigaction(SIGUSR1, &sa, NULL) == 0, "sigaction");
	kill(getpid(), SIGUSR1);
	check(caught == SIGUSR1, "  handler ran");
	caught = 0;
	kill(getpid(), SIGUSR1);
	check(caught == SIGUSR1, "  and stays installed");
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	caught = 0;
	sigprocmask(SIG_BLOCK, &set, NULL);
	kill(getpid(), SIGUSR1);
	check(caught == 0 && sigpending(&pending) == 0 && sigismember(&pending, SIGUSR1),
	      "sigprocmask blocks, sigpending sees it");
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	check(caught == SIGUSR1, "  delivered when unblocked");

	fd = mkstemp(name);
	check(fd >= 0 && strncmp(name, "/tmp/sdk", 8) == 0, "mkstemp");
	check(dup2(fd, 9) == 9, "dup2");
	check((f = fdopen(9, "w")) != NULL && fprintf(f, "%lld\n", 1LL << 40) == 14 &&
	      fclose(f) == 0, "fdopen, fprintf, fclose");
	check(stat(name, &st) == 0 && st.st_size == 14, "  wrote 14 bytes");
	check(remove(name) == 0, "remove");

	check(strcmp(getprogname(), "sdk") == 0, "getprogname");

	{
		volatile int n = 0;
		int r = setjmp(jb);

		if (r == 0) {
			n = 1;
			longjmp(jb, 0);
		}
		check(r == 1 && n == 1, "setjmp, longjmp(env, 0) returns 1");
	}
	check(fp2_kept(), "  longjmp restores fp2");
	sigemptyset(&set);
	sigprocmask(SIG_SETMASK, &set, NULL);
	if (sigsetjmp(sjb, 1) == 0) {
		sigaddset(&set, SIGUSR1);
		sigprocmask(SIG_BLOCK, &set, NULL);
		siglongjmp(sjb, 1);
	}
	sigprocmask(SIG_BLOCK, NULL, &set);
	check(!sigismember(&set, SIGUSR1), "siglongjmp restores the signal mask");

	{
		struct passwd *pw = getpwnam("root");

		check(pw && pw->pw_uid == 0 && !strcmp(pw->pw_dir, "/"), "getpwnam root");
		pw = getpwuid(0);
		check(pw && !strcmp(pw->pw_name, "root"), "getpwuid 0");
		check(getpwnam("no such user") == NULL, "  and no one else");
	}
	check(!strcmp(strsignal(SIGTERM), "Terminated") &&
	      !strcmp(sys_siglist[SIGTSTP], "Stopped"), "strsignal, sys_siglist");

	{
		char *m;

		fd = open("/etc/passwd", O_RDONLY);
		m = mmap(NULL, 4, PROT_READ, MAP_PRIVATE, fd, 0);
		check(m != MAP_FAILED && !strncmp(m, "root", 4), "mmap a file privately");
		check(lseek(fd, 0L, SEEK_CUR) == 0, "  file offset left alone");
		check(munmap(m, 4) == 0, "munmap");
		check(mmap(NULL, 4, PROT_READ, MAP_SHARED, fd, 0) == MAP_FAILED && errno == ENODEV,
		      "  MAP_SHARED: ENODEV");
		close(fd);
	}
	fd = open("/dev/null", O_RDONLY);
	check(tcgetpgrp(fd) == -1, "tcgetpgrp of a file that isn't a terminal");
	close(fd);
	check(!strcmp(nl_langinfo(CODESET), "US-ASCII"), "nl_langinfo: the C locale's codeset");
	times_and_names();
	wide();
	processes();
	programs();
	links();
	scanning();
	terminal();
	return failures;
}
