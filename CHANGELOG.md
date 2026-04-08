# Changelog

All notable changes to this component are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## 0.1.0

### Added

- Initial release: GMF element `esp_gmf_mp3_enc` wrapping the Shine fixed-point MP3 encoder for use with `espressif/gmf_core`.
- Bundled Shine encoder sources under `shine/` (LGPL-2.0; see `shine/COPYING`).
- Example pipeline: PCM file → MP3 encoder → MP3 file (`examples/mp3_enc_sdcard`).

### Fixed

- Shine: flush bitstream cache after each frame and pad MPEG Layer III CBR frames to the slot length (`whole_slots_per_frame` + `padding`) so decoders (e.g. FFmpeg) step frame boundaries correctly.
