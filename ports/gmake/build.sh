# Repackage GNU make 3.74 from the jagubox archive's gmake-3.74.tar.gz ($SRC): GNU's
# source tree with an A/UX build of June 1996 left in it (gcc -O2, stripped). Nothing is
# compiled. The tarball is the package's source as well: GNU's servers keep make from
# 3.75 on only.
#
# The binary goes where the tree's Makefile installs it, /usr/local/Gnu/make, with a
# gmake link in /usr/local/bin. A make in /usr/local/bin would hide A/UX's own
# /bin/make from anyone with /usr/local/bin ahead of /bin in PATH.
#
# Left out: the info pages, as the gzip port leaves out its own, and the build folder's
# other names for the binary (GNUmake, Nmake).
mkdir -p "$STAGE/usr/local/Gnu" "$STAGE/usr/local/bin" "$STAGE/usr/local/man/man1"
cp "$SRC/make" "$STAGE/usr/local/Gnu/make"
chmod 755 "$STAGE/usr/local/Gnu/make"
ln -s ../Gnu/make "$STAGE/usr/local/bin/gmake"
cp "$SRC/make.man" "$STAGE/usr/local/man/man1/gmake.1"
chmod 644 "$STAGE/usr/local/man/man1/gmake.1"
