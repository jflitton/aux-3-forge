# A/UX 3 ports

Software for A/UX 3, Apple's Unix for 68k Macs, packaged for [pkg](../pkg/README.md),
A/UX's package manager: programs cross-compiled on macOS, and 1990s builds from the A/UX
archives, repackaged. This is the `ports/` folder of aux-3-forge.

**Status:** early. Six ports, built and tested in A/UX 3.1 and 3.0.1, all on pkg's
server (`pkg install gzip`), the GPL ones with their source beside them. gzip 1.14, mksh
R59c and less 394 are cross-compiled; gcc 2.7.2 and GNU make 3.74 are builds from the
jagubox archive; netsetup is a program of our own. vim is next.

| Port | Version | What's in the package |
|---|---|---|
| gzip | 1.14 | `gzip`, `gunzip` and `zcat`, and their manual pages. Not gzip's shell scripts (`zgrep`, `zdiff`, `zmore`...), which need a newer shell than A/UX's |
| mksh | R59c | `mksh`, the MirBSD Korn shell, and its manual page: line editing with the arrow keys, tab completion, history and job control, which A/UX's `/bin/sh` lacks |
| less | 394 | `less`, which shows a file or a command's output a screen at a time and goes back as well as forward, with `lesskey` (sets its keys), `lessecho` (which it uses for file names) and their manual pages |
| gcc | 2.7.2 | `gcc`, the GNU C compiler, with its preprocessor, GNU's assembler and its runtime libraries: Jim Jagielski's build for A/UX, of December 1995. C only |
| gmake | 3.74 | `gmake`, GNU make, and its manual page: the jagubox archive's build, of June 1996. A/UX's own `make` stays `make` |
| netsetup | 1.0 | Sets up a network interface by DHCP or by hand, `dhcpc` gets and keeps DHCP leases |

### mksh

Type `mksh` in CommandShell to start it. To keep its history between sessions and have
control-Z stop a job, put these lines in `~/.mkshrc`, which it reads as it starts:

    HISTFILE=$HOME/.mksh_history
    stty susp '^Z'

To make it your login shell, `chsh yourname /usr/local/bin/mksh`, then log out and back
in: CommandShell starts the shell you had when you logged in. (Installing mksh adds it to
`/etc/shells`, which `chsh` needs; it takes pkg 0.3 or later.) Leave root's shell as
`/bin/sh`. pkg won't remove mksh while it's someone's login shell; `chsh yourname` puts
yours back to `/bin/sh`.

### less

`less file`, or `command | less`. Space goes forward a screen and `b` back; `/` searches,
`G` goes to the end, `h` lists every key and `q` quits. To read A/UX's manual pages with
it, put these lines in `~/.profile`, or in `~/.mkshrc` for mksh:

    PAGER='less -R'
    export PAGER

A/UX's `man` finds only the pages in `/usr/catman`, so `man less` doesn't work. This does:

    nroff -man /usr/local/man/man1/less.1 | less

A file with characters that aren't ASCII, such as a Mac text file with accented letters,
"may be a binary file": answer `y` to see it, with those characters as codes (`<8E>`).
`less -r` sends them to the screen as they are.

This is less 394, of November 2005, as later releases are slower at searching: in A/UX,
the newest, less 710, takes about five times as long to search a large file as less 290
of 1995, and 394 about twice. It has one fix from a later release, for CVE-2024-32487,
where a file's name could run a command.

### gcc

`gcc` compiles C as GCC 2.7.2 does: C89 and GNU's extensions. Its files are in
`/usr/local/Gnu`, where the binaries look for them, and `/usr/local/bin/gcc` links to it.
It links programs with A/UX's own `/bin/ld`, startup files and libc, and with
`libUTIL.a`, which adds what A/UX's libc lacks (`strerror`, `memmove`, `strdup`,
`snprintf`, `strtoul`...). `__STDC__` is 2 unless you give `-ansi`.

With gmake, it builds programs from their source in A/UX: `make test-toolchain`, in
`ports/`, installs gcc, gmake and gzip with pkg and builds, checks and installs gzip 1.3.5
with them. A configure script that A/UX's `/bin/sh` can't run may run
under its `ksh` (`CONFIG_SHELL=/bin/ksh ksh ./configure CC=gcc`).

Not in the package: C++ and Objective-C, and the startup files that `-p` and `-pg`
(profiling) and `-smac` (Mac Toolbox programs) need. Its source is on pkg's server beside
it: GCC 2.7.2's and binutils 2.8.1's, and the archive's tarball, which has its A/UX diffs.

### gmake

Type `gmake` where a build wants GNU make. Unlike A/UX's `make`, it runs commands with
the shell a Makefile's `SHELL` names (`gmake SHELL=/bin/ksh`), and it has GNU make's
pattern rules, functions, conditionals and `-j`. The binary is `/usr/local/Gnu/make`,
where its build installs it: with `/usr/local/Gnu` ahead of `/bin` in PATH, `make` is
GNU make too; otherwise `make` is still A/UX's.

### netsetup

It works with any network interface A/UX has a driver for: `dp0`, the DaynaPORT that a
BlueSCSI or ZuluSCSI with Wi-Fi emulates (`make-disk.sh`'s `--daynaport`, which puts
netsetup on the disk too), and Apple's Ethernet cards and built-in Ethernet (`ae0`,
`as0`, `ac0`, `ao0`), though only `dp0` has been tried. As root:

    netsetup                      how each interface is set up, and its address now
    netsetup dp0 dhcp             dp0's address by DHCP, now and at every boot
    netsetup dp0 192.168.1.50 netmask 255.255.255.0 gateway 192.168.1.1 dns 192.168.1.1
                                  an address set by hand, now and at every boot
    netsetup dp0 off              no address
    netsetup dns 192.168.1.1,8.8.8.8

In CommandShell, type `netsetup` and press Command-K for its dialog. A change to the
interface you're connected through drops a telnet session; it carries on regardless.

DHCP needs a server that answers clients asking for broadcast replies, as home routers
do. The lease is renewed in the background by `dhcpc`, which notes what happens in
`/usr/adm/dhcpc.log`. Mac programs that use MacTCP use A/UX's own network, so they get
the same settings.

## How it works

The cross-compiled ports are built with m68k-elf-gcc and call A/UX's own shared C
library, `/shlib/libc1_s`, whose entry points are at the same addresses in A/UX 3.0,
3.0.1 and 3.1. A program holds only those addresses, not the library's code, so no Apple
code goes into it. That library is the core of libc (stdio, strings, system calls);
libaux, ours, has the rest, such as `malloc`, the time functions, a printf with C99's
conversions and the POSIX signal calls, and is linked into each program. A termcap
library, also ours, reads A/UX's `/etc/termcap` for programs that draw on the screen.
Programs aren't changed to suit A/UX: our headers describe it, and `./configure
--host=m68k-apple-aux3.1` works.

gcc and gmake are builds from the 1990s, from Jim Jagielski's A/UX archive (jagubox),
repackaged as they are: the port names the archive's file by URL and SHA-256 and copies
what the package needs out of it, compiling nothing. Like every program of their day,
they hold the parts of A/UX's libc that its `ld` copies into a program.

Building a port, in `ports/`: `make port-gzip` makes `build/packages/gzip-1.14-1.pkg`,
and `make test-port-gzip` then installs it with pkg in A/UX and tests it. What a port
downloads comes from the site its `source` file names, or, when that site fails, from
pkg's server, which keeps a copy of every file. See
[docs/development.md](docs/development.md).

## Layout

In `ports/`:

| Path | What |
|---|---|
| `sdk/` | The headers, libaux, a termcap library, the startup code, the linker scripts with the shared library's addresses, `aux-cc` and the tools that make an A/UX program |
| `NAME/` | One per program (`gzip/`, `mksh/`, `less/`, `gcc/`, `gmake/`, `netsetup/`): where its source or binary comes from, with its SHA-256; any patches; how it's built and tested; its `+PKG` |
| `test/` | Programs that test the SDK in A/UX, and `toolchain.sh`, in which the gcc, gmake and gzip packages build gzip 1.3.5 in A/UX (`make test-toolchain`) |
| `docs/` | [development.md](docs/development.md), [todo.md](docs/todo.md), [prior-art.md](docs/prior-art.md) |

[`tools/build-port.py`](../tools/build-port.py), at the top of the repository, builds a
port into a package and tests it.

## License

MIT for our own files; see [LICENSE](../LICENSE). A port's patches are under
the license of the program they patch, and a package of a GPL program is published with
its source.
