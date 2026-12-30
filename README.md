# tape mixdowns

An [open-field](https://github.com/LaP0573/open-field) pack for the OP-1 Field (OS 1.7.3). Each of the eight tapes gets its own two mixdowns, sides A and B, up to 9:59 a side.

<img src="picture.png" alt="A record and a tape" width="300">

## What it does

- **Two sides for every tape.** The original OS has one side A and one side B for the whole unit. With the pack, the `COM` page shows the sides of the loaded tape.
- **Longer sides.** Up to 9:59 each instead of six minutes, and up to 12:00 for both together. Recording stops at the limit.
- **In the tape's folder.** In MTP mode, `side_a.wav` and `side_b.wav` are next to the tape's tracks. Copy them out, or copy your own in, for any tape, loaded or not.
- **It takes no space from anything else.** Your tapes, presets and samples keep all their room. The mixdowns go into a part of the memory that the OS sets apart and leaves almost empty: one gigabyte, exactly two sides for each of the eight tapes. TE probably meant it for this.
- **The groove being cut.** While you record, a red groove follows the sound and moves towards the centre of the record. TE drew it for the `COM` page, but left it just above the edge of the screen and never used it.

<img src="screen.gif" alt="The COM page during a recording: the red line and groove move towards the centre" width="450">

## Install

The pack needs open-field's base pack (`base.pack`).

1. Copy [`out/tape mixdowns.pack`](out/tape%20mixdowns.pack) into `packs/`, in **MTP** mode.
2. Copy [mtp mode fix](https://github.com/Reverdy-Carrasco/mtp-mode-fix), version 2 or later, next to it.
3. Restart the unit.

`mtp mode fix` is not required, but recommended. Without it, an imported side stops at six minutes, and the original OS can stop answering on some WAVs.

If the unit does not start, hold `Help` at boot to disable all packs, then delete the file.

## Good to know

- The two mixdowns you already had go to the tape loaded when the pack first starts.
- A new or copied tape starts with two empty sides.
- An imported side is cut without a warning where the 12 minutes end. If side B lasts 6:10, side A stops at 5:50.
- Deleting `side_a.wav` or `side_b.wav` from a tape's folder empties that side and frees its time.
- It covers the unit's own eight tapes. See below for `vtape`.

### With vtape

The extra tapes of [vtape](https://github.com/atticusmas/open-field-vtape) have no mixdowns of their own: the memory has room for eight pairs of sides. While one of them is loaded, the sides of the tape whose slot it uses are locked:

- the `COM` page shows two empty sides, and a recording stops as soon as it starts;
- over MTP, that slot's folder shows no sides and refuses them. In the `mixdown` folder, a side you copy in is not kept.

Load the slot's own tape again, and its two sides are back. To make a mixdown of an extra tape, first copy it into one of the eight slots with `CLONE`.

Before you remove vtape, load the slot's own tape, as vtape's README says. Otherwise the slot counts as another tape, and a new mixdown there replaces both sides.

### If you remove the pack

The unit shows the two original sides again, six minutes each. The other sides stay in memory and come back with the pack. Until then, do not record or import a mixdown if one of the original sides is longer than 6:20: it could overwrite the end of that side. To be safe, copy your sides to the computer first.

## State

**Version 7, 30 December 2026.** It works on one OP-1 Field without vtape; the lock for vtape, new in this version, was only tested in the emulator. Version 6 was validated on the same unit with a Linux computer: a side of more than seven minutes recorded, played to its end, copied out and copied into another tape.

Also tested in the [op1emu](https://github.com/atticusmas/op1emu) emulator:

- recordings up to 9:59, stopped at the limit;
- imports of 9:30 and 2:20, compared with the original;
- tapes changed, copied and erased, a restart, and the pack removed then put back;
- 18 other packs installed (version 6);
- with vtape 8: sides recorded, an extra tape loaded, recordings and imports tried on it, a restart, then the slot's own tape loaded again. Its sides were unchanged, byte for byte.

Not tested: Windows and macOS, and a power cut during a recording.

## How it works

The unit's memory has a gigabyte between tape 8 and the clipboard. The OS uses two places of 64 MiB in it, one for each side. The fourteen others are never named, read or written by OS 1.7.3 or its bootloader, and they were empty on our unit. That makes two places for each tape.

The pack points the OS to the two places of the loaded tape. A side longer than 6:20 goes on at the end of the other side's place, from the end backwards, so the two never meet within 12 minutes. The lengths are in the pack's own folder, and each tape's file holds a number that ties it to its sides. To know when one of vtape's tapes is loaded, the pack reads vtape's own small file, `user/pf/vtape/cur.bin`.

It changes ten places of OS 1.7.3:

| Address | Role |
|---|---|
| `0x8fcaf6ee` | Lists the sides in a tape's folder |
| `0x8fcbbacc` | Finds a side by its name in that folder |
| `0x8d4efb28`, `0x8d4efbf0` | Keep the length of side A and side B |
| `0x8d502200`, `0x8d50235c` | Write a recording |
| `0x8d5023d0` | Reads a side to play it |
| `0x8d502080` | Where a side ends |
| `0x8fcac5f4`, `0x8fcac638` | Read and write a side over MTP |

The groove needs none: the pack moves the parts of TE's own drawing.

## Build

In an open-field checkout with the open-xy toolchain, copy `examples/tape-mixdowns/` into its `examples/`, then:

```bash
python3 -I tools/table_build.py --profile examples/tape-mixdowns/profile.json --all
python3 -I tools/pack_build.py card \
    --recipe examples/tape-mixdowns/recipe.json \
    --out examples/tape-mixdowns/tape_mixdowns_card.s
python3 -I tools/pack_build.py build3 \
    --recipe examples/tape-mixdowns/recipe.json \
    --profile examples/tape-mixdowns/profile.json \
    --out "out/tape mixdowns.pack"
```

Built with open-field commit `f30430a` and open-xy commit `f10f6bd`.

No firmware binary is in this repository.

## License

MIT, see [LICENSE](LICENSE). By Reverdy-Carrasco, on top of [open-field](https://github.com/LaP0573/open-field).
