# dialtone

![dialtone: the desk, the phone and the first phone book](docs/img/hero.png)

An incremental PS1 game about cold calls. You are stuck at a desk making calls for a corporation
that never says what it sells. It pays a little per call and more for a sale. Buy phone books and
work through them number by number, buy lines and an autodialer that runs several calls at once,
answer the corp when it rings about your quota, and when the residential books are done a note
turns up from somebody higher up who wants out too. Transfer to a new desk to be paid in standing, which
buys permanent perks, and get promoted to move up a floor. There are four floors and three endings.

How to play, every upgrade and every number: [docs/phonebooks.md](docs/phonebooks.md). Where the story goes: [DESIGN.md](DESIGN.md).

Built on [psyqo-madnight-engine](https://github.com/Forceh91/psyqo-madnight-engine), pulled in
as a submodule and not modified.

## Building

```
git clone --recursive https://github.com/rixnobis/dialtone
cd dialtone
make BUILD=ReleaseFast DEFINES=PCDRV
./tools/make_assets.sh
```

That gives `dialtone.ps-exe` plus `build/dialtone.bin`, the asset archive a PCDRV build reads off
the host. Run it with pcsx-redux:

```
cp dialtone.ps-exe build/
pcsx-redux -run -pcdrv -pcdrvbase build -loadexe build/dialtone.ps-exe
```

`tools/autoplay.lua` and `tools/run.sh` press X on the title screen at `TITLE_AT` (vsync 70). For a disc image instead, build without `DEFINES=PCDRV` (run `make clean` first, the engine is
built with the same defines) and run pcsx-redux's `authoring` tool on `toc.json`.

The callers can also talk. The recorded lines live in a separate repository,
[dialtone-assets](https://github.com/rixnobis/dialtone-assets); the build takes them only when you
pack them in:

```
git clone https://github.com/rixnobis/dialtone-assets ../dialtone-assets
python3 -I tools/pack_voices.py ../dialtone-assets     # writes assets/VOICE/
./tools/make_assets.sh                                 # or just the make_image.py line in it
```

`assets/VOICE` is not tracked. After pulling either repository, pack again: a pack made for another
version of the game is refused at boot and the callers stay silent.

For a disc, `python3 -I tools/make_toc.py > toc-full.json` and give `authoring` that file instead
of `toc.json`. The stream files must stay uncompressed, which needs an `authoring` from pcsx-redux
ff24ce773 or later (it honours `"compress": false`). Without `assets/VOICE` everything builds and
plays as before, callers silent.

The bank stays on the CD. When a call starts ringing the game already knows how it will go, so it
picks the caller's lines then and reads them into one of two slots in sound RAM while the phone
rings (one slot for your line, one for the autodialer call on its readout). A pick-up waits for
its read, up to 4 s more of ringing; past that, or when the read failed, one of the short stock
lines kept in sound RAM from boot answers instead. The supervisor and the insider are read off the CD the same way, while your phone rings.
`DIALTONE_STREAM_DELAY=N` in `DEFINES` holds every read back N frames, to watch that happen.
The office musak needs nothing extra: `tools/make_musak.py` writes `src/musak_data.inc`.

The fonts and icons in `assets/FONTS` are baked by `tools/make_fonts.sh` with the engine's font baker, and
the UI's textures in `assets/UI` are drawn by `tools/make_ui_textures.py`; both are committed like the
meshbins. [CREDITS.md](CREDITS.md) has where every picture and font comes from.

`make_assets.sh` needs Blender (headless is fine) and Python with numpy. The desk lives in
`tools/build_desk.py`, which also saves `blender/desk.blend` to look at and writes
`src/desk_layout.hh` with where the keys, handset and lamps go. The meshbins it produces are
committed, so you only need Blender to change the desk.

`make DEFINES="PCDRV DIALTONE_START_CASH=300"` starts you with money, for trying the upgrades;
`DIALTONE_SEED=N` fixes the books (and prints every number, for scripted runs, which
dial with `DIAL="vsync:digits,..."`), and `DIALTONE_PREDIAL=N` starts with every number called but
the last N of the last book, to reach the note quickly. `tools/run.sh`
runs a headless session with `tools/autoplay.lua` driving the pad (`CARD=` keeps the memory card
between runs, `SEQ=` presses buttons at given frames).

clangd works without setting anything up: `compile_flags.txt` and `.clangd` have the flags. It needs the submodules,
`mipsel-none-elf-g++` on `PATH` (a link to `mipsel-linux-gnu-g++` with that name will do),
and an editor that passes `--query-driver=**/mipsel-*-g*` to clangd, as `.vscode/` does.

## Where things are

- `src/title_scene.cpp`: the title screen. Pressing START switches to the desk, and `BookScene::start` seeds a
  new game's books from the GPU clock right then (a loaded save keeps its own seed, `DIALTONE_SEED` fixes it).
- `src/book_sim.cpp`: the game: the books, call outcomes, lines, the autodialer, the corp, the
  note. No rendering in here, so it is the file to change for balance.
- `tools/host_sim`: the same file built on Linux. `make run` plays whole games with a bot, to measure how
  long they take and what a transfer does to that; `make amounts` checks the number type for money; `make rings` fails if your phone ever rings over your own call, or a call you are owed never comes.
- `src/ui.cpp`: the 2D layer: fonts, icons, the book's page, and where each goes in VRAM.
- `src/save.cpp`: the memory card save, loaded when the game starts and written in the background.
- `src/book_scene.cpp`: the desk, the book panel, supplies, the office and the note.
- `src/musak.cpp`: the office musak, a 16-bar bossa loop on SPU voices 8-15 from
  five tiny synthesised instruments (`tools/make_musak.py`), ducked under voices, Triangle in the
  office turns it off.
- `src/voice_lines.cpp`: the optional caller, supervisor and insider lines, streamed off the CD
  during the ring (see above); a number always gets the same voice, a number called before may
  say so, never the same line twice running.
- `src/tones.cpp`: DTMF, ringback (the North American 2 s on, 4 s off), busy and the win jingle, generated on the SPU from a
  two-block looping sine (loop start on the first block, end + repeat on the second), no sample
  files.
