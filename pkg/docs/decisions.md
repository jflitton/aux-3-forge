# Decisions

What we've settled about `pkg`, and why. Newest last. When a decision changes, edit it here
and say what replaced it, rather than leaving two answers.

## 2026-10-29: the first round

### Package manager first, toolchain and runtime later

`pkg` comes before a toolchain or a shared runtime library. glibc can't run on A/UX: it
needs Linux's syscalls and ELF's dynamic loader, and A/UX has COFF and System V Release 3
static shared libraries (`/shlib/libc_s` and friends, built with `/bin/mkshlib`). The
work that exists elsewhere is a compiler, not a libc: gcc 2.5.7 to 2.7.2 binaries from the
1990s jagubox archive (mirrored on discmaster from ftp.mayn.de), and uyjulian's unfinished
modern cross-toolchain (github.com/uyjulian/aux_crosscompile_toolchain). Those, and a
shared runtime library, will be delivered as packages, so the delivery mechanism comes
first. Ports, and the toolchain that builds them, are in `ports/` (2026-10-30, "Ports
have a place of their own").

### Its own folder, copied into the patches as a binary

pkg is in `pkg/`, MIT licensed. Until 2026-11-06 it was a repository of its own,
aux-3-pkg; [the repository's decisions](../../docs/decisions.md) say why it isn't now.
`make-disk.sh --pkg` installs a built `pkg` from `patches/pkg/bin/`, copied there by
`patches/pkg/update.sh`, which records its version and tag. `pkg` is built only from our
own source, so it meets the patches' rule for `bin/`. The patch also registers `pkg` as an
installed package, so it can upgrade itself.

### Built freestanding on macOS

`pkg` is C, cross-compiled with m68k-elf-gcc, with our own syscall stubs and the small
part of libc it needs, and converted from ELF to an A/UX COFF executable by our own tool.
No Apple code goes into the binary, the build is reproducible, and building needs no
emulator. The alternative, compiling on A/UX with its own `cc`, was rejected: that
compiler is pre-ANSI (no prototypes, `const` or `volatile`), every build would need an
emulator, and the binary would carry Apple's libc.

### Plain HTTP, a signed index

A/UX can't realistically do TLS, so `pkg` speaks plain HTTP. Integrity comes from the
index instead:

- The server holds an `index` listing its packages, each with its SHA-256, and a
  signature of the index (Ed25519). Since 2026-12-19 the list is dated and names only
  each package's newest version ("Lists are dated", "Lists name only the newest
  version").
- The maintainer keeps the signing key and signs once per publish, when the index is
  rebuilt. Packages themselves aren't signed; the index's hashes cover them. Authors who
  aren't the maintainer send packages in, or run their own server with their own key.
- `pkg` trusts the keys built into it plus any added in `/etc/pkg.conf`, each for one
  server only (2026-10-30, "Keys belong to a server"). More than one key can be trusted
  for a server at once, so a key can be replaced by shipping a `pkg` that knows the new
  one.
- A custom server either has its key in `/etc/pkg.conf` or is accepted unsigned there
  (or, for the default server, with `pkg update --unsigned`).
- A package file installed from disk is checked against its own checksums only: the same
  trust as running any program you downloaded.

### Servers

pkg has a default server built in, which answers plain HTTP (and HTTPS for browsers).
The user can add other servers in `/etc/pkg.conf` or name one on the command line. During
development, a local server. How several work together: 2026-10-30, "More than one
server".

### A/UX 3.1 required, 3.0.1 wanted

3.1 must work; 3.0.1 should, if its syscalls match.

### Packages never overwrite files they don't own

If any file in a package already exists and doesn't belong to that same package (as in an
upgrade), `pkg` refuses the whole package before writing anything. There's no `--force`.
Directories that already exist, such as `/usr/local/bin`, are shared. A config file
found on the disk is the one exception, and it's kept, not overwritten (2026-12-19,
"Config files"). Replacing A/UX's own
files isn't needed: fixes to A/UX itself go through the patches (`make-disk.sh`), and new
software goes in `/usr/local`.

### No install or remove scripts

Packages are files, plus changes outside them that `pkg` itself makes and undoes: so
far, adding a package's shells to `/etc/shells` ("Packages name their shells",
2026-10-30) and its boot commands to `/etc/inittab` ("Packages name their boot commands",
2026-10-31). A script could change any file, which would break the rule above, and `pkg`
couldn't check or undo what it did. A package that needs other setup gets another such
change, not a script.

### Command line only

A Mac front end can come later, as a package of its own.

### No dependencies yet

Every A/UX program links against Apple's libc, which is always present, so packages can
be self-contained. Dependencies become worth having with a shared runtime library, and
we add them then. Until then every package records its format version, and `pkg` refuses
a format newer than it understands ("upgrade pkg first"), so packages that need
dependencies can't be installed by a `pkg` that would ignore them.

## 2026-10-29: while building it

### Formats

Settled in [formats.md](formats.md). Packages are gzip-compressed ustar archives, which
any host can make and which pkg unpacks itself (A/UX has no gzip). Text files are lines of
tab-separated fields, so Mac file names with spaces need no quoting. `index.sig` signs
the whole index, and each line carries its public key in full, so a list can carry
signatures by more than one key during a change of keys. Versions compare as Debian's do.

### The package list remembers its server

`-s` goes with `pkg update` only. Installs and upgrades fetch a package from the server
whose list named it, so a list and its packages can't come from different places. (With
more than one server, each list remembers its own.)

### Mac file names in Mac Roman

`pkg-build.py` writes names in Mac Roman, which A/UX's Finder shows; macOS names are UTF-8.

### Tested in QEMU, against a server inside A/UX

QEMU's Quadra 800 has no network card A/UX 3.1 can drive, so the A/UX tests run a small
HTTP and DNS server on A/UX's loopback interface. pkg also builds for the host, where the
same code is tested against a local server in seconds.

### pkg doesn't know how servers are hosted

pkg's messages say what it needs from a server (plain HTTP), not how to set up any
particular host. A redirect to HTTPS is refused with "redirects to HTTPS, which pkg can't
use", and no mention of whatever serves the files. What a server needs is in
[publishing.md](publishing.md).

### Packages are trusted

The no-overwrite rule guards against accidents, not malicious packages: a package can put
files anywhere but pkg's own directory, and pkg doesn't police paths through symbolic
links a package installed. The signature is what says a package can be trusted.

## 2026-10-30: publishing

### The repository is public

It holds nothing about the machines it's developed on or how the default server is
hosted. Paths to the A/UX disk and ROM the tests boot go in `local.mk`, which git
ignores; the signing key stays out of git; and `tools/publish.sh` takes the bucket and
the server's URL as arguments. The default server's address is in `src/defaults.h`, as
pkg needs it.

### Packages are cached for a year, the list not at all

A package never changes once it's up: a new build needs a new version, and
`tools/publish.sh` refuses to replace one with a different file. So packages can be
cached for a year. `index` and `index.sig` shouldn't be cached: pkg reads them as a pair,
and two files cached separately could come from different publishes.

### Tests never reach the default server

The build for this machine, which the tests use, leaves the default server out. Its
built-in keys are the real ones.

## 2026-10-30: more than one server

### Replacing the default server and adding servers are different things

pkg's own server is called `main`. A `server` line in `/etc/pkg.conf` replaces it: with
a mirror, which the built-in keys still verify because a list names its packages
relative to the server, or with a different set of packages altogether, given its key by
`key` lines. `repo NAME URL KEY` lines add servers beside it. Cargo draws the same line
(source replacement is for mirrors; other registries are named), as Debian does between
a mirror and another source.

### Keys belong to a server

The built-in keys and `key` lines are trusted for main only, and the keys on a repo line
for that server only. Otherwise, over plain HTTP, whoever held a key added for one server
could pass a list off as another's; that's why Debian replaced `apt-key`'s shared
keyring with a key per source. `unsigned` is per server too, and `--unsigned` is for main
only: accepting one hobbyist's server unsigned mustn't leave main unchecked.

### The first server that has a package has it

Servers are searched in order: main, then the repo lines as written. The first that has a
package by a name is where it comes from, whatever version the others have, and
`SERVER/NAME` picks one. apt, dnf and pip's `--extra-index-url` take the highest version
on any server, which lets any server replace any package by numbering it higher
("dependency confusion"); pacman's ordered repositories don't. Only one package of a name
can be installed, so names aren't namespaced, as npm's scopes are: `SERVER/NAME` only
chooses.

### Packages stay with the server they came from

An installed package's record names its server, and it's upgraded from there only, as
FreeBSD's pkg does by default. A repo adding a package main has, or main adding one a
repo has, doesn't move anyone's installed copy; `pkg install SERVER/NAME` does. If pkg
has no list from a package's server any more, it says so and doesn't upgrade it from
elsewhere. A package installed from a file follows the first server that has it.

A record's `installed`, `from` and `server` lines are pkg's own, so a package's `+PKG`
may not have them: one could otherwise name its server for itself.

### A server that can't be had keeps its last list

`pkg update` gets every server's list. From one it can't reach, or whose list it refuses,
it keeps the list it had, so a server being down neither hides its packages nor changes
which server a name resolves to; `pkg update` still fails. A server no longer in
`/etc/pkg.conf` is dropped. `-s` still names main's server for one update.

### Dependencies between servers, once there are dependencies

Not built yet ("No dependencies yet"), but decided now, while it's cheap: a package may
depend on packages from its own server or from main, and nothing else, as Ubuntu's PPAs
build on its main archive. A repo can rely on main; main never relies on a repo, and no
repo on another.

## 2026-10-30: the command line

What matters most is that pkg does exactly what was meant or nothing; then that it's
what someone would guess; then that it looks like package managers they know.

### A mistake on the command line does nothing

Every option and argument is checked before pkg changes anything, and a mistake gets a
line saying what's wrong (exit 2), not the whole usage.

### Options go anywhere

Before or after the command, with `--` ending them, as apt and Homebrew allow. Otherwise
an option after the command would be taken for a package: `pkg remove games -r /mnt`
would remove games from `/`, then say `-r` and `/mnt` aren't installed. No package's name
starts with `-`, so this is never ambiguous.

### Files and packages are told apart by how they're written

A package file ends in `.pkg` or is a path with a `/` in it; `SERVER/NAME` is a package,
even if a file has that name (`./SERVER/NAME` is the file), whatever is in the current
directory. Package names may not end in `.pkg`, so that a mistyped file name is reported
as a missing file, not a missing package.

### pkg takes back every name it shows

`pkg list` shows a package from a server other than main as `SERVER/NAME`, as `pkg list
-a` does, and every command that takes an installed package takes that form, checking
it came from that server.

### `owner` takes whole paths

From `/`, without `.` or `..`: pkg doesn't resolve a relative path, and `..` can't be
resolved without knowing which directories are symbolic links, so either could give a
wrong answer. A directory a package made is that package's.

### Option names

`-r` for another root, as for FreeBSD's pkg and pacman; `-R` reads as "recursive", which
FreeBSD's `pkg delete -R` is. `--unsigned`, the word `/etc/pkg.conf` uses: the one option
that turns checking off is spelled out (as apt's `--allow-unauthenticated` and dnf's
`--nogpgcheck` are), and `-u` would read like `update` or `upgrade`. `-s` and
`--unsigned` go with `update` and are shown there.

### Exit status

0 done; 1 couldn't, or found nothing (`search`, `owner`, `info`), or `verify` found
changes, or wasn't told to go ahead (2026-12-19, "pkg asks first"); 2 a mistake on the
command line.

## 2026-10-30: ports

### Ports have a place of their own

Programs ported to A/UX, and the toolchain that cross-compiles them, are in `ports/`,
apart from pkg, which stays buildable on its own, freestanding on `rt/`: nothing in `pkg/`
uses the SDK or a port. They make their packages with `tools/pkg-build.py`. Until
2026-11-06 the ports were a repository of their own, aux-3-ports, on the model of
Homebrew's formulae and FreeBSD's ports tree; [the repository's
decisions](../../docs/decisions.md) say why they aren't now.

### pkg is a package on its own server

So `pkg upgrade` upgrades pkg, as `--pkg` intends by recording it as installed.
`make package` makes it from the same build as `patches/pkg/bin/pkg`, with the same
record. Its version is `PKG_VERSION` exactly, with no `-1`: versions compare as Debian's
do, so `0.2-1` would be newer than the `0.2` a disk from `make-disk.sh --pkg` has, and `pkg
upgrade` would install the same pkg again. So a new pkg always has a new `PKG_VERSION`.

## 2026-10-30: shells

### Packages name their shells

mksh was the first package to need setup: A/UX's `chsh` refuses a shell `/etc/shells`
doesn't list, `ftpd` refuses users whose shell it doesn't list, and the Mac login window
gives them only a console, not the Finder. So `+PKG` can say `shell /usr/local/bin/mksh`,
as FreeBSD's `@shell` does, and `pkg` adds the line on install and takes it out on
remove, keeping the file's owner and mode; `pkg verify` checks it's there. The shell must
be a file in the package.

Removing the package, or upgrading to a version that drops the shell, is refused while
it's someone's login shell in `/etc/passwd`, since they'd be left with none. `chsh` puts
theirs back first.

### Format 2, for packages that need it

`pkg` 0.2 would install a package with a `shell` line and ignore the line, so packages
with one are format 2, which 0.2 refuses ("upgrade pkg"). Others stay format 1, so 0.2
can still install them, and a record keeps its package's format, so an older `pkg` can
still read the records of what it understands. The package list's format is separate and
still 1.

## 2026-10-31: pkg upgrades itself first

### Then the new pkg does the rest

A package can need a newer pkg than the one installed, which refuses it ("upgrade pkg").
`pkg upgrade` went through packages in alphabetical order, so pkg 0.2 refused mksh,
which comes before pkg, and then upgraded pkg. Now pkg goes first, and if there's more
to do, pkg runs the new pkg in its own place to do it: `pkg upgrade` again, with the same
packages less pkg (from pkg 0.7, `pkg upgrade -y` with the packages still to upgrade:
2026-12-19, "pkg asks first"). The new pkg is `/usr/local/bin/pkg`, where its package puts it, and
it keeps the lock, as it's the same process; if it can't be run, the old one carries on.
With `-r` the old one always carries on, since the pkg running isn't the one it
upgraded. From pkg 0.4: older ones still go in alphabetical order.

Rejected: upgrading pkg first and carrying on in the old pkg, which can't install what
needs the new one; and running the new pkg as a child, which needs `fork` and `wait` in
`rt/` and the lock handed to another process, to gain only the old pkg's exit status.

## 2026-10-31: boot commands

### Packages name their boot commands

The network setup package (`ports/netsetup`) has to get an address by DHCP at every
boot, and A/UX starts nothing at boot that a package could add a file for: `/etc/startup`
is rebuilt from the kernel's modules each time, and the rest is `/etc/inittab`. So
`+PKG` can say `boot /usr/local/bin/netsetup boot`, and `pkg` adds a line to
`/etc/inittab` on install and takes it out on remove, as it does with `/etc/shells`;
`pkg verify` checks it's there. A boot line's program must be a file in the package, and
its arguments are plain words, as nothing in the line may mean something to inittab
(`:`) or to the shell init runs it with.

The line goes after the one running `/etc/rc`, with any of pkg's already there: after
the disks are mounted and `/tmp` cleaned, and before the network daemons, the end of the
progress bar and the login window, so what it sets up is there for them. Its action is
`wait`, so init waits for it: a boot command must finish quickly, or put itself in the
background. A line is found again by its command and the `# pkg NAME` after it, not its
id, so one the user has edited or turned off is still the package's to take out.

Considered: install and remove scripts, as Debian's and FreeBSD's packages have, which
would cover whatever later packages need. Rejected for now, as before ("No install or
remove scripts"): pkg couldn't check or undo what a script did.

### Format 3

As with format 2, `pkg` 0.4 would install a package with a `boot` line and ignore it, so
such packages are format 3, which needs pkg 0.5.

## 2026-11-06: releases

### One command

A release was a dozen steps over three repositories, easy to get wrong between pkg
versions. Now it's a new `PKG_VERSION`, committed, and `make release`
(`tools/pkg-release.sh`): checks, tests, tag, package, server, push, GitHub, in an order
that leaves nothing half done. The tag is made before the package, so its record names
it, and taken off again if the package doesn't get onto the server; pushing comes after,
so a tag on GitHub is always a pkg on the server. `make release-dry-run` does it all
short of the server and GitHub.

### The server's list is fetched, not kept

`tools/pkg-publish.py` starts from what the server has: it downloads the list, checks its
signature with the key that's about to sign the new one, and downloads every package it
names, checking each. So there's no local copy of the site to keep in step, and a package
changed on the server is caught rather than signed again. It only adds: a package can't
be taken off with it, though a new version takes its older one's line in the list
(2026-12-19, "Lists name only the newest version"). The ports publish with it too.

### GitHub releases, for getting pkg by hand

Each release is also a GitHub release, with `pkg` and `pkg-VERSION.pkg` taken from the
server, so they're the files pkg installs; "Getting pkg" links to the latest. The
downloaded `pkg` is for installing pkg from the server (`/tmp/pkg install pkg`), not for
copying into `/usr/local/bin`: a pkg put there by hand has no record, so `pkg upgrade`
never upgrades it, and `pkg install pkg` refuses it as a file in the way. Only pkg has
GitHub releases; the ports are released to pkg's server, so GitHub's "latest" is always
pkg's. Considered: building the release on GitHub Actions; but the release has to be the
build on the server, which is signed with a key that stays off GitHub, and `make
test-aux` needs an A/UX disk and a ROM that can't go there.

### The patches' pkg is updated when a patch needs it

pkg upgrades itself before anything else, and a package that needs a newer pkg says so
("upgrade pkg"), so a disk made with an older pkg comes up to date with its first `pkg
upgrade`. `patches/pkg/bin/pkg` is updated (`patches/pkg/update.sh`) when a patch needs a
newer pkg, as `--daynaport` needed 0.5, not with every release.

### The bucket comes from the environment

`PKG_S3` gives `make release` the server's bucket, as the repository holds nothing about
how the server is hosted (2026-10-30, "The repository is public"). It's kept in `.env`,
beside the key, and `.envrc` exports it with direnv. Only it: the tools read the key from
`.env` themselves, so it isn't in every program's environment.

## 2026-12-19: pkg 0.7, from the 286

### What came back from 2.11BSD-286

pkg 0.6 was ported to 2.11BSD on the 286 (github.com/jflitton/2.11BSD-286,
`usr/src/local/pkg`) and grew there, to 0.16. Reading the two side by side, four of its
changes suit A/UX as well, and are below. The rest answer a 16-bit machine at 10 MHz, or
a system that is itself made of packages, and stay there: BLAKE2s and CRC-32 where pkg
has SHA-256, gunzip as a program of its own, lists and records read a line at a time,
hard links (gzip's other names are symbolic links here), the system's own files as
packages (A/UX's are Apple's, and can't be published), and FreeBSD's command names
(2026-10-30, "The command line", settled ours).

None of the four stops a pkg 0.6 or older from working with the server: the list is
still format 1, and only a package with a `config` line is one they refuse ("Format 4").

### Lists are dated, and an older one is refused

Over plain HTTP, anyone on the way could answer `pkg update` with an old list, properly
signed, and keep a fix from a Mac for as long as they liked. So a list says when it was made, and pkg
refuses one older than the list it has from the same address, keeping the one it has.

- The date is a line `# date SECONDS`, a comment to pkg 0.6 and older, which skip it.
  Making it a real line would have made the list format 2, which they refuse, and a pkg
  that refuses the list can't fetch the pkg that reads it.
- A list with no date is older than any with one. Otherwise the lists signed before
  this, which have none, could still be sent.
- Only from the same address: a list from another address (`-s`, a mirror, a `server`
  line naming other packages) isn't compared with the one pkg has. Whoever can change
  what a Mac is sent does it to the address the Mac asks.
- `pkg update --older` takes an older list, for a server that really has gone back. It's
  spelled out, as `--unsigned` is: it turns a check off.
- The tools date a list now, and `pkg-publish.py` later than the list it replaces, so a
  clock that's behind can't make a list pkg refuses.

This stops a Mac being taken back to an older list. It doesn't stop the list pkg has
from being sent again and again, hiding newer ones. Considered: lists that expire. That needs the Mac's clock to be right, and these Macs'
batteries are thirty years old; and a server whose owner is away would lock its users
out.

### A list that hasn't changed isn't checked again

When `pkg update` checks a list's signature, `servers` keeps the key that signed it and
the list's SHA-256. A list from the same address with that SHA-256 is the list that key
signed, so while the key is still trusted for that server, pkg doesn't fetch `index.sig`
or check the signature again. How long the check takes on a 68030 hasn't been measured
(in QEMU's Quadra 800, 50 ms), so this may save little; it costs one SHA-256 of the
list, and saves a request either way.

pkg knows the list by the SHA-256 in `servers`, not by comparing it with the copy in
`lists/`. The list is saved before `servers` is, so a pkg that stops between the two
leaves a list that `servers` doesn't describe; if that list had been taken unsigned
(`--unsigned`), comparing copies would have passed it as signed the next time. A list
that was taken unsigned is fetched with its `index.sig` every time.

### Lists name only the newest version

The server's list had a line for every version ever published, seven for four packages,
and pkg uses only the highest of each. `pkg-repo.py` now lists the newest version of
each package. Older packages stay on the server, unlisted, so a pkg that read the list
before can still fetch what it named. pkg 0.6 and older read such a list as they read
any. `pkg-publish.py` refuses a package older than the one listed.

`pkg-publish.py` still downloads every package the list names and checks it (2026-11-06,
"The server's list is fetched, not kept"), now one for each package. The 286's tools
stopped downloading them, when adding four packages took minutes; that's not needed here
yet.

### Config files

A package's files are replaced by its next version, which is wrong for a file its user
is meant to edit: an upgrade would undo their settings, silently. So `+PKG` can say
`config /usr/local/etc/NAME.conf`, as dpkg's conffiles and FreeBSD's `@config` do, and for
that file pkg compares three things: the file on the disk, the one the version before
installed (its record has the checksum), and the new package's.

- On the disk as the version before installed it: replaced, as any file is.
- Changed on the disk, and the package's hasn't changed: left, with nothing said.
- Changed on the disk, and the package's has changed too: left, and the package's goes
  beside it as `FILE.pkgnew`, with a line saying so. pkg doesn't merge them.
- `pkg remove` leaves one that was changed, and says so. `pkg verify` only checks it's
  there.

A config file found on the disk that no package owns is kept the same way, not refused
as a file in the way: otherwise a package removed with its settings left behind couldn't
be installed again. Nothing is overwritten, so the rule the refusal is for still holds
(2026-10-29, "Packages never overwrite files they don't own"). Another package's file is
still in the way.

The record keeps the package's file, not the one on the disk, so the next upgrade can
tell whether the package's has changed. `FILE.pkgnew` isn't in the record: pkg removes
it once `FILE` is the package's again, and with the package.

### Format 4

As with formats 2 and 3, pkg 0.6 would install a package with a `config` line and ignore
the line, replacing the file. So such packages are format 4, which needs pkg 0.7; pkg
0.6 refuses them ("upgrade pkg"), and `pkg upgrade` upgrades pkg first. Others stay
formats 1 to 3.

### pkg asks first

`install`, `upgrade` and `remove` show what they're about to do and ask, `Go ahead?
[y/N]`. What matters most is that pkg does exactly what was meant or nothing
(2026-10-30, "The command line"), and `pkg upgrade` names nothing: the first anyone saw
of what it meant was its having been done.

- Only `y` is yes. No answer at all, as when a script runs pkg, is a no, and pkg says
  that `-y` goes ahead. Considered: going ahead unasked when nobody is at a terminal,
  so that scripts written for pkg 0.6 carry on. But a question nobody saw hasn't been
  agreed to, and a script that means it can say `-y`.
- `-y` goes ahead without showing or asking: what pkg prints is then what 0.6 printed.
- `-n` only shows. It changes nothing, so it takes no lock, and exits 0.
- Nothing to do, nothing to ask: `pkg upgrade` with everything up to date just says so.
- Not being told to go ahead exits 1: pkg didn't do what it was asked.

When pkg upgrades itself and has the new pkg do the rest (2026-10-31), it runs `pkg
upgrade -y` with the packages still to upgrade: those are what was agreed to. A pkg 0.6
or older runs the new one as plain `pkg upgrade`, so the upgrade to 0.7 asks about the
rest, once. From a script it gets no answer and leaves the rest for the next `pkg
upgrade -y`.
