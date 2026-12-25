# stb_vorbis (vendored)

stb_vorbis is a single-header OGG Vorbis decoder by Sean Barrett (public
domain / MIT). Used by FuhGameEngine to decode OGG audio files (AUD-2)
without external dependencies.

- Upstream: https://github.com/nothings/stb
- License: Public Domain / MIT, see `LICENSE.stb_vorbis.txt`
- Version: 1.25, commit `21866938dc8288aec83f31bb02e655a0d3847cd7`, file `stb_vorbis.c` unchanged

CMake finds `stb_vorbis.c` here and defines `FUHGAME_HAS_STB_VORBIS=1`;
`src/audio/stb_vorbis_impl.cpp` compiles it. Without it OGG loading returns false
and WAV remains the supported format; `openOggMusic` returns null.
