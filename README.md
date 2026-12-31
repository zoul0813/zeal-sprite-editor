# Zeal Sprite Editor

A native ZealOS editor for raw 16×16 sprites. Both document depths use ZVB 1.0.0 mode 3, a 320×200 indexed bitmap with 20-line borders. The editor runs entirely on the Zeal. It uses a keyboard and optionally the ZealOS `#MOUS` driver.

![The included rocket tiles in the editor on Zeal Native Emulator](examples/editor.png)

## Try it

Copy `zse.bin`, `rocket.zts` and `rocket.ztp` to the same writable directory on the Zeal. Use a recent ZealOS build with page allocation and file write support. In that directory run

```sh
./zse.bin rocket.zts
```

Choose **4 BPP** and press Enter. Select a swatch, point at the grid and draw. Press **A** to save a copy as `ship.zts`. Leave the palette field empty to generate `ship.ztp`. Use Page Down to compare the four flame shapes.

Launch without arguments for a blank tile, or supply an explicit palette with `./zse.bin art.zts shared.ztp`. Command-line paths are space-separated. Use the Open dialog for names containing spaces. Saving modifies both named files, including a shared palette. Use Save As to make independent copies.

## Grow a tileset

Start with one tile and press **Insert** for a blank second tile, or **D** for a copy you can edit. Both commands insert immediately after the selection and select the new tile. The **+** after the final thumbnail always appends a blank tile. These commands also work in existing files. Save with F2.

Press F10 and move right three times to reach **Tiles**. Operations that change existing indices ask for confirmation. Press Y to continue or Esc to cancel. External tilemaps keep their old indices. Append at the end to preserve those references.

## Controls

| Keys | Action |
|---|---|
| F1 / F10 | Help / menu bar. Use arrows, Enter and Esc in menus |
| Arrows / Space / Backspace | Move / draw / erase. Hold Space or Backspace while moving for a stroke |
| P, E, F, I | Pencil, eraser, connected fill, eyedropper |
| L, R | Line or rectangle. Choose two endpoints with Space or two clicks |
| X, Y, T | Flip horizontally, flip vertically, rotate clockwise |
| C, V, Delete | Copy, paste at the same depth, clear tile |
| Insert / D | Insert a blank tile / duplicate the current tile |
| Shift+Delete | Remove the tile and close the gap. At least one tile must remain |
| Shift+Left / Shift+Right | Swap with the adjacent tile and follow the selection |
| U, J or Ctrl+Z, Ctrl+Y | Undo and redo up to 62 edits across tiles and palette changes |
| Tab, arrows, Enter | Choose a swatch and return to drawing |
| [ and ] / minus and equals | Step through inks / switch 4bpp palette banks |
| Page Up, Page Down, Home, End | Previous, next, first, last tile |
| F3 | Browse tiles. Arrows select, Page Up/Down change pages, Enter opens |
| F4 | RGB565 color editor. Up/down choose channel, left/right adjust, Enter applies |
| F5 / G | Exact palette preview / toggle grid |
| N / O / F2 / A | New / Open / Save / Save As |
| Esc / Q | Cancel / quit. Confirm discarding unsaved work with Y |

In New, use left/right for depth, up/down for tile count and Page Up/Down for steps of 16. In path fields, Tab switches fields and Ctrl+U clears a field. Type the extension. Use Shift and semicolon for a drive colon.

With a mouse, left-click tools, menus, swatches and tiles. Drag to paint, right-click to erase. File names still use the keyboard. The status bar shows a star for unsaved edits and numbers tiles from 1.

## Formats and recovery

- ZTS stores raw tile bytes in order. Choose the correct depth on open. File length alone cannot disambiguate the two formats or detect compressed files. RLE and LZ are unsupported.
- 4bpp stores the left pixel in the high nibble. Each tile uses 128 bytes, up to 512 tiles. Bank selection only changes the view. 8bpp stores one byte per pixel, up to 256 tiles. Pixel zero is transparent in the workspace.
- ZTP contains 1–256 little-endian RGB565 words. A missing file uses a default palette. Short palettes retain their length. When **F4 ADD** appears, apply the color in F4 to extend the palette through that index. Intervening entries use defaults. Drawing an index alone does not extend the palette.
- The workspace uses hardware entries 250–255 for controls. Its preview approximates those artwork colors. F5 uses the original palette, including slot zero. Press any key to return. Document indices and saved palette values are independent of the UI.
- Opening stages the replacement before discarding the old document. Allow one 16 KiB RAM page for history and one to four per document, including the staged copy while opening.
- Each document starts with fresh 16 KiB banks holding packed tiles. One bank holds 128 tiles at 4bpp or 64 at 8bpp. Crossing a bank boundary allocates or releases a bank, including during undo and redo. The four-bank limit applies to the tileset. The palette, active tile and undo log are separate.
- Before overwriting files the editor creates temporary recovery copies with extensions .bts and .btp. Leave space for both. Existing recovery copies block overwrites. A pair of writes cannot be atomic on ZealOS. After a failed write, save under a new name, then inspect both outputs and recover originals from backups if necessary.

## Build and test

From this project directory with Zeal Dev Environment installed, run

```sh
zde exec cmake -S . -B build
zde exec cmake --build build -j 3
python3 tests/check.py
```

The binary and linker map are in `bin/`. Tests require Python 3, `zeal-headless`,
and a ZealOS ROM with HostFS, autoexec, TF, and the `cp` command. Set
`ZSE_ROM` to override `~/.zeal8bit/roms/default.img` and `ZSE_EMULATOR` to
override `zeal-headless`.

Sprite document tests run on disposable copies of a ZealFS v2 TF image
mounted as `T:`. Set `ZSE_TF_BASE` to a fixture without Sprite files. The
runner falls back to `ZEAL_TF_BASE`, then `~/.zeal8bit/roms/tf.img`.
HostFS supplies the app, startup script, and fixture files. The runner
checks the document files directly in the TF image after the emulator exits.
Mouse tests substitute a file of ZealOS packets for the device name in a
disposable binary copy.

Run `python3 tests/check.py --bank-save` for the separate TF regression.
It inserts a tile into a full 16 KiB bank, checks undo and redo, then
verifies the expanded tileset and palette byte-for-byte.

On the 10 MHz emulator, a sample cursor move took 185,432 cycles and a pencil mark took 107,480 cycles from key injection to the next input poll. Full workspace redraws take around a second. These are emulator measurements. For board verification, open the sample on a ZVB 1.0.0 machine, test keyboard and mouse strokes, save a copy to writable storage, reopen it, and verify the shell display and keyboard after quitting. Also check read-only media, a full disk and low RAM before relying on original assets.

### Shared Zeal UI build (LAB-84)

In ZDE with the Zeal OS and VideoBoard SDKs installed, install ZUI through
the Software Collection and build from this editor's root:

```sh
zde --no-tty deps install zui
zde --no-tty cmake
```

See the [Software Collection setup](https://github.com/zoul0813/zeal-ui-lib/blob/main/docs/suite-build.md).
ZDE sets `ZUI_PATH`; no manual path configuration is needed.

The editor discovers `ZUI::Core` and `ZUI::SuiteTheme` through CMake.
There is no source copy and no build-time dependency fetch. UI palette indices and
bitmap display are separate from the serialized document and its palette.

## License

[Apache License 2.0](LICENSE).
