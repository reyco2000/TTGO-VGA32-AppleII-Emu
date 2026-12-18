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
- **WiFi and an HTTP API**: join your network from the menu and drive the Apple from a script or an AI assistant: memory, keys, disks, screenshots. See [docs/DEBUG_API.md](docs/DEBUG_API.md).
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
<td width="50%"><img src="pictures/supervisor-tiles-menu.png" width="400" alt="Supervisor tiled menu"><br><sub><b>F1</b> supervisor: Disks, Setup, Network, Reset, About and Resume tiles, over the paused Apple screen.</sub></td>
<td width="50%"><img src="pictures/Setup.png" width="400" alt="Setup Menu"><br><sub><b>SETUP</b>: machine, keyboard layout, joystick keys, serial card, printer capture, speed and debug log.</sub></td>
</tr>
<tr>
<td width="50%"><img src="pictures/About.png" width="400" alt="About page"><br><sub><b>ABOUT</b>: machine, firmware version, free memory and credits.</sub></td>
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

No toolchain needed, just Chrome or Edge:

1. Download `ESP32-AppleII-v0.14.0.bin` from [Releases](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases) and connect the board over USB.
2. Open the [ESP Web Tool](https://espressif.github.io/esptool-js/), click **Connect** and pick the board's serial port.
3. Set the offset to `0x0000`, choose the file and click **Program**.

If it cannot connect, hold the board's **BOOT** button while clicking **Connect**.

**Want to build it yourself?** With ESP-IDF 6.1 it is one command, `idf.py build`. The **[build and flash guide](docs/BUILD_AND_FLASH.md)** has all the details: [building from source](docs/BUILD_AND_FLASH.md#build-from-source), [flashing from the command line](docs/BUILD_AND_FLASH.md#flash-from-the-command-line), and [running from the ESP32_Bootloader menu](docs/BUILD_AND_FLASH.md#esp32_bootloader-sd-card-menu).

## SD Card

A **MicroSD card formatted as FAT32**, inserted before powering on, with:

| On the card | Where | Needed |
|---|---|---|
| Floppy images, 140K: `.dsk`, `.do`, `.po`, `.nib` | any folder | to run disks |
| ProDOS hard disks, up to 32 MB: `.hdv`, ProDOS-order `.2mg`, `.po` over 140K | any folder | optional |
| ROM files | `/roms` | for the //e and the serial card |

Copy-protected software generally needs a `.nib`.

### ROM files

The Apple ][+ needs none: its ROMs are built in. The others are Apple's copyright and not included, so supply your own dumps, exactly these sizes:

| File in `/roms` | Bytes | Contents | Needed for |
|---|---|---|---|
| `apple2e_enhanced.rom` | 16,384 | enhanced //e system ROM, 342-0304-A then 342-0303-A | Apple //e |
| `apple2e_enhanced_video.rom` | 4,096 | enhanced //e character ROM, 342-0265-A | Apple //e |
| `ssc.rom` | 2,048 | Super Serial Card firmware, 341-0065 | Super Serial Card |

Joining a //e ROM that comes in two halves, optional ROMs and checking a dump: see the [manual](docs/USAGE.md#sd-card-and-rom-files).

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

**In 0.14.0**
- **WiFi and an HTTP API**: join your network from the new **Network** tile of the F1 menu, then read and write memory, type keys, mount disks and take screenshots over HTTP. See the [debug API guide](docs/DEBUG_API.md).
- **More internal RAM**: about 54K free on a //e instead of 14K, enough for WiFi.
- **Cleaner menu**: smaller text, and folder, floppy and hard disk icons in the disk list.

**In 0.12.0**
- **Keyboard joystick**: play with the arrow keys when there is no mouse. Turn it on in **F1 > Setup > Joystick keys**.
- **About** shows free internal RAM as well as PSRAM.

**In 0.11.0**
- New base: [FabGL2](https://github.com/fdivitto/FabGL2) and [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/) 6.1.
- Faster at MAX, and sound at the right pitch.

Every version back to the first is in the **[changelog](CHANGELOG.md)**.
