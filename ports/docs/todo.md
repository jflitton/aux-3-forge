# To do

What isn't known or done yet. When an item is settled, take it out, and put what was
learned in [development.md](development.md).

## Testing

- **A/UX 3.0.** QEMU's Quadra 800 stops at the blinking-disk icon with
  `AUX_3_Use_in_Shoebill.zip` (3.0, `/etc/RELEASE_ID` March 9, 1992): 3.0 and its Mac OS
  predate the Quadra 800. Shoebill, which emulates a Mac II, runs it, but has no harness
  like `tools/aux-run.py`. (3.0.1 is tested: [development.md](development.md).)
- **gnulib's remaining guesses** (`configure.out`, "guessing"): ungetc on arbitrary bytes,
  lstat/stat/unlink/utime with trailing slashes, rmdir, memchr, utimes. Each costs a
  replacement wrapper, not a wrong answer. Running gnulib's test programs in A/UX and
  adding the answers to `sdk/config.site` would settle them.
- **Checking our COFF with binutils.** binutils 2.30 built with `m68k_coff_aux_vec`, just
  for its `objdump` ([prior-art.md](prior-art.md)).

## libaux

Still missing: strtod, setvbuf, tmpfile/tmpnam, scanf and fscanf (it has sscanf), rand and
srand, `grp.h`, getc/putc as macros (they're functions now), termios (tcgetattr... on A/UX's
termio ioctls), most of `math.h`, wide characters beyond the C locale.

`malloc` keeps its free blocks in one list and walks it from the start. A program that frees
and allocates thousands of small blocks can spend most of its time there. vim 6.4 doesn't,
but newer releases of vim would. Lists by size would fix it.

## A/UX

- **How A/UX returns a structure**: a1 and a static buffer, by GCC 3.2.3's defaults, where
  GCC 16's m68k-elf uses a0 and registers. libc has no `div` or `ldiv`; check what else
  returns one (`inet_makeaddr`?) before declaring it.
- **What `_ac_s` and `_ac_r` are** (data.o sets `_ac_r = &_ac_s`, shared data at
  0x47fc205c). Nothing seems to need them yet.

## Ports

- **vim in CommandShell**, and on a real Mac. Tested on a pseudo-terminal as `mac2cs`, not
  yet in a CommandShell window: whether its arrow, Home, End, Delete and function keys work
  there, how fast it draws, and whether it notices when the window changes size.
- **Digits on the numeric keypad in vim**, in CommandShell. vim asks the terminal for the
  keypad's own codes, and doesn't know the ones for digits: when they're sent to vim, each
  digit opens a new line. Leaving `\E=` out of `t_ks` should have the keypad send plain digits.
- **Home, End and the function keys in less and mksh.** Neither knows what CommandShell sends
  for them (`development.md`, "CommandShell's keys"), and what they do with it is untried.
- **Mac characters in vim**, such as accented letters in a Mac text file: how it shows them in
  a CommandShell window is untried.
- **less in CommandShell**, and on a real Mac. Tested on a pseudo-terminal as `mac2cs`, not
  yet in a CommandShell window: whether its arrow keys reach less, and how fast it scrolls
  back.
- **Mac characters in less.** It shows bytes over 127 as codes (`<8E>`).
  `LESSCHARDEF=8bcccbcc18b95.b.` has it send them as they are: whether a CommandShell
  window then shows Mac characters is untried.
- **gdiff on a Mac with 8 MB of memory.** It holds both files in memory, so comparing large
  files will use virtual memory. How slow that is hasn't been tried.
- **mksh in CommandShell.** Tested on a pseudo-terminal in QEMU, not yet in a
  CommandShell window: whether its VT102 emulation draws mksh's line editing right, and
  whether its windows have a suspend key (`stty -a`), which pseudo-terminals don't.
- **gzip's scripts** (zgrep, zdiff, zmore, znew, gzexe...) under A/UX's `/bin/ksh` (ksh88,
  which has `$(...)`): rewrite their `#!` and test them, then add them to the package.
  They also use `printf`, which A/UX lacks as a command.

## netsetup

- **Apple's Ethernet cards and built-in Ethernet** (`ae`, `as`, `ac`, `ao`): untried.
  netsetup uses only A/UX's own ioctls, so they should work as `dp0` does.
- **Two interfaces by DHCP at once.** Each `dhcpc` takes out every default route while it
  asks, and they share port 68, so a reply can reach the wrong one (it ignores it, as
  the transaction ID differs, and asks again).
- **Rebinding**, after the server that gave the lease stops answering: a broadcast from a
  configured address, which goes through the default route. Untried.
- **The Commando dialog** hasn't been opened in CommandShell yet.
- **Manual pages** for netsetup and dhcpc.
- **Network headers in the SDK** (`sys/socket.h`, `netinet/in.h`, `net/if.h`,
  `net/route.h`): netsetup has its own, in `src/net.h`, from A/UX's.

## Packages

- **A `source` line in `+PKG`**, pointing at the package's `source/NAME-VERSION/` on the
  server, so `pkg info` says where its source is. gzip's would need a 1.14-2 to get one.
- **Reproducible packages.** A package's files keep the times they were built at, so
  building a port twice gives the same files in packages with different SHA-256s. Setting
  the staged files' times (to the source tarball's, say) before `pkg-build.py` would fix
  it.
- **Build paths in programs.** gzip's `assert`s (gnulib's `lib/fchdir.c` and
  `lib/chdir-long.c`) hold `__FILE__`, the whole path of the folder it was built in, so
  the published gzip 1.14-1 names a folder on the machine that built it, and gzip's bytes
  change with where it's built (mksh's and netsetup's don't). `-ffile-prefix-map`, from
  `aux-cc` for every port, would fix it (patch's and diffutils' `build.sh` give it
  themselves); gzip would need a 1.14-2.
