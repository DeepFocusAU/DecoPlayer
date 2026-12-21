# DecoPlayer

An underwater MP3 player for long decompression stops. The electronics sit in a sealed pressure housing with a 2" colour screen, two piezo push buttons that work through the case, and a separate sealed speaker pod on a cable gland. Music goes onto the card over WiFi from a phone or PC, so the housing never has to be opened.

<p align="center">
  <img src="docs/images/now-playing.jpg" width="49%" alt="DecoPlayer in its housing, playing a track">
  <img src="docs/images/speaker-pod.jpg" width="49%" alt="Sealed speaker pod with cable gland">
</p>
<p align="center">
  <img src="docs/images/wifi-transfer.jpg" width="49%" alt="WiFi file transfer screen on the player">
  <img src="docs/images/web-upload.jpg" width="49%" alt="Upload page in a web browser">
</p>

*Top: Now Playing screen, and the sealed speaker pod. Bottom: WiFi file transfer screen, and the upload page it serves to a phone or PC.*

## Features

* Plays MP3s from microSD in order, with resume, previous/next, volume and 1x / 2x / 3x playback speed.
* Two-button interface (MOVE and SELECT) designed for gloves and piezo switches.
* Battery gauge, screen timeout and deep sleep to stretch one 18650 cell.
* WiFi file transfer: a built-in web page to upload, download and delete MP3s, on your home network or the player's own hotspot.
* Firmware updates over WiFi (OTA), so the housing stays sealed.

## Hardware

* **MCU:** WEMOS LOLIN D32 Pro V2.0.0 (ESP32-WROVER, 16 MB flash, PSRAM, onboard microSD and LiPo charger)
* **Display:** GMT020-02, 2.0" ST7789V 240x320 TFT
* **Audio:** I2S DAC / amplifier (MAX98357A, PCM5102A or similar) driving the speaker pod
* **Buttons:** two piezo pulse switches (MOVE, SELECT)
* **Power:** one 18650 Li-ion cell
* **Bezel:** 3D-printable display bezel in `bezel-renders/` (`DecoPlayer-Bezel.3mf`)
* **Speaker pod:** 3D model and STEP file in [`uw-headphone/`](uw-headphone/README.md). Its speaker hole pattern was inspired by the iDive300 speaker

## Building

PlatformIO project (Arduino framework, `espressif32@6.9.0`).

1. Copy `secrets.example.ini` to `secrets.ini` and fill in your values. `secrets.ini` is git-ignored and holds the optional default WiFi network, the OTA update password and the board addresses.
2. Build and flash by USB: `pio run -t upload`
3. Serial monitor: `pio device monitor`

Hardware test sketches live in `tools/` (`sdtest`, `tfttest`, `tonetest` environments in `platformio.ini`).

## Wiring (all pins in `src/config.h`)

| Function            | GPIO | Notes                                          |
|---------------------|------|------------------------------------------------|
| TFT SCK / MOSI      | 18 / 23 | Shared with the onboard microSD             |
| TFT CS / DC / RST   | 27 / 14 / 33 | CS and DC swapped vs. the LOLIN TFT-port labels |
| TFT BLK (backlight) | 32   | PWM. Add a transistor if the backlight draws >20 mA |
| microSD CS          | 4    | Onboard slot                                   |
| I2S BCLK / LRCK / DIN | 13 / 15 / 22 | MAX98357A, PCM5102A, etc.            |
| Button MOVE         | 26   | Active-low pulse, internal pull-up             |
| Button SELECT       | 25   | Active-low pulse; also wakes from sleep        |
| Battery sense       | 35   | Onboard 100k/100k divider (JST battery input)  |

If your piezo switches give an active-high pulse, set `BTN_ACTIVE_LOW = false`.

## Using it

Two buttons, one rule everywhere: **MOVE** moves the yellow highlight, **SELECT** activates it.

Now Playing control bar: `VOL-  VOL+  PREV  PLAY/STOP  NEXT  SPEED  FILES  SETTINGS`

* The highlight returns to PLAY/STOP after 15 s, so a single SELECT always plays or stops.
* PREV restarts the track if more than 3 s in, otherwise goes to the previous track.
* SPEED cycles 1x, 2x, 3x. Pitch rises with speed.
* STOP keeps the position. PLAY resumes.
* Tracks play in order and wrap around to the first.
* While the screen is off, the first press only wakes it.
* The player sleeps after 10 min with no playback and no input. Press SELECT to wake.

## Loading files (WiFi file transfer)

Settings → **WiFi file transfer**. WiFi is off at all other times to save power. Playback stops while it's on, and pressing SELECT turns WiFi off and rescans the card.

The page lets you upload MP3s (several at once, with progress), delete files, and change the WiFi settings. It works on phones and PCs, with no app needed.

* **Home network** (default): the player joins your WiFi by DHCP. On a PC or phone on the same network, open the URL shown on the player's screen (for example `http://192.168.1.57`, or `http://decoplayer.local`).
* **Hotspot**: choose *WiFi: Hotspot* in Settings. On your phone, join `DecoPlayer-XXXX` (password `decoplayer`), then open `http://192.168.4.1`. This works anywhere, with no router needed.
* If the home network can't be joined within 15 s, the player starts its hotspot instead.
* Home network name and password are set on the page (*WiFi settings*) and apply next time transfer starts.
* Only `.mp3` files can be uploaded. They go in the card root folder; subfolders are ignored.
* Speed is about 300 KB/s with a good signal, so a 5 MB song takes about 17 s. The transfer screen and web page show the signal: below about -75 dBm ("weak") uploads slow to a crawl and can stall. Move the player closer to the router, or use hotspot mode with the phone next to the player.
* A stalled upload is aborted after 15 s without progress and retried twice. Unfinished `.part` files are removed the next time transfer starts.
* Anyone on the same WiFi network can open the page while transfer is on. Turn it off when finished.

## SD card

* Format **FAT32**. For cards over 32 GB use Rufus (*Non bootable, MBR, Large FAT32, 32 KB clusters*). Windows and SD Formatter use exFAT on these, which the player can't read.
* Some cards are unreliable in the SPI mode the player uses even though they work in a PC. If the log shows `GO_IDLE_STATE failed` or `Check status failed`, try another card (SanDisk works well).
* With no readable card the player retries three times, then starts with an empty library so WiFi transfer and firmware updates still work.

## Firmware updates over WiFi

1. On the player open **Settings > WiFi file transfer** (home network mode).
2. From VS Code / a terminal:
   * bench board: `pio run -e ota -t upload`
   * prototype board: `pio run -e ota_proto -t upload`
   * any other address: `pio run -e ota -t upload --upload-port 192.168.1.x`
3. The player shows progress, verifies the image and restarts. A failed update leaves the old firmware in place.

Board addresses (`ota_host`, `ota_host_proto`) and the update password are in `secrets.ini`. Reserve the addresses in the router (DHCP reservation) so they don't change.
