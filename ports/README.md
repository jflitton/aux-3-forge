# A/UX 3 ports

These are programs packaged for A/UX 3, Apple's Unix for 68k Macs. You install them with
[pkg](../pkg/README.md), so `pkg install gzip` gets you gzip.

There are nine ports so far, all tested in A/UX 3.1 and 3.0.1. gzip, mksh, less, vim, patch
and diffutils are cross-compiled on macOS. gcc and gmake were built in the 1990s, and we've
repackaged them from the jagubox A/UX archive. netsetup is our own.

| Port | Version | What's in the package |
|---|---|---|
| gzip | 1.14 | `gzip`, `gunzip` and `zcat`, with their manual pages. gzip's shell scripts (`zgrep`, `zdiff`, `zmore` and so on) aren't included, because they need a newer shell than A/UX has. |
| mksh | R59c | The MirBSD Korn shell and its manual page. Unlike A/UX's `/bin/sh`, it has line editing with the arrow keys, tab completion, history and job control. |
| less | 394 | `less`, which lets you scroll forward and back through a file or a command's output. The package also has `lesskey`, which changes its keys, `lessecho`, which less uses for file names, and their manual pages. |
| vim | 6.4 | `vim`, the text editor, with its help and its highlighting for more than 400 kinds of file, and `vimdiff`, which shows two files side by side. The package also has `xxd`, which shows a file in hexadecimal, and their manual pages. A/UX's own `vi`, `ex` and `view` are still there. |
| patch | 2.8.1 | GNU patch, which applies the changes in a diff to your files, and its manual page. A/UX doesn't come with a `patch`. |
| diffutils | 3.12 | GNU's `diff`, `cmp`, `diff3` and `sdiff`, with their manual pages. They're installed as `gdiff`, `gcmp`, `gdiff3` and `gsdiff`, so A/UX's own are still there. |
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

### vim

Run `vim file` to edit a file. vim works like A/UX's `vi`, but you can undo as many changes
as you like, move with the arrow keys while you type, split the screen between files and
fold away parts of a long one. To quit without saving, type `:q!`. `:help` opens the manual,
and `:help` with a word, such as `:help split`, finds that subject in it.

The Home and End keys go to the start and end of the line, and Page Up, Page Down, forward
Delete and Help work too. If your keyboard doesn't have them, type `0` to go to the start of
the line and `$` to go to the end. While you're typing text, press Control-O before either
one. The Command key with an arrow does nothing, because CommandShell keeps the Command key
for its menus.

F1 opens the help. F2 to F15 are free for your own commands: `:map <F2> :w<CR>` has F2 save
the file, and you can put the same line in your `~/.vimrc` without the colon in front. Until
you do that, pressing one of them while you're typing puts its name, such as `<F2>`, in the
text.

Your settings go in `~/.vimrc`. These lines are a good start:

    set backspace=indent,eol,start
    syntax on
    filetype plugin indent on

The first lets the Delete key join lines and delete text that was there before you started
typing. The second turns on highlighting, which is off until you ask for it, because A/UX's
terminals have no colors and vim can only show it as underlined and reversed text. The third
indents code as you type, by the rules of the language it's in. Settings for everyone who
uses the Mac go in `/usr/local/share/vim/vimrc`, and pkg keeps your changes to that file when
you upgrade vim.

If you've installed gzip, vim can also open and save files whose names end in `.gz`.

We chose vim 6.4, from October 2005, because newer releases are too much for these Macs. With
highlighting on and a C file open, vim 6.4 uses about 2 MB of memory and vim 9.2 uses 22 MB,
and 9.2 takes about three times as long to page through the file. 6.4 doesn't have the tab
pages, spell checking and completion menus that came with vim 7. It also doesn't have the
security fixes made since 2005, so be careful with files from people you don't trust.

vim can read settings from a line in the file you're editing, called a modeline. We've turned
that off, because a file could use it to do harm. To turn it on, put `set modeline` at the
end of your `~/.vimrc`.

This vim was built with every feature except the graphical version and the scripting
languages A/UX doesn't have, such as Perl and Python. `vimtutor` and the translated menus
aren't included. Our changes to vim are in `/usr/local/share/vim/changes`, as its license
asks.

vim needs pkg 0.7 or later. If pkg says that vim is for a newer pkg, run `pkg upgrade pkg`
first.

### patch

`patch` applies a diff to the files it was made from, which is how changes to a program's
source are usually passed around. Go to the folder that has the source, and run one of
these:

    patch -p1 --dry-run <../hello.diff   show what would change, without changing anything
    patch -p1 <../hello.diff             make the changes
    patch -R -p1 <../hello.diff          undo them

`-p1` takes the first folder off the file names in the diff, so that
`hello-1.0/src/main.c` means `src/main.c` in the folder you're in. Most diffs need it.

If part of a diff doesn't fit your copy of a file, patch makes the other changes, saves that
part in a file whose name ends in `.rej`, and exits with status 1. The file names in a diff
can't make patch change anything outside the folder you run it in, even through a symbolic
link.

### diffutils

Use `gdiff` when you need something A/UX's `diff` can't do, such as unified diffs (`-u`),
which most people expect when you send them a change. To make a diff of your changes to a
program, keep a copy of the original source beside yours and compare the two folders:

    gdiff -ruN hello-1.0.orig hello-1.0 >hello.diff

Someone else can then apply `hello.diff` with `patch -p1`.

The programs themselves are in `/usr/local/Gnu`, under their usual names. If you want `diff`
to run GNU diff, put `/usr/local/Gnu` ahead of `/bin` in your PATH. If you've installed
gmake, `make` will then run GNU make too.

gdiff keeps both files in memory while it compares them. Two files of 1.5 MB take about
6.7 MB.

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

We change programs as little as we can to suit A/UX. Our headers describe what A/UX has, so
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
| `NAME/` | One folder per program (`gzip/`, `mksh/`, `less/`, `vim/`, `patch/`, `diffutils/`, `gcc/`, `gmake/`, `netsetup/`). It says where the source or binary comes from, with its SHA-256, and how to build and test it. It also has any patches, and the package's `+PKG` file. |
| `test/` | Programs that test the SDK in A/UX, and `toolchain.sh`, which `make test-toolchain` runs |
| `docs/` | [development.md](docs/development.md), [todo.md](docs/todo.md) and [prior-art.md](docs/prior-art.md) |

The script that builds and tests a port is [`tools/build-port.py`](../tools/build-port.py),
at the top of the repository.

## License

MIT for our own files; see [LICENSE](../LICENSE). A port's patches are under
the license of the program they patch, and a package of a GPL program is published with
its source.
