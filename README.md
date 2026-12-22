# aux-3-forge

A/UX was Apple's Unix for 68k Macs, but it only supported a few models. This project gets
A/UX 3.1 running on more Macs, and makes it easier to get online and install software.

There are three parts:

- `make-disk.sh` patches an A/UX 3.1 disk image to add support for more Macs, Wi-Fi
  networking through a BlueSCSI or ZuluSCSI, and a few other things.
- [pkg](pkg/README.md) is a package manager that runs in A/UX.
- [ports](ports/README.md) has the software you can install with pkg. So far that's gzip,
  less, mksh, GCC (C only), GNU make and a network setup tool.

You'll need your own copy of A/UX. There's no Apple software in this repo.

## Making a disk

`make-disk.sh` copies your disk image and patches the copy, so your original isn't
modified. You'll need:

- macOS or Linux, with Python 3.9 or later.
- An A/UX 3.1 disk image. Start with `AUX_3_1_1GB_Use_In_Shoebill.zip`, which is the one
  used for testing and is easy to find online. You don't have to unzip it. Don't use
  `AUX_3_Use_in_Shoebill.zip`, which is A/UX 3.0 and won't work.
- If you're using `--enabler`, hfsutils and unar (`brew install hfsutils unar` on macOS).

To make a disk for a Quadra 605 with all the patches:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda \
        --enabler System_Enabler_065_12-sea.bin --daynaport --date --pkg

Networking uses DHCP unless you set an address with `--ip`. Run `./make-disk.sh --help` to
see all the options. If something goes wrong, the script deletes the unfinished image and
saves a log next to it, in this case `HD0_AUX.hda.log`.

### Adding support for your Mac

If A/UX doesn't support your Mac, download the System Enabler that Mac needs for System 7.1
and pass it to `--enabler`. The script uses it to choose the right patch.

| Mac | Enabler | Status |
|---|---|---|
| [Quadra 605, LC 475, Performa 475/476](patches/q605/README.md) | 065 | Works on the Quadra 605 and should work on the others. You'll need to replace the stock 68LC040 with a full 68040, because A/UX requires an FPU. |
| [LC III, LC III+, Performa 450/460/466/467](patches/lc3/README.md) | 003 (version 1.1) | Works on an LC III at 33 MHz. Requires an FPU. |
| [LC 520, LC 550, Color Classic II, Performa 275/520/550/560](patches/lc520/README.md) | 403 | Nobody has tried this yet. If you do, please open an issue and say how it went. Requires an FPU. |

A disk can only have one of these patches, so make a separate disk for each row you need.

### Other patches

| Option | What it does |
|---|---|
| [`--daynaport`](patches/daynaport/README.md) | Adds networking over Wi-Fi with a BlueSCSI or ZuluSCSI. Tested on the Quadra 605 and LC III. |
| [`--date`](patches/date/README.md) | Fixes the `date` command for years after 1999. |
| [`--pkg`](patches/pkg/README.md) | Installs pkg. |

### Starting A/UX

Copy the new image to the SD card in your BlueSCSI or ZuluSCSI and start the Mac from it.
It boots into System 7.1 first, then launches A/UX and logs you in as `root`. There's no
root password, so set one with `passwd` before you put the Mac on a shared network.

To get a shell, choose CommandShell from the Apple menu. When you're finished, use
**Special → Shut Down**. Cutting the power can damage the A/UX file system.

## Installing software

If you made your disk with `--pkg`, you can install software over the network. You'll need
either `--daynaport` or a network card that A/UX supports. Open CommandShell as root and
run:

    pkg update            # get the latest package list
    pkg list -a           # see what's available
    pkg install mksh      # install something
    pkg upgrade           # upgrade everything, including pkg

The [pkg README](pkg/README.md) explains how to add pkg to an existing A/UX system, install
packages without a network, and make your own packages.

## Development

See [docs/development.md](docs/development.md) for how the repo is organized and how to
build and test it.

## License

MIT; see [LICENSE](LICENSE).

## Disclaimer

This project is provided "as is", without warranty of any kind, express or implied,
including the warranties of merchantability and fitness for a particular purpose. A patched
operating system can lose data or leave a Mac unable to start; you use it at your own risk,
so keep backups. The authors are not liable for any damage or
loss arising from its use.

This project isn't affiliated with or endorsed by Apple. A/UX, Macintosh, Performa and
Quadra are trademarks of Apple Inc.; other names are trademarks of their owners.
