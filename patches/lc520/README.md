# LC 520, LC 550 and Color Classic II

This patch should get A/UX 3.1 running on the LC 520, LC 550 and Color Classic II, and on the
Performa versions of them: the Performa 275, 520, 550 and 560. **Nobody has tried it yet**,
either on a real Mac or in an emulator. If you do, please open an issue and say how far it
got.

These Macs are built on Apple's Sonora chip with the Cuda system controller. A/UX already
supports similar hardware in the Mac IIvx, including the 68030 processor, the 5380 SCSI chip
and built-in video with its own memory. It just doesn't recognize these models, so it stops
with "unsupported motherboard type".

The patch combines two parts that already work on other Macs. Its support for the Sonora
chip comes from the [LC III patch](../lc3/README.md), and its support for Cuda, which handles
the keyboard, mouse, clock and power, comes from the [Quadra 605 patch](../q605/README.md).

## What you need

- A floating-point unit (FPU), which A/UX requires. These Macs have a socket for a 68882,
  and it's often empty.
- At least 8 MB of memory, and preferably 16 MB or more, which A/UX's Find File service
  needs. These Macs have 4 MB on the logic board and one 72-pin SIMM slot, and can take up
  to 36 MB in all.
- System Enabler 403. We've only looked at version 1.0.2. The file is usually called
  `System_Enabler_403_1.0.2.sea.bin` and is widely archived online. Leave it as you
  downloaded it, because `make-disk.sh` unpacks it for you.
- hfsutils and unar (`brew install hfsutils unar` on macOS).

## Making the disk

Pass the enabler to `make-disk.sh`, which uses it to choose this patch:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda \
        --enabler System_Enabler_403_1.0.2.sea.bin

The [main README](../../README.md#starting-aux) explains how to start A/UX from the new
disk.

Only use the disk in the Macs listed on this page. To make room for its own code, the patch
replaces kernel code that other Macs need. Quadras with the Orwell and djMEMC memory
controllers need some of it, and the LC III and other Macs with an Egret need the rest.

The patch adds the System Enabler to the disk's copy of System 7.1 and makes System 7.1
accept these Macs. It also makes the A/UX kernel treat them like a IIvx, use their Cuda, work
out how much memory they have, and set up their sound hardware.

## Compatibility

| | Tested | Not tested yet | Won't work |
|---|---|---|---|
| **Mac** | | LC 520, LC 550, Color Classic II, Performa 275, 520, 550, 560 | Macintosh TV (it also has Sonora and Cuda, but a different ROM and enabler) |
| **Processor** | | 68030 with a 68882 | No FPU |
| **A/UX disk** | | `AUX_3_1_1GB_Use_In_Shoebill.zip` | |
| **With** | | `--date`, `--daynaport` | The Quadra 605 and LC III patches (System Enablers 065, 003) |

The Color Classic II's built-in screen is only 512×384. That's small for A/UX but should be
usable, since A/UX also runs on the SE/30's 512×342 screen.

## Troubleshooting

**A/UX Startup says "No FPU".** Fit a 68882 in the FPU socket.

**You see "Command is respawning too rapidly" for `catsearchd`.** `catsearchd` is A/UX's
Find File service. It needs at least 16 MB of memory, and A/UX found less than that.

**The screen goes dark after "Launching…" and stays dark.** You can find out where A/UX
stopped by making a checkpoint disk, which restarts the Mac at a point you choose. You'll
need the m68k-elf cross compiler, which [development.md](../../docs/development.md) covers.

1. Make a copy of an A/UX disk, and run `CKPT=1 patches/lc520/apply.sh DISK ENABLER` on the
   copy.
2. Start the Mac from it, and hold down one of the keys below from "Launching…" until the
   screen goes dark.
3. If the Mac restarts, with its startup chime, A/UX got at least as far as that key's
   step, so try again with a later key. If it doesn't restart, try an earlier one.

| Key | Restarts once the kernel has | Key | Restarts once the kernel has |
|---|---|---|---|
| 1 | started | 6 | set up the Cuda (clock, PRAM) |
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
| `kernel-patch.py` | Puts the Sonora module's and the Cuda transport's patch sites together; writes the kernel patch |
| `src/lc520.S` | The kernel hooks: which Macs these are (`IFOURMAC`), `SONORA_CUDA`, then the modules below |
| `src/kernel.ld` | Links the hooks over `orwellsize` and `memcdjsize`, and the Cuda transport into the space of A/UX's Egret code |
| `src/toolbox.txt` | Byte patch to the Toolbox (`Patch.067C`): these Macs' BoxFlags |
| `bin/kernel.txt` | The kernel patch, for `/unix` and `/etc/config.d/newunix` |
| `../../modules/sonora/` | The Sonora board module (`sonora.S`, its patch sites in `sites.py`), and the Toolbox and sound driver changes all Sonora Macs take (`toolbox.txt`, `snd.txt`) |
| `../../modules/cuda/` | The Cuda transport for A/UX's Egret driver (`cuda.c`, `sites.py`) |
| `../../modules/common/hooks.S` | Hooks the board modules share, and the checkpoint code |

Notes: [docs/findings.md](../../docs/findings.md).
