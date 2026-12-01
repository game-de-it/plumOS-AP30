<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# Licensing and credits

[Project README](../README.md) · [日本語](#日本語)

## plumOS-AP30 contributions

The [MIT License](../LICENSE-MIT) applies to original plumOS-AP30 contributions explicitly marked with `SPDX-License-Identifier: MIT`. That includes the bilingual project READMEs, user manuals, installation guides, the demo artwork and original screenshot contributions under [docs/img/plumos-v0.1/](img/plumos-v0.1/), and the following independent firmware modules:

| Original module | Files |
| --- | --- |
| Common emulator menu | [game_menu.c](../firmware/ui/game_menu.c), [game_menu.h](../firmware/ui/game_menu.h) |
| Cartridge save storage | [cart_save.c](../firmware/svc/cart_save.c), [cart_save.h](../firmware/svc/cart_save.h) |
| Manual save-state storage and streams | [machine_state.c](../firmware/svc/machine_state.c), [machine_state.h](../firmware/svc/machine_state.h), [state_stream.c](../firmware/svc/state_stream.c) |
| ROM selection reference | [rom_key.h](../firmware/svc/rom_key.h) |
| Build and diagnostic tools | [clang_emu_core.sh](../tools/clang_emu_core.sh), [bin2include.py](../tools/bin2include.py), [mkjpfont.py](../tools/mkjpfont.py), [mknesprobe.py](../tools/mknesprobe.py) |

## Base firmware and third-party components

The combined firmware carries the [GPL-3.0-or-later licence](../LICENSE) from alternateAP30firmware by Benjamin Bonnal and contributors. Source files and assets that carry upstream material retain the applicable copyright and licence notices. The screenshots depict firmware UI and include rendered fonts covered by their own notices.

| Component | Source and notices |
| --- | --- |
| **alternateAP30firmware** | Base firmware, including AP30 board support and the original player UI. [Upstream repository](https://github.com/bbonnal/alternateAP30firrmware) · [Source provenance](PROVENANCE.md) |
| **echo-mini-newfw** | Portions of the audio path, storage code, and library index. [MIT notice](../firmware/third_party/ECHO_MINI_LICENSE) · [Third-party notices](../firmware/third_party/ECHO_MINI_THIRD_PARTY_NOTICES.md) |
| **Walnut-CGB / minigb_apu** | GB/GBC core and sound emulation. [Walnut-CGB licence](../firmware/third_party/walnut-cgb/LICENSE) · [minigb_apu licence](../firmware/third_party/minigb_apu/LICENSE) |
| **SMS Plus / redcode Z80** | Game Gear video and I/O, and Z80 emulation. [AP30 port and credits](../firmware/third_party/smsplus/README.ap30.md) · [SMS Plus terms](../firmware/third_party/smsplus/COPYING) · [Z80 terms](../firmware/third_party/redcode-z80/COPYING.LESSER) |
| **Nofrendo / emu2413** | FC/NES emulation and VRC7 FM synthesis. [Nofrendo port](../firmware/third_party/nofrendo/README.ap30.md) · [Nofrendo licence texts](../firmware/third_party/nofrendo/) · [emu2413 MIT notice](../firmware/third_party/emu2413/LICENSE) |
| **Fonts and other libraries** | [Montserrat OFL](../firmware/third_party/montserrat/OFL.txt) · [Fusion Pixel OFL](../firmware/third_party/fusion-pixel-12px/OFL.txt) · [Vendor manifest](../firmware/third_party/vendor.toml) |

HIDIZS AP30 Music Boy, Game Boy, Game Boy Color, Game Gear, Famicom, and NES are used to identify the hardware and supported systems.

## 日本語

[日本語README](../README.ja.md)

plumOS-AP30独自部分のうち、`SPDX-License-Identifier: MIT` と明示した箇所には[MITライセンス](../LICENSE-MIT)を適用します。英語・日本語のREADMEや各マニュアル、サンプル用アートワークと画面キャプチャの独自部分、共通エミュメニュー、カートリッジセーブ、手動ステート保存、ROM選択用の独立モジュールと一部のビルド・診断ツールが対象です。ソースファイルの一覧は上の表にあります。

ファームウェア全体には、ベースのalternateAP30firmwareと同じく[GPL-3.0-or-later](../LICENSE)が適用されます。移植元や外部ライブラリ、画面に使うフォントには、それぞれの著作権表記とライセンスが適用されます。[ソースの来歴](PROVENANCE.md)と上の一覧から各ライセンスを確認できます。
