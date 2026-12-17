# miniaudio (vendored)

miniaudio is a single-header C library for audio playback and recording.
It is used by FuhGameEngine as the concrete backend behind
`fuhgame::audio::Device` (see `docs/adr/005-audio-backend.md`).

- Upstream: https://github.com/mackron/miniaudio
- License: Public Domain (Unlicense) or MIT-0, at your choice.
  See `LICENSE.miniaudio.txt` in this directory.
- Pinned revision: `b52e8b6` (master, 2025-12)

## How to vendor the header

Download the single-header release and place it here:

```sh
curl -L -o third_party/miniaudio/miniaudio.h \
  https://raw.githubusercontent.com/mackron/miniaudio/b52e8b6/miniaudio.h
```

Then define `FUHGAME_HAS_MINIAUDIO=1` at build time (CMake option
`FUHGAME_ENABLE_MINIAUDIO`, default ON when the header is present).
When the macro is not defined, the engine falls back to `NullDevice`
(headless) and uses its own WAV/PCM decoder.
