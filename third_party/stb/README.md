# stb_vorbis (vendored)

stb_vorbis is a single-header OGG Vorbis decoder by Sean Barrett (public
domain / MIT). Used by FuhGameEngine to decode OGG audio files (AUD-2)
without external dependencies.

- Upstream: https://github.com/nothings/stb
- License: Public Domain / MIT, see `LICENSE.stb_vorbis.txt`
- Pinned revision: `v1.22` (stb_vorbis.c from the stb repository)

## How to vendor the header

```sh
curl -L -o third_party/stb/stb_vorbis.c \
  https://raw.githubusercontent.com/nothings/stb/8af2c8a0c4d3f9d3e0e0e0e0e0e0e0e0e0e0e0e0/master/stb_vorbis.c
```

When the file is present, CMake defines `FUHGAME_HAS_STB_VORBIS=1` and the
engine decodes OGG via `decodeOggFile`/`decodeOggMemory`. Without the header,
OGG loading returns false and WAV remains the supported format.
