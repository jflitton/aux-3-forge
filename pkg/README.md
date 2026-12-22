# pkg for A/UX 3

The missing package manager for A/UX 3.1, Apple's Unix for 68k Macs. It can install
software from package files or over HTTP. A/UX can't use HTTPS, so pkg checks every
download against a signed package list instead. Installed packages can be upgraded, checked
and removed cleanly.

pkg is still at an early stage. The default server has nine packages besides pkg itself,
all from [the ports](../ports/README.md): gzip, mksh, less, vim, patch, diffutils, gcc,
gmake and netsetup. pkg also works in A/UX 3.0.1, but nobody has tried it in 3.0.

## Getting pkg

The easiest way to get pkg is to use the `--pkg` option when you make a disk with
`make-disk.sh`. The [main README](../README.md) explains how.

If you already have A/UX running, you can install pkg there yourself:

1. Download `pkg` from the
   [latest release](https://github.com/jflitton/aux-3-forge/releases/latest).
2. Copy it to `/tmp/pkg` in A/UX. If you use `ftp`, use binary mode.
3. Open CommandShell as root and run these commands, which make pkg install itself from the
   server as a package:

       chmod 755 /tmp/pkg
       /tmp/pkg update
       /tmp/pkg install pkg
       rm /tmp/pkg

If A/UX isn't on a network, download `pkg-VERSION.pkg` from the release as well and copy it
to `/tmp`. Then run `/tmp/pkg install /tmp/pkg-VERSION.pkg` in place of the `update` and
`install` commands.

Don't just copy `pkg` into `/usr/local/bin`. It has to be installed as a package for
`pkg upgrade` to keep it up to date.

A/UX doesn't include `/usr/local/bin` in root's PATH. You can add it in `/.profile` (or
`/.login` if root uses csh), or type `/usr/local/bin/pkg` each time. Disks made with
`--pkg` already have it.

If you'd rather build pkg from source, see [docs/development.md](docs/development.md). The
file you want at the end is `build/aux/pkg`.

## Using pkg

Open CommandShell as root. These are the commands you'll use most:

    pkg update                    get the latest package lists from the servers
    pkg list -a                   see which packages are available
    pkg install mksh              install a package from a server
    pkg install hello-1.0.pkg     install a package from a file
    pkg upgrade                   upgrade everything you have installed
    pkg remove mksh               remove a package

And these tell you about packages:

    pkg list                      see what's installed
    pkg search WORD               search package names and summaries
    pkg info mksh                 show the details of a package
    pkg files mksh                list the files a package installed
    pkg verify                    check whether installed files have changed
    pkg owner /PATH               find out which package installed a file

`pkg help` lists every command and option. Options can go before or after the command.

### Confirming changes

`install`, `upgrade` and `remove` show you what they're going to do and ask before they
change anything:

    # pkg upgrade
    upgrade   mksh R59c-2 to R59c-3
    upgrade   pkg 0.6 to 0.7
    Go ahead? [y/N]

Type `y` to continue. Any other answer cancels. In a script, use `-y` to skip the question,
because pkg treats no answer as a no. If you only want to see what would happen, use `-n`.
Versions of pkg before 0.7 don't ask, and don't have `-y`.

### Upgrades

`pkg upgrade` upgrades pkg first and then uses the new version for everything else, because
a new package may need a newer pkg. If your pkg is older than 0.4, run `pkg upgrade pkg`
yourself before you upgrade anything else.

If you've changed a package's settings file, an upgrade leaves your copy alone. When the new
version of the package has changed the same file, pkg saves the new copy next to yours as
`FILE.pkgnew` and tells you, so you can compare the two. `pkg remove` leaves settings files
you've changed in place as well. This only works for files that the package lists as
settings, which is covered in [Making packages](#making-packages).

### Package names and files

pkg can tell whether you mean a package or a file from the way you type it. Anything that
ends in `.pkg` is a file, and so is a path such as `/tmp/hello` or `./hello`. Anything else
is the name of a package.

### Exit status

| Status | Meaning |
|---|---|
| 0 | pkg did what you asked. |
| 1 | pkg couldn't do it. It also means that `search`, `info` or `owner` found nothing, or that `verify` found changed files. |
| 2 | There was a mistake in the command line, and pkg didn't do anything. |

## Using other servers

pkg's own server is called `main`. You can add others by giving each one a name in
`/etc/pkg.conf`, along with the public key that its package lists are signed with. Whoever
runs the server can give you the key.

    repo jeff http://example.com/aux/ PUBLIC-KEY

After that, `pkg update` gets the lists from every server, and `pkg list -a` shows that
server's packages as `jeff/NAME`.

When you install a package by name, pkg looks on main first and then on the other servers,
in the order they're listed in `/etc/pkg.conf`. It uses the first one it finds, even if
another server has a newer version. To choose the server yourself, include its name, as in
`pkg install jeff/hello`. Every command accepts names in this form.

pkg only upgrades a package from the server it came from. To move a package to a different
server, install it again from that server. `pkg list` shows which server each package came
from.

You can also replace main with another server, such as a mirror. Add these lines to
`/etc/pkg.conf`, leaving out the `key` line if the server is a mirror of main:

    server http://example.com/aux/
    key PUBLIC-KEY

To use another server in place of main just until the next update, run
`pkg update -s http://example.com/aux/`.

pkg only trusts a key for the server you listed it with. If a server doesn't sign its lists,
or signs them with a key you don't have, you can put `unsigned` on its `repo` line to accept
them anyway. For main, use a line that just says `unsigned`, or run
`pkg update --unsigned`. If you do this, pkg can't tell whether a download was changed on
its way to you.

## What pkg won't do

- It won't overwrite a file that it didn't install, or one that belongs to another package.
  If a file is in the way, pkg tells you which one and doesn't install any of the package.
- It won't run scripts from packages. A package is only files, although it can ask pkg to
  add a shell to `/etc/shells` or a boot command to `/etc/inittab`. pkg undoes both when you
  remove the package.
- It won't install, upgrade or remove anything without asking, unless you use `-y`.
- It doesn't handle dependencies, so each package has to include everything it needs.

## Making packages

Put the files in a directory, laid out the way they'll be installed. Then add a file called
`+PKG` at the top of that directory:

    format 1
    name hello
    version 1.0
    summary Prints a greeting

Run [`tools/pkg-build.py`](../tools/pkg-build.py) `DIR` to build the package. This example
makes `hello-1.0.pkg`, which you can copy to A/UX and install with
`pkg install hello-1.0.pkg`.

A few extra features need another line in `+PKG` and a higher `format` number:

| Feature | Line to add | Format |
|---|---|---|
| Add a login shell to `/etc/shells` | `shell /usr/local/bin/NAME` | `format 2` |
| Run a command at every boot, from `/etc/inittab` | `boot /usr/local/bin/NAME ARGS` | `format 3` |
| Keep a user's changes to a settings file | `config /usr/local/etc/NAME.conf` | `format 4`, which needs pkg 0.7 or later |

[docs/formats.md](docs/formats.md) describes the formats in full, and
[docs/publishing.md](docs/publishing.md) explains how to run your own server.

## Limitations

- You have to trust the packages you install. A package can put files anywhere except pkg's
  own directory, including through a symbolic link that it installed. The signature tells
  you who made the package list, but pkg doesn't judge what's in the packages.
- An attacker on the network can hide new versions from you. They can't send you an older
  signed list than the one you have, because pkg 0.7 and later refuse it, but lists don't
  expire, so they can keep sending you the same one. If a server really has gone back to an
  older list, use `pkg update --older` to accept it.
- pkg only supports HTTP.

## License

MIT; see [LICENSE](../LICENSE). pkg's Ed25519 follows TweetNaCl (public domain) and its
inflate Mark Adler's puff.c (zlib license).

## Disclaimer

This project is provided "as is", without warranty of any kind, express or implied,
including the warranties of merchantability and fitness for a particular purpose. pkg runs
as root and installs software from wherever you point it; software can lose data or leave
a Mac unable to start, so you use it at your own risk, and keep backups. Packages are the
work of their own authors, who answer for them. The authors of pkg are not liable for any
damage or loss arising from its use, or from the use of anything it installs.

This project isn't affiliated with or endorsed by Apple. A/UX, Macintosh and Quadra are
trademarks of Apple Inc.; other names are trademarks of their owners.
