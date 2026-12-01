<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# plumOS-AP30 user manual

[Project README](../README.md) · [日本語](user-guide.ja.md) · [Install, update, and recover](install.md)

For firmware **0.1.0**. Screenshots come from the firmware’s UI simulator and game-menu renderer, using sample media. On-screen labels below match the English interface.

[Home and controls](#home) · [USB file transfer](#transfer) · [Music](#music) · [Games and saves](#games) · [Bluetooth](#bluetooth) · [Equaliser](#equaliser) · [Settings](#settings) · [Troubleshooting](#troubleshooting)

<a id="home"></a>
## Home and controls

| Home | A jumps into the selected menu |
| --- | --- |
| ![Pixel character standing under the Music block](img/plumos-v0.1/home.png) | ![Pixel character in mid-air beneath Music](img/plumos-v0.1/jump.png) |

Press the dial to wake the player, then use **Left / Right** to walk beneath a block. Press **A** and wait for the jump animation to finish. Press **B** from a submenu to go back. On Home, **B** cancels a jump in progress.

| Block | Opens |
| --- | --- |
| **Music** | Library, favourites, shuffle, and directory browsing. On the Music block itself, **Select** is a shortcut to shuffle. |
| **Games** | The `ROMS` folder on the microSD card. |
| **Bluetooth** | Bluetooth audio controls and connection status. |
| **Equaliser** | Sound presets and a 10-band custom curve. |
| **Settings** | Music browsing, display, themes, diagnostics, and USB modes. |

| Control | Standard use |
| --- | --- |
| **D-pad** | Up / Down select a row. Left / Right jump by initial in lists that show a letter index, or change the highlighted value in Settings. |
| **A** and **B** | A opens or confirms. B returns to the previous page or parent folder. |
| **Start** | Opens Now playing from normal menu pages. In Now playing it changes the play order. In Equaliser it toggles playback while browsing presets. |
| **Select** | Its action depends on the page. Look at the footer for the shortcut. |
| **Turn the dial** | Adjusts volume. |
| **Tap the dial** | Locks or unlocks the screen in the player UI. During a game it opens or closes the pause menu. |
| **Hold the dial** | Powers off the player from its main UI after about 1.5 seconds. |

<a id="transfer"></a>
## Copy music and games over USB

1. Connect the AP30 to your computer with a USB data cable.
2. Open **Settings → USB disk**. The internal storage and an inserted card appear as separate volumes if both are available.
3. Copy music to either volume. A folder such as `Music` is convenient. Copy game files to `ROMS` at the root of the microSD card.
4. Eject both mounted volumes on the computer. If the AP30 still shows the USB screen, press the dial to return.
5. After the AP30 receives disk writes in this mode, it rebuilds the music library. If you added songs using a separate card reader, use **Settings → Rebuild the library** on the player.

**USB disk** is for copying files. **Loader mode** presents a firmware maintenance connection with a black screen. Use the [installation guide](install.md) when applying an IMG.

<a id="music"></a>
## Music

![Music menu showing Artists, Favourites, Shuffle all, and Directory](img/plumos-v0.1/music.png)

| Menu row | What it does |
| --- | --- |
| **Artists**, **Albums**, **Songs**, or **Genres** | The first row follows **Settings → Browse music by**. Open an artist or genre to narrow the library, an album to see its tracks, or **Songs** to browse all indexed tracks. |
| **Favourites** | Browse and play tracks marked with **Select** in Now playing. Press **Select** again on the same track to remove the mark. |
| **Shuffle all** | Starts a shuffled queue from the indexed library and sets the play order to **Shuffle**. |
| **Directory** | Browse actual folders on either storage volume. With **Browse music by → Folders**, this row moves to the top. |

### Browse by tag

| Artists | An artist’s albums and songs |
| --- | --- |
| ![Artists page with a letter index and demo artists](img/plumos-v0.1/artists.png) | ![Album and track lists for the selected artist](img/plumos-v0.1/albums.png) |

Use **Up / Down** to highlight an artist and **Left / Right** to jump by initial. **Select** shuffles the highlighted artist’s tracks. Press **A** to open the highlighted artist. In the split view, **Up / Down** changes the album and **Left / Right** changes the highlighted song. Press **A** to start at that song or **Select** to play from the start of the album. Use **B** to back out.

### Browse by directory

| Choose storage | Choose a track within a folder |
| --- | --- |
| ![Directory browser showing Internal memory and Card](img/plumos-v0.1/volumes.png) | ![Track files inside the Orbit folder on the microSD card](img/plumos-v0.1/directory.png) |

Open **Music → Directory → Card → Music**, for example, then open any nested folder with **A**. **B** returns one level at a time. The volume called **Internal memory** is the storage inside the player. **Card** is the inserted microSD.

Pressing **A** on a track queues the indexed music files directly inside that folder, in the displayed filename order, starting from that track. The current play order still applies. To play a subfolder, enter it and start a track there. When a song appears under Albums but you cannot find its path, check both volumes. The library scans music across the internal storage and the card, including supported audio files outside `Music`.

### Now playing

![Now playing with demo artwork, track metadata, and a playback progress bar](img/plumos-v0.1/playing.png)

| Control | Action |
| --- | --- |
| **A** | Pause or resume. |
| **Left / Right** | Previous or next track. |
| **Up / Down** | Seek forward or back by 10 seconds when the track supports seeking. |
| **Select** | Toggle the favourite mark. The heart shows the current state. |
| **Start** | Cycle **In order**, **Shuffle**, **Repeat**, and **Repeat one**. |
| **B** | Return to the previous screen while playback continues. |

The screen shows the title, artist, album, playback time, codec, sample rate, and bit depth when available. An embedded JPEG supplies cover art. Audio formats include FLAC, MP3, AAC and ALAC in M4A, Ogg Vorbis, Opus, WAV, AIFF, Musepack, and WavPack, with rates up to 192 kHz depending on the format and output. PNG covers, lyrics, imported playlists, and USB audio input are outside this release.

<a id="games"></a>
## Games

| ROM browser | Pause menu shared by all three emulators |
| --- | --- |
| ![Games shows GG and NES folders and sample GB and GBC filenames](img/plumos-v0.1/games.png) | ![Game Gear pause menu with save, load, restart, and exit commands](img/plumos-v0.1/pause.png) |

Put your own uncompressed cartridge files on the microSD card. Open **Games**, highlight a file, and press **A**. The game browser displays supported Japanese filename characters.

| System | File and folder | Controls and compatibility |
| --- | --- | --- |
| **Game Boy / Game Boy Color** | `.gb` or `.gbc` in `/ROMS` | D-pad, A, B, Start, Select. Offers Fit, Fill, and 1:1. |
| **Game Gear** | `.gg` in `/ROMS` or `/ROMS/GG` | D-pad, **B = 1**, **A = 2**, Start. Native Game Gear cartridges up to 512 KiB. Fit only. |
| **Famicom / NES** | `.nes` in `/ROMS` or `/ROMS/NES` | D-pad, A, B, Start, Select. NTSC cartridge emulation, with 88 registered mapper IDs. Fit only. Mapper registration does not guarantee every board variant or ROM fits and works. [Mapper list and expansion audio details](../firmware/third_party/nofrendo/README.ap30.md) |

**Fit** uses a centred 240 × 216 image for GB/GBC and a 266 × 240 image for Game Gear. FC/NES uses a 296 × 222 image and trims the top and bottom overscan rows. GB/GBC also offers **Fill**, which stretches to the panel, and **1:1**, which displays the native 160 × 144 pixels. The AP30 reads the D-pad and face keys through a shared ADC input. Two simultaneous presses may register as a single key, so games that require a direction held with A or B can be difficult to control.

### Pause menu and saving

Tap the dial during play. Use **Up / Down** to choose an item, **A** to select it, and **B** or another dial tap to resume. Read the status line after a save.

| Item | Effect |
| --- | --- |
| **Back to the game** | Resume where you paused. |
| **Picture** | Cycle **Fit**, **Fill**, and **1:1** for GB/GBC. GG and FC/NES show **Fit** as a fixed setting. |
| **Save now** | Writes the cartridge save when the game has save RAM. Use the game’s own save function first when it has one. GB/GBC also writes its automatic resume point here. |
| **Save State** | Capture the emulator’s current position, including mid-game progress. Each ROM has one user-visible manual snapshot. A new successful save replaces it. |
| **Load State** | Restore that ROM’s manual snapshot. Press **A** again to confirm. The current run returns to the saved position. |
| **Start again** | Restart the cartridge from its boot screen. Press **A** again to confirm. Previously saved manual snapshots remain available. |
| **Leave the game** | Return to the game list and run the emulator’s normal save handling. If a save error is shown, use **B** to go back and check the card before leaving. |

**Cartridge saves** store data written by the game. GB/GBC writes a `.sav` file alongside the ROM when applicable and a separate `.state` file for auto-resume. GB/GBC can write automatically after game save RAM becomes idle and when leaving normally. GG and FC/NES write supported cartridge saves under `/ROMS` on the card, with filenames starting with `GG` or `FC`, and handle pending data when restarting or leaving normally. Use **Save now** if you want to check that the write succeeded immediately.

**Manual save states** use separate files under `/ROMS` on the card. The filenames start with `GBS`, `GGS`, or `FCS`. Back up the ROM and both files of each save pair before moving data. A different ROM dump or firmware with a changed emulator core can invalidate the snapshot. Use cartridge saves for longer-term backups and keep the microSD inserted until you leave the game.

<a id="bluetooth"></a>
## Bluetooth headphones

![Bluetooth screen showing the switch-on control and connection state](img/plumos-v0.1/bluetooth.png)

1. Open **Bluetooth**. Press **Select** to turn Bluetooth on, or select **Switch on** and press **A**.
2. Put your headphones or speaker in pairing mode. Use **Left / Right** to highlight **Search** and press **A**. **Stop** ends a search.
3. Use **Down** to reach the devices, select one with **Up / Down**, then press **A** to connect. Start or resume a song once connected.
4. Use **Connect** for the last device, **Disconnect** to end a connection, **Cancel** during connection, or **Forget it** to remove the saved last device. If auto-reconnect is active, give it a moment on startup. Press **Select** to turn Bluetooth off.

The player can use a paired device’s play, pause, and skip buttons. Unplug wired headphones when listening over Bluetooth because the jack takes priority. To inspect connection messages, press **Up** from the action tiles, then **A** on the log icon. **B** returns to the Bluetooth page.

<a id="equaliser"></a>
## Equaliser

![Equaliser showing a frequency response graph and the selected preset](img/plumos-v0.1/equaliser.png)

Use **Left / Right** to browse the presets and watch their response curves. **Off** bypasses equalisation. To make your own curve, choose **My own**, then press **A**. Use **Left / Right** to select one of the ten bands and **Up / Down** to change its gain from −12 to +12 dB. Press **A** or **B** to finish editing. The settings take effect as you change them. Press **B** again to leave the page.

| Preset | Effect |
| --- | --- |
| **Off** | Bypass the equaliser. |
| **Bass** / **More bass** | Boost the low frequencies, with the second preset applying a stronger boost. |
| **Treble** | Boost the high frequencies. |
| **Bass and treble** | Boost both ends, with a modest reduction near the middle. |
| **Voice** | Emphasise the vocal range and reduce the low and very high frequencies. |
| **Soft** | Reduce upper-mid and high frequencies. |
| **Car** | Boost low and high frequencies and reduce some lower mids. |
| **My own** | Adjust the ten bands from 31 Hz to 16 kHz. |

<a id="settings"></a>
## Settings

| Music and display | Diagnostics, firmware version, and USB |
| --- | --- |
| ![Settings with Browse music by, Play order, Screen off after, and Game picture](img/plumos-v0.1/settings.png) | ![Lower Settings rows with Diagnostics, Version, USB disk, and Loader mode](img/plumos-v0.1/settings-tools.png) |

Choose a row with **Up / Down**. For a value, use **Left / Right** or press **A** to cycle forward. **Select** returns the highlighted value to what it was when you opened Settings. For an action, press **A**.

| Item | Details |
| --- | --- |
| **Browse music by** | Chooses the first Music row. Options are **Artists**, **Albums**, **Songs**, **Genres**, and **Folders**. |
| **Play order** | **In order** plays the queue once. **Shuffle** mixes its order. **Repeat** loops the queue. **Repeat one** loops the current track. |
| **Screen off after** | Use **15 s**, **30 s**, **1 min**, **5 min**, or **Never**. Playback can continue with the screen off. A button wakes it after an idle timeout. Use the dial to unlock after locking it manually. |
| **Game picture** | Sets **Fit**, **Fill**, or **1:1** for GB/GBC. GG and FC/NES run in Fit. |
| **Theme** | Changes submenu colours, icons, and row layout. **Night signs** uses a navy palette, **Brick board** emphasises the selected row, and **Workshop** adds a detail pane. |
| **Rebuild the library** | Rescans both volumes for music and builds the searchable index. Use it after changing files with a separate card reader or if a previously copied track is missing. The row shows the current song count. |
| **Diagnostics** | Shows the recognized key and raw ADC value, dial inputs, battery and charging state, card status, jack detection, processor clock, display DMA, and boot slot. Hold **B** for about one second to return. |
| **Version** | Displays the firmware version. It reads **0.1.0** on this release. The screenshot shows the simulator’s value. |
| **USB disk** | Mounts storage on the connected computer for file transfer. Eject the volumes before returning. |
| **Loader mode** | Restarts into the Rockchip firmware loader. Connect USB before selecting it. A black screen is expected until the computer resets the loader or you power the unit off. |

| Night signs | Brick board | Workshop |
| --- | --- | --- |
| ![Settings in the navy Night signs theme](img/plumos-v0.1/theme-night.png) | ![Settings in Brick board with an enlarged highlighted row](img/plumos-v0.1/theme-brick.png) | ![Settings in Workshop with a right-side detail pane](img/plumos-v0.1/theme-workshop.png) |

<a id="troubleshooting"></a>
## Troubleshooting

| Symptom | What to check |
| --- | --- |
| **No card** or **No /ROMS folder on the card** | Confirm the card is seated and that `ROMS` is at its root. Use the supported extensions and folder names above. |
| Music is missing | Check **Directory** on both volumes and try rebuilding the library. Verify the file plays in its original format and includes supported tags where needed. |
| The cover is missing | Check that the image is embedded in the audio file as a JPEG. |
| The game or save cannot be opened | Confirm the ROM format, card readability, and whether a state was created for the same ROM and emulator build. Use a writable card with free space for saves. |
| A or B disappears while holding a direction | In **Diagnostics**, compare the raw ADC reading for the direction alone and the combination. If both readings are the same, the firmware receives the same input in both cases. |
| USB storage does not mount | Choose **USB disk**, use a known data cable, and reconnect. The two volumes can have similar labels, so check their sizes and folders before copying. |
| Screen stays black | Tap the dial to wake a sleeping screen. If you just selected **Loader mode**, check for the device on the computer. For a boot problem, use the [hardware loader sequence and recovery steps](install.md#recovery). |
