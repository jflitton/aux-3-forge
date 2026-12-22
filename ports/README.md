# A/UX 3 ports

These are programs packaged for A/UX 3, Apple's Unix for 68k Macs. You install them with
[pkg](../pkg/README.md), so `pkg install gzip` gets you gzip.

There are six ports so far, all tested in A/UX 3.1 and 3.0.1. gzip, mksh and less are
cross-compiled on macOS. gcc and gmake were built in the 1990s, and we've repackaged them
from the jagubox A/UX archive. netsetup is our own. vim is next.

| Port | Version | What's in the package |
|---|---|---|
| gzip | 1.14 | `gzip`, `gunzip` and `zcat`, with their manual pages. gzip's shell scripts (`zgrep`, `zdiff`, `zmore` and so on) aren't included, because they need a newer shell than A/UX has. |
| mksh | R59c | The MirBSD Korn shell and its manual page. Unlike A/UX's `/bin/sh`, it has line editing with the arrow keys, tab completion, history and job control. |
| less | 394 | `less`, which lets you scroll forward and back through a file or a command's output. The package also has `lesskey`, which changes its keys, `lessecho`, which less uses for file names, and their manual pages. |
| gcc | 2.7.2 | The GNU C compiler, with its preprocessor and runtime libraries, and the GNU assembler. It only compiles C. Jim Jagielski built it for A/UX in December 1995. |
| gmake | 3.74 | GNU make and its manual page, built in June 1996. It's installed as `gmake`, so A/UX's own `make` is still there. |
| netsetup | 1.0 | Sets up a network interface by DHCP or by hand, `dhcpc` gets and keeps DHCP leases |

### mksh

Type `mksh` in CommandShell to start it. mksh reads `~/.mkshrc` when it starts, so put these
lines there to keep your history between sessions and have control-Z stop a job:

    HISTFILE=$HOME/.mksh_history
    stty susp '^Z'

To make mksh your login shell, run `chsh yourname /usr/local/bin/mksh`, then log out and
back in. CommandShell uses the shell you had when you logged in, so you won't see the change
until then. `chsh` only accepts shells that are listed in `/etc/shells`. pkg adds mksh to
that file when it installs the package, as long as you have pkg 0.3 or later.

Leave root's shell as `/bin/sh`.

pkg won't remove mksh while it's anyone's login shell. To go back to `/bin/sh`, run
`chsh yourname`.

### less

Run `less file`, or send a command's output to it with `command | less`. Space goes forward
a screen and `b` goes back. `/` searches, `G` goes to the end, `h` lists all the keys and
`q` quits.

To read A/UX's manual pages with less, put these lines in `~/.profile`, or in `~/.mkshrc` if
you use mksh:

    PAGER='less -R'
    export PAGER

`man less` doesn't work, because A/UX's `man` only finds pages in `/usr/catman`. Use this
instead:

    nroff -man /usr/local/man/man1/less.1 | less

If a file has characters that aren't ASCII, such as a Mac text file with accented letters,
less warns you that it "may be a binary file". Answer `y` to open it anyway. The characters
show up as codes such as `<8E>`, unless you use `less -r`, which sends them to the screen as
they are.

We chose less 394, from November 2005, because later releases are slower at searching. In
A/UX, searching a large file with the newest release, less 710, takes about five times as
long as it does with less 290 from 1995. With 394 it takes about twice as long. We added one
fix from a later release, for CVE-2024-32487, which let the name of a file run a command.

### gcc

GCC 2.7.2 compiles C89 with GNU's extensions. Its files are in `/usr/local/Gnu`, because
that's where the original binaries look for them, and `/usr/local/bin/gcc` is a link to the
compiler there.

gcc links programs using A/UX's own `/bin/ld`, startup files and libc. It also links them
with `libUTIL.a`, which has functions that are missing from A/UX's libc, such as `strerror`,
`memmove`, `strdup`, `snprintf` and `strtoul`. `__STDC__` is 2 unless you use `-ansi`.

With gcc and gmake, you can build programs from source in A/UX. If A/UX's `/bin/sh` can't
run a program's configure script, its `ksh` may be able to:

    CONFIG_SHELL=/bin/ksh ksh ./configure CC=gcc

The package doesn't include C++ or Objective-C, or the startup files needed for `-p` and
`-pg` (profiling) and `-smac` (Mac Toolbox programs). The source is on pkg's server next to
the package. It's made up of GCC 2.7.2, binutils 2.8.1 and the archive's tarball, which has
the A/UX diffs.

### gmake

Use `gmake` for programs that need GNU make. It has GNU make's pattern rules, functions,
conditionals and `-j`. It also runs commands with the shell that `SHELL` is set to, as in
`gmake SHELL=/bin/ksh`, which A/UX's `make` doesn't do.

If you want `make` to run GNU make as well, put `/usr/local/Gnu` ahead of `/bin` in your
PATH. The program itself is `/usr/local/Gnu/make`.

### netsetup

netsetup works with any network interface that A/UX has a driver for. That includes `dp0`,
which is the DaynaPORT adapter that a BlueSCSI or ZuluSCSI with Wi-Fi emulates, and Apple's
Ethernet cards and built-in Ethernet (`ae0`, `as0`, `ac0` and `ao0`). So far, only `dp0` has
been tried. If you made your disk with `--daynaport`, you already have netsetup.

Run it as root:

    netsetup                      show how each interface is set up, and its address now
    netsetup dp0 dhcp             get dp0's address by DHCP, now and at every boot
    netsetup dp0 192.168.1.50 netmask 255.255.255.0 gateway 192.168.1.1 dns 192.168.1.1
                                  set dp0's address by hand, now and at every boot
    netsetup dp0 off              turn dp0 off, so it has no address
    netsetup dns 192.168.1.1,8.8.8.8
                                  set the DNS servers

If you'd rather use a dialog, type `netsetup` in CommandShell and press Command-K.

Changing the interface you're connected through will drop your telnet session, but netsetup
still finishes making the change.

DHCP needs a server that can answer with broadcast replies, which home routers do. `dhcpc`
renews the lease in the background and keeps a log in `/usr/adm/dhcpc.log`. Mac programs
that use MacTCP go through A/UX's network, so they get the same settings.

## How it works

The cross-compiled ports are built with m68k-elf-gcc. They use A/UX's own shared C library,
`/shlib/libc1_s`, whose functions are at the same addresses in A/UX 3.0, 3.0.1 and 3.1. A
program contains only those addresses and not the library's code, so there's no Apple code
in it.

The shared library only covers the core of libc, such as stdio, strings and system calls.
The rest comes from libaux, a library we wrote that's linked into each program. It has
`malloc`, the time functions, the POSIX signal calls and a `printf` that supports C99's
conversions, among other things. We also wrote a termcap library that reads A/UX's
`/etc/termcap`, for programs that draw on the screen.

We don't change programs to suit A/UX. Our headers describe what A/UX has, so
`./configure --host=m68k-apple-aux3.1` works.

gcc and gmake come from Jim Jagielski's A/UX archive, known as jagubox, and nothing in them
is recompiled. The port downloads a file from the archive, checks its SHA-256 and copies out
what the package needs. Like all A/UX programs from that time, they contain the parts of
A/UX's libc that its `ld` copied into them.

GPL programs are published with their source, which is on pkg's server next to the package.

## Building a port

Run these in `ports/`:

    make port-gzip                build the package, build/packages/gzip-1.14-1.pkg
    make test-port-gzip           install the package with pkg in A/UX, and test it
    make test-toolchain           use the gcc, gmake and gzip packages to build, check and
                                  install gzip 1.3.5 in A/UX

Each port has a `source` file that says where to download the program from. If that site is
down, the build gets the file from pkg's server, which keeps a copy of everything the ports
download. [docs/development.md](docs/development.md) has the details, including how to add a
port.

## Layout

In `ports/`:

| Path | What's there |
|---|---|
| `sdk/` | Everything needed to make an A/UX program: the headers, libaux, the termcap library, the startup code, the linker scripts with the shared library's addresses, `aux-cc` and a few tools |
| `NAME/` | One folder per program (`gzip/`, `mksh/`, `less/`, `gcc/`, `gmake/`, `netsetup/`). It says where the source or binary comes from, with its SHA-256, and how to build and test it. It also has any patches, and the package's `+PKG` file. |
| `test/` | Programs that test the SDK in A/UX, and `toolchain.sh`, which `make test-toolchain` runs |
| `docs/` | [development.md](docs/development.md), [todo.md](docs/todo.md) and [prior-art.md](docs/prior-art.md) |

The script that builds and tests a port is [`tools/build-port.py`](../tools/build-port.py),
at the top of the repository.

## License

MIT for our own files; see [LICENSE](../LICENSE). A port's patches are under
the license of the program they patch, and a package of a GPL program is published with
its source.
