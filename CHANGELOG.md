# Changelog

What changed in each version of the TTGO-VGA32 APPLE II+ IIe Emulator, newest first. The firmware files are on the [Releases](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases) page.

## Unreleased

- **Full-screen F1 menu.** The menu now fills the whole screen. The main menu tiles and the **D1**, **D2** and **HD** buttons are wider, so a mounted image's name shows up to 22 characters per line.
- **Clearer file list icons.** In **Disks** the icons keep their proportions instead of being stretched wide, and each row shows its icon whole, with a line between rows. The folder is plain yellow with a black outline, and the floppy is drawn in black and white.

## [0.14.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.14.0) - 2026-12-18

- **WiFi and an HTTP API.** The **Network** tile of the F1 menu turns WiFi on, scans for networks and joins one; the password is typed in the menu. The board then serves an HTTP/JSON API (registers, memory, keys, disks, reset, machine switch, screenshot) with the same routes as the CoCo3 emulator, so its MCP bridge drives the Apple too. See [docs/DEBUG_API.md](docs/DEBUG_API.md).
- **Smaller menu text.** The F1 menu draws its text in the 8x8 font at normal width (the 80-column look), with titles at double width, so rows and popups have room for longer names.
- **File list icons.** In **Disks**, folders, floppy images and hard disk images each have an icon, the same ones as the CoCo3 emulator.
- **More internal RAM.** The system ROM and both language cards moved to PSRAM, with no measurable loss of speed: a //e has about 54K of internal RAM free instead of 14K. With WiFi connected it keeps about 15K, at 61 FPS and full speed.

## [0.12.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.12.0) - 2026-12-17

- **Keyboard joystick.** No mouse? **Setup > Joystick keys** makes the arrow keys the stick, with **Right Ctrl** and **Right Alt** as its buttons. See [Joystick](docs/USAGE.md#joystick).
- **About shows free internal RAM** as well as PSRAM, and the logo is drawn in its proper proportions.
- The README is shorter: the full manual is now [docs/USAGE.md](docs/USAGE.md), building and flashing are in [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md), and the version history lives in this file.
- The sample disk images are no longer in the repository.

## [0.11.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.11.0) - 2026-12-17

- **New base: [FabGL2](https://github.com/fdivitto/FabGL2) and ESP-IDF 6.1** replace FabGL 1.x and the Arduino core. Everything works as before, and settings saved by 0.10.0 carry over when only the parts are flashed (see [docs/BUILD_AND_RELEASE.md](docs/BUILD_AND_RELEASE.md#2-flash-locally-to-test-before-publishing)).
- **Faster at MAX.** The ][+ runs at about 346% of a real Apple II (was 265%) and the //e at about 359% (was 279%). *Karateka* loads in under 15 s instead of 20 s.
- **Sound at the right pitch.** At 1X the speaker now plays in real Apple II time. Earlier versions played it as fast as the ESP32 emulated it, about 2.6 times too high and broken up by silence 60 times a second. At MAX, and while a disk is loading, sound still runs at emulation speed.
- **The //e's auxiliary memory is in fast internal RAM**; it used to be in PSRAM.

## [0.10.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.10.0) - 2026-10-05

- **Tiled Supervisor menu (F1).** The menu is now a grid of icon tiles over the paused Apple screen: **Disks**, **Setup**, **Reset**, **About** and **Resume**. The arrow keys move the highlight, **Enter** opens a tile, **ESC** goes back one level and **F1** closes the menu from anywhere.
- **Setup is one list.** **Machine**, **Keyboard**, **Serial card**, **SD capture**, **Speed** and **Debug log** are rows in a single Setup screen, instead of the old row of buttons.
- **Disks** keeps the **D1**, **D2** and **HD** buttons above the SD card browser, which walks subdirectories. Mounting still never resets the machine.
- **New blue theme** with the Apple logo stripes, in its own palette.

## [0.9.2](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.9.2) - 2026-10-02

- **Drive picker popup.** Selecting a floppy image in the F1 menu opens a window with **DRIVE 1** and **DRIVE 2** buttons, each showing the disk it holds. If the chosen drive already has a disk, a second window asks before replacing it (**CANCEL** is the default). A hard disk image asks the same when another one is mounted in slot 7.
- **Drive buttons show the disk.** The two drive buttons now read `D1:NAME` with an eject mark, and pressing one ejects that disk. The separate disk line and the directory path line are gone, so the file list shows 14 rows instead of 12, and the title names the machine, e.g. `APPLE ][+ SUPERVISOR`.
- **New ABOUT screen** with the CoCo Byte Club logo and centred credits.

## [0.9.1](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.9.1) - 2026-09-30

- **F2 counter readable on the //e.** On the //e the counter's letters showed up as MouseText symbols and solid blocks; it now reads `60FPS 1X` as on the ][+.

## [0.9.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.9.0) - 2026-09-29

- **Real Apple II speed.** The machine now runs at a real Apple II's 60.05 frames a second, and every frame is drawn (it used to run about 2.3× too fast and draw one frame in four). **F4** switches to **MAX**, as fast as the ESP32 can go, and back; the choice is kept across power cycles. Disk loads run flat out at either speed. The **F2** counter shows frames drawn and the speed, e.g. `60FPS 1X`.
- **Faster everywhere.** At MAX the CPU is about 18% faster (a 32-bit cycle counter instead of 64-bit) and *Karateka* loads in about 19 s instead of 22.6 s. Hires screens draw through a lookup table, about twice as fast, and the old full-screen repaint every half second is gone.
- **Disks keep what you save.** What programs write to a `.dsk`, `.do`, `.po` or `.nib` is now written back to the image on the SD card when the drive stops or the disk is ejected — keep copies of images you care about. If the card refuses the write, the drive turns write-protected so DOS says so.
- **ProDOS hard disks.** `.hdv`, ProDOS-order `.2mg` and `.po` images bigger than 140K (up to 32 MB) mount in slot 7 from the F1 menu — pick the image and it mounts straight away; pick it again to eject it. A mounted hard disk boots before the floppies; a blank one (not yet formatted) lets the floppy boot instead, so you can format it from a ProDOS disk.
- **The drive motor behaves like the real card:** Ctrl-Reset stops it, and `$CFFF` no longer does (it now only releases the expansion ROMs, which the Super Serial Card relies on).
- **Measuring speed:** `tools/build-dev.sh`, `tools/flash-parts.sh` and `tools/capture-log.py` build, flash (keeping settings) and time the emulator — see [docs/BUILD_AND_RELEASE.md](docs/BUILD_AND_RELEASE.md#measuring-speed).

## [0.8.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.8.0) - 2026-09-21

- **Super Serial Card.** A 6551-based SSC can be put in slot 1 or slot 2 from the F1 menu's new **SERIAL** button. Its serial line is the board's USB port, so `PR#2` / `IN#2` talk to a terminal on the computer at the other end of the programming cable, and `PR#1` prints a listing to it. With **ALSO CAPTURE TO SD CARD** on, everything the Apple prints is written to `/printer/print-NNN.txt` as well. The card needs its firmware ROM on the SD card — see [Super Serial Card](docs/USAGE.md#super-serial-card).
- While the card is installed the firmware's own serial log stops, so nothing of ours lands in the middle of the Apple's output.

## [0.7.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.7.0) - 2026-09-19

- **Redesigned F1 supervisor menu.** The actions are now real buttons above the SD card browser: **RESET**, **MACHINE**, **KEYBOARD** and **ABOUT** on one row, **UNMOUNT D1** and **UNMOUNT D2** below them. They're drawn as raised buttons, and the focused one turns cyan. An unmount button for an empty drive is dimmed.
- **Arrow keys move in all four directions.** LEFT/RIGHT move along a row of buttons, and UP/DOWN move between the button rows and the file list. The status line shows what the focused button does, including the machine and keyboard layout in use.
- **Both drives share one line** at the top of the menu (`D1: ...  D2: ...`). Only the file name is shown, and a name too long for its half ends in `~`.
- The file list shows 12 entries at a time, up from 10, now that the actions are no longer rows in it.

## [0.6.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.6.0) - 2026-09-18

- **`.dsk`, `.do` and `.po` disk images.** 140K sector images mount directly, with no conversion to `.nib` first. Copy-protected software generally still needs a `.nib`.

## [0.5.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.5.0) - 2026-09-18

- **ESP32_Bootloader support.** The emulator can run from the SD-card menu of [ESP32_Bootloader](https://github.com/ESP-WORKS/ESP32_Bootloader) as well as on its own, and every release carries both builds.

## [0.4.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.4.0) - 2026-09-15

- **Joystick from a PS/2 mouse** in the board's second PS/2 jack. The paddle timers run in CPU cycles, so `PDL()` returns exactly the stick position.
- The speaker drives GPIO 25 only; GPIO 26 is the mouse port's clock line.

## [0.3.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.3.0) - 2026-09-11

- **Apple //e (enhanced)**: 65C02, 128K, 80-column text, lowercase and MouseText, chosen from the F1 menu.
- **640x200 picture in 16 colours**, so 80-column text gets real pixels.
- **System ROMs from the SD card**, in `/roms`.
- The flash partition layout changed: upgrading from 0.2.x needs the complete image at `0x0000`.

## [0.2.1](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.2.1) - 2026-09-09

- **The F1 supervisor menu in colour**, with a new ABOUT page showing the firmware version, build date and credits.

## [0.2.0](https://github.com/reyco2000/TTGO-VGA32-AppleII-Emu/releases/tag/v0.2.0) - 2026-09-09

- First release here: an Apple II+ with `.nib` disks from the SD card, the F1 menu to mount them, and the F2 FPS counter.
