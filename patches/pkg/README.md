# pkg

This patch installs [pkg](../../pkg/README.md), a package manager for A/UX. You can use it to
install software from package files or over the network, and to upgrade and remove it later.
It works on any Mac that runs A/UX 3.1.

To use it, add `--pkg` when you run `make-disk.sh`. To install software over the network,
you'll also need `--daynaport` or a network card that A/UX supports.

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda --pkg --daynaport

The patch puts pkg in `/usr/local/bin` and records it as an installed package, so
`pkg upgrade` upgrades pkg too. It also adds `/usr/local/bin` to root's PATH, because that's
where packages put their programs. Other users already have it in theirs.

See [pkg's README](../../pkg/README.md) for how to use it.

## For developers

| File | What it is |
|---|---|
| `apply.sh DISK` | Applies the patch to a copy of a disk image |
| `update.sh` | Builds pkg in `pkg/` and copies it into `bin/` |
| `bin/pkg` | pkg, built from `pkg/` |
| `bin/record` | The start of pkg's record of itself: its version, and the tag or commit `bin/pkg` was built from |
