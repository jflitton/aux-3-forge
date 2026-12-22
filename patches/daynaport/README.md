# DaynaPORT

This patch gives A/UX a driver for the DaynaPORT SCSI network adapter. BlueSCSI and ZuluSCSI
devices with Wi-Fi can act as a DaynaPORT, so with one of those you can use TCP/IP programs
such as `ping`, `telnet` and `ftp` over Wi-Fi, at about 120 KB/s. If the Mac doesn't have an
adapter, the driver does nothing.

## Making the disk

Add `--daynaport` when you run `make-disk.sh`, along with any other patches you want:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda --daynaport

Your router gives the Mac an address by DHCP, as it does for other computers. If you'd
rather set the address yourself, use these options:

| Option | If you leave it out |
|---|---|
| `--ip ADDRESS` | The Mac uses DHCP |
| `--netmask MASK` | `255.255.255.0` |
| `--gateway ADDRESS` | The IP address with `.1` at the end |
| `--dns ADDRESS` | The same as the gateway |

## Setting up Wi-Fi

Turn on Wi-Fi and DaynaPORT emulation on your device by following its guide:

- [BlueSCSI](https://bluescsi.com/docs/WiFi-DaynaPORT)
- [ZuluSCSI](https://github.com/ZuluSCSI/ZuluSCSI-firmware/wiki/WiFi-DaynaPORT-Ethernet-emulation-for-Classic-Mac-OS)

Skip the parts about installing Mac OS software (MacTCP or Open Transport). This patch does
that job in A/UX.

## Changing the network settings in A/UX

The patch also installs netsetup, which you can use to check or change the network settings.
A/UX calls the adapter `dp0`. Open CommandShell as root and run:

    netsetup                      show the settings and dp0's current address
    netsetup dp0 dhcp             get dp0's address by DHCP
    netsetup dp0 192.168.1.50 gateway 192.168.1.1 dns 192.168.1.1
                                  set dp0's address by hand
    /usr/etc/ping 192.168.1.1 64 3
                                  check that the connection works

If you'd rather use a dialog, type `netsetup` and press Command-K.

Changes take effect right away and stay in place when you restart. Make them at the Mac
itself and not over telnet, because changing the address drops the connection.

There's no root password on a new disk, so set one with `passwd` before you join a network
you share with other people.

If you have pkg on the disk (`--pkg`), `pkg upgrade` keeps netsetup up to date.

## Compatibility

| | Tested | Not tested yet |
|---|---|---|
| **Mac** | Quadra 605, LC III (each with `--enabler`) | Other Macs that A/UX supports |
| **Adapter** | BlueSCSI or ZuluSCSI with Wi-Fi | Other DaynaPORT emulators, a real DaynaPORT |
| **A/UX disk** | `AUX_3_1_1GB_Use_In_Shoebill.zip` | Other A/UX 3.1 disks |

The driver has worked with both of A/UX's SCSI drivers. One is for the 53C96 chip in the
605 and other Quadras and Centrises, and the other is for the 5380 chip in the LC III, the
SE/30 and the Mac II family. AppleTalk doesn't work over Wi-Fi.

## Troubleshooting

If the network isn't working, type `/etc/ifconfig dp0` in CommandShell.

**It says there's no such interface.** A/UX didn't find the adapter. Check its setup against
your device's guide, linked above.

**There's no address, or names don't resolve.** Run `netsetup` to see what's wrong. If you're
using DHCP, look in `/usr/adm/dhcpc.log` as well, and make sure that something on your
network answers DHCP requests. Home routers do.

**`make-disk.sh` says the disk "already has the DaynaPORT network driver".** You gave it a
disk that's already been patched. Start from the original disk image.

## For developers

| File | What it is |
|---|---|
| `apply.sh DISK [IP [NETMASK [GATEWAY [DNS]]]]` | Applies the patch to a copy of a disk image |
| `build.sh KERNEL OUTDIR` | Builds `bin/` from `src/` (needs the m68k-elf cross compiler) |
| `src/dayna.c` | The driver, `dp0`, an A/UX `boot.d` module |
| `src/daynaport.h` | The DaynaPORT protocol, from the Linux driver, unchanged |
| `src/aux.h` | The A/UX kernel interfaces the driver uses |
| `src/module.ld` | Linker script for the module |
| `src/master` | Its `/etc/master.d` entry |
| `src/startup` | `/etc/startup.d/dayna`: brings `dp0` up from `/etc/NETADDRS` at every start |
| `bin/dayna` | The driver module |
| `bin/netsetup-*.pkg` | The netsetup package, from `ports/netsetup` |
| `update-netsetup.sh` | Builds that package in `ports/` and copies it here |
| `NOTES.md` | How the driver works and is linked into `/unix`; speed trials |

Based on Jeff Flitton's
[DaynaPORT driver for Linux](https://github.com/jflitton/daynaport-scsilink-linux-driver)
(GPL version 2), relicensed here under the MIT License by its author.
