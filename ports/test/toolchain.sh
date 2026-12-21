# The GCC toolchain end to end in A/UX, run by `make test-toolchain` with pkg, the gcc,
# gmake and gzip packages and gzip 1.3.5's source (test/source) in /usr/local/bin: the
# packages are installed with pkg, and build, install and check gzip 1.3.5.
B=/usr/local/bin
SRC=$B/gzip_1.3.5.orig.tar.gz
W=/usr/tmp/toolchain
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }

pkg install -y $B/gcc-*.pkg $B/gmake-*.pkg $B/gzip-*.pkg
check $? "pkg install gcc gmake gzip"

mkdir $W && cd $W || exit 1
gzip -dc $SRC | tar xf -; check $? "the gzip package unpacks gzip 1.3.5"
cd gzip-1.3.5 || exit 1

# A/UX's /bin/sh stops in this configure ("symbol too long"); its ksh runs it.
echo "configure (real, user, sys):"
/bin/time /bin/ksh -c \
	'CONFIG_SHELL=/bin/ksh ./configure CC=gcc CFLAGS=-O2 >../configure.log 2>&1'
check $? "configure with CC=gcc"
echo "gmake (real, user, sys):"
/bin/time sh -c 'gmake >../make.log 2>&1'; st=$?
check $st "gmake builds gzip with gcc"
test $st = 0 || tail -20 ../make.log
grep "^gcc .*-c .*gzip.c" ../make.log >/dev/null; check $? "  gcc compiled gzip.c"
test "`grep -c warning ../make.log`" = 0; check $? "  with no warnings"

./gzip -V 2>&1 | grep "gzip 1.3.5" >/dev/null; check $? "gzip -V says 1.3.5"
./gzip -9 -c ChangeLog > c.gz && ./gzip -dc c.gz | cmp - ChangeLog
check $? "it compresses and decompresses a file"
./gzip -t c.gz; check $? "  gzip -t passes what it wrote"
./gzip -dc $SRC > a.tar && $B/gzip -dc $SRC | cmp - a.tar
check $? "it reads a file gzipped elsewhere (its own source) as the gzip package does"
$B/gzip -dc c.gz | cmp - ChangeLog; check $? "the gzip package reads what it writes"
$B/gzip -c ChangeLog > p.gz && ./gzip -dc p.gz | cmp - ChangeLog
check $? "it reads what the gzip package writes"

echo "gmake install (real, user, sys):"
/bin/time sh -c "gmake install prefix=$W/inst >../install.log 2>&1"
check $? "gmake install prefix=$W/inst"
$W/inst/bin/gzip -V 2>&1 | grep "gzip 1.3.5" >/dev/null
check $? "  the installed gzip runs"

cd /
pkg remove -y gcc gmake gzip; check $? "pkg remove gcc gmake gzip"
left=0
for f in /usr/local/Gnu/gcc /usr/local/Gnu/make $B/gcc $B/gmake $B/gzip; do
	ls $f >/dev/null 2>&1 && left=1
done
test $left = 0; check $? "  their files are gone"

exit $fail
