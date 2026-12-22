# Developing the SDK and ports

The SDK and ports are the `ports/` folder of aux-3-forge; [the repository's
guide](../../docs/development.md) says how they fit with the patches and pkg. Paths here
are within `ports/`, where `make` runs, except `tools/` and `pkg/`, at the top of the
repository.

## Setup

    brew install m68k-elf-gcc m68k-elf-binutils qemu

The tools run on the system `python3` with only the standard library, as `python3 -I`.
`tools/pkg-build.py` makes the packages. Tests boot A/UX in QEMU with `tools/aux-run.py`,
with pkg from `pkg/` (built if it isn't), which needs a stock A/UX 3.1 disk image (the
Shoebill one, `AUX_3_1_1GB.dsk`) and a Quadra 800 ROM. Say where those are, as whole
paths, in `local.mk` at the top of the repository, which git ignores and pkg's Makefile
reads too:

    AUX_DISK = /path/to/AUX_3_1_1GB.dsk
    AUX_ROM = /path/to/quadra_800.BIN

The tests run in A/UX 3.0.1 too, given a 3.0.1 disk image as `AUX_DISK` on make's
command line. `tools/make-301-disk.py` makes one in about a minute from an image of the
A/UX 3.0.1 install CD and the 3.1 disk image: the CD's root partition, which holds a
complete 3.0.1 system, on a copy of the 3.1 disk, booted once so that 3.0.1's
autoconfig fits the kernel and device nodes to QEMU's Quadra 800:

    AUX_ROM=/path/to/quadra_800.BIN python3 ../tools/make-301-disk.py \
        /path/to/AUX_3.0.1_CD.iso /path/to/AUX_3_1_1GB.dsk /path/to/AUX_3_0_1.dsk
    make test-port-mksh AUX_DISK=/path/to/AUX_3_0_1.dsk

A/UX 3.0 can't be tested this way ([todo.md](todo.md)).

## Building and testing

    make                  the SDK (build/sdk/) and its test programs (build/test/)
    make test-aux         the test programs, in A/UX 3.1 booted in QEMU (about 20 s)
    make port-NAME        NAME/'s package, in build/packages/
    make test-port-NAME   that, then installed with pkg and tested in A/UX
    make test-toolchain   the gcc, gmake and gzip packages, installed with pkg in A/UX,
                          building gzip 1.3.5 there from its source (about 70 s)
    make clean            all of build/; the downloads in dist/ are kept

`make test-toolchain` builds the three packages here, fetches what `test/source` names
(`tools/build-port.py --fetch test`, with the same fallback to the server's copy), and
runs `test/toolchain.sh` in A/UX: configure under A/UX's `ksh` with `CC=gcc`, `gmake`,
checks on the gzip it built against the gzip package, `gmake install`, and `pkg remove`.

## Building other software with the SDK

With `sdk/bin` first in PATH, `./configure --host=m68k-apple-aux3.1` finds a compiler
and tools under that name: `m68k-apple-aux3.1-gcc` is `sdk/bin/aux-cc`, and `-ar`,
`-ranlib`, `-nm` and `-objdump` are m68k-elf's. Set `CONFIG_SITE=sdk/config.site` too, so
that configure knows what it can't find out by running a test program when
cross-compiling.

`aux-cc` compiles with `-m68020 -m68881` against `sdk/include` (then gcc's own headers,
for `stddef.h`, `stdarg.h` and the like). It links with `sdk/lib/aux.ld`,
`build/sdk/crt/crt0.o` first and `build/sdk/libaux.a` and `-lgcc` last, and writes the
result as COFF with `sdk/tools/elf2aout.py`. `-ltermcap` is `build/sdk/libtermcap.a`,
which has termcap's six functions and reads A/UX's `/etc/termcap`. With
`AUX_CC_KEEP_ELF=1` it keeps the ELF, which has the symbols, as `OUT.elf`.

Configure scripts made by autoconf 2.13 (1999, but used for years after) need more help. They
take `CC` and `CFLAGS` from the environment and not from their arguments. They stop when
they can't run a test program, so patch in the answers for A/UX, as
`vim/aux-configure.patch` does. They may also ask `uname` which system they're building for,
so `vim/build.sh` puts a `uname` that answers `A/UX` first in PATH.

To find a crash: A/UX's `adb` reads a core file. `echo '$r' | adb PROGRAM core` shows
the registers and the faulting instruction, and `m68k-elf-nm -n OUT.elf` the function
it's in.

## Making a port

`NAME/` holds:

| File | What |
|---|---|
| `+PKG` | The package's description (`pkg/docs/formats.md`); its version is the program's, then `-N` for our build of it |
| `source` | The source tarball's URL and SHA-256, on one line. Any further lines, written the same way, name more files to publish as the package's source, which aren't unpacked: what a repackaged binary was built from |
| `src/` | For a program of our own, instead of `source`: its source, copied as it is |
| `*.patch` | Patches to the source, applied in name order with `patch -p1` |
| `build.sh` | Run by `/bin/sh -e` in a build directory, with `SRC` (the unpacked source), `STAGE` (where to install, laid out from /) and `TESTDIR` (files the test needs) set, `sdk/bin` first in PATH and `CONFIG_SITE` set |
| `aux-test.sh` | Run in A/UX, with pkg, the package and TESTDIR's files in `/usr/local/bin`; it installs the package with pkg, checks it, removes it, and exits non-zero if anything failed |

`tools/build-port.py` does the rest: the download (into `dist/`, checked against the
SHA-256 every time), unpacking and patching (into `build/ports/NAME/`), the package, and
a copy of every file `source` names and the patches in `build/packages/source/`. A port
with `src/` has nothing to download: `src/` is copied in its place.

A file whose URL fails, or gives a file with another SHA-256, comes from the package
server's copy instead, `distfiles/FILE` on pkg's default server (`pkg/src/defaults.h`),
so a port still builds when the site it names goes away. `build-port.py --mirror URL`
takes another copy, and `--mirror ''` none.

A repackaged binary, such as gcc's or gmake's, has the archive's file as `source`'s first
line, and its `build.sh` copies what the package needs from `SRC` into `STAGE`, compiling
nothing.

## Publishing a port

To pkg's own server (`pkg/docs/publishing.md` has the general steps), with the signing
key and `PKG_S3=s3://BUCKET` in `.env` at the top of the repository (ignored by git;
direnv's `.envrc` exports `PKG_S3`) and the AWS CLI signed in to the server's bucket, in
`ports/`:

    make port-NAME
    python3 -I ../tools/pkg-publish.py ../.env "$PKG_S3" \
        http://auxpkg.zerobytesfree.org/ build/packages/NAME-VERSION.pkg
    python3 -I ../tools/mirror-distfiles.py "$PKG_S3" http://auxpkg.zerobytesfree.org/ NAME

`tools/pkg-publish.py` fetches the packages the server has, checks them against its
signed list, adds the new one, signs the new list and uploads it (`-n` stops short of
uploading). `tools/mirror-distfiles.py` puts every file the port's `source` names into
`distfiles/` on the server, for `build-port.py` to fall back to; a file already there is
left alone if it's the same and refused if it isn't, and each new one is read back
through the server.

Then the source of a GPL program, into `source/NAME-VERSION/` beside its package:
every file in `build/packages/source/` that its `source` names, and `aux-3-forge.tar.gz`,
the repository's files as `git ls-files --cached --others --exclude-standard` lists
them, under `aux-3-forge/`: the SDK, the port and the tools that built it. (Until
2026-11-06 this was `aux-3-ports.tar.gz`, of the ports' own repository.) Like packages,
these never change once they're up; upload them with
`--cache-control "public, max-age=31536000, immutable"`.

## Test scripts

Test scripts run under A/UX's `/bin/sh`, a System V Bourne shell: no `!`, no `$(...)`,
`test` has no `-h`, `mkdir` no `-p`, and there's no `printf` command. `cp -r` copies into a
folder that already exists, and won't make one. `touch` takes a year of two digits and
reads 01 as 1970, so give a file a date in the 1990s.

A few more surprises in that shell and its commands:

- Calling a function replaces the caller's own `$1`, `$2` and so on, so copy them into
  variables first.
- There's no `$PPID`. `/bin/ksh` has it.
- When several commands add to one file with `>>` at the same time, some lines are lost.
  Give each its own file.
- `sed` drops NUL characters, and the last line of its input if that doesn't end in a
  newline.

To test an interactive program, `ptyrun` (`test/ptyrun.c`, in `/usr/local/bin` for every
port's test) runs it on one of A/UX's pseudo-terminals and types at it:

    ptyrun 'echo hi\r' '\e[A\r' '^Z' -- /usr/local/bin/mksh -i

Each argument before `--` is typed once the program has been quiet for half a second;
`\e`, `\r`, `\n`, `\t` and `^X` (control-X) stand for what they say, and `\^` for `^`.
What the program writes is printed with control characters shown, for the test to grep:
a line's end is `^M` and the end of the line, and the NULs that pad for the terminal's
speed (`^@`, from a termcap entry such as `mac2cs`'s) can fall in the middle of a word.
Have the program quit by itself, with its own key as the last argument: one still running
when `ptyrun` closes its terminal can have the next `ptyrun`'s program killed by a hangup
(status 129). `type` is one of A/UX's `sh`'s own commands, so a function can't have that
name.

## Layout

| Path | What |
|---|---|
| `sdk/include/` | Headers describing A/UX's libc, for what the shared library and libaux have |
| `sdk/libaux/` | libaux: what A/UX's libc has outside the shared library, and what it lacks |
| `sdk/libtermcap/` | The termcap library, which a program links with `-ltermcap` |
| `sdk/crt/crt0.S` | Program entry |
| `sdk/lib/aux.ld` | The executable's layout; `libc1_s.ld`, the shared library's addresses |
| `sdk/bin/` | `aux-cc`, and the tools under the names `./configure --host=m68k-apple-aux3.1` looks for |
| `sdk/config.site` | Answers for configure about libaux and A/UX |
| `sdk/tools/` | `elf2aout.py` (ELF to A/UX COFF, from pkg's `tools/elf2aout.py`), `shlib-table.py` (writes `libc1_s.ld`) |
| `NAME/` | One directory per port |
| `tools/build-port.py` (at the top) | Builds a port into a package, and tests it |
| `test/` | The SDK's test programs, `aux-test.sh`, which runs them in A/UX, and `ptyrun.c`, which types at interactive programs for ports' tests; `toolchain.sh` and `source`, for `make test-toolchain` |
| `dist/` | The files ports download (ignored by git; the package server has a copy of each, in `distfiles/`) |

## How a program uses A/UX's shared C library

Found from A/UX 3.1's own programs, `/lib/libc_s.a`, `/lib/crt1.o` and
`/lib/libposix.a`; the SDK follows them.

- **The executable.** As a static one (`pkg/docs/development.md` has the layout), plus a
  section of type `STYP_LIB` (0x200) named `.lib`, after `.data` in the file, holding
  `/shlib/libc1_s` padded with zeros to 64 bytes. The kernel maps the library's text at
  0x47f00000 and a private copy of its data at 0x47fc0000. A/UX's ld also writes
  headers for the library's sections, at those addresses and marked not to be loaded;
  the kernel doesn't need them. `.bss` must follow `.data`: if a program aligns `.bss`
  further, `elf2aout.py` pads `.data` to meet it.
- **Entry points.** Functions are 6-byte `jmp` entries in a table from 0x47f02000;
  data, such as `errno`, are at fixed addresses from 0x47fc2000. `/lib/libc_s.a` gives
  each as an absolute symbol, and `sdk/tools/shlib-table.py` writes those that are the
  same in each version as `sdk/lib/libc1_s.ld`.
- **The program's side.** The library uses some of the program's own data and functions,
  through pointers at 0x47fc2000 to 0x47fc2028 that the program fills in as it starts:
  `_ctype`, `malloc`, `free`, `realloc`, `_smbuf`, `_iob`, `&_lastbuf`, `_bufendtab`,
  `&environ`, `end` and `_cleanup`. A/UX's ld does it with `.init` sections from
  `/lib/libc_s.a`; libaux's `__aux_init` does it, called from `crt0`.
- **stdio's data** is the program's: `FILE _iob[128]` (14 bytes each: `_cnt`, `_ptr`,
  `_base`, `_flag`, `_file`), with stdin reading, stdout writing and stderr writing
  unbuffered into `_smbuf[2]`; `_smbuf[129][8]`; `_lastbuf = &_iob[128]`; and
  `_bufendtab[129]`, where each stream's buffer ends.
- **Compatibility mode.** A/UX gives each process a set of `setcompat` flags that choose
  between System V and BSD behaviour. The BSD signal calls (`sigvec`, `sigblock`...) fail
  with EINVAL unless `COMPAT_BSDSIGNALS` is set. `/lib/libposix.a` sets its POSIX set at
  startup (`0xc90d`); libaux sets the same less `COMPAT_EXEC`.
- **Terminals and job control.** A terminal's settings are System V's `struct termio`,
  read and set with `ioctl`'s `TCGETA` and `TCSETA` (`termio.h`); libposix's termios
  calls aren't ours to use, and libaux has none yet. `tcgetpgrp` and `tcsetpgrp` are the
  ioctls `TC_PX_GETPGRP` and `TC_PX_SETPGRP`, as in libposix. `COMPAT_BSDTTY` marks a
  process and its descendants for job control, and an exec keeps the mark and the
  process group, so even A/UX's own System V programs that a port runs stop on
  control-Z. A new terminal, pseudo-terminals at least, has no suspend key until `stty
  susp '^Z'`.
- **termcap.** `/etc/termcap`, the same file in 3.1 and 3.0.1, describes the terminals:
  `mac2` is the console and `mac2cs` a CommandShell window, which is a `vt100` by its `tc`
  capability. `mac2cs` and `vt100` ask for padding, which goes out as NULs.
- **CommandShell's keys.** CommandShell sends some keys as Control-A, a letter and Return,
  which termcap doesn't mention. The letter is `S` for Home, `P` for End, `T` for Page Up,
  `Q` for Page Down, `O` for forward Delete, `R` for Help, and `@` and `A` to `N` for F1 to
  F15. A program that doesn't know about them takes them for three typed characters.
  `vim/vimrc` tells vim about them. termcap's codes for F1 to F4 come from the numeric
  keypad's Num Lock (Clear), `=`, `/` and `*` keys instead. Its `ks` asks the keypad to send codes for the
  digits too, `ESC O p` to `ESC O y`, so `vim/vimrc` has vim ask for plain digits. Keys
  pressed with Command go to CommandShell's menus and never reach the program.
- **A child's status.** `waitpid` extends a status's 16 bits by their sign, so an exit
  status over 127 makes the whole number negative. libaux's `system` and `pclose`
  return the 16 bits alone, as a caller may take a negative number for an error.
- **Opening a file by its directory.** A/UX has no `openat`, `fchdir` or `O_NOFOLLOW`.
  libaux's `open` adds `O_NOFOLLOW`, by checking for a link with `lstat` first, because
  programs such as patch depend on it to stay inside their own folder. Without it, gnulib
  defines the flag as 0 and the program follows links without a word. gnulib has
  replacements for `openat` and `fchdir` that work, but they change to the directory and
  back for every file, which made `diff -r` take about six times as long.
  `openat-by-name.patch`, in `patch/` and `diffutils/`, has them use the directory's name
  instead. Another program that opens many files with gnulib's `openat` will need the same
  patch.
- **A terminal that closes.** The program gets SIGHUP. If it goes on to wait for a key with
  `select`, that wait never ends, because A/UX doesn't report a closed terminal as ready to
  read. `vim/aux-hangup.patch` is for a program that did this as it exited.
- **The host's name.** `uname` gives only its first 8 characters. libaux's `gethostname`
  makes the system call that A/UX's own has, and gives all of it.
- **Commands that programs run.** `ed` and `pr` are in `/bin`. A configure script that looks
  for them finds macOS's, which may be somewhere else (`/usr/bin/pr`), so name them in
  `build.sh`, as patch's and diffutils' do.
- **Manual pages.** A/UX's `man` looks only in `/usr/catman`, for formatted pages. A
  port's, in `/usr/local/man`, are for `nroff -man`. Its pager is `$PAGER`, after `ul`,
  which turns underlining into the terminal's own codes.
- **Startup**, in A/UX's `crt1.o`: save the stack limit from d0, set `environ`, call
  `initfpu`, the `.init` sections and `__compatmode` (the first is empty; the last is
  empty in libc, `setposix` in libposix and `setbsd` in libbsd), then `main`, then `exit`,
  which calls `_cleanup` and `_exit`. `crt0` keeps argc, argv and envp in registers and
  pushes them again for each call, as gcc's code may change the arguments it was passed.

## What's in A/UX's C library

Checked against the libraries of A/UX 3.0, 3.0.1 and 3.1.

- **Two shared libraries.** `/lib/libc_s.a` links against `/shlib/libc1_s` (its first
  member, `ttmp7GAAa04504`, holds the `.lib` section and the library's section headers).
  `/shlib/libc_s`, identical in all three versions, is older: in 3.1 only the X11
  programs use it (60 of 736 COFF files; 565 use `libc1_s`, and 111 are static).
- **What's in `libc1_s`.** 3.1's `libc_s.a` has 238 absolute symbols: stdio (`printf`,
  `fopen`, `fread`, `_doprnt`, `_filbuf`, `_flsbuf`...), the basic string functions,
  `atoi`, `atof`, `qsort`, `getenv`, `calloc`, and nearly all the system calls (`open`,
  `stat`, `fork`, `select`, `opendir`, `ioctl`, `sigvec`, sockets...). 234 are the same in
  all three versions (checked against each library's own symbols, and that each
  function's entry is a `jmp`). `gettimeofday` and `settimeofday` have entries only in
  3.1's (3.0's and 3.0.1's `libc_s.a` have their own code instead); `alphasort` is a
  direct address that differs in each.
- **What libaux has to write.** The rest of `libc_s.a` is code that A/UX's linker copies
  into each program, so it's Apple's and not ours to use: `malloc`/`free`/`realloc`,
  `exit`, `abort`, `setjmp`/`longjmp`, `signal`, `vfprintf` (on `_doprnt`), `getc`/`putc`
  as functions, `setvbuf`, `strtol`, `strtod`, `bsearch`,
  `localtime`/`gmtime`/`ctime`/`mktime`/`strftime`, `dup2`, `execv`/`execvp`, `getcwd`,
  `perror`, `tmpfile`, `tmpnam`, and `isalpha` and the like as functions. `strtoul` is in
  neither. `initfpu` and `__compatmode` are empty in libc (`libbsd.a` and `libposix.a`
  may have others).
- **What A/UX's libc lacks altogether** (3.1's `libc.a` and `libc_s.a` agree): `atexit`,
  `strerror`, `strdup`, `snprintf`, `vsnprintf`, `memmove`, `div`, `ldiv`, `getrlimit` and
  wide characters (libaux's are the C locale's: each is one byte). The POSIX calls
  (`sigaction`, `sigprocmask`, `tcgetattr`...) are in the static `/lib/libposix.a`, which
  is Apple's code, so libaux's are written on A/UX's system calls and ioctls. It does have
  `_cleanup` (which flushes stdio), `utime`, `fchmod`, `fchown`, `lstat`, `readlink`,
  `symlink`, `rename`, `mkdir`, `rmdir`, `inet_ntoa` and `sys_errlist`.
