# A/UX on the Quadra 605 and LC III: findings

*Developer notes: what was found out about A/UX 3.1 and these Macs, and why each patch
changes what it does. To make a disk, see the [README](../README.md); for working on the
code, [development.md](development.md). The sections with a date in their heading were
written that day and say how things stood then.*

Ground truth is from disassembling the shipped kernels, plus MAME's and Linux's sources.
Addresses are for A/UX 3.1's `/unix` as on `AUX_3_1_1GB.dsk` unless a section says
otherwise. "In MAME" means seen only in the emulator; "a real 605" or "a real LC III"
means on hardware.

## How A/UX boots (relevant parts)
1. Mac OS runs **A/UX Startup** (SASH). It checks for FPU + PMMU via Gestalt; no machine
   allow-list found in its strings (still to confirm by disassembly).
2. SASH runs **`launch`**, which loads `/unix` (m68k COFF, magic 0x150) and passes a kernel
   info block; the kernel copies `machineID` from it in `scopy%` (pstart 0x54032).
3. `/unix` is **link-time configured**: `autoconfig` links `/etc/config.d/newunix` (fully
   linked core, has symbols, no relocs) with `/etc/boot.d/*` (ar archives of COFF objects).
   Apple's own AWS 95/3.1 upgrade ships as *cpio over / + `autoconfig -Iu -o /unix -S /etc/startup`*.

## The gate: `boardinit` (pstart 0x57ff2, 3.0.1 `/unix`)
`machineID` = **Gestalt − 2**. `boardinit` does `switch(machineID)` over 4..0x39 and
**panics "unsupported motherboard type"** otherwise. Quadra 605 = Gestalt 94 → **0x5C**;
LC 475 = 89 → 0x57; LC 575 = 92 → 0x5A. All out of range.

| A/UX id | Machine | boardinit case |
|---|---|---|
| 4–7 | II, IIx, IIcx, SE/30 | nothing special |
| 9, 16 | IIci, IIsi | RBV |
| 11 | IIfx | OSS/IOP |
| 18, 20, 24 | Q900, Q700, Q950 | 53C96 @0x50F0F000, DAFB monitor detect |
| 28, 33, 34, 50, 51, 57 | C650, Q800, Q650, C610, Q610, (Gestalt 59) | **djMEMC/IOSB** case at 0x5829e: 53C96 @0x50F10000, SWIM 0x5001E000, SCC 0x50F0C020, sound 0x50014000, `devices[5]=2` (→ `memcdjsize`), DAFB monitor detect |
| 42, 43, 46 | IIvi, IIvm, IIvx | present but never officially supported |

Other `machineID` consumers: `enable_caches`, `doboot`, `setup_rbv`, `setup_040` (no-op
list), `parityinit`, `orwellsize`, `restoreVideoInfoPtr`, `dopowerdown`, `egret_init`,
`egret_reset`. Device addresses mostly come from `boardinit`; `setupProductInfo` also copies
the ROM's ProductInfo (UnivInfoPtr @ $DD8) for ROM version ≥ $067C.

## 605 vs. its supported twin (Centris 650 / Quadra 800)
MAME: *"cost-reduced Wombat: djMEMC → MEMCjr, IOSB → PrimeTime (mostly compatible)"*.
Linux `config.c`: Q605 = Q800 on VIA, SCSI, SCC and floppy; differs in ADB, Ethernet, NuBus.

| Area | C650/Q800 (supported) | Q605 | What the patch does |
|---|---|---|---|
| Board ID | 0x1C / 0x21 | 0x5C | `boardinit`'s switch takes the C650's case |
| I/O ASIC | IOSB | PrimeTime (same map, real VIA core as VIA2) | nothing |
| SCSI | 53C96 + Turbo SCSI in IOSB | same | nothing (`cpuspeed`, for its timeouts) |
| Memory ctl | djMEMC (`memcdjsize`) | MEMCjr (different regs) | the generic probe, with a limit |
| Video | DAFB II in djMEMC, VRAM 0xF9000000, regs 0xF9800000 | DAFB II in MEMCjr, same addresses, **regs written 6 bits at a time via holding reg 0x5000E07C** | a ProductInfo copy, so slot 0 finds its display; A/UX's sense code as it is; mode and CLUT go through the ROM's driver |
| ADB | VIA-based "ADB modem" (`via_fdb_*`) | **Cuda** on VIA1 PB3 TREQ / PB4 BYTEACK / PB5 TIP + SR | a Cuda transport under A/UX's Egret driver |
| RTC / PRAM / power-off / reboot | VIA RTC chip, VIA2 power | Cuda | the same transport (the Egret path already sends 0x0A to power down) |
| Ethernet | onboard SONIC | none (PDS card) | nothing |
| Expansion | PDS + NuBus | PDS only | nothing |
| Sound | IOSB ASC-like | PrimeTime ASC-like + DFAC II (via Cuda I²C) | not looked at |
| ROM | $067C | $067C, a later release (MAME: `ff7439ee.bin`) | A/UX's `Patch.067C` Toolbox set applies (below) |


## Which Mac is which

A/UX's `machineID` is Gestalt − 2, and the Toolbox's BoxFlag (the ROM's ProductKind) is
Gestalt − 6. The 605's ROM picks its ProductInfo by the CPU ID register ($5FFFFFFC =
$A55Axxxx), and in the MEMCjr family the low bits of that ID give the clock, so a 605 at
33MHz is a different machine to A/UX from one at 25MHz. From the ROM's records (its
MEMCjr ProductInfo table is at ROM+$A8038, $48 a record):

| CPU ID | BoxFlag | Gestalt | machineID | Machine |
|---|---|---|---|---|
| $2221 | 0x53 | 89 | 0x57 | LC/Performa 475, 25MHz (MAME `maclc475`) |
| $2222 | 0x54 | 90 | 0x58 | LC/Performa 475, 33MHz |
| $222E | 0x56 | 92 | 0x5A | LC/Performa 575, 33MHz (MAME `maclc575`); not supported |
| $2225 | 0x58 | 94 | 0x5C | Quadra 605, 25MHz (MAME `macqd605`) |
| $2226 | 0x59 | 95 | 0x5D | Quadra 605, 33MHz (Linux `MAC_MODEL_Q605_ACC`) |

The Sonora Macs' ROM ($067C, `ecbbc41c`) also picks by the CPU ID (MAME: $A55A0001 and
$A55A0003). Gestalt 27 is the LC III and Performa 450 (machineID 0x19, BoxFlag 0x15);
Gestalt 62 the LC III+ and Performa 460, 466 and 467 (machineID 0x3C, BoxFlag 0x38; Linux
`MAC_MODEL_P460`). Sonora makes the CPU clock, and its CPU ID follows the clock setting as
MEMCjr's does: an LC III board run at 33MHz reports Gestalt 62, an LC III+.

Mac OS 7.1 needs System Enabler 065 on the MEMCjr Macs ("System 7.1 does not work on this
model" without it) and 003 on the Sonora ones; 003 1.0 lacks the LC III+'s ID, 1.1 has it.

## The q605 patch: what it changes, and why

For the Quadra 605 and, in theory, the LC and Performa 475 (below). The kernel code is
`modules/memcjr/memcjr.S` and `modules/cuda/cuda.c`; the Toolbox patch is
`patches/q605/src/toolbox.txt`. Every hook acts only on these Macs' machineIDs (`ourmac`).

### What stops an unpatched A/UX 3.1

In MAME's `macqd605`, with the enabler in Mac OS's System Folder, each fixed in memory to
find the next:

1. A/UX Startup launches the kernel: the booter has no gate. `boardinit` sees machineID
   0x5C and takes its panic path, calling `panic()` (in .text) from physical mode: a grey
   screen.
2. Taken as a Centris 650 (0x1C): `memcdjsize` reads MEMCjr register $50F0E02C as 0, so
   bank 0 has no size and the page-table setup overwrites pstart's data (`cputype` among
   it); the 030 MMU path then runs on an 040.
3. With the generic `banksize` probe (`devices[5]` = 0): RAM is sized and the 040 MMU
   comes on. Then the ROM's slot initialisation calls `_EgretDispatch`, which A/UX routes
   to its own Egret driver (`aEgretDispatch` → `cEgretDispatch` → `send_packet`). Bytes
   pass between it and Cuda, but the first unsolicited packet ends in panic "viaclrius
   called from non-interrupt".
4. With `aEgretDispatch` stubbed out: every driver attaches (SCC, SWIM, the 53C96 finds
   its disks) and init runs, but `open("/dev/syscon")` gives ENXIO: there is no display.
5. With Cuda and video fixed, the A/UX Toolbox starts and refuses the Mac: "This startup
   disk will not work on this Macintosh model".

### The kernel hooks, in boot order

**`boardinit`'s switch** (`b605_switch`, at `move.w machineID,d0; ext.l d0; bra switch`).
These Macs take the Centris 650's case, at the switch only: `machineID` keeps its value
for everything else. (`boardinit` reads it again at +0x1CA, +0x1D6, +0x1FA and +0x2AC, for
the Quadra 900's and 950's paths.)

**After `boardinit`** (`b605_board`, at `_start`'s `jsr boardinit`):

- `devices[1]` = 1, "has Egret". It turns on `egret_init`, ADB through Egret (`fdb_init`
  → `egret_fdb_start`), power-off and restart, the interrupt set-up and the DFAC. Its
  users: `onesec`, `dopowerdown`, `doreboot`, `egret_init`, `egret_shutdown`,
  `init_egret_onesec`, `setup_autovectors`, `via1init`, `fdb_init`, `setDFACByte`.
- `devices[5]` = 0: the generic RAM probe, not `memcdjsize`.
- `cpuspeed` = 25 or 33, from bit 1 of the CPU ID's low byte (ProductInfo+$45), as the
  ROM's video initialisation reads it. The Centris 650 case sets `cpuspeed` only for its
  own family, which leaves the default, 16. It only sizes the SCSI polling timeouts
  (`scsisched`, `scsitask`, `choosetask`: cpuspeed×50/16 and ×100/16).
- It builds the ProductInfo copy (below) from the ROM's own record. No ROM bytes are in
  the repository or the patch.

**RAM sizing** (`BANKSIZE` in `modules/common/hooks.S`, at `memsize`'s `jsr banksize`).
A/UX's `banksize` probes 4KB pages upward from the kernel's end (a 5AA5/A55A pattern, and
checks for an alias at $0 and at powers of two) with no upper limit, until a check fails.
During it the bus error vector points at `memerror%`, which abandons `memsize`, so a bus
error past the end of RAM would leave the bank unrecorded. MAME mirrors RAM, so the alias
check ends the probe there; what a real MEMCjr does past the last SIMM isn't known. The
hook is the same probe with a bus error catch around each access (as `pdsprobe` treats
absent cards) and an upper limit: the larger of Mac OS's BufPtr rounded up to 1MB and
PhysMemTop. `launch` leaves BufPtr at `kstart+$10C` and PhysMemTop at `kstart+$1EF8`; its
kernel-info block has no RAM size, and `kstart+$108` (MemTop) is the kernel's end there.
BufPtr alone isn't enough: with 32-bit addressing off, Mac OS uses 8MB and BufPtr is below
that, whatever is fitted. In MAME the hook gives `banksize`'s own banks at 32, 128 and
192MB, and a faked bus error at 24MB gives 24MB. A real 605 with 132MB (a 128MB SIMM,
beyond Apple's 36MB) sizes all of it.

**The Cuda transport** (`modules/cuda/cuda.c`). Linked at `cEgretDispatch`, over it and
the Egret driver's byte-level helpers (`send_packet` to `get_urgent_response`, all
internal), with `jmp` stubs at `shift_reg_intr`, `egret_reset` and
`abort_pending_transactions`. Nothing outside that range calls into it but through
`cEgretDispatch`. It reuses A/UX's `valid_packet`, byte-count tables, `resprec` and the
ADB and key completions, so the rest of the Egret driver (clock, PRAM, ADB, power) works
unchanged above it. Signalling follows Linux's `via-cuda.c`: TIP and TACK active low, TACK
toggling for each byte, an idle byte before each packet, and open-ended replies stopped by
the host when its buffer is full. Checked in MAME: the ROM's PRAM and 6805 reads, the
clock, setting the time.

**ProductInfo and built-in video** (`b605_lowmem`, at `vadrspace`'s `jsr
setup_lowmem_globals`, straight after `turnon_mmu`). init's console (`disp_open`, major
7) needs `video_count` ≥ 1, and `video_find` asks the Slot Manager for slot 0's display
sResource. The 605 ROM's ProductInfo ($408A82C0) points at a VideoInfo ($408A894E) whose
VRAMLogAddr32 is $51900000: under Mac OS the ROM's MMU tables map VRAM there (ScreenBase
is $51901000). A/UX's supervisor translation maps $40000000–$7FFFFFFF one to one, so
$519xxxxx isn't VRAM, and the ROM's slot 0 primary init leaves no display sResource
(`smNoMoresRsrcs`). The fix is a relocated copy of ProductInfo whose VideoInfo says
$F9000000, installed as `ProductInfoPtr`, which `setup_lowmem_globals` hands to the ROM as
`$DD8`. Then slot 0's `getDevBase` is $F9001000 and `video_count` is 1.

- The copy is 0x48 bytes. A/UX's own `setupProductInfo` copies 0x34 (fields up to +0x30),
  but the 605 ROM also uses +0x34 and +0x38 (`_WriteXPRam` → ProductInfo+0x34 → a routine
  table → `jsr`), and a 0x34-byte copy crashes with a garbage PC. The fields to relocate
  are +00, 04, 08, 0C, 28, 2C, 30, 34 and 38; 0 means absent and stays 0.
- At boot `*(kstart+$DD8)` is the ROM's own record, so `setupProductInfo` copies nothing
  and A/UX would use the ROM's in place.
- The copy is written with the MMU off, at its physical address, and read only once it
  is on. Readers in physical mode (`get_rbv_info`) see the ROM's record, so
  `rbv_base_addr` becomes $51900000; it's used only when `rbv_monitor` is set (IIci,
  IIsi).
- With the MMU off, .text is at `endpstart` rounded up to 4KB (0x5c000 in 3.1), not at
  `endpstart`.
- The primary init reads the CPU ID byte at ProductInfo+$45 to choose MEMCjr's pipeline
  settings (ROM+$F7052, $F7108); the copy has it.

**Interrupt levels 3, 5 and 6** (`NOINTR_VECTORS`, at `vadrspace`'s `jsr
setup_autovectors`): `autovec`+8, +16 and +20 become `nointr`, an `rte`. For machineIDs
above 0x10, the IIfx apart, `setup_autovectors` leaves levels 3 and 5 on `faulthdlr` and
level 6 on `powerintr` (SIGPWR to init); for the Quadra 700 and older it points all three
at `nointr`. A real 605 at 33MHz panicked once with `trap type 27` (the level 3
autovector) inside `c94_intr`, after root was mounted. The 605 interrupts at levels 1, 2
and 4 only. In its ROM, levels 5 and 6 go to a bare `rte` ($40809B00) and level 3 to the
slot interrupt queue for slot 9 (an expansion card's; with none queued the interrupt is
dropped). So `nointr` is what Mac OS does with no card fitted. The stray level 3 was most
likely the IPL lines reading 3 for a moment between levels 1 and 2; not confirmed, and
with `nointr` it wouldn't show again. A level 3 that stayed on is ruled out: with `nointr`
it would hang the Mac as soon as VIA1's and the SCSI interrupt overlapped.

**`_EgretDispatch`'s result** (`EGRET_RESULT`, at `aEgretDispatch+2`): the hook calls
`cEgretDispatch` and returns d0 = pbResult. A/UX's `aEgretDispatch` returns
`cEgretDispatch`'s C result, 1 for done, where Mac OS returns pbResult, 0 for no error.
The kernel's own callers of `ReadXPRam` and `WriteXPRam` ignore d0, but ROM code running
inside the kernel doesn't: the 605 ROM's XPRAM routine (ROM+$B37EC) passes the trap's d0
on, so every `_ReadXPRam` and `_WriteXPRam` the ROM made reported failure.

What that broke was the picture. On a real 605, A/UX's picture sat shifted left, with a
strip of the next row's bytes at the right edge, by more pixels at lower colour depths
(right in Mac OS, and at 640×480 and 800×600 alike). A/UX's kernel runs the ROM's slot
initialisation again (`video_init` → `initMacEnvironment`). The DAFB driver's Open
(`.Display_Video_Apple_DAFB`, ROM+$F9EE8) reads slot 0's PRAM record, and bit 1 of its
byte 6 decides whether each mode set runs the RAMDAC step and the MEMCjr pipeline
correction to HAL and HFP (`tst.b $22(a3)` at ROM+$FB53E). With the PRAM read reporting
failure, Open took its error exit and A/UX's mode sets left the raw table values (HAL $88,
HFP $308; Mac OS ends at $83, $303). DAFB's horizontal registers count in units of a clock
divided by the depth, so a constant error is more pixels at lower depths. The shift
didn't show in MAME, only the registers' values. With the hook, the picture is right at
every depth on a real 605, and A/UX comes up in the depth saved in PRAM.

**DAFB monitor sensing is A/UX's own**, as on a Centris 650. MEMCjr passes 12-bit
registers 6 bits at a time: a read leaves the upper six bits in a holding register
(MEMCjr+$7C, $50F0E07C) and the next write ORs them in. `DAFBReadSenseLines` pauses with
reads of DAFB $2C, which the ROMs never do (they pause with VIA reads), so `boardinit`
returns with $2C's upper bits in the holding register. That turned out harmless: the ROM's
mode code loads the register itself before each 12-bit write, and a real 605 goes through
this code. The only DAFB access in the kernel is this one, in `_DAFBMonitorDetect`.

### On other Macs

The Cuda transport replaces Egret code, so this kernel isn't for A/UX's Egret Macs:
`boardinit` sets `devices[1]` for the IIsi (0x10), Quadra 900 (0x12), Quadra 950 (0x18),
IIvi (0x2a), Performa 600 (0x2b) and IIvx (0x2e). There the transport only keeps out of
the way: reset returns at once, a request fails with pbResult −1 (the existing timeout
path), and the interrupt handler only reads the shift register. Such a Mac would run
without clock, PRAM or soft power, and the IIsi, IIvi and IIvx without ADB; not tried, and
they should use an unpatched disk. Every other Mac A/UX supports never reaches the
replaced code, which is why QEMU's Quadra 800 is the regression test: a patched disk still
boots there.

### Why a kernel patch, and not a module

Everything above runs before any `boot.d` module's init, and `newunix` is fully linked (no
relocations, no undefined symbols), so it can't call into a module whose address depends
on the configuration. So the same spec patches `/unix` and `/etc/config.d/newunix`.
`autoconfig` rewrites only configuration data: a forced relink in MAME gave a `/unix` with
the same pstart, .text and .data, byte for byte. `sysinitrc` runs `autoconfig -a` at every
boot, and `-a` relinks only when the modules don't match the hardware.

### The Toolbox's model check

The A/UX System 7.0.1 (`/mac/lib/SystemFiles/private/System`, AppleSingle) refuses any
BoxFlag above the Quadra 950's, in its `boot` 2 resource (`cmpi.b #$14,BoxFlag`; system
error 102). A/UX gets newer Macs past that in the Toolbox, not the System:
`GetLowFromKernel` in `/mac/lib/Patches/Patch.067C` (the Toolbox image `startmac` loads
for ROM version $067C; a COFF with all its symbols) saves the kernel's BoxFlag in
`realBoxFlag` and rewrites BoxFlag to 0x10, the Quadra 700's, for the Centris and Quadra
610, 650 and 800. `InstallMyGestalts` then answers Gestalt `mach` with realBoxFlag + 6.
The patch adds 0x53, 0x54, 0x58 and 0x59 to those that become 0x10: the 36 bytes from the
range check to the jump table, redone as two unsigned range tests and the old check in
word operations. Every later reader of BoxFlag in the Toolbox (`doVariables`, `cSysBeep`,
`do_new_boot`) runs after it. Run under unicorn for all 256 BoxFlags, original against
patched: only those four change. The same bytes are at the same symbol in 3.0.1's
`Patch.067C`.

**The ROM's release.** The 605's ROM is version $067C, as the Quadra 800's is, but
release $26F1 where the 800's is $23F2: the same layout, with about 60 regions that
differ. Everywhere the Toolbox binds to a fixed ROM address was checked:

- `Patch.067C`: 15 absolute jumps into the ROM, to code that's the same in both.
  `doROMArray` takes its entry points from the ROM's ForeignOS table (ROM+$16).
- The System's `lpch` resources: 417 binds to the ROM. 414 point at identical code, two
  differ in a `bsr` displacement inside the routine, and one is the same entry with a nil
  check dropped. The loader's conditions on the release look at its high byte ($15 or $17
  against any other), and the 605 takes the Quadra 800's branch.
- `PTCH` 1660: 168 references, all identical.
- `ptch` 42 returns into ROM code that differs on the 605, but it's the virtual memory
  patch, which `boot` 2 skips under A/UX (HWCfgFlags bit 9).

**ProductInfo in user processes.** `InitUniversalPtr` gets 0x34 bytes of ProductInfo
through the UI device (`UI_get_prodinfo`) and rebases the offsets. The ROM's readers of
+0x34 and +0x38 are the same seven places in both ROMs, so that's no worse than on a
Quadra 800. A MAME breakpoint on every ROM instruction that reads VideoInfo or those
fields hit 75 times from power-on to the Finder, all in the kernel. With the kernel's
copy, the Toolbox's rebased VideoInfo pointer lands in its own address space, so a Toolbox
path that did read VideoInfo would get garbage; none has been seen.

**"Total Memory" is 16MB** in About This Macintosh under A/UX on a Mac with more: that's
the Mac environment's own size, not physical RAM. `bt_3` in `/shlib/libmac1_s` takes it
from `startmac -m`, `$TBMEMORY` or the "memory size" preference, else the System file's
`'vm  '` resource, else physical RAM capped at 16MB. A/UX does the same on any Mac.

### The LC and Performa 475

They use the 605's ROM. With the self-relative pointers resolved, the 475's ProductInfo
records point at the same decoder, RAM, video and routine tables as the 605's, and differ
only in the ProductKind and the CPU ID. Linux gives the Performa 475 the 605's Cuda, VIA,
SCSI and floppy types. Every other test of `machineID` in the kernel compares with IDs up
to 0x39, so 0x57 and 0x58 take the same paths as 0x5c and 0x5d. machineID's low bit means
33MHz on the 605 and 25MHz on the 475, which is why `cpuspeed` comes from the CPU ID.
MAME's `maclc475` has a 68LC040, so the test is `macqd605` with the 475's CPU ID
(`CPUID=2221` or `2222` with `tools/mame-snap.lua`): Mac OS 7.1 with Enabler 065 accepts
it and A/UX reaches the Finder. No real 475 has run it.

### A/UX 3.0.1

The q605 kernel patch as first built (2026-10-28) linked unchanged against 3.0.1's
`/unix`, and every site verified on the 3.0.1 CD's roots: `cEgretDispatch` and the whole
Egret driver are at the same addresses. Not checked again since, and never booted:
`make-disk.sh` takes 3.1 only. The Toolbox patches verify on 3.0.1's `Patch.067C`.

## The checkpoint kernel

For a Mac that goes dark after "Launching…" and has no console to say why. `launch`
leaves Mac OS's KeyMap at `kstart+$174`, so the kernel can see a key held down through
"Launching…". A checkpoint build (`CKPT=1 patches/GROUP/apply.sh`) restarts through the
ROM (`move.w #$2700,sr; jmp $4080000A`, as A/UX's `doboot` does) when it reaches the
checkpoint whose key is held, and the startup chime means "got this far". Each `CKPT n`
is `move.w #n,-(sp); jsr ckpt`. The code is linked over `orwellsize`, in pstart, which is
identity-mapped, so it runs the same with the MMU off or on; only Orwell Macs call
`orwellsize`. The later checkpoints are entries in the `init_first` and `initfunc` tables
and main's `jsr startup`, so they are in `/unix` only: `autoconfig` writes those tables.
On MEMCjr the restart clears the holding register first. The keys are in the board
modules, and for the LC III in [its README](../patches/lc3/README.md).
`tools/mame-ckpt-test.lua` holds a key in MAME and logs each jump to the ROM's restart.

It found the 33MHz 605: key 1 chimed and key 2 didn't, because every hook then tested for
0x5C alone, and at 0x5D `boardinit` panicked.

## The clock, and `date`

`init_time` (from `startup`) reads XPRAM $0C (the `NuMc` signature) and $EC (location:
minutes west, DST), then the ROM's `_ReadDateTime`, and prints `unix=…; mac=…;
minswest=…; dst=…` on the console. `_ReadDateTime` asks Cuda nothing: it returns the
`Time` low-memory global, Mac OS's clock as `launch` left it. If the signature is missing,
A/UX falls back to the root superblock's time ("The Macintosh system clock was invalid").
When the Toolbox starts, A/UX writes the clock back through `_EgretDispatch`
(pseudo-command $09, local time by A/UX's TZ), then XPRAM $EC. `stime()` writes the Mac's
clock too (`stime` → `setthetime` → `SetMacClock`). The Mac's clock runs to February 2040
and A/UX's `time_t` to January 2038.

So a wrong date under A/UX is the Mac's own. Mac OS's Date & Time panel offers only the
years 1920 to 2019, so 2026 can't be entered there: a 605 showed 1926 in Mac OS 8 and
under A/UX alike. A/UX can set it, but 3.1's
`/bin/date` takes `mmddhhmm[yy]`, and its `gtime` adds 1900 to `yy`: `date 1029143026`
sets 1970. The date patch (`patches/date/src/date-y2k.txt`) rewrites `gtime`'s year code
over its old year and day-count code: `mmddhhmm[[cc]yy]`, with `yy` 70–99 as 19yy and
00–69 as 20yy, and years outside 1970–2037 refused. It also fixes the digit formatter,
which printed `%y` and `%D` as `<6` for 2026 (one byte). Tested by running `gtime` and
the formatter from the real binary under unicorn, original against patched: 1,500 random
dates from 1970 to 2037 in both forms match `calendar.timegm`, and 19yy inputs match the
original. 3.0.1's `date` is a different build and would need its own spec. `/bin/touch`
has the same `gtime`, not patched.

## The lc3 patch: what it changes, and why

For the LC III and LC III+ at either clock, and their Performa twins. The kernel code is
`modules/sonora/sonora.S`; the byte patches are `modules/sonora/toolbox.txt`,
`modules/sonora/snd.txt` and `patches/lc3/src/toolbox.txt`.

### The LC III against the IIvx

`boardinit` panics on both machineIDs: 0x19 falls on the switch's panic case and 0x3C is
past the table's end. Linux's `config.c` gives the LC III the IIvx's ADB (Egret), VIA (RBV
style), SCSI, SCC and floppy types; only expansion differs. A/UX has a case for the IIvx,
IIvi and Performa 600 (0x2a, 0x2b, 0x2e), which Apple never supported: `devices[1]` = 1
(Egret), `devices[0]` = 3, `via2_addr` $50026000, `rbv_exists`, `obv_monitor` = 1 (video
with its own VRAM), `cpuspeed` 32. Sonora decodes VIA1, the ASC, the SWIM, its pseudo-VIA,
the SCC and SCSI with A20–A23 ignored, so the Mac II addresses A/UX uses ($500xxxxx)
reach the same devices as the ROM's $50F0xxxx, in MAME and on a real LC III. VRAM is at
$60000000, RAM is one bank from 0, and interrupts are at levels 1 (VIA1), 2 (the
pseudo-VIA: SCSI, ASC, VBL, PDS) and 4 (SCC).

Every other reader of `machineID` compares with single machines or with "above the IIci
and IIsi", so 0x19 and 0x3C take the IIvx's paths everywhere.

Checked, and needing nothing:

- Clearing the pseudo-VIA's interrupt flags. Linux clears with bit 7 off on the LC III
  only. A/UX writes $88 (SCSI) and $90 (ASC) to VIA2+$1A03, exactly what the LC III ROM's
  own handlers write.
- ProductInfo: slot 0 finds its display sResource unaided.
- `cpuspeed` stays the IIvx's 32, which suits the timeouts at 25 and 33MHz alike.

### The kernel hooks

1. `boardinit`'s switch (`sonora_switch`): 0x19 and 0x3C take the IIvx's case, at the
   switch only.
2. `memsize`'s `tst.l rbv_exists` (`sonora_rbv`): the one-bank path, not the RBV one (a
   bank from 0 and another at $04000000, the IIci's layout, both probed without limit).
3. `memsize`'s `banksize` call: the bounded probe, as on the 605. A real LC III with 36MB
   sizes it all, so on-board RAM and the SIMM are one bank.
4. Levels 3, 5 and 6 to `nointr`, as on the 605: Sonora has no source for them either.
5. `aEgretDispatch+2`: return pbResult. The LC III ROM's XPRAM routine (ROM+$B37D6) is
   the 605's.
6. After `boardinit` (`sonora_board`): `devices[0]` = 2, and the DFAC's bits worked out
   from Mac OS's volume (both under Sound).
7. `cEgretDispatch`'s first instruction (`sonora_cegret`): the DFAC filter (Sound).

The code goes over `orwellsize` and `memcdjsize` in pstart, the RAM sizing of Orwell and
djMEMC Macs, which nothing calls here. pstart is identity-mapped, so the hooks need no
split between physical and virtual addresses.

### The Toolbox

BoxFlags 0x15 and 0x38 become 0x0C, the IIsi's, not 0x10: 0x10 would tell System 7.0.1
it's on an 040 Quadra. The later readers are `doVariables` (≥ 0x0C), the TimeDBRA set-up
(anything up to 0x14 is the same) and `cSysBeep` (below). The 36-byte site can't hold a
second store, so the shared exit at `GetLowFromKernel+0xa` becomes `move.b d1,BoxFlag`,
and the dispatch sets d1 to 0x10 before the table and 0x0C before the LC III's branches.
Under unicorn, for all 256 BoxFlags: only 0x15 and 0x38 change.

### Sound

Three things were wrong, found in this order (the test: `dd if=/unix of=/dev/snd/raw`,
recorded with MAME's `-wavwrite`).

**The sound chip's type.** With `devices[0]` = 3, the IIvx's classic ASC, `ASCIntr`
refills on status bit 0 (FIFO A half empty), and `dd` never returns. Sonora's ASC
(MAME's, which was checked against real hardware) reads FIFO A as empty in playback, has
half empty at bit 2, and has interrupt enables at $F09 and $F29. `devices[0]` = 2 is the
Quadras' path (`sndinit` programs the $F00 block, `ASCIntr` refills on bit 2), and with it
`dd` completes. The LC III ROM itself programs Sonora like that for the chime.

**The DFAC.** It's in the LC III's output path: the ASC's output goes through a low-pass
filter, then (bit 1) the amplifier and an attenuator (bits 7–5). A/UX's `initHardware`
sends it 0 and then `setAGC`'s $08 through Egret (pseudo-command $0E, the byte
bit-reversed): volume off. Mac OS's value at volume 3 is $6A. `setDFACByte` is in the
`snd` module, which `autoconfig` relinks, so the fix is in the core: `sonora_cegret` puts
bit 1 and the bits of Mac OS's volume (SdVolume, $260) into every DFAC request. The DFAC's
volume is set once, from Mac OS's, while A/UX's own control drives the ASC's ($806), so a
low volume in Mac OS at startup also lowers A/UX's loudest.

**FIFO A.** On the Quadra path `sndintr` writes each sample to FIFO B only (`cmpi.b
#2,devices; beq` past the FIFO A write, at sndintr+0x352); the classic path, and the ROM's
chime, write both. Sonora plays A and B as its two channels and the LC III's speaker
takes A. `modules/sonora/snd.txt` makes that `beq` a `nop`, in `/unix` and in
`/etc/boot.d/snd` (a relocatable object; the branch is PC-relative, so the same two
bytes), so that an `autoconfig` relink keeps it. FIFO A is still skipped while sound input
records.

**Simple Beep** is `'snd '` 1, a square wave, where the other alert sounds are sampled.
On the Quadra path the kernel has no wavetable synthesizer (`sndopen` gives EIO for
`/dev/snd/note` and `/dev/snd/wave*`). `cSysBeep` dispatches on BoxFlag for alert 1: the
Quadras go to `quadraSimpleBeep`, which plays `'snd '` 1 from
`/mac/lib/Resources/sampledBeep`; 0x0C is below the table and got the square wave, which
fails, and the menu bar flashed. `modules/sonora/toolbox.txt` sends the table's
out-of-range branch (cSysBeep+0x78) to `quadraSimpleBeep`.

On a real LC III every alert sound plays, and A/UX's volume slider works: real Sonora
applies ASC $806, which MAME's ignores.

### Seen on the way

- **`catsearchd` "respawning too rapidly".** Its `check_minmem` wants 16MB (`uvar`'s
  v_maxpmem × 4KB against `minmem`; `-m` sets it). A/UX does that on any Mac with less.
- **Console `initDFAC - unexpected machine type`**: `initHardware` names only the IIsi and
  the Quadras, then falls through to the same `setDFACByte`. It goes away with
  `devices[0]` = 2.
- **The DaynaPORT driver on the 5380.** `scsireq` and `scsichar` dispatch through
  `scsitab` to the 5380 driver (`c80_*`). `scsi_in` wraps its pseudo-DMA in `setjmp`, as
  a target that stops early ends the transfer with a bus error, so short reads are
  handled. It works on a real LC III.

### MAME and the LC III

MAME 0.289's `maclc3`, `maclc3p` and `maclc520` stop in the ROM's Test Manager with a
black screen. The ROM's CPU test (ROM+$47204) sets CACR bit 15 and reads it back set,
which only an 040 does, so it takes MAME's 030 for an 040, executes `cinva` and fails.
`tools/mame-lc3.lua` turns that `beq` into a `bra` and takes $700 off the ROM checksum, in
MAME's copy only. It also turns on MAME's FPU setting, which is off by default.

## Testing the Toolbox in MAME

To make the Toolbox do something without a hand on the mouse: a breakpoint at
`cGetOSEvent` (0x6A38 in `Patch.067C`, keyed on its own bytes, as other processes run code
at the same address) that pushes the return address and jumps to the routine wanted, armed
from Lua with a key press to wake the Finder. That's how the beeps were played: each goes
`cSysBeep` → `setSndVol` → `cSndPlay` → `cSndNewChannel` → `cSendToKernel` →
`writeToKernel` → the kernel → the ASC. Driving the Finder by keyboard works too
(`natkeyboard` for letters, fields for Command and the arrows;
`manager.machine.time.seconds` is whole seconds, so use `time:as_double()`), but the Sound
control panel plays nothing when arrowed through.

## Networking: DHCP, and MacTCP under A/UX (2026-10-31)

A/UX 3.1 has no tool for setting up TCP/IP beyond `newconfig`, which asks for an Ethernet
card's address and netmask once, while it builds a kernel (`/etc/startup.d/ae6 -i`), and
never for a gateway or DNS servers. The MacTCP control panel configures nothing under
A/UX: it's MacTCP 1.1 without its `.ipp` driver. The Toolbox patches
(`/mac/lib/Patches/Patch.0178`, `.067C`) have one of their own (`mactcpdrvr.c`, `tcp.c`,
`udp.c`) on A/UX's sockets, reading the interface's address with an ioctl and DNS from
`/etc/resolv.conf`, so Mac programs follow whatever A/UX is set to.

DHCP works from an ordinary UDP socket (tried on the 605's DaynaPORT): with the interface
at 0.0.0.0, broadcast 255.255.255.255 and no other default route, the DISCOVER leaves
through it and the server's broadcast reply comes back in. A/UX takes 0.0.0.0 as an
address; the kernel widens its netmask to the class's (255.0.0.0), and its network route
is the default route. netsetup's `dhcpc` does this at boot: on the 605, a `--daynaport`
disk made without `--ip` had dp0's address from the router at its first start. Details,
and A/UX's ioctl numbers (not 4.3BSD's), are in `ports/docs/decisions.md` ("netsetup"). A/UX's `ifconfig` can't take 255.255.255.255 (inet_addr gives -1),
and `route` exits 1 even when it worked. `nslookup` (BIND 4.8's) times out against a
UniFi router whose DNS the libc resolver uses fine; not looked into.

## 2026-11-01: Mac patches as groups built from modules; `--enabler`

**Why.** The Color Classic II (below) is Sonora, the LC III patch's board, with Cuda, the
605 patch's system controller. The two patches were separate kernels with code copied
between them (the `_EgretDispatch` result hook, the interrupt vectors, the bounded RAM
probe, the checkpoint code). They can't be stacked on a disk: both redirect the same call
sites (boardinit's switch, `_start`'s `jsr boardinit`, `setup_autovectors`, memsize's
banksize call, `aEgretDispatch+2`), and binpatch checks each site's original bytes. Nor can
one kernel serve every Mac: the Cuda transport takes 1,924 of the 2,028 bytes of the Egret
driver it replaces, so an Egret Mac would lose its clock, PRAM, ADB and soft power; keeping
both needs about 2KB more, and the space over `orwellsize` (766 bytes to
`_DAFBMonitorDetect`) holds the Sonora hooks (494). So: one patch per group of Macs, a
group being a board module with Egret or with Cuda, put together from shared source when
it's built.

**Layout.** `modules/common/hooks.S` holds macros (`CKPT`, `EGRET_RESULT`,
`NOINTR_VECTORS`, `BANKSIZE`, `CKPT_CODE`); `modules/memcjr/memcjr.S` and
`modules/sonora/sonora.S` are board modules (their hooks and `ourmac`, the test for the
group's Macs); `modules/cuda/cuda.c` calls `ourmac`. A group's `src/GROUP.S` defines
`IFOURMAC` (its machineIDs) and includes `hooks.S` and its board module. That makes one
assembly unit, so calls to `ourmac` stay short `bsr`s and the code lands where it did;
`src/kernel.ld` places the sections; `kernel-patch.py`, `build.sh` and `apply.sh` as before,
the enabler step shared as `tools/put-enabler.sh`. Groups are named after Macs (`q605`,
`lc3`), modules after chips.

**Verified.** Both groups' `bin/kernel.txt`: identical to the old `kernel-605.txt` and
`kernel-sonora.txt` but for the two header comment lines. Checkpoint builds: q605's .text,
.text2 and .text3 the same sizes (`ckpt_capture` and `ckpt_restart` swapped places); lc3's
714 bytes (was 702), as it now takes all 20 checkpoint keys. Disks from the old
`make-disk.sh` (`--memcjr`, `--sonora`) and the new (`--enabler`), same enabler and
`--date`: identical but for the HFS volume's last-modified date and the same date in its
catalog. Not booted, since the bytes are the same.

**`--enabler`**: the System Enabler picks the group.
`tools/enabler.py` reads the enabler's `gbly` resource: a version word (1), a long, a count
word, then the BoxFlags as words. Enabler 065 1.2 lists 0x53 0x54 0x58 0x59 (the 475 and
605 at each speed) and 0x56 (the LC 575, not supported); 003 1.1 lists 0x15 0x38; 403 1.0.2
lists 0x4b 0x32 0x4d 0x4a. A group is chosen if the enabler lists any of its BoxFlags
(`BOXFLAGS_GROUP` in `make-disk.sh`). The enabler still goes into the System Folder as
"System Enabler NNN", the number from its file name. `--memcjr` and `--sonora` still work,
with their own enablers only. 003 1.0 (0x15 alone) is still accepted: it's fine on an LC III
at 25MHz.

**The 605's RAM probe** stopped at BufPtr alone (the 24-bit mode fix went into the Sonora
copy only). It stayed so through the refactor, which then changed no bytes; afterwards the
605 took the shared `BANKSIZE`. The only change to its kernel is the PhysMemTop test, 10
bytes in `b605_banksize` (.text 1934 of 2028 bytes, the checkpoint build 1990); the code
after it is the same, moved up. The 605 and 475 do run System 7.1 in 24-bit mode (32-bit
addressing is a Memory control panel setting on them, on by default), where A/UX had 8MB
whatever was fitted. In 32-bit mode BufPtr and PhysMemTop round up to the same 1MB, so
nothing changes there. On a real 605 (a disk made with `--enabler` 065, `--daynaport`,
`--date` and `--pkg`), with 32-bit addressing on, A/UX boots with all its RAM, as before. Not yet run with 32-bit addressing off.

**Color Classic II, LC 520, LC 550** (Sonora with Cuda). Linux `config.c` gives the Color
Classic II the LC III's types but `MAC_ADB_CUDA`. The LC III's ROM (`ecbbc41c`, $067C) has
its ProductInfo pointers at ROM+$D2780 (17, self-relative): Sonora-decoder (kind $0B)
records for Gestalt 27 (LC III, CPU ID word $0001 at +$3C), 62 (LC III+, $0003), 28, 40, 41
and 42, none for 56, 80 or 83. MAME's `maclc520` and `maclc550` use `ede66cbd.rom` (not
here), `mactv` `eaf1678d`; MAME has no Color Classic II. Enabler 403 1.0.2 lists 0x32 (LC
520, Gestalt 56), 0x4a (LC 550, 80), 0x4d (Color Classic II, 83) and 0x4b (Gestalt 81,
unknown: perhaps a clock variant, as with the LC III+): machineIDs 0x36, 0x4e, 0x51, 0x4f.
Plan: a group with the Sonora module over `orwellsize` and the Cuda transport over the
Egret driver (the two spaces don't overlap), the DFAC filter ahead of `cuda_dispatch`
(`sonora_cegret`'s hook, cEgretDispatch's first instruction, is gone with the Egret code),
the Toolbox's 0x32 and 0x4a-0x4d to 0x0C, enabler 403; first in MAME's `maclc550`.

## 2026-11-01: the LC 520, LC 550 and Color Classic II (`lc520`), not run yet

The plan above, as `patches/lc520`. Built and checked on the host only: no real Mac, and
MAME needs `ede66cbd.rom`, which isn't here.

**Kernel.** `src/lc520.S` defines `IFOURMAC` for machineIDs 0x36 (LC 520), 0x4e (LC 550),
0x4f (Gestalt 81) and 0x51 (Color Classic II), and `SONORA_CUDA`, then includes the Sonora
module, now exporting `ourmac` for the Cuda transport (lc3's bytes unchanged). The module
goes over `orwellsize` (498 of 766 bytes, the checkpoint build 716); the Cuda transport,
compiled for the 030, over the Egret code from `cEgretDispatch+6` (1450 of 2022 bytes).
`cEgretDispatch` itself gets `jmp sonora_cegret`, as on the LC III, and with `SONORA_CUDA`
the DFAC filter ends in `jmp cuda_dispatch` instead of resuming A/UX's Egret code, so
`setDFACByte` and `_EgretDispatch` requests both pass it. Cuda drives the DFAC's latch and
IIC lines itself (MAME `cuda.cpp`), and pseudo-command $0E is Egret's "send DFAC" kept in
Cuda; not seen working on these Macs. The patch sites are now with the modules
(`modules/sonora/sites.py`, `modules/cuda/sites.py`) and the groups put them together;
lc3's and q605's specs came out the same.

**machineID readers.** Every `cmpi.w #n,machineID` in /unix (pstart and .text, linked
modules included) has n = 4, 9, 11, 16, 18, 20 or 24, and the eight `move.w machineID,d0`
readers are boardinit's switch (remapped) and compare chains over 9, 11, 18, 20, 24, 28,
33, 34, 50, 51 and 57. None of the new IDs appears, and none falls between 0x2e and them in
a range test, so they take the IIvx's paths everywhere, as the LC III's do.

**Toolbox.** BoxFlags 0x32 (LC 520), 0x4a (LC 550), 0x4b and 0x4d (Color Classic II).
Separate tests for all four don't fit the 36-byte site, so 0x4a-0x4d is one unsigned range
test (0x4c, unknown, comes along) and 0x32, inside the jump table's range (0x18-0x35),
gets its table entry (GetLowFromKernel+0x92, was -76, the "leave BoxFlag" exit) pointed at
a 4-byte stub in the swbeg header's place (`moveq #$c,d1; bra.b` the exit). The table
dispatch stays at its address. Modelled for all 256 BoxFlags against the original: only
0x32 and 0x4a-0x4d change, to 0x0C; the Quadras still get 0x10. The parts both Sonora
groups take (the exit storing d1, Simple Beep) moved to `modules/sonora/toolbox.txt`, with
the sound driver change (`modules/sonora/snd.txt`); each group's `src/toolbox.txt` has its
own BoxFlags.

**Unverified.** The ROM: archives list `ede66cbd` for the Color Classic II, LC 550,
Performa 275/550/560 and TV, MAME's `maclc520` uses it too, but its version isn't
confirmed. A/UX loads `/mac/lib/Patches/Patch.<ROM version>` and has only `Patch.0178`
and `Patch.067C`; the LC III's ROM before it and the 605's after it are $067C. Also
untried: the built-in displays (the Color Classic II's 512x384), sound, and Cuda on a
68030.

## 2026-12-19: A/UX without an FPU (looked at; nothing built)

What a software FPU for A/UX would meet. From the 3.1 `/unix` and a scan of every COFF
binary on `AUX_3_1_1GB.dsk` (each `.text` disassembled, 68881 instructions counted).

**The kernel already knows "no FPU" on a 68020/68030.** At boot (pstart 0x54128) it points
its F-line vector (0x5002c) at 0x54202 and executes `frestore fpnull%`. No trap: `fp881`
(0x5af98) = 2, then 3 if the `fsave` frame is not a 68881's ($18). A trap leaves `fp881`
= 0 and boot goes on. The 020 and 030 context switches (0x54352, 0x543ea), `fpsave`
(0x547d6), `fp_fixup` and `trap()` all test `fp881` and skip the FPU. The boot message
names the FPU only when `fp881` is not 0.

**Not on a 68040.** The 040 path (0x54172) sets `cputype` 5, then `frestore`; on a
68LC040 that traps to 0x54122 and ends at 0x54202 with `fp881` = 0, so boot goes on. But
the 040 context switch (0x54482) executes `fsave` without testing `fp881`, and `fprest`
picks the 040 code by `cputype`, so the first context switch takes an F-line trap in
supervisor mode. Not run on a 68LC040; read from the code. The 040 path also copies the
Mac ROM's vectors 48 and 51 to 54 (0xC0, 0xCC to 0xD8) to 0x5afb0, presumably to keep
using the ROM's handlers for the 040's FP exceptions.

**Each process has a place for FPU state in its u area** whatever the CPU: a saved flag
(0x12fff3e0), FPIAR/FPSR/FPCR (0x12fff3e4), FP0 to FP7 (0x12fff3f0) and the `fsave` frame
(0x12fff450). An emulator could keep its registers there.

**Who uses the FPU.** Of 736 COFF binaries, 430 have no 68881 instruction, among them
`sh`, `csh`, `ksh`, `vi`, `sed`, `cat`, `grep`, `find`, `ps`, `inetd`, `cron`, `syslogd`
and `ifconfig`. 306 have some; in most (`ls`, `cp`, `mv`, `rm`, `mount`, `init`, and
`/shlib/libc_s` itself) it looks like libc's code for printing and reading floating-point
numbers (moves, compares, multiplies by ten), which would run only when a program prints
or reads one; not confirmed by tracing. 142 have 20 or more that are real arithmetic:
`XmacII` (3,495), `pic`, `trek`, `grap`, `awk` (745), `eqn`, `graph`, `sar`, `xcalc`,
`xeyes`, `ccom` (223).

**`cc` saves no FP registers, with an FPU instruction.** 41 binaries have, at each
function's entry and exit, `fmovem #0,d(%fp)` (`F236 F000 0170` + 32-bit offset; `D000`
on the way out): an empty register list, which still traps without an FPU. In 25 of them
it is nearly the only FPU instruction. They include `CommandShell` and `cmdo` (97
functions each), `ed`, `lex`, `dc`, `egrep`, `sdb`, `mailx`, `rpc.lockd` and `rpc.statd`.
Two traps for each call: an emulator would need a short path that skips it, or the
instructions turned into `nop`s on the disk.

Not looked at: what `trap()` does with a user F-line trap (presumably SIGILL); whether
A/UX Startup's Gestalt check stops a Mac without an FPU (see "How A/UX boots"); the Mac
environment. MAME's `maclc3` has its FPU off unless `tools/mame-lc3.lua` turns it on, and
its `maclc475` has a 68LC040, so both cases can be booted there. NetBSD's
`sys/arch/m68k/fpe` (BSD licence, about 7,500 lines of C) is the likely emulator to port.


## Open items

- `lc520`: a first run, on a real LC 520, LC 550 or Color Classic II, or in MAME's
  `maclc550` (needs `ede66cbd.rom`, and probably `mame-lc3.lua`'s CPU test fix at that
  ROM's address). The checkpoint kernel (`CKPT=1 patches/lc520/apply.sh`) is the fallback
  if it stops after "Launching".
- A real 475 (with a full 68040): a first run, ideally with the checkpoint kernel at hand.
- A real 605 at 25MHz, with 512KB of VRAM, and with 32-bit addressing off (the shared
  `BANKSIZE` should size all its RAM).
- LC III: a 25MHz board (Gestalt 27) and the Performas on real hardware; sound input, the
  floppy drive and the serial ports (found by the kernel, not exercised).
- The 605's sound under A/UX: not looked at.
- A/UX's `_EgretDispatch` returning 1 for success is fixed on these patches' Macs only.
  A/UX's other Egret Macs (IIsi, IIvi, IIvx, Performa 600, Quadra 900 and 950) have the
  same convention, untouched.
- The Toolbox's VideoInfo pointer on the 605 ("ProductInfo in user processes"): exercise
  Monitors and depth changes, sound, shutdown and restart in the Toolbox. If anything
  reads VideoInfo, `UI_get_prodinfo` (in `boot.d/toolbox`) needs to hand out a view whose
  VideoInfo points at the ROM's.
- Disassemble `launch` and A/UX Startup for any machine checks, and for the layout of the
  kernel-info block.
- A/UX 3.0 isn't supported: its kernel has no `memcdjsize` or Cuda, and its System 7.0.x
  is too old for Enablers 065 and 003. No spec verifies on it, and `make-disk.sh` reads
  `/etc/RELEASE_ID` and refuses any release but 3.1.
- A/UX without an FPU: looked at (above), nothing built.
