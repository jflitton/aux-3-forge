# Build GNU patch with the SDK and install it into $STAGE. ED: where A/UX has ed, which
# patch runs for an ed script. The prefix map keeps this machine's folders out of what
# assert prints. --disable-year2038: A/UX's times are 32 bits.
"$SRC/configure" --host=m68k-apple-aux3.1 --prefix=/usr/local --mandir=/usr/local/man \
	--disable-year2038 ED=/bin/ed CFLAGS="-Os -ffile-prefix-map=$SRC=."
make -j4
make install DESTDIR="$STAGE"
