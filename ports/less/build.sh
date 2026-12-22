# Build less with the SDK and install it into $STAGE. Its searches use the regular
# expressions that come with it, as A/UX's shared library has none.
sh "$SRC/configure" --host=m68k-apple-aux3.1 --prefix=/usr/local \
	--mandir=/usr/local/man --with-regex=regcomp-local \
	CC=m68k-apple-aux3.1-gcc CFLAGS='-Os -std=gnu89'
make -j4
# its Makefile knows no DESTDIR
make install prefix="$STAGE/usr/local" mandir="$STAGE/usr/local/man"
