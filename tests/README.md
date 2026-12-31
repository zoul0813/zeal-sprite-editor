# Sprite Editor tests

Build the editor using the [README](../README.md#install-and-build), then run the checks from the repository root.

Tests require Python 3, `zeal-headless`,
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

The separate TF regression inserts a tile into a full 16 KiB bank, checks undo and redo, then
verifies the expanded tileset and palette byte-for-byte.
