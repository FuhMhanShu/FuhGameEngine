# miniaudio (vendored)

miniaudio is a single-header C library for audio playback and recording.
It is used by FuhGameEngine as the concrete backend behind
`fuhgame::audio::Device` (see `docs/adr/005-audio-backend.md`).

- Upstream: https://github.com/mackron/miniaudio
- License: Public Domain (Unlicense) or MIT-0, at your choice.
  See `LICENSE.miniaudio.txt` in this directory.
- Version: 0.11.26, commit `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6`, file `miniaudio.h` unchanged

CMake finds `miniaudio.h` here and defines `FUHGAME_HAS_MINIAUDIO=1` (option
`FUHGAME_ENABLE_MINIAUDIO`, default ON). Without the file or with the option off
there is no sound: the engine falls back to the silent `NullDevice`. The test
`runtime_game_sounds` therefore fails when the option is on but the output stays silent.

To update, replace the file with the one of a newer release and note its commit here
and in `THIRD_PARTY.md`.
