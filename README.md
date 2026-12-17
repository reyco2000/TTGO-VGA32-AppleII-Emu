# TTGO-VGA32 APPLE II+ IIe Emulator

**A whole Apple II on a board that fits in your hand.** Plug a VGA monitor and a PS/2 keyboard into a [LilyGO TTGO VGA32](https://lilygo.cc/en-us/products/fabgl-vga32?_pos=1&_sid=4c095f59b&_ss=r), switch it on, and the `]` prompt is waiting for you. No PC, no operating system, no emulator window: just an ESP32 being an Apple ][+ or an Apple //e.

Fill an SD card with your favourite disks and pick up where you left off in the eighties: boot DOS 3.3, print a banner in *The Print Shop*, dodge barrels in *Donkey Kong*, or write that Applesoft program you never finished.

**[Download](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases)** · **[Get started](#build--flash)** · **[Manual](docs/USAGE.md)** · **[Changelog](CHANGELOG.md)** · **[How it works](docs/ARCHITECTURE.md)**

<p align="center"><img src="pictures/supervisor-tiles-menu.png" width="560" alt="The F1 supervisor menu over the paused Apple screen"></p>

## Features

**Two Apples in one**
- **Apple ][+**: 6502, 48K plus a 16K Language Card. Its ROMs are built in, so it boots straight out of the box.
- **Apple //e (enhanced)**: 65C02, 128K, 80-column text, lowercase and MouseText. [Bring your own ROMs](#rom-files).
- Both CPU cores pass Klaus Dormann's functional test suites.

**It feels like the real thing**
- A real Apple II's 60 frames a second, every frame drawn, with the speaker at its true pitch.
- In a hurry? **F4** switches to MAX, about 3.5 times real speed. Disks always load flat out.
- Text, lores and hires in 16 colours on a plain VGA monitor.

**Disks, the way you remember them**
- Two Disk II drives for `.dsk`, `.do`, `.po` and `.nib` images, plus a ProDOS hard disk up to 32 MB (`.hdv`, `.2mg`, `.po`).
- What you save is written back to the SD card, so keep copies of images you care about.
- Swap disks in the middle of a game: mounting never resets the machine.

**Everything one key away**
- **F1** pauses the Apple and opens a tiled menu for disks, setup and reset, with an SD card browser that walks your folders.
- US, Latin American and Brazilian ABNT2 keyboard layouts.

**Plug things in**
- **Joystick**: use a PS/2 mouse, or just the arrow keys.
- **Super Serial Card**: talk to a terminal over the USB cable, or "print" listings to a file on the SD card.
- **[ESP32_Bootloader](https://github.com/ESP-WORKS/ESP32_Bootloader)**: keep it on one SD card next to your other emulators.

Not there yet: double hi-res is written but not verified on screen, and `.woz` images are not supported.

## Screenshots

Pixel-exact captures, read back from the ESP32's framebuffer.

<table>
<tr>
<td width="50%"><img src="pictures/prodos33.png" width="400" alt="Apple II ProDOS boot screen"><br><sub>Apple II with a ProDOS disk mounted.</sub></td>
<td width="50%"><img src="pictures/v030-iie-80col.png" width="400" alt="Apple //e 80-column text"><br><sub>//e after <code>PR#3</code>: 80 columns, upper and lower case, and a line of MouseText.</sub></td>
</tr>
<tr>
<td width="50%"><img src="pictures/supervisor-tiles-menu.png" width="400" alt="Supervisor tiled menu"><br><sub><b>F1</b> supervisor: Disks, Setup, Reset, About and Resume tiles, over the paused Apple screen.</sub></td>
<td width="50%"><img src="pictures/Setup.png" width="400" alt="Setup Menu"><br><sub><b>SETUP</b>: machine, keyboard layout, serial card, printer capture, speed and debug log.</sub></td>
</tr>
<tr>
<td width="50%"><img src="pictures/About.png" width="400" alt="About page"><br><sub><b>ABOUT</b>: machine, CPU, firmware version and credits.</sub></td>
<td width="50%"><img src="pictures/DKK.png" width="400" alt="DONKEY KONG"><br><sub>Donkey Kong.</sub></td>
</tr>
<tr>
<td width="50%"><img src="pictures/DKK!.png" width="400" alt="DKK GAME"><br><sub>Donkey Kong, in play.</sub></td>
<td width="50%"><img src="pictures/tps1.png" width="400" alt="The Print Shop title screen"><br><sub><i>The Print Shop</i> title screen.</sub></td>
</tr>
<tr>
<td width="50%"><img src="pictures/tps2.png" width="400" alt="The Print Shop"><br><sub><i>The Print Shop</i> main menu.</sub></td>
<td width="50%"><img src="pictures/Machinetype.png" width="400" alt="Supervisor Setup Submenu"><br><sub><i>Choose Machine Type</i> Apple II or IIe.</sub></td>
</tr>
</table>

## Hardware Requirements

- **[LilyGo TTGO VGA32 v1.4](https://lilygo.cc/en-us/products/fabgl-vga32?_pos=1&_sid=4c095f59b&_ss=r)** (ESP32-WROVER-E, 4 MB PSRAM, 4 MB flash)
- **VGA monitor** capable of 640×480 @ 60 Hz (most VGA CRTs and adapters; some modern LCDs accept this mode, others won't sync)
- **PS/2 keyboard** plugged into the board's mini-DIN PS/2 jack
- **PS/2 mouse** (optional) in the second PS/2 jack — it becomes the Apple II joystick
- **MicroSD card** (FAT32 formatted) inserted in the on-board socket
- **3.5 mm audio output** (mono) on the board's jack
- **5 V USB-C** for power and serial programming

## Build & Flash

### Quick Flash (Pre-built Firmware)

If you just want to run the emulator without building from source, grab the pre-built firmware and use the browser-based flasher — no toolchain, no drivers to install beyond your board's USB-serial driver.

1. Download `ESP32-AppleII-v0.11.0.bin` from the [Releases](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases) page
2. Connect your TTGO VGA32 board via USB
3. Open [ESP Web Tool](https://espressif.github.io/esptool-js/) in a Chrome or Edge browser
4. Click **Connect** and select the board's serial port
5. Set the flash offset to `0x0000`
6. Choose the downloaded `ESP32-AppleII-v0.11.0.bin`
7. Click **Program** and wait for the flash to complete

Hold the **BOOT** button on the board while clicking **Connect** if the browser cannot reach the device.

That file is a complete image — bootloader, partition table, OTA selector and application merged together — so `0x0000` is the only offset you need. Verify the download against `SHA256SUMS` on the same release if you want to be sure it arrived intact.

> **Upgrading from 0.2.x:** 0.3.0 changes the flash partition layout. Flash the complete image at `0x0000` as above, not just the application image.

### Flash from the command line

Same binary, if you'd rather not use a browser:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 921600 \
  write_flash 0x0 ESP32-AppleII-v0.11.0.bin
```

Depending on the board's USB-serial chip the port may enumerate as `/dev/ttyACM0` instead of `/dev/ttyUSB0`.

### ESP32_Bootloader (SD-card menu)

[ESP32_Bootloader](https://github.com/ESP-WORKS/ESP32_Bootloader) turns the board into an SD-card emulator loader. It is flashed once, and at power-up it shows a menu of every emulator on the card. This emulator can be one of them, next to other TTGO VGA32 emulators, without reflashing over USB.

Each release carries two builds. Use the one that matches how you run the board:

| You want | Release files | Install |
|---|---|---|
| Only this emulator, flashed over USB | `ESP32-AppleII-v0.11.0.bin` | at offset `0x0`, as above |
| This emulator in the ESP32_Bootloader menu | `firmware.bin` + `version.txt` | on the SD card, as below |

The two are not interchangeable: `firmware.bin` is built to hand the board back to the bootloader, and the standalone image is not.

**1. Install the bootloader (once).** Flash ESP32_Bootloader following [its own instructions](https://github.com/ESP-WORKS/ESP32_Bootloader). It replaces whatever was on the board, this emulator included.

**2. Put the emulator on the card.** Download `firmware.bin` and `version.txt` from the [release](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases), and put both in a folder named `AppleII` at the root of the card. Keep `/roms` and your disk images where they always are; the bootloader and the emulator share the card.

```
SD card root
├── AppleII/          <- the menu shows the folder name
│   ├── firmware.bin
│   └── version.txt
├── roms/             <- //e ROMs, as usual
├── Games/            <- your disk images, anywhere
└── <other emulators>/
```

If `firmware.bin` and `version.txt` sit in the card root instead of a folder, the bootloader skips the menu and always starts this emulator.

**3. Start it.** Power on, highlight **AppleII** with the arrow keys and press Enter. The first time, the bootloader shows its flashing progress and then the emulator boots. After that it starts right away.

**Everyday use**

- **Power cycle** to get back to the bootloader menu, and pick another emulator from there.
- **MACHINE** switches between the ][+ and the //e and restarts straight into the emulator, not the menu.
- **ABOUT** shows `0.11.0 (SD BOOTLOADER)` in this build, so you can tell which one is running.
- **Updating:** replace both files in `AppleII/` with the ones from the new release. The bootloader reflashes only when `version.txt` changes, so always copy both.
- **Settings** (machine, keyboard layout) are kept in the board's NVS, which the bootloader shares, so they carry over between sessions. They are lost if the whole flash is erased.

To build `firmware.bin` and `version.txt` yourself, see [Build from source](#build-from-source).

### Build from source

Built with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/) 6.1 or later. FabGL2 is downloaded from the ESP component registry by the first build:

```bash
idf.py build                          # build
idf.py -p /dev/ttyUSB0 flash monitor  # flash, then serial monitor (Ctrl-] leaves it)
```

To produce a release image of your own — bootloader + partition table + boot_app0 + app merged at offset `0x0`, plus checksums:

```bash
tools/build-firmware.sh          # output in build/, plus SHA256SUMS
```

The same run also builds the ESP32_Bootloader flavour into `build/sdcard/AppleII/` (`firmware.bin` + `version.txt`, ready to copy to the card). To build only that one:

```bash
tools/package-bootloader.sh      # output in build/sdcard/AppleII/
```

It is the same source compiled with `-DBUILD_TARGET=1` (see [`src/BuildConfig.h`](src/BuildConfig.h)). The standalone build stays the default.

The image is named after `FW_VERSION_STR` in [`src/Version.h`](src/Version.h) — currently `ESP32-AppleII-v0.11.0.bin`. See [docs/BUILD_AND_RELEASE.md](docs/BUILD_AND_RELEASE.md) for the full build, test and release procedure.

The CPU cores have host-side tests that run on the build machine rather than the ESP32 (they need `g++` and `curl`, and download the test images on first run):

```bash
tests/host/run-cpu-tests.sh      # Klaus Dormann's 6502 and 65C02 suites, both must PASS
tests/host/run-dsk-tests.sh      # .dsk/.po nibblizer, round-tripped through an RWTS-style decoder
tests/host/run-disk-tests.sh     # Disk II write-back to .dsk/.po/.nib, reset stopping the motor
tests/host/run-hdd-tests.sh      # hard disk card: firmware bytes, ProDOS block commands, .2mg headers
tests/host/run-pacer-tests.sh    # frame pacing: 1X real time, MAX, fast disk, frame skipping
tests/host/run-hires-tests.sh    # hires lookup table against the old per-dot renderer, every cell
```

## SD Card Setup

1. Format the card as FAT32
2. Copy `.dsk`, `.do`, `.po` or `.nib` disk images onto it — either in the root or in subdirectories, the F1 browser walks both
3. For the Apple //e, create a `roms` folder and copy its ROM files into it (below)
4. Insert the card before powering on

The card is driven over SPI on the VGA32's on-board socket — SCK 14, MISO 2, MOSI 12, CS 13 — which matters only if you are adapting the firmware to a different board.

| Images | Mount in |
|---|---|
| 140K 5.25" floppies: `.dsk`, `.do` (DOS 3.3 order), `.po` (ProDOS order), `.nib` | drive 1 or 2 |
| ProDOS hard disks up to 32 MB: `.hdv`, ProDOS-order `.2mg`, `.po` bigger than 140K | hard disk, slot 7 |

Copy-protected software generally needs a `.nib`. What programs write is saved back to the image on the card, a floppy's when its drive stops or the disk is ejected. With no card or no disk mounted the machine still boots straight to BASIC.

### ROM files

The Apple ][+ system ROM and the Disk II boot PROM are built into the firmware, so the ][+ needs nothing on the card. The Apple //e ROMs are Apple's copyright and are not included — supply your own dumps in `/roms`:

| File in `/roms` | Size (bytes) | Contents | Needed for |
|---|---|---|---|
| `apple2e_enhanced.rom` | 16,384 | enhanced //e system ROM: 342-0304-A (`$C000`-`$DFFF`) followed by 342-0303-A (`$E000`-`$FFFF`) | Apple //e — required |
| `apple2e_enhanced_video.rom` | 4,096 | enhanced //e character ROM 342-0265-A (lowercase, MouseText) | Apple //e — required |
| `apple2plus.rom` | 12,288 | Apple ][+ Applesoft and Autostart ROM | optional, replaces the built-in one |
| `diskii.rom` | 256 | Disk II boot PROM 341-0027 | optional, replaces the built-in one |
| `ssc.rom` | 2,048 | Super Serial Card firmware 341-0065 | Super Serial Card — required |

The //e system ROM is often found as two 8K halves; join them in this order:

```bash
cat 342-0304-a.e10 342-0303-a.e8 > apple2e_enhanced.rom
```

Each file must be exactly the size shown. The serial log prints the CRC32 of every ROM it loads, so a dump can be checked against a known-good one. If the //e files are missing, **Setup > Machine** marks the model "needs ROM" and names the missing file when it is chosen, and a //e saved as the startup machine falls back to the ][+ with a note in the F1 menu.

## Usage

The machine powers on into BASIC. Press **F1**, open **Disks**, pick an image, then choose **Reset** (or type `PR#6`) to boot it.

| Keys | Action |
|---|---|
| **F1** | menu: disks, setup, reset |
| **F2** | FPS counter |
| **F3** | centre the joystick |
| **F4** | speed: 1X or MAX |
| **Ctrl+F12** | Ctrl-Reset |
| **Left Alt / Right Alt** | Open Apple / Solid Apple |

**The full manual is in [docs/USAGE.md](docs/USAGE.md)**: every menu and key, the [Super Serial Card](docs/USAGE.md#super-serial-card), the [joystick](docs/USAGE.md#joystick) and the [keyboard layouts](docs/USAGE.md#keyboard-layouts).

## License

MIT — see [LICENSE](LICENSE). Note that the embedded Apple II ROM and disk image
data (`src/AppleII/rombios.h`, `src/AppleII/LodeRunner.h`) and `src/Tools/Log.h`
(CC BY-SA 4.0, by bitluni) are third-party components under their own terms.
The Apple //e ROM images are not included in this repository or its releases and
must be supplied by the user (see [ROM files](#rom-files)).

## Vibe Coding Alert

Full transparency: this project was built by an ESP32 hobbyist working with AI coding assistants, not a professional embedded/C++ developer. If you're an experienced embedded engineer, you might look at this codebase and wince. That's okay.

The goal here was to scratch an itch — get an Apple II emulator running on cheap VGA32 hardware — and learn along the way. The code works, but it's likely missing patterns, optimizations, or elegance that only years of embedded/C++ experience can provide.

This is where you come in. If you see something that makes you cringe, please consider contributing rather than just closing the tab. This is open source specifically because human expertise is irreplaceable. Whether it's refactoring, better error handling, cycle-accuracy fixes, or architectural guidance — PRs and issues are welcome.

Think of it as a chance to mentor an AI-assisted developer through code review. We all benefit when experienced developers share their knowledge.

If you're planning to dig in, start with [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — it covers how the pieces fit together and, more usefully, the handful of constraints that are easy to break by accident because they're invisible in the code (memory placement, which core runs what, single-buffering, render cache invalidation).

## Credits

- **Reinaldo Torres / CoCo Byte Club** — ESP32 port and hardware design — reyco2000@cocobyte.club
- Based on the original [ESP32-VGA_AppleII_Emulator](https://github.com/codesafe/ESP32-VGA_AppleII_Emulator) by [codesafe](https://github.com/codesafe) — the 6502 core, Apple II machine emulation, and VGA rendering come from that project.
- [FabGL2](https://github.com/fdivitto/FabGL2) by Fabrizio Di Vittorio — VGA signal generation and PS/2 keyboard support.
- [6502/65C02 functional tests](https://github.com/Klaus2m5/6502_65C02_functional_tests) by Klaus Dormann — used to check the CPU cores (downloaded at test time, not included).

## What's new

**Coming in the next release**
- **Keyboard joystick**: play with the arrow keys when there is no mouse.
- **About** shows free internal RAM as well as PSRAM.

**In 0.11.0**
- New base: [FabGL2](https://github.com/fdivitto/FabGL2) and [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/) 6.1.
- Faster at MAX, and sound at the right pitch.

Every version back to the first is in the **[changelog](CHANGELOG.md)**.
