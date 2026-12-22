# Date

This patch fixes A/UX's `date` command for years after 1999. Without it, `date` can't set
the year correctly (`date 1029143026` sets it to 1970), and `date +%y` shows 2026 as `<6`.
It works on any Mac that runs A/UX 3.1.

To use it, add `--date` when you run `make-disk.sh`:

    ./make-disk.sh AUX_3_1_1GB_Use_In_Shoebill.zip HD0_AUX.hda --date

With the patch:

- Two-digit years from 00 to 69 mean 2000 to 2069. 70 to 99 still mean 1970 to 1999.
- You can use four-digit years, as in `date 102914302026`.
- `%y` and `%D` print years after 1999 correctly.

A/UX still can't handle dates after 2037. The patch was tested in MAME with
`AUX_3_1_1GB_Use_In_Shoebill.zip`.

## For developers

| File | What it is |
|---|---|
| `apply.sh DISK` | Applies the patch to a copy of a disk image |
| `src/date-y2k.txt` | Byte patch to `/bin/date`; its comments explain each change |
