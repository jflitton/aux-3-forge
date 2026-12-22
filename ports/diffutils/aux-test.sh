# GNU diffutils' checks in A/UX, run by tools/build-port.py --test with pkg and the package
# in /usr/local/bin. Where A/UX's own diff, cmp and diff3 do the same, their output is what
# is wanted.
B=/usr/local/bin G=/usr/local/Gnu
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
# is STATUS WANT WHAT: the last command's exit status, and its output, in out
is() {
	if [ "$1" = "$2" ] && cmp out want >/dev/null; then check 0 "$3"; else
		check 1 "$3: exit $1, and said"; cat out; fi
}

before=`cat /usr/bin/diff /bin/cmp /bin/diff3 /usr/bin/sdiff | sum`
pkg install -y $B/diffutils-*.pkg; check $? "pkg install"
pkg files diffutils
for p in diff cmp diff3 sdiff; do
	g$p --version | sed -n 1p | grep "^$p (GNU diffutils) 3.12\$" >/dev/null
	check $? "runs: g$p --version"
done
if ls $B/diff $B/cmp $B/diff3 $B/sdiff >/dev/null 2>&1; then false; fi
check $? "nothing in $B has the name of an A/UX command"
[ "`cat /usr/bin/diff /bin/cmp /bin/diff3 /usr/bin/sdiff | sum`" = "$before" ]
check $? "  and A/UX's own are as they were"

T=/tmp/difftest
mkdir $T && cd $T || exit 1
TZ=GMT0
export TZ
awk 'END { for (i = 1; i <= 3000; i++) print "line " i, i % 7 }' /dev/null >old
sed -e '20s/$/ changed/' -e '100,110d' -e '1500a\
added' -e '2999,3000s/line/LINE/' old >new

/usr/bin/diff old new >want; gdiff old new >out; is $? 1 "gdiff says what A/UX's diff does"
/usr/bin/diff -e old new >want; gdiff -e old new >out; is $? 1 "  and with -e"
cp old copy; >want
gdiff old copy >out; is $? 0 "  nothing, and exit 0, when they're the same"
gdiff old nosuch >out 2>&1
echo 'gdiff: nosuch: No such file or directory' >want; is $? 0 "  a missing file, by name"
gdiff old nosuch >/dev/null 2>&1; test $? = 2; check $? "  with exit 2"

(echo a; echo b; echo c; echo d; echo e; echo f; echo g; echo h; echo i) >one
(echo a; echo b; echo c; echo d; echo E; echo f; echo g; echo h; echo i; echo j) >two
touch -m 0203040595 one
touch -m 0304050696 two
cat >want <<'EOT'
--- one	1995-02-03 04:05:00 +0000
+++ two	1996-03-04 05:06:00 +0000
@@ -2,8 +2,9 @@
 b
 c
 d
-e
+E
 f
 g
 h
 i
+j
EOT
gdiff -u one two >out; is $? 1 "gdiff -u, with the files' dates"
(TZ=PST8PDT; export TZ; gdiff -u one two) | sed -n '1s/.*	//p' >out
echo '1995-02-02 20:05:00 -0800' >want; is 0 0 "  in local time"
cat >want <<'EOT'
*** L1
--- L2
***************
*** 5 ****
! e
--- 5 ----
! E
***************
*** 9 ****
--- 10 ----
+ j
EOT
gdiff -C0 -L L1 -L L2 one two >out; is $? 1 "gdiff -C0 -L"
cat >want <<'EOT'
d								d
e							      |	E
f								f
g								g
h								h
i								i
							      >	j
EOT
gdiff -y one two | sed 1,3d >out; is 0 0 "gdiff -y, side by side"
gdiff - two <one >out; /usr/bin/diff one two >want; is 0 0 "gdiff - reads its input"

(echo 'Some  text'; echo; echo '# 1'; echo end) >s1
(echo 'some text '; echo '# 2'; echo end) >s2
>want; gdiff -i -b -B -I '^#' s1 s2 >out; is $? 0 "gdiff -i -b -B -I"
gdiff -i -b -B -I '^\(x\|%\)' s1 s2 >out; test $? = 1; check $? "  and -I passes over only its pattern"
echo 'a\0000b' >b1; echo 'a\0000c' >b2
echo 'Binary files b1 and b2 differ' >want; gdiff b1 b2 >out; is $? 1 "gdiff: binary files"
gdiff -l old new >out; grep 'Page 1' out >/dev/null; check $? "gdiff -l, through A/UX's pr"

mkdir d1 d1/sub d1/sub/low d2 d2/sub d2/sub/low
for f in same sub/differs sub/low/differs; do echo text >d1/$f; echo text >d2/$f; done
echo more >>d2/sub/differs
echo more >>d2/sub/low/differs
echo only >d1/sub/only1
echo only >d2/new
cat >want <<'EOT'
Only in d2: new
diff -r d1/sub/differs d2/sub/differs
1a2
> more
diff -r d1/sub/low/differs d2/sub/low/differs
1a2
> more
Only in d1/sub: only1
EOT
gdiff -r d1 d2 | sed 's/^[^ ]*diff -r/diff -r/' >out; is 0 0 "gdiff -r"
cat >want <<'EOT'
Files ./sub/differs and ../d2/sub/differs differ
Files ./sub/low/differs and ../d2/sub/low/differs differ
Only in ./sub: only1
EOT
(cd d1; gdiff -rq -x new . ../d2) >out; is 0 0 "  -q -x, between . and .."
gdiff -rN -L x -L y -U0 d1/sub d2/sub | grep '^-only$' >/dev/null
check $? "  -N: a missing file is an empty one"
ln -s sub d2/link; ln -s nowhere d1/link
echo "Symbolic links 'd1/link' -> 'nowhere' and 'd2/link' -> 'sub' differ" >want
gdiff -r --no-dereference d1 d2 | grep '^Symb' >out; is 0 0 "  --no-dereference compares links"
gdiff --no-dereference d1/link d2/link >out; is $? 1 "  and links named to it"

>want; gcmp old copy >out; is $? 0 "gcmp: the same"
/bin/cmp one two >want; gcmp one two >out; is $? 1 "  different, where A/UX's cmp says"
/bin/cmp -l old new 2>/dev/null | awk '{ print $1, $2, $3 }' >want
gcmp -l old new 2>/dev/null | awk '{ print $1, $2, $3 }' >out; is 0 0 "  -l, as A/UX's"
>want; gcmp -s one two >out; is $? 1 "  -s says nothing"
gcmp -n 8 one two >out; is $? 0 "  -n 8 stops before the difference"

sed '5s/.*/mine/' one >mine
sed '5s/.*/yours/' one >yours
sed 's/^b$/B/' one >apart
/bin/diff3 mine one yours >want; gdiff3 mine one yours >out; is $? 0 "gdiff3, as A/UX's"
sed 's/^b$/B/' mine >want; gdiff3 -m mine one apart >out; is $? 0 "  -m merges two sets of changes"
cat >want <<'EOT'
a
b
c
d
<<<<<<< mine
mine
||||||| one
e
=======
yours
>>>>>>> yours
f
g
h
i
EOT
gdiff3 -m mine one yours >out; is $? 1 "  and marks a conflict, exit 1"

(echo l; echo r) | gsdiff -o merged one two >/dev/null
(echo 9a10; echo '> j') >want; gdiff one merged >out; is $? 1 "gsdiff -o merges, asking which side"
gsdiff -s one two >out; test $? = 1 && test "`wc -l <out | tr -d ' '`" = 2
check $? "  -s shows only what differs"
[ $fail = 0 ] || ls -lR .
cd /
rm -rf $T

pkg remove -y diffutils; check $? "pkg remove"
left=0
for p in diff cmp diff3 sdiff; do
	ls $B/g$p $G/$p /usr/local/man/man1/g$p.1 2>/dev/null | grep . >/dev/null && left=1
done
test $left = 0; check $? "  removed its files"

exit $fail
