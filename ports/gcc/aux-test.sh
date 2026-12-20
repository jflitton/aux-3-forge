# GCC's checks in A/UX, run by tools/build-port.py --test with pkg and the package in
# /usr/local/bin.
B=/usr/local/bin
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }

pkg install -y $B/gcc-*.pkg; check $? "pkg install"
pkg files gcc

gcc -v 2>&1 | grep "gcc version 2.7.2" >/dev/null; check $? "gcc -v says 2.7.2"

mkdir /tmp/gc && cd /tmp/gc || exit 1

cat > hello.c <<'EOT'
#include <stdio.h>
int main(int argc, char **argv) { printf("hello, A/UX %d\n", 6 * 7); return 0; }
EOT
gcc -o hello hello.c; check $? "compile and link hello.c"
./hello > out; check $? "  it runs"
echo "hello, A/UX 42" | cmp - out; check $? "  and prints its line"

# Two files, compiled apart at -O2 and then linked; long long needs libgcc.a.
cat > a.c <<'EOT'
long long scale(long long x) { return x * 1000 / 7; }
EOT
cat > b.c <<'EOT'
#include <stdio.h>
extern long long scale(long long);
int main() {
	long long v = scale(123456789012LL);
	printf("%ld %06ld\n", (long)(v / 1000000), (long)(v % 1000000));
	return 0;
}
EOT
gcc -O2 -c a.c && gcc -O2 -c b.c; check $? "compile two files with -O2 -c"
gcc -o ab a.o b.o; check $? "  link them"
test "`./ab`" = "17636684 144571"; check $? "  long long multiply and divide"

# GCC's own headers, and A/UX's limits.h through GCC's.
cat > hdr.c <<'EOT'
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include <limits.h>
#include <float.h>
struct s { char c; long l; };
int sum(int n, ...) {
	va_list ap; int t = 0;
	va_start(ap, n);
	while (n-- > 0) t += va_arg(ap, int);
	va_end(ap);
	return t;
}
int main() {
	printf("%d %d %d %d %d %d\n", sum(4, 1, 2, 3, 4), (int)offsetof(struct s, l),
		CHAR_BIT, INT_MAX, DBL_DIG, PATH_MAX);
	return 0;
}
EOT
gcc -o hdr hdr.c; check $? "stdarg.h, stddef.h, limits.h, float.h"
test "`./hdr`" = "10 2 8 2147483647 15 1024"; check $? "  their values"

# libUTIL.a (strerror, memmove), the math library, and A/UX's own assert.h.
cat > lib.c <<'EOT'
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <assert.h>
int main(int argc, char **argv) {
	char buf[16];
	strcpy(buf, "abcdef");
	memmove(buf + 2, buf, 4);
	printf("%s|%s|%.4f\n", strerror(ENOENT), buf, sqrt(2.0));
	assert(argc == 1);
	return 0;
}
EOT
gcc -O -o lib lib.c -lm; check $? "strerror, memmove, sqrt, assert"
test "`./lib`" = "No such file or directory|ababcd|1.4142"; check $? "  their results"
./lib x >/dev/null 2>err; test $? != 0; check $? "  a failed assert stops the program"
grep "argc == 1" err >/dev/null; check $? "  and names the expression"

cat > pp.c <<'EOT'
#if __STDC__ == 2
int relaxed = N;
#else
int strict = N;
#endif
EOT
gcc -E -DN=7 pp.c | grep "int relaxed = 7" >/dev/null; check $? "gcc -E: __STDC__ is 2"
gcc -E -ansi -DN=7 pp.c | grep "int strict = 7" >/dev/null; check $? "gcc -E -ansi: __STDC__ is 1"

gcc -g -o hellog hello.c && ./hellog >/dev/null; check $? "-g"
gcc -S -O2 a.c && grep "scale" a.s >/dev/null; check $? "-S writes assembly"

echo "int main() { return 0 }" > bad.c
gcc -c bad.c 2>err; test $? = 1; check $? "a syntax error exits 1"
grep "bad.c:1: parse error" err >/dev/null; check $? "  and says where"

pkg remove -y gcc; check $? "pkg remove"
if ls $B/gcc /usr/local/Gnu/gcc >/dev/null 2>&1; then false; fi; check $? "  removed its files"

exit $fail
