# Build GNU diffutils with the SDK and install it into $STAGE. PR_PROGRAM: where A/UX has
# pr, for diff -l. The prefix map keeps this machine's folders out of what assert prints.
# --disable-year2038: A/UX's times are 32 bits. gl_cv_socklen_t_equiv is only for gnulib's
# own tests, which aren't built, but configure stops without it.
#
# A/UX has a diff, cmp, diff3 and sdiff of its own, which these would hide in
# /usr/local/bin from anyone with it ahead of /bin in PATH. So they go in /usr/local/Gnu,
# as gmake's make does, with links in /usr/local/bin: gdiff, gcmp, gdiff3 and gsdiff.
# diff3 and sdiff run the diff in /usr/local/Gnu, as A/UX's lacks the options they use.
"$SRC/configure" --host=m68k-apple-aux3.1 --prefix=/usr/local --disable-year2038 \
	PR_PROGRAM=/bin/pr gl_cv_socklen_t_equiv=int \
	CFLAGS="-Os -ffile-prefix-map=$SRC=."
make -C lib -j4
make -C src -j4 gdiff=/usr/local/Gnu/diff

cd "$STAGE"
mkdir -p usr/local/Gnu usr/local/bin usr/local/man/man1
for p in cmp diff diff3 sdiff; do
	cp "$OLDPWD/src/$p" usr/local/Gnu/$p
	ln -s ../Gnu/$p usr/local/bin/g$p
	cp "$SRC/man/$p.1" usr/local/man/man1/g$p.1
	chmod 755 usr/local/Gnu/$p
	chmod 644 usr/local/man/man1/g$p.1
done
