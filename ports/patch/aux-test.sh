# GNU patch's checks in A/UX, run by tools/build-port.py --test with pkg, the package and
# ptyrun in /usr/local/bin. A/UX's own diff makes the diffs, but for the unified ones,
# which it can't.
B=/usr/local/bin
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
# says TEXT WHAT: the last command's output, in out, has TEXT
says() { grep "$1" out >/dev/null; r=$?; check $r "$2"; [ $r = 0 ] || cat out; }

pkg install -y $B/patch-*.pkg; check $? "pkg install"
pkg files patch
patch --version | grep '^GNU patch 2.8.1$' >/dev/null; check $? "runs: patch --version"

T=/tmp/patchtest
mkdir $T && cd $T || exit 1
awk 'END { for (i = 1; i <= 200; i++) print "line " i }' /dev/null >old
sed -e '20s/$/ changed/' -e '100d' -e '150a\
added' old >new
diff -c old new >c.diff
diff old new >n.diff
diff -e old new >e.diff
for k in c n e; do
	cp old f
	patch f $k.diff >out 2>&1 && cmp f new; r=$?
	check $r "applies A/UX's diff, `echo $k | sed 's/c/-c/;s/n/plain/;s/e/-e (with ed)/'`"
	[ $r = 0 ] || cat out
done
patch -R f c.diff >out 2>&1 && cmp f old; check $? "-R takes it out again"

(echo one; echo two; echo three; cat old) >f
(echo one; echo two; echo three; cat new) >want
patch -b f c.diff >out 2>&1 && cmp f want; check $? "finds a place that has moved"
says 'Hunk #1 succeeded at 20 (offset 3 lines)' "  and says how far"
sed 1,3d f.orig | cmp - old; check $? "  -b keeps the file as it was in f.orig"

sed '20s/.*/something else/' old >f
patch f c.diff >out 2>&1; test $? = 1; check $? "a change that doesn't fit: exit 1"
says '1 out of 3 hunks FAILED -- saving rejects to file f.rej' "  and says so"
grep 'line 20 changed' f.rej >/dev/null; check $? "  and saves it in f.rej"
grep '^added$' f >/dev/null; check $? "  and makes the others"

# Several files, one made, one removed and one renamed, as git writes them
mkdir w w/src w/src/deep
cd w
(echo alpha; echo beta; echo gamma) >src/one
(echo alpha; echo beta; echo gamma) >src/deep/two
echo 'to go' >src/gone
echo 'keeps its text' >src/was
cat >../git.diff <<'EOT'
diff --git a/src/one b/src/one
--- a/src/one
+++ b/src/one
@@ -1,3 +1,3 @@
 alpha
-beta
+BETA
 gamma
diff --git a/src/deep/two b/src/deep/two
--- a/src/deep/two
+++ b/src/deep/two
@@ -1,3 +1,4 @@
 alpha
 beta
 gamma
+delta
diff --git a/src/fresh/new b/src/fresh/new
new file mode 100755
--- /dev/null
+++ b/src/fresh/new
@@ -0,0 +1,2 @@
+made by
+a patch
diff --git a/src/gone b/src/gone
deleted file mode 100644
--- a/src/gone
+++ /dev/null
@@ -1 +0,0 @@
-to go
diff --git a/src/was b/src/is
similarity index 100%
rename from src/was
rename to src/is
EOT
patch -p1 --dry-run <../git.diff >../out 2>&1; check $? "--dry-run"
test -f src/gone && grep beta src/one >/dev/null; check $? "  changes nothing"
patch -p1 <../git.diff >../out 2>&1; check $? "-p1, a git diff of several files"
[ "`cat src/one`" = "alpha
BETA
gamma" ]; check $? "  changed one"
[ "`tail -1 src/deep/two`" = delta ]; check $? "  and one deeper"
[ "`cat src/fresh/new`" = "made by
a patch" ]; check $? "  made a file, and its folder"
test -x src/fresh/new; check $? "  which can be run, as the diff says"
test ! -f src/gone; check $? "  removed one"
test ! -f src/was && [ "`cat src/is`" = 'keeps its text' ]; check $? "  renamed one"
patch -p1 -R <../git.diff >../out 2>&1; check $? "  and -R"
test ! -d src/fresh && [ "`cat src/gone src/was`" = "to go
keeps its text" ] && cmp src/one src/deep/two; check $? "  puts it all back"
cd ..

cat >date.diff <<'EOT'
--- one	1995-02-03 04:05:00 +0000
+++ one	2002-03-04 05:06:07 +0000
@@ -1 +1 @@
-1
+2
EOT
echo 1 >one
TZ=GMT0 touch -m 0203040595 one
patch -Z <date.diff >out 2>&1
[ "`cat one`" = 2 ] && TZ=GMT0 ls -l one | grep 'Mar  4  2002' >/dev/null
check $? "-Z sets the file's date from the diff"

# Names that would lead out of the folder
cat >out.diff <<'EOT'
--- /dev/null
+++ ../../tmp/patch-outside
@@ -0,0 +1 @@
+outside
EOT
cat >abs.diff <<'EOT'
--- /dev/null
+++ /tmp/patch-outside
@@ -0,0 +1 @@
+outside
EOT
for d in out abs; do
	patch -p0 -f <$d.diff >out 2>&1; test $? != 0; check $? "refuses a name outside the folder"
	test ! -f /tmp/patch-outside; check $? "  and makes no file there"
done
echo target >target
ln -s target link
cat >link.diff <<'EOT'
--- link
+++ link
@@ -1 +1 @@
-target
+changed
EOT
patch -p0 -f <link.diff >out 2>&1; test $? = 1 && [ "`cat target`" = target ]
check $? "refuses to change a file through a link"

mkdir /tmp/patchother
echo safe >/tmp/patchother/f
cat >plant.diff <<'EOT'
diff --git a/way b/way
new file mode 120000
--- /dev/null
+++ b/way
@@ -0,0 +1 @@
+../patchother
\ No newline at end of file
diff --git a/way/planted b/way/planted
new file mode 100644
--- /dev/null
+++ b/way/planted
@@ -0,0 +1 @@
+planted
EOT
patch -p1 -f <plant.diff >out 2>&1; test $? != 0 && test ! -f /tmp/patchother/planted
check $? "refuses a diff that makes a link, to write through it"
cat >through.diff <<'EOT'
--- a/link2/f
+++ b/link2/f
@@ -1 +1 @@
-safe
+changed
EOT
ln -s ../patchother link2
patch -p1 -f <through.diff >out 2>&1; test $? != 0 && [ "`cat /tmp/patchother/f`" = safe ]
check $? "refuses to go through a link that leads outside"
rm link2
mkdir inside; echo safe >inside/f; ln -s inside link2
patch -p1 -f <through.diff >out 2>&1 && [ "`cat inside/f`" = changed ]
check $? "  but not one that stays inside"
rm -rf /tmp/patchother

echo 'nothing like a diff' | patch >out 2>&1; test $? = 2; check $? "not a diff: exit 2"
says 'Only garbage was found in the patch input' "  and says so"
sed 's/one/nosuch/' date.diff | patch -f >out 2>&1; test $? = 1; check $? "no file to patch: exit 1"
says 'No file to patch.  Skipping patch' "  and says so"

echo 1 >asked
sed 's/one/nosuch/' date.diff >ask.diff
ptyrun 'asked\r' -- $B/patch -i ask.diff >out 2>&1
[ "`cat asked`" = 2 ]; check $? "asks which file to patch, and takes the answer"
says 'File to patch: ' "  from the terminal"
[ $fail = 0 ] || ls -lR .
cd /
rm -rf $T

pkg remove -y patch; check $? "pkg remove"
if ls $B/patch /usr/local/man/man1/patch.1 >/dev/null 2>&1; then false; fi
check $? "  removed its files"

exit $fail
