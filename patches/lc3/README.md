# LC III

This patch gets A/UX 3.1 running on the LC III and LC III+, and on the Performa versions of
them: the Performa 450, 460, 466 and 467. All of these Macs are built on Apple's Sonora chip
with the Egret system controller.

A/UX already supports similar hardware in the Mac IIvx, including the 68030 processor,
Egret, the 5380 SCSI chip and built-in video with its own memory. It just doesn't recognize
these models, so it stops with "unsupported motherboard type".

We've tested the patch on an LC III with 36 MB of memory, running at 33 MHz. (At that speed,
it identifies itself as an LC III+.) A 25 MHz LC III and the Performas have only run it in
the MAME emulator. If you try it on one of those, please open an issue and say how far it
got.

## What you need

- A floating-point unit (FPU), which A/UX requires. These Macs have a socket for a 68882,
  and it's often empty.
- System Enabler 003, version 1.1. The file is usually called
  `System_Enabler_003_1.1.sea.bin` and is widely archived online. Version 1.0 doesn't
  support the LC III+. Leave the file as you downloaded it, because `make-disk.sh` unpacks
  it for you.
- hfsutils and unar (`brew install hfsutils unar` on macOS).

## Making the disk

Pass the enabler to `make-disk.sh`, which uses it to choose this patch:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda \
        --enabler System_Enabler_003_1.1.sea.bin

The [main README](../../README.md#starting-aux) explains how to start A/UX from the new
disk. The patch's old option, `--sonora`, still works too.

Only use the disk in the Macs listed on this page. To make room for its own code, the patch
replaces kernel code that Quadras with the Orwell and djMEMC memory controllers need. A disk
also can't have both this patch and the Quadra 605 patch.

The patch adds the System Enabler to the disk's copy of System 7.1 and makes System 7.1
accept these Macs. It also makes the A/UX kernel treat them like a IIvx, work out how much
memory they have, and set up their sound hardware.

## Compatibility

| | Tested | Not tested yet | Won't work |
|---|---|---|---|
| **Mac** | LC III at 33 MHz (identifies itself as an LC III+); LC III and LC III+ in MAME | Performa 450, 460, 466, 467 | LC 520, LC 550 and Color Classic II, which have [their own patch](../lc520/README.md); Macintosh TV |
| **Processor** | 68030 with a 68882 | | No FPU |
| **Clock speed** | 33 MHz; 25 MHz in MAME | | |
| **Memory** | 36 MB; 32 MB in MAME, with 32-bit addressing off or on | Other amounts | |
| **Video memory** | 512 KB (up to 256 colors), 768 KB (thousands) | | |
| **A/UX disk** | `AUX_3_1_1GB_Use_In_Shoebill.zip` | Other A/UX 3.1 disks | |
| **With** | `--date`, `--daynaport` | | The Quadra 605 patch (System Enabler 065) |

On the LC III we tested, A/UX starts up to its desktop and finds all the memory. Video works
at 640×480 in 256 colors with 512 KB of video memory, or thousands of colors with 768 KB.
Every alert sound plays, A/UX's volume control works, and so do DaynaPORT networking,
shutting down and restarting. The kernel finds the floppy drive, serial ports and sound
input, but nobody has tried using them.

## Troubleshooting

**A/UX Startup says "No FPU".** Fit a 68882 in the FPU socket.

**You see "Command is respawning too rapidly" for `catsearchd`.** `catsearchd` is A/UX's
Find File service. It needs at least 16 MB of memory, and A/UX found less than that. If your
Mac has more, your disk may have the first version of this patch, which didn't find all the
memory when 32-bit addressing was off in Mac OS. Making a new disk fixes that.

**The screen goes dark after "Launching…" and stays dark.** You can find out where A/UX
stopped by making a checkpoint disk, which restarts the Mac at a point you choose. You'll
need the m68k-elf cross compiler, which [development.md](../../docs/development.md) covers.

1. Make a copy of an A/UX disk, and run `CKPT=1 patches/lc3/apply.sh DISK ENABLER` on the
   copy.
2. Start the Mac from it, and hold down one of the keys below from "Launching…" until the
   screen goes dark.
3. If the Mac restarts, with its startup chime, A/UX got at least as far as that key's
   step, so try again with a later key. If it doesn't restart, try an earlier one.

| Key | Restarts once the kernel has | Key | Restarts once the kernel has |
|---|---|---|---|
| 1 | started | 6 | set up the Egret (clock, PRAM) |
| 2 | identified the Mac | 7 | set up the video |
| 3 | sized the memory | 8 | set up the keyboard and mouse |
| 4 | turned on the memory management unit | 9 | started its drivers (SCSI) |
| 5 | set up the VIAs | 0 | mounted the A/UX disk |

A/UX stopped somewhere after the last key that still restarts the Mac. If you use key 0,
A/UX checks the disk the next time it starts ("Checking…"), which is normal.

## For developers

| File | What it is |
|---|---|
| `apply.sh DISK ENABLER` | Applies the patch to a copy of a disk image |
| `build.sh KERNEL OUTDIR` | Builds `bin/` from `src/` and the modules (needs the m68k-elf cross compiler) |
| `kernel-patch.py` | Writes the kernel patch, with the Sonora module's patch sites |
| `src/lc3.S` | The kernel hooks: which Macs these are (`IFOURMAC`), then the modules below |
| `src/kernel.ld` | Links them into the space of `orwellsize` and `memcdjsize` |
| `src/toolbox.txt` | Byte patch to the Toolbox (`Patch.067C`): the LC III's and LC III+'s BoxFlags |
| `bin/kernel.txt` | The kernel patch, for `/unix` and `/etc/config.d/newunix` |
| `../../modules/sonora/sonora.S` | The Sonora board module: `boardinit`'s switch, RAM sizing, interrupt vectors, `_EgretDispatch`'s result, the sound chip type and the DFAC (sound output); `ourmac`, the test for these Macs |
| `../../modules/sonora/sites.py` | The places in an A/UX kernel the module's hooks go |
| `../../modules/sonora/toolbox.txt` | Byte patch to the Toolbox for all Sonora Macs: BoxFlag 0x0C, Simple Beep |
| `../../modules/sonora/snd.txt` | Byte patch to the sound driver (`/unix` and `/etc/boot.d/snd`): samples to both sound FIFOs |
| `../../modules/common/hooks.S` | Hooks the board modules share, and the checkpoint code |

Notes: [docs/findings.md](../../docs/findings.md).
