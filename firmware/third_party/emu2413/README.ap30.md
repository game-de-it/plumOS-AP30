emu2413 from Digital Sound Antiques, commit a1d5120903b75f93d3eb7690e34a29c0b4add903.
Upstream: https://github.com/digital-sound-antiques/emu2413

The AP30 uses a static VRC7 instance at the chip's native sample clock. It
caches the phase increments for each vibrato position. The NES application
passes register writes to core B in CPU-cycle order and mixes the generated
PCM into its existing 44.1 kHz output. See LICENSE for upstream terms.
