<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# 導入・更新・復旧

[日本語README](../README.ja.md) · [English](install.md) · [利用マニュアル](user-guide.ja.md)

> ファームウェアの適用では **HIDIZS AP30 Music Boy** の内部ストレージを書き換えます。書き込みの失敗、電源断、ハードウェアの違いによって起動できなくなる場合があります。復旧にはその個体の純正バックアップを使います。純正V1.8.3へ更新したAP30で動作を確認しています。ほかのリビジョンでは挙動が異なる場合があります。

[準備](#prepare) · [ローダーに入る](#loader) · [純正バックアップ](#backup) · [導入・更新](#flash) · [復旧](#recovery)

<a id="prepare"></a>
## 準備

- リリースのIMGを用意するか、[ビルド手順](../README.md#build-and-simulator)で `pack_player.img` を作成します。以下の例ではリポジトリの最上位にリリースIMGを置きます。
- 本体を十分に充電し、USB-Cデータケーブルを使います。別のRockchip機器がローダーモードで接続されている場合は外します。
- ホストツールにはPython 3.11以降、`uv`、libusbが必要です。Linuxでは初回に下記のUSBアクセス設定を行い、AP30を接続し直します。macOSでHomebrewを使っている場合、libusbは `brew install libusb` で導入できます。

```bash
sudo cp tools/70-ap30-rockusb.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
```

配布用の `plumOS-AP30-v0.1.0.img` のSHA-256は `0c7f5df242e9f336d472a63701ba1a4fc43eae6f51dc1193c98ceaa710bdb078` です。macOSでは `shasum -a 256 plumOS-AP30-v0.1.0.img`、Linuxでは `sha256sum plumOS-AP30-v0.1.0.img` で比較できます。ローカルでビルドしたIMGの値は異なる場合があります。

<a id="loader"></a>
## USBローダーに入る

**plumOS-AP30が起動する場合**は、USB接続後に **Settings → Loader mode** を選びます。

![Settingsの最終2項目にUSB diskとLoader modeが表示されている](img/plumos-v0.1/settings-tools.png)

**純正ファームウェアから導入する場合や、電源を入れても途中で止まる場合**は、ボタン操作で入ります。

1. USBケーブルを外します。
2. ダイヤルを15秒間押し続け、本体の電源を完全に切ります。
3. 十字キーの **右** を押したままUSBを接続します。
4. 右を押したまま約3秒待ってから離します。

ローダーモード中は画面が黒くなります。リポジトリの最上位から次のコマンドを実行し、パソコン側で接続を確認します。

```bash
cd tools
uv run rockusb.py info
```

確認済みの構成ではRockusbローダー `2207:262d`、`EMMC`、**983,040セクター**、チップID `262C` が表示され、LBA 0を読み取れます。識別値が異なる場合や読み取りに失敗した場合は、書き込みへ進まないでください。データ転送用ケーブル、別のUSBハブ、または直接接続を試してローダーに入り直し、再度 `info` を確認します。

<a id="backup"></a>
## 初回の書き込み前に純正ファームウェアをバックアップする

ファームウェアスロットに純正FWが入っているうちに、ローダーモードでバックアップを作成します。

```bash
mkdir -p ../work/backup
backup=../work/backup/ap30_emmc_loader_lba0_full.bin
test ! -e "$backup" && uv run rockusb.py dump "$backup" --sectors 974848
```

ローダーが公開している範囲を先頭から974,848セクター（約476 MiB）読み取ります。数分かかる場合があります。既存のダンプがある場合は上書きせず停止します。中断したダンプは退避し、両ファイルが揃うまで書き込みへ進まないでください。リポジトリ内の `work/backup/ap30_emmc_loader_lba0_full.bin` と隣に生成される `.sha256` の両方を保管し、別の場所にもコピーしてください。バックアップにはこの個体のファームウェアスロットやデータが含まれます。ローダー領域を含む物理ストレージ先頭の4 MiBは、ローダーから公開される範囲の外です。書き込み・復元時にツールはバックアップの存在とハッシュを確認します。

次のリリースへ更新するときも、最初に取得した純正バックアップと、そのダンプに対応する `.sha256` を使います。

<a id="flash"></a>
## IMGを適用する

`tools/` で下記を上から順に実行し、各操作が成功したことを確認してから進みます。自分でビルドした場合のIMGパスは `../build/fw/pack_player.img` です。

```bash
uv run rockusb.py flash fw1 ../plumOS-AP30-v0.1.0.img --dry-run
uv run rockusb.py flash fw1 ../plumOS-AP30-v0.1.0.img
uv run rockusb.py verify fw1 ../plumOS-AP30-v0.1.0.img
uv run rockusb.py reset
```

ドライランでIMGとバックアップを確認します。書き込み先は主スロット `fw1` です。書き込みながら各ブロックを読み戻し、その後の `verify` でIMGとスロットを比較します。予備スロット、純正設定、ファイル領域はこの書き込み範囲の外です。検証が完了し、ローダーをリセットするまではケーブルを接続したままにしてください。

ホームが表示されたら、**Settings → Version** で **0.1.0** を確認します。初回は **Settings → Rebuild the library** で既存の曲を登録します。

<a id="recovery"></a>
## 純正ファームウェアへ戻す

[ボタン操作でローダーに入り](#loader)、上記の場所に、その個体の純正バックアップと対応するハッシュファイルがあることを確認します。`tools/` から実行します。

```bash
uv run rockusb.py restore fw1 --dry-run
uv run rockusb.py restore fw1
uv run rockusb.py reset
```

この操作で主スロットを純正バックアップから戻します。リセット後に純正ファームウェアが起動することを確認します。CFWの更新後に起動できなくなった場合は、[IMGの適用手順](#flash)で動作確認済みの版を書き込むこともできます。

純正ローダーはIMGのヘッダーが無効なとき、予備スロットから起動を試みることがあります。ヘッダーが有効で実行途中に停止する場合は、ボタン操作でローダーに入って復旧します。この手順での復旧にはUSBローダーの応答が必要です。正常なケーブルとポートで再試行しても認識されない場合は、この手順の対象外です。
