# Building and flashing

Every way to get the emulator onto the board, and how to build it yourself. For just the quick route, see the [README](../README.md#build--flash).

- [Flash from the browser](#flash-from-the-browser)
- [Flash from the command line](#flash-from-the-command-line)
- [ESP32_Bootloader (SD-card menu)](#esp32_bootloader-sd-card-menu)
- [Build from source](#build-from-source)
- [Run the tests](#run-the-tests)

## Flash from the browser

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

## Flash from the command line

Same binary, if you'd rather not use a browser:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 921600 \
  write_flash 0x0 ESP32-AppleII-v0.11.0.bin
```

Depending on the board's USB-serial chip the port may enumerate as `/dev/ttyACM0` instead of `/dev/ttyUSB0`.

## ESP32_Bootloader (SD-card menu)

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
- **Setup > Machine** switches between the ][+ and the //e and restarts straight into the emulator, not the menu.
- **About** shows `0.11.0 (SD bootloader)` in this build, so you can tell which one is running.
- **Updating:** replace both files in `AppleII/` with the ones from the new release. The bootloader reflashes only when `version.txt` changes, so always copy both.
- **Settings** (machine, keyboard layout) are kept in the board's NVS, which the bootloader shares, so they carry over between sessions. They are lost if the whole flash is erased.

To build `firmware.bin` and `version.txt` yourself, see [Build from source](#build-from-source).

## Build from source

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

It is the same source compiled with `-DBUILD_TARGET=1` (see [`src/BuildConfig.h`](../src/BuildConfig.h)). The standalone build stays the default.

The image is named after `FW_VERSION_STR` in [`src/Version.h`](../src/Version.h) — currently `ESP32-AppleII-v0.11.0.bin`. See [BUILD_AND_RELEASE.md](BUILD_AND_RELEASE.md) for the full build, test and release procedure.

## Run the tests

The CPU cores have host-side tests that run on the build machine rather than the ESP32 (they need `g++` and `curl`, and download the test images on first run):

```bash
tests/host/run-cpu-tests.sh      # Klaus Dormann's 6502 and 65C02 suites, both must PASS
tests/host/run-dsk-tests.sh      # .dsk/.po nibblizer, round-tripped through an RWTS-style decoder
tests/host/run-disk-tests.sh     # Disk II write-back to .dsk/.po/.nib, reset stopping the motor
tests/host/run-hdd-tests.sh      # hard disk card: firmware bytes, ProDOS block commands, .2mg headers
tests/host/run-pacer-tests.sh    # frame pacing: 1X real time, MAX, fast disk, frame skipping
tests/host/run-hires-tests.sh    # hires lookup table against the old per-dot renderer, every cell
```
