<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# plumOS-AP30

[English](README.md)

plumOS-AP30は、**HIDIZS AP30 Music Boy**向けのコミュニティ製ファームウェアです。音楽再生機能とGB／GBC、ゲームギア、ファミコン／NESのエミュレーターを備えています。ホームではドット絵のキャラクターを左右に動かし、ブロックの下でAを押すとジャンプしてメニューを開きます。

![Music、Games、Bluetooth、Equaliser、Settingsのブロックが並ぶホーム画面](docs/img/plumos-v0.1/home.png)

| ガイド | 内容 |
| --- | --- |
| [利用マニュアル](docs/user-guide.ja.md) | 基本操作、音楽、ゲームのセーブ、Bluetooth、イコライザー、USB転送、設定の全項目を画面付きで解説 |
| [導入・更新・復旧](docs/install.ja.md) | 純正ファームウェアのバックアップ、IMGの適用、ローダー経由での純正復旧 |
| [ライセンスとクレジット](docs/licensing.md#日本語) | MITで提供する独自部分、ベースのファームウェア、サードパーティー部品の扱い |

## リリース 0.1.0

[v0.1.0 のIMGとSHA-256をダウンロード](https://github.com/game-de-it/plumOS-AP30/releases/tag/v0.1.0)

- アーティスト、アルバム、曲、ジャンル、ディレクトリから音楽を選べます。フォルダー内再生、ライブラリ全体のシャッフル、お気に入り、埋め込みJPEGのカバーアートに対応します。
- microSDからGB、GBC、GG、FC／NESのゲームを起動できます。ダイヤル短押しの共通メニューで、ゲーム内セーブの保存と別枠のステートセーブが使えます。FC／NESコアは[88種類のマッパー番号](firmware/third_party/nofrendo/README.ap30.md)を登録しています。
- サブメニューのレイアウトと配色は **Night signs**、**Brick board**、**Workshop** の3種類から選べます。ホームは共通のドット絵レイアウトです。

> ファームウェアの適用では本体の内部ストレージを書き換えます。動作確認は純正V1.8.3へ更新した個体を含む限られた実機で行っています。書き込みの中断やハードウェアの違いによって起動できなくなる場合があります。試す前に純正状態のバックアップを作成し、[導入ガイド](docs/install.ja.md)に沿って作業してください。

## 開発とライセンス

ビルド、シミュレーター、ソース構成は[主版README](README.md#build-and-simulator)を参照してください。

ベースは **alternateAP30firmware** です。その一部は **echo-mini-newfw** から移植されています。組み合わせたファームウェアはGPL-3.0-or-laterに従い、明示したplumOS-AP30独自部分はMITで提供します。[ライセンスとクレジット](docs/licensing.md#日本語)
