<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# Install, update, and recover

[Project README](../README.md) · [日本語](install.ja.md) · [User manual](user-guide.md)

> Firmware installation writes to the internal storage of the **HIDIZS AP30 Music Boy**. A failed write, power loss, or hardware mismatch can stop the player from booting. Use the device’s own stock backup to recover. Testing includes an AP30 that was updated to stock V1.8.3 before installation. Other revisions may behave differently.

[Prepare](#prepare) · [Enter the loader](#loader) · [Back up stock](#backup) · [Install or update](#flash) · [Recover](#recovery)

<a id="prepare"></a>
## Prepare

- Get the release IMG or build `pack_player.img` from the [repository instructions](../README.md#build-and-simulator). For the steps below, put the file at the repository root and use its filename in the commands.
- Use a USB-C data cable and a sufficiently charged device. Disconnect any other Rockchip device in loader mode before running the tools.
- The host tools need Python 3.11 or later, `uv`, and libusb. On Linux, install the supplied device permissions once, then reconnect the AP30. On macOS, if you use Homebrew, libusb is available with `brew install libusb`.

```bash
sudo cp tools/70-ap30-rockusb.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
```

For the distributed `plumOS-AP30-v0.1.0.img`, the SHA-256 is `0c7f5df242e9f336d472a63701ba1a4fc43eae6f51dc1193c98ceaa710bdb078`. Run `shasum -a 256 plumOS-AP30-v0.1.0.img` on macOS or `sha256sum plumOS-AP30-v0.1.0.img` on Linux and compare the result. A local build can have a different digest.

<a id="loader"></a>
## Enter the USB loader

**If plumOS-AP30 starts**, connect the cable and choose **Settings → Loader mode**.

![USB disk and Loader mode are the final two rows in Settings](img/plumos-v0.1/settings-tools.png)

**From stock firmware or a player that hangs at startup**, use the hardware sequence:

1. Unplug the USB cable.
2. Hold the dial down for 15 seconds to power the device fully off.
3. Hold **D-pad Right** while plugging the USB cable back in.
4. Keep holding **Right** for about three seconds, then release it.

The display stays black in loader mode. Check the connection from the repository root:

```bash
cd tools
uv run rockusb.py info
```

The documented hardware reports Rockusb loader `2207:262d`, `EMMC`, **983,040 sectors**, and chip ID `262C`. The tool should be able to read LBA 0. If these checks fail or the identifiers differ, stop before issuing a write command. Try reconnecting with a data cable, a different hub or a direct connection, then enter the loader again and rerun `info`.

<a id="backup"></a>
## Back up the stock firmware before the first install

While the player is still running its original firmware from the firmware slots, make a backup in loader mode:

```bash
mkdir -p ../work/backup
backup=../work/backup/ap30_emmc_loader_lba0_full.bin
test ! -e "$backup" && uv run rockusb.py dump "$backup" --sectors 974848
```

This reads the first 974,848 loader-visible sectors, about 476 MiB, and can take several minutes. The command skips the dump if the destination already exists. Move an interrupted dump aside and obtain both files before flashing. Keep `work/backup/ap30_emmc_loader_lba0_full.bin` and its adjacent `.sha256` file together, and copy both somewhere safe. The backup contains the device’s firmware slots and data, so keep it private. The first 4 MiB of physical storage, which hold the loader area, are outside the loader’s exposed address range. The write guard requires the recorded backup and checks its digest before flashing or restoring.

For later updates, keep using your original stock backup. Its `.sha256` file belongs with that same dump.

<a id="flash"></a>
## Apply the IMG

Run these commands from `tools/` and check each result before continuing. For `pack_player.img` from a local build, use `../build/fw/pack_player.img` as the image path.

```bash
uv run rockusb.py flash fw1 ../plumOS-AP30-v0.1.0.img --dry-run
uv run rockusb.py flash fw1 ../plumOS-AP30-v0.1.0.img
uv run rockusb.py verify fw1 ../plumOS-AP30-v0.1.0.img
uv run rockusb.py reset
```

The dry run checks the image and backup. Flashing writes the primary firmware slot, `fw1`, and checks the chunks as it goes. The separate verification compares the image against the target slot. The secondary slot, stock settings and file storage are outside this write. Keep the cable connected until verification finishes and the loader has been reset.

When Home appears, open **Settings → Version** and verify **0.1.0**. On the first start, use **Settings → Rebuild the library** to index any music already on the device.

<a id="recovery"></a>
## Restore the original firmware

Use the [hardware loader sequence](#loader), then verify you have the original stock backup and matching digest file at the path above. From `tools/`, run:

```bash
uv run rockusb.py restore fw1 --dry-run
uv run rockusb.py restore fw1
uv run rockusb.py reset
```

The restore command copies the primary firmware slot from your own backup. Check that the stock firmware boots after the reset. For a CFW update that simply failed to start, the same loader can also write a known working release using the [IMG steps above](#flash).

The stock loader can fall back to its secondary slot for an invalid image header. A firmware that begins executing and then hangs can still look valid to the loader, so use the hardware sequence for recovery. Recovery with these tools depends on the USB loader responding. A device that remains absent after repeating the sequence with a working cable and USB port is outside this recovery procedure.
