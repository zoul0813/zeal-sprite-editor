# Zeal Sprite Editor

Draw and edit 16×16 sprites for the Zeal 8-bit Computer. Sprite Editor saves raw 4bpp and 8bpp tilesets with RGB565 palettes and runs on the Zeal Video Board's 320×200 bitmap mode.

![The included rocket tiles in Zeal Sprite Editor on the native emulator](examples/editor.png)

## Install and build

With [Zeal Development Environment (ZDE)](https://github.com/zoul0813/zeal-dev-environment) installed, run these commands from the editor checkout:

```sh
zde deps install zos zvb coreutils zgdk zui
zde cmake
```

## Update

From the editor checkout, pull the latest source, sync the dependencies, and rebuild:

```sh
git pull --ff-only
zde deps install zos zvb coreutils zgdk zui
zde cmake
```

Replace the executable on your TF card with the newly built copy from `bin/`.

## Run

Copy `bin/zse.bin` and the [rocket example files](examples/) (`rocket.zts` and `rocket.ztp`) to the same directory on a writable TF card. In ZShell, change to that directory and run:

```sh
./zse.bin rocket.zts
```

Choose **4 BPP** and press Enter. Pick a swatch and draw on the grid. Use **Page Down** to see the other flame frames. Press **A** to save a copy as `ship.zts`, and leave the palette field blank to save `ship.ztp` beside it.

Launch without an argument to start with a blank tile. Pass an explicit palette with `./zse.bin art.zts shared.ztp`. Use **File → Open** for paths containing spaces. Save As makes an independent tileset and palette.

## Controls

Press **F10** to open the menus and **F1** for help. Use the arrow keys and Enter to choose a command, or click with a ZealOS `#MOUS` mouse. Use **F2** to save, **A** to save a copy, and **Q** to quit.

| Keys | Action |
|---|---|
| Arrows / Space / Backspace | Move / draw / erase. Hold Space or Backspace while moving for a stroke |
| P, E, F, I | Pencil, eraser, connected fill, eyedropper |
| L, R | Line or rectangle. Choose two endpoints with Space or two clicks |
| X, Y, T | Flip horizontally, flip vertically, rotate clockwise |
| C, V, Delete | Copy, paste at the same depth, clear tile |
| Insert / D | Insert a blank tile / duplicate the current tile |
| Shift+Delete | Remove the tile and close the gap. At least one tile must remain |
| Shift+Left / Shift+Right | Swap with the adjacent tile and follow the selection |
| U or Ctrl+Z / J or Ctrl+Y | Undo / redo up to 62 tile and palette edits |
| Tab, arrows, Enter | Choose a swatch and return to drawing |
| [ and ] / minus and equals | Step through inks / switch 4bpp palette banks |
| Page Up, Page Down, Home, End | Previous, next, first, last tile |
| F3 | Browse tiles. Arrows select, Page Up/Down change pages, Enter opens |
| F4 | RGB565 color editor. Up/down choose channel, left/right adjust, Enter applies |
| F5 / G | Exact palette preview / toggle grid |
| N / O | New / Open |
| Esc | Cancel. Confirm discarding unsaved work with Y |

In New, use left/right for depth, up/down for tile count and Page Up/Down for steps of 16. In path fields, Tab switches fields and Ctrl+U clears a field. Type the extension. Use Shift and semicolon for a drive colon.

With a mouse, left-click tools, menus, swatches and tiles. Drag to paint, right-click to erase. File names still use the keyboard. The status bar shows a star for unsaved edits and numbers tiles from 1.

## Grow a tileset

Start with one tile and press **Insert** for a blank second tile, or **D** for a copy you can edit. Both commands insert immediately after the selection and select the new tile. The **+** after the final thumbnail always appends a blank tile. These commands also work in existing files. Save with F2.

Press F10 and move right three times to reach **Tiles**. Operations that change existing indices ask for confirmation. Press Y to continue or Esc to cancel. External tilemaps keep their old indices. Append at the end to preserve those references.

## File formats

- ZTS stores raw tile bytes in order. Choose the correct depth on open. File length alone cannot disambiguate the two formats or detect compressed files. RLE and LZ are unsupported.
- 4bpp stores the left pixel in the high nibble. Each tile uses 128 bytes, up to 512 tiles. Bank selection only changes the view. 8bpp stores one byte per pixel, up to 256 tiles. Pixel zero is transparent in the workspace.
- ZTP contains 1–256 little-endian RGB565 words. A missing file uses a default palette. Short palettes retain their length. When **F4 ADD** appears, apply the color in F4 to extend the palette through that index. Intervening entries use defaults. Drawing an index alone does not extend the palette.
- The workspace uses hardware entries 250–255 for controls. Its preview approximates those artwork colors. F5 uses the original palette, including slot zero. Press any key to return. Document indices and saved palette values are independent of the UI.

## Memory use

Allow one 16 KiB RAM page for history and up to four per document. Opening
another document stages its art before replacing the current one. A page holds
128 tiles at 4bpp or 64 at 8bpp. The palette, active tile and history remain
separate from the tileset.

## Save and recovery

Before overwriting files the editor creates temporary `.bts` and `.btp` recovery copies. Leave space for both. Existing recovery copies block overwrites. The editor writes the tileset and palette separately. After a failed write, save under a new name, then inspect both outputs and recover originals from backups if necessary.

## Test

```sh
python3 tests/check.py
python3 tests/check.py --bank-save
```

See the [test setup](tests/README.md) for the ROM and TF fixtures.

## License

[Apache License 2.0](LICENSE).
