# Repackage the C compiler from Jim Jagielski's binaries of GCC 2.7.2 for A/UX ($SRC, the
# jagubox archive's gcc-2.7.2.bin.tar.gz of December 1995). Nothing is compiled. The
# binaries find their files only in /usr/local/Gnu, so that's where they go, laid out as
# the tarball's install-gcc-aux does it, with a link in /usr/local/bin.
#
# What it was built from, for source's other lines to publish beside the package: GCC
# 2.7.2 with the tarball's own aux-gcc.diffs, and binutils 2.8.1, which its as says it is.
#
# Left out:
# - C++ and Objective-C (cc1plus, cc1obj, g++, c++, libobjc.a), for packages of their own.
# - What install-gcc-aux makes from A/UX's own files, and the tarball's copies of them:
#   the headers fixincludes rewrites, includes/syslimits.h and includes/assert.h (A/UX's
#   limits.h and assert.h), mcrt0.o and maccrt0.o (A/UX's startup files for profiling and
#   for Mac programs, patched by aux-crtfix), and NEWld (A/UX's ld, patched). GCC uses
#   the ones in /usr/include and /lib.
# - gas (1.38; GCC runs the as beside cc1), protoize, unprotoize, etags, libgmalloc.a.
G="$STAGE/usr/local/Gnu"
L="$G/lib/gcc/aux/2.7.2"
mkdir -p "$L/include" "$STAGE/usr/local/bin"

cp "$SRC/bin.Gnu/gcc" "$G/gcc"
# ld is collect2, which gathers constructors and then runs A/UX's /bin/ld.
for f in cc1 cpp as collect2 ld; do
	cp "$SRC/lib.Gnu/$f" "$L/$f"
done
chmod 755 "$G/gcc" "$L/cc1" "$L/cpp" "$L/as" "$L/collect2" "$L/ld"
# libUTIL.a is the archive's own: what A/UX's libc lacks (strerror, memmove, strdup...).
# specs links every program with it.
cp "$SRC/lib.Gnu/libgcc.a" "$SRC/lib.Gnu/libUTIL.a" "$SRC/lib.Gnu/specs" "$L/"

# GCC's own headers. Its limits.h includes syslimits.h, which is GCC's gsyslimits.h here:
# it passes on to A/UX's limits.h.
cp "$SRC"/lib.Gnu/include/*.h "$L/include/"
cp "$SRC/includes/limits.h" "$SRC/includes/float.h" "$L/include/"
cat > "$L/include/syslimits.h" <<'EOT'
/* syslimits.h stands for the system's own limits.h file.
   If we can use it ok unmodified, then we install this text.
   If fixincludes fixes it, then the fixed version is installed
   instead of this text.  */

#define _GCC_NEXT_LIMITS_H		/* tell gcc's limits.h to recurse */
#include_next <limits.h>
#undef _GCC_NEXT_LIMITS_H
EOT
chmod 644 "$L/libgcc.a" "$L/libUTIL.a" "$L/specs" "$L"/include/*.h

ln -s ../Gnu/gcc "$STAGE/usr/local/bin/gcc"
