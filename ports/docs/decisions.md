# Decisions

What we've settled about the SDK and the ports, and why. Newest last. When a decision changes, edit
it here and say what replaced it, rather than leaving two answers.

## 2026-10-30: the first round

### A place of their own

Ports, and the SDK that builds them, are kept apart from pkg, in `ports/`: pkg stays
buildable on its own, and a port's patches to a GPL program are under that program's
license. Their packages are made with `tools/pkg-build.py`. Until 2026-11-06 they were a
repository of their own, aux-3-ports, as Homebrew keeps its formulae out of `brew` and
FreeBSD its ports tree out of `pkg`; [the repository's decisions](../../docs/decisions.md)
say why they aren't now.

The SDK and the ports start out together, because the SDK is only proven by building
ports. The SDK can move out if someone wants it alone.

### Cross-compiled, calling A/UX's shared libc

Ports are built on macOS with m68k-elf-gcc, as pkg is, so they get a current compiler and
need no emulator to build. They call A/UX's own shared C library, `/shlib/libc1_s`, at
the fixed addresses of its entry points: a program holds those addresses, not the
library's code, so no Apple code goes into it.

That library is only the core of libc: about 240 entry points, mostly stdio, the string
functions and the system calls. The rest, which A/UX's `/lib/libc_s.a` would copy into
each program (`malloc`, `exit`, `setjmp`, `strtol`, the time functions...), is ours, in
libaux, along with what a 1990 libc lacks (`snprintf`, `strerror`, `atexit`...).
Programs aren't changed to suit A/UX's libc: our headers describe its structures,
constants and types.

Rejected: growing pkg's `rt/` into a whole libc, a larger job when A/UX's shared library
has the core of one; and compiling on A/UX with 1990s gcc, which is slow and takes only
old C. (It also puts Apple's libc into every program, which until 2026-12-20 ruled it out
by itself. A package may hold such a program now: "A package may hold what a linker
copied from Apple's libc", below. So whether the ports go on being cross-compiled is open
again.)

### `libc1_s`, not `libc_s`

A/UX 3 has two shared C libraries. `/shlib/libc1_s` is the one `/lib/libc_s.a` links
against, and 565 of A/UX 3.1's programs use it. `/shlib/libc_s` is an older one, the
same file in every version, used only by 60 of its X11 programs; nothing on the disk
links against it any more.

### A/UX 3, all of it

`libc1_s` differs between A/UX 3.0, 3.0.1 and 3.1, but 234 of its entry points are at the
same addresses in all three, and those are all we use (`sdk/lib/libc1_s.ld`). The others,
`gettimeofday` and `settimeofday` (3.1 only) and `alphasort` (at a different address in
each), are left to libaux. So one build should run on all three. 3.1 is what we test:
QEMU's Quadra 800 can't boot A/UX 3.0's disk, and we have 3.0.1 only as an install CD.

### libaux is linked into each program

Not a shared library of its own. pkg has no dependencies yet, which a shared runtime
would need; an A/UX shared library sits at fixed addresses with a table of entry points
that can never be reordered, which is a lot to commit to while the library is young; and
it's small, and a program gets only the parts it uses. Worth revisiting if something big,
such as ncurses, ends up in many ports.

### A/UX's calling convention

Read from A/UX 3.1's libc. Arguments are on the stack, as gcc passes them. A pointer is
returned in both a0 and d0, and gcc reads d0. A double is returned in fp0, so ports are
built with `-m68881` (A/UX requires an FPU anyway), where pkg uses `-msoft-float`.

Where gcc differs: A/UX's code reads a returned pointer from a0. The shared library calls
the program's `malloc` and `realloc`, so libaux's return there too. Structures are
returned differently, so our headers leave out the few functions that return one.

### Written ourselves, with GCC's and binutils' old A/UX support as reference

Nothing in the community can be used as it is. The one modern attempt, uyjulian's
aux_crosscompile_toolchain, uses Apple's headers and links statically against Apple's
libraries converted to ELF, and has no license. The 1990s ports (the jagubox archive,
nleymann.de) survive as binaries, without their patches. So the headers, the linking
against `libc1_s`, the startup code and each program's patches are ours.

What A/UX expects is read from A/UX's own files, and from GCC 3.2.3's A/UX configuration
(`config/m68k/a-ux.h`, `aux-crt1.c`; GCC dropped A/UX in 3.3) and binutils 2.30's A/UX
COFF support (`bfd/coff-aux.c`, `include/coff/aux-coff.h`; dropped in 2.31). Both are GPL:
we read them as a description of A/UX and write our own code, so this repository stays
MIT. [prior-art.md](prior-art.md) has what each of these has.

### GPL programs come with their source

A GPL program's package is published with the source it was built from, beside the
package on the server: in `source/NAME-VERSION/`, the upstream tarball and a snapshot of
this repository (the files git would commit), which has the patches, the build scripts,
and libaux and the startup code, which are linked into the program. (2026-10-30: the
snapshot, not just the patches, as libaux is part of every program.)

## 2026-10-30: gzip, the first port

### Ports are configured as for any cross-compiler

`./configure --host=m68k-apple-aux3.1`, with `sdk/bin` first in PATH: it holds the
compiler and tools under the names configure looks for, so ports need no CC, AR or
RANLIB of their own (macOS's ar and ranlib can't index m68k archives). `sdk/config.site`
answers what configure would otherwise guess when it can't run a test program, about
libaux and A/UX: gnulib's guesses were wrong both ways, such as that open can't open
directories, which broke `gzip -r`. Only what's known goes in it.

### libaux has its own printf

A/UX's `_doprnt` predates C99: no long long, so `%lld` and gnulib's own printf, which
passes `%lld` down, printed 0. libaux's printf family does every conversion itself
except floating point, which it hands to `_doprnt` one at a time, as that does it well.
Also `snprintf`, `vsnprintf`, `asprintf`, `dprintf`. Not argument positions (`%1$d`),
which only translations use.

### Programs run in A/UX's POSIX mode

libaux's startup sets the `setcompat` flags `/lib/libposix.a` does: without
`COMPAT_BSDSIGNALS` the signal calls sigaction is built on fail. Less `COMPAT_EXEC`, so
that A/UX's own programs a port runs keep their usual System V behaviour.

### Local time from A/UX's zone files

libaux's localtime reads `/etc/zoneinfo/$TZ` as A/UX's does, so a port shows the same
times as A/UX's own commands, out-of-date daylight saving rules included.

### Ports are tested through pkg

A port's test installs its package with pkg in A/UX, checks the program, and removes the
package again: the package is what users get, so that's what's tested.

### gzip: the programs, not the scripts

gzip's zgrep, zdiff, zmore and the rest are shell scripts for a POSIX shell, and A/UX's
`/bin/sh` is older; they're left out until they're made to work. gunzip and zcat are
scripts too, so they're links to gzip instead, built with `-DGNU_STANDARD=0` so that gzip
acts on the name it's run by. `uncompress` is left out so as not to hide A/UX's own.

## 2026-10-30: mksh, a shell

### mksh, not bash

A/UX's `/bin/sh` has no line editing, so in CommandShell the arrow keys and tab go into
the command; its ksh88 has editing, but not with the arrow keys or tab completion. mksh,
the MirBSD Korn shell, has them, with history kept in a file and job control. It's small
(190 KB here), needs no terminal library, as it draws with plain VT100 codes, has a
permissive licence, and its `Build.sh` already knows A/UX. bash needs readline and
termcap, is several times the size and is GPL.

Its tarball comes from Debian's archive, which keeps the upstream one byte for byte
(Debian's signed `.dsc` has its SHA-256): mirbsd.org's DNS was failing.

### Through termio, so libaux still has no termios

mksh can drive a terminal with System V's `struct termio` and `TCGETA`/`TCSETAW` when
there's no `termios.h`, and A/UX's terminals take those directly, so `termio.h` and
`sys/ioctl.h` describe them and libaux gets no termios yet. less and vim will want one.

### libaux's setjmp keeps the FPU's registers

gcc keeps fp2-fp7 across calls when it uses the FPU, as ports do, so a `jmp_buf` holds
them too: 31 words, where A/UX's, for its own cc, has 14. Programs never share a
`jmp_buf` with A/UX's code, so the difference doesn't matter. `setjmp` doesn't save the
signal mask; `sigsetjmp` does when asked.

### A private mmap

A/UX has no `mmap`. libaux's makes private mappings only, by reading the file into
memory; `MAP_SHARED` fails, so nothing can rely on writes reaching the file. That's
enough for mksh, which maps its history file to read it, and so keeps history between
sessions.

### What configure turns on, libaux supports

mksh's `Build.sh` turns on gcc's `-fstack-protector-strong` when it links, so libaux has
`__stack_chk_guard` and `__stack_chk_fail`. Its checks also find `sys_siglist`,
`strsignal`, `getpwnam` and `killpg`, now libaux's, so jobs are reported as "Stopped" and
"Terminated", and `~user` works.

### Installed beside A/UX's shells, not instead

The package puts `mksh` in `/usr/local/bin` and changes no one's login shell; root's
stays `/bin/sh`, so a broken package can't keep root from logging in.

It does add itself to `/etc/shells`, through pkg's `shell` line (pkg's decisions,
"Packages name their shells"): without that A/UX's `chsh` refuses it, `ftpd` refuses its
users and the Mac login window gives them only a console. That makes the package format
2, so it needs pkg 0.3.

## 2026-10-31: netsetup, a program of our own

### With the ports, as a port with its source

netsetup is ours, so it has no tarball to download: `ports/netsetup/src/` holds its source,
and `tools/build-port.py` copies that where it would unpack one. It's built, packaged and
tested as the other ports are, and published the same way. `make-disk.sh --daynaport`
bundles the package (`patches/daynaport/update-netsetup.sh` builds it here).

### DHCP over an ordinary UDP socket

A/UX lets no program send raw packets, but a DHCP client doesn't need to: as BSD clients
of its time did, it sets the interface to 0.0.0.0 with broadcast address 255.255.255.255,
takes out the default routes (0.0.0.0's network route is then the default route, through
that interface), and asks the server to broadcast its answers, which A/UX's IP takes in.
Tried on the Quadra 605's DaynaPORT before writing it (2026-10-31): DISCOVER to ACK in 0.4
seconds, then a renewal straight to the server. dhcpc, written after, does the same at
boot: a disk from `make-disk.sh --daynaport` with no address set had dp0's from the
605's router at its first start. It uses only A/UX's own ioctls, so it needs nothing from
any driver. A server that ignores the broadcast flag can't be
reached; RFC 2131 says servers must honour it, and home routers do.

The ioctls' numbers come from A/UX's headers, as they aren't 4.3BSD's (`SIOCSIFBRDADDR`
is 28). A/UX's `ifconfig` can't set 255.255.255.255 (inet_addr returns -1 for it, so it
looks the name up), which is another reason dhcpc sets everything itself.

### Two programs, and A/UX's own files

`dhcpc` gets a lease, waiting up to 15 seconds at boot so that the address is there for
the login window and MacTCP, then carries on in the background: renewing at half the
lease from the server that gave it, from seven-eighths by broadcast, and asking again if
it runs out or none answered. `netsetup` is what people use: it changes the settings and
makes them at once.

The settings stay where A/UX keeps them, so its own startup scripts and tools still
agree: an address set by hand is the interface's `/etc/NETADDRS` line, which A/UX's
startup scripts read at boot (`ae6`'s for Apple's cards, the DaynaPORT patch's for
`dp0`), with the gateway after it, as that patch already wrote it; the DNS servers are
`/etc/resolv.conf`'s. Only the list of interfaces using DHCP is new, `/etc/dhcpc.conf`,
as NETADDRS has no way to say it that A/UX's scripts would ignore.

### Started at boot by pkg's boot line

A/UX's boot runs nothing a package can add a file for, so the package says `boot
/usr/local/bin/netsetup boot` (pkg's decisions, "Packages name their boot
commands"), and pkg adds that to `/etc/inittab`, after `/etc/rc`. `netsetup boot` adds the
gateways A/UX's scripts don't (`ae6` ignores them) and starts `dhcpc` for each DHCP
interface. That makes the package format 3, for pkg 0.5.

### Its dialog leaves empty fields alone

Commando can't fill a field in (none of Apple's 562 dialogs does), so the dialog can't
show the current settings. Instead a field left empty keeps what the interface has, and
netsetup takes its words in any order, as Commando may put them. Changing the network
needs root, so the dialog only works when logged in as root.

## 2026-12-20: what a package may hold

### A package may hold what a linker copied from Apple's libc

Until now no package held any Apple code: our ports call the shared library by address
and take the rest from libaux. That was stricter than anything done for A/UX in its day.
A/UX's `ld` copies `malloc`, `exit`, `strtol` and the like from `/lib/libc_s.a` into
every program it links, so every program shipped for A/UX holds them: the vendors', and
the GNU ports on jagubox, GCC among them, which John Coolidge ported at Apple
([prior-art.md](prior-art.md)). So a package may now hold a program linked that way,
whether it was built in the 1990s or is built now, in A/UX, with its `cc` or a GCC there.

What this doesn't change:

- **Nothing of Apple's goes into git**: not its libraries, its headers or anything else
  from its media. A port that needs them gets them at build time, from a disk the builder
  has.
- **Apple's files aren't packaged as themselves**: no package of `libc.a`, of its headers
  or of its programs. Only what a linker put into someone else's program.

What it leaves open: whether our own ports go on being cross-compiled against libaux, now
that one of the reasons for it is gone. Until that's decided they're built as they have
been.

### Programs from the A/UX archives may be packaged as they are

A binary from jagubox, or an archive like it, may be published as a package. Its port
names the archive's file by URL and SHA-256, as another port names its source tarball,
and repackages it, so the binary isn't in git either. The package's description says
whose build it is and of when, so nobody takes it for a new one. A GPL program's still
comes with its source ("GPL programs come with their source"): the upstream tarball and
the archive's diffs.

The first would be GCC 2.7.2: a compiler in A/UX without cross-compiling one first, which
is how A/UX's users got GCC too.
