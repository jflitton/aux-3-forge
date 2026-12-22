# Build vim with the SDK and install it into $STAGE, with every feature but the GUI and the
# script languages (Perl, Python and so on), which A/UX doesn't have. A/UX has a vi, ex and
# view of its own, so vim's links by those names are left out.
#
# configure and osdef.sh ask uname which system they're building for, and would take macOS.
# --with-modified-by: vim's license asks that a changed vim says so, in :version and when it
# starts, and comes with its changes, which are the patches in share/vim/changes.
cp -R "$SRC/." .
mkdir host
printf '#!/bin/sh\necho A/UX\n' >host/uname
chmod 755 host/uname
PATH=$PWD/host:$PATH
cd src
CC=m68k-apple-aux3.1-gcc CFLAGS='-Os -std=gnu89' \
	auto/configure --srcdir=. --cache-file=auto/config.cache --host=m68k-apple-aux3.1 \
	--prefix=/usr/local --with-features=huge --with-tlib=termcap --without-x \
	--enable-gui=no --disable-gpm --disable-netbeans --disable-nls \
	--with-modified-by='the A/UX 3 ports (aux-3-forge)' --with-compiledby=aux-3-forge
# without the time it was compiled, building it again gives the same program
sed '/HAVE_DATE_TIME/d' auto/config.h >config.tmp
mv config.tmp auto/config.h
make -j4 vim
m68k-apple-aux3.1-gcc -Os -std=gnu89 -DUNIX -o xxd/xxd xxd/xxd.c

share=/usr/local/share/vim
bin=$STAGE/usr/local/bin man=$STAGE/usr/local/man/man1 run=$STAGE$share/vim64
mkdir -p "$bin" "$man" "$run/doc" "$STAGE$share/changes"
cp vim xxd/xxd "$bin"
ln -s vim "$bin/vimdiff"
cp "$(dirname "$0")/vimrc" "$STAGE$share"
cp "$(dirname "$0")"/*.patch "$STAGE$share/changes"

# Left out of the runtime files: vimtutor, the GUI's menus in other languages, and scripts
# for Perl, awk and csh. The help has the license (:help license).
cd ../runtime
cp doc/*.txt doc/tags "$run/doc"
cp -R colors compiler ftplugin indent keymap macros plugin print syntax *.vim "$run"
rm "$run/gvimrc_example.vim" "$run/makemenu.vim"
for page in vim vimdiff xxd; do
	sed -e "s,/usr/local/lib/vim/vimrc,$share/vimrc," \
		-e "s,/usr/local/lib/vim,$share/vim64," doc/$page.1 >"$man/$page.1"
done
chmod -R u=rwX,go=rX "$STAGE/usr"
chmod 755 "$bin"/*

# for aux-test.sh: vim's own tests
(cd ../src && COPYFILE_DISABLE=1 tar --format ustar -cf "$TESTDIR/vimtests.tar" testdir)
