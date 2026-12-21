# GNU make's checks in A/UX, run by tools/build-port.py --test with pkg and the package
# in /usr/local/bin.
B=/usr/local/bin
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }

before=`sum < /bin/make`
pkg install -y $B/gmake-*.pkg; check $? "pkg install"
pkg files gmake

gmake -v 2>&1 | grep "GNU Make version 3.74" >/dev/null; check $? "gmake -v says 3.74"
ls $B/make >/dev/null 2>&1; test $? != 0; check $? "  nothing named make in $B"
test "`sum < /bin/make`" = "$before"; check $? "  A/UX's /bin/make is as it was"

mkdir /tmp/gm /tmp/gm/sub && cd /tmp/gm || exit 1
echo abc > a.in
echo xyz > b.in
cat > Makefile <<'EOT'
SRCS := $(wildcard *.in)
OUTS := $(patsubst %.in,%.out,$(SRCS))
all: $(OUTS)
%.out: %.in
	sed 's/^/from $<: /' $< > $@
clean:
	rm -f $(OUTS)

ifeq ($(shell echo yes),yes)
COND = ifeq and shell work
endif
cond:
	@echo $(COND)

recurse:
	@$(MAKE) -C sub

fail:
	@exit 3
EOT
cat > sub/Makefile <<'EOT'
all:
	@echo sub runs $(MAKE)
EOT
# A/UX's make runs /bin/sh whatever SHELL says; $(...) is ksh's, not /bin/sh's.
cat > ksh.mk <<'EOT'
SHELL = /bin/ksh
all:
	@echo $$(echo ran by ksh)
EOT

gmake > out 2>&1; check $? "a pattern rule, wildcard and patsubst"
test "`cat a.out`" = "from a.in: abc" && test "`cat b.out`" = "from b.in: xyz"
check $? "  made a.out and b.out"
gmake > out 2>&1; grep "Nothing to be done" out >/dev/null; check $? "  a second run has nothing to do"
sleep 2
echo def > a.in
gmake > out 2>&1
grep "a.in" out >/dev/null && test "`grep -c b.in out`" = 0; check $? "  a changed a.in remakes a.out alone"

gmake clean >/dev/null && gmake -j2 > out 2>&1; check $? "-j2"
test -f a.out && test -f b.out; check $? "  made both"

test "`gmake -s cond`" = "ifeq and shell work"; check $? "ifeq and \$(shell)"
test "`gmake -s -f ksh.mk`" = "ran by ksh"; check $? "SHELL = /bin/ksh runs the commands"

gmake recurse > out 2>&1; check $? "\$(MAKE) -C sub"
grep "sub runs gmake" out >/dev/null; check $? "  runs gmake again"

gmake fail > out 2>&1; test $? = 2; check $? "a failing command stops gmake, exit 2"
grep "\[fail\] Error 3" out >/dev/null; check $? "  and names the target and its status"

cd /
pkg remove -y gmake; check $? "pkg remove"
left=0
for f in $B/gmake /usr/local/Gnu/make /usr/local/man/man1/gmake.1; do
	ls $f >/dev/null 2>&1 && left=1
done
test $left = 0; check $? "  removed its files"

exit $fail
