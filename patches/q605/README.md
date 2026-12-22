# Quadra 605

This patch gets A/UX 3.1 running on the Quadra 605. A/UX doesn't normally support this Mac,
because it doesn't have code for its memory and video controller (MEMCjr) or its system
controller (Cuda).

The patch should also work on the LC 475 and Performa 475/476, but nobody has tried it on a
real one yet. The Mac's ROM describes them exactly as it does the 605, apart from the model
and CPU ID numbers, so the patch treats them as a 605. It works in the MAME emulator on a
Quadra 605 that's set to report a 475's CPU ID. If you try it on a real 475 or 476, please
open an issue and say how far it got.

The LC 575 family also uses MEMCjr, but it isn't supported yet.

## What you need

- A full 68040 processor. The 605 and 475 came with a 68LC040 (marked *MC68LC040*), which
  doesn't have the floating-point unit that A/UX requires.
- System Enabler 065, version 1.2. The file is usually called
  `System_Enabler_065_12-sea.bin` and is widely archived online. Leave it as you downloaded
  it, because `make-disk.sh` unpacks it for you.
- hfsutils and unar (`brew install hfsutils unar` on macOS).

## Making the disk

Pass the enabler to `make-disk.sh`, which uses it to choose this patch:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda \
        --enabler System_Enabler_065_12-sea.bin

The [main README](../../README.md#starting-aux) explains how to start A/UX from the new
disk. The patch's old option, `--memcjr`, still works too.

The patch adds the System Enabler to the disk's copy of System 7.1 and makes System 7.1
accept the 605 and 475. It also adds support to the A/UX kernel for the 605's memory, video
and Cuda, which handles the keyboard, mouse, clock and power.

## Compatibility

| | Tested | Not tested yet | Won't work |
|---|---|---|---|
| **Mac** | Quadra 605 | LC 475, Performa 475 and 476 (work in MAME) | LC 575 family (not supported yet) |
| **Processor** | Full 68040 | | 68LC040 |
| **Clock speed** | 33 MHz | 25 MHz, the standard 605 (works in MAME) | |
| **Memory** | 132 MB | Other amounts; 32-bit addressing off | |
| **Video memory** | 1 MB | 512 KB, the 605's standard amount | |
| **A/UX disk** | `AUX_3_1_1GB_Use_In_Shoebill.zip` | Other A/UX 3.1 disks | |

On the Quadra 605 we tested, A/UX starts up to its desktop, and video works at every color
depth.

## Troubleshooting

**A/UX Startup won't launch A/UX.** Your Mac has a 68LC040, and A/UX needs a full 68040.

**You see "Command is respawning too rapidly" for `catsearchd`.** `catsearchd` is A/UX's
Find File service. It needs at least 16 MB of memory, and A/UX found less than that. If your
Mac has more, check when you made the disk. Disks made with this patch before November 2026
only found 8 MB when 32-bit addressing was off in the Memory control panel, and making a new
disk fixes that.

## For developers

| File | What it is |
|---|---|
| `apply.sh DISK ENABLER` | Applies the patch to a copy of a disk image |
| `build.sh KERNEL OUTDIR` | Builds `bin/` from `src/` and the modules (needs the m68k-elf cross compiler) |
| `kernel-patch.py` | Finds the places to change in an A/UX kernel; writes the kernel patch |
| `src/q605.S` | The kernel hooks: which Macs these are (`IFOURMAC`), then the modules below |
| `src/kernel.ld` | Links the hooks and the Cuda transport into the space of A/UX's Egret code |
| `src/toolbox.txt` | Byte patch to the Toolbox (`Patch.067C`): the 605's and 475's BoxFlags |
| `bin/kernel.txt` | The kernel patch, for `/unix` and `/etc/config.d/newunix` |
| `../../modules/memcjr/memcjr.S` | The MEMCjr board module: `boardinit`, `devices[]`, `cpuspeed`, ProductInfo, RAM sizing; `ourmac`, the test for these Macs |
| `../../modules/cuda/cuda.c`, `sites.py` | Cuda transport for A/UX's Egret driver, and the places in the kernel it goes |
| `../../modules/common/hooks.S` | Hooks the board modules share, and the checkpoint code |

`CKPT=1 apply.sh …` installs a checkpoint kernel for locating hangs (see
`modules/common/hooks.S` and `modules/memcjr/memcjr.S`).
Notes: [docs/findings.md](../../docs/findings.md).
