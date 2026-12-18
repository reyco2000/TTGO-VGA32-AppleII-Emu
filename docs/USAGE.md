# Using the emulator

The full manual. For flashing and setting up the SD card, see the [README](../README.md).

- [The basics](#the-basics)
- [SD card and ROM files](#sd-card-and-rom-files)
- [Super Serial Card](#super-serial-card)
- [Joystick](#joystick)
- [Keyboard layouts](#keyboard-layouts)
- [WiFi and the HTTP API](#wifi-and-the-http-api)

## The basics

- The machine powers on into BASIC with no disk, as whichever model was chosen last (the ][+ the first time).
- Press **F1** to open the supervisor menu. The arrow keys move through the tiles and **Enter** opens one; **ESC** goes back one level and **F1** closes the menu from anywhere. In **Disks**, **Tab** (or Up from the first file) moves between the drive buttons **D1**, **D2**, **HD** and the file list. **Enter** on a disk image asks which drive takes it, and asks again before replacing a disk or mounting the same image twice; a hard disk image goes to **HD** (slot 7). **Enter** on a drive button that holds a disk asks to unmount it. Every confirmation starts on **No**.
- **Setup** holds the machine and emulator settings, one row each:
  - **Machine** switches between the Apple ][+ and the Apple //e. The choice is saved and the emulator restarts into it, remounting the disks that were in the drives.
  - **Keyboard** picks the PS/2 keyboard layout: US, Latin American, or Brazilian ABNT2. It takes effect as soon as you choose it, with no restart, and is remembered for the next boot.
  - **Joystick keys** turns the keyboard joystick on and off (see [Joystick](#joystick)).
  - **Serial card** installs or removes the Super Serial Card, and **SD capture** turns the SD card capture file on and off (see [Super Serial Card](#super-serial-card)).
  - **Speed** and **Debug log** set the emulator speed and the serial debug output.
  - **Network** turns WiFi on, joins a network and starts the HTTP API (see [WiFi and the HTTP API](#wifi-and-the-http-api)).
- **Reset** (or `PR#6` from BASIC) boots a mounted disk. The **D1** and **D2** buttons in **Disks** show the mounted disks; pressing one ejects it.
- On the //e, `PR#3` turns on 80-column text; **Esc** then **4** or **8** switches between 40 and 80 columns, and **Esc** then **Ctrl+Q** turns the 80-column firmware off.

| Keys | Action |
|---|---|
| **F1** | supervisor menu |
| **F2** | FPS counter on / off |
| **F3** | centre the joystick |
| **F4** | emulation speed: 1X (real Apple II) or MAX |
| **Ctrl+F12** | Ctrl-Reset: a warm reset, memory kept |
| **Ctrl+Left Alt+F12** | //e: Open-Apple-Ctrl-Reset, a cold boot |
| **Ctrl+Left Alt+Right Alt+F12** | //e: the built-in self-test, which ends with "System OK" |
| **Left Alt / Right Alt** | Open Apple / Solid Apple (pushbuttons 0 and 1) |

## SD card and ROM files

What has to be on the card is listed in the [README](../README.md#sd-card). The details:

- Disk images can sit in the root or in any folder; the F1 browser walks both.
- What programs write is saved back to the image on the card: a floppy's when its drive stops or the disk is ejected, a hard disk's straight away.
- With no card or no disk mounted the machine still boots straight to BASIC.
- `/roms` can also hold replacements for two built-in ROMs: `apple2plus.rom` (12,288 bytes, Applesoft and Autostart) and `diskii.rom` (256 bytes, boot PROM 341-0027).
- The card is driven over SPI on the on-board socket (SCK 14, MISO 2, MOSI 12, CS 13), which matters only if you are adapting the firmware to a different board.

The //e system ROM is often found as two 8K halves; join them in this order:

```bash
cat 342-0304-a.e10 342-0303-a.e8 > apple2e_enhanced.rom
```

Each file must be exactly the size shown. The serial log prints the CRC32 of every ROM it loads, so a dump can be checked against a known-good one. If the //e files are missing, **Setup > Machine** marks the model "needs ROM" and names the missing file when it is chosen, and a //e saved as the startup machine falls back to the ][+ with a note in the F1 menu.

## Super Serial Card

**Setup > Serial card** in the F1 menu puts a Super Serial Card in **slot 1** or **slot 2**, or takes it out again; **Setup > SD capture** turns the capture file on and off. The choice is saved and comes back at the next boot; installing or removing the card takes effect at once, without a restart, and the Apple sees it at its next `PR#` or `IN#`.

The card is Apple's, and so is its firmware: put a 2,048-byte dump of the 341-0065 ROM in `/roms/ssc.rom`. Without it the menu says which file to copy instead of installing the card.

Its serial line is the ESP32's USB port — the same cable the board is flashed and logged over, since every other pin on the TTGO VGA32 is taken by VGA, SD, PS/2 and audio. So **while the card is installed, the firmware's log goes quiet**: otherwise `Heap : ...` would appear in the middle of a listing. Take the card out to get the log back.

On the computer at the other end, open the port at **115200 baud, 8N1, no flow control**, and keep DTR and RTS low — the board's USB-serial chip resets the ESP32 when a terminal raises them:

```bash
picocom -b 115200 --lower-dtr --lower-rts /dev/ttyACM0
# or:  minicom -D /dev/ttyACM0 -b 115200   (turn hardware flow control off)
```

Then, from Applesoft with the card in slot 2:

```
PR#2          : send what the Apple prints to the terminal
IN#2          : take what is typed in the terminal as keyboard input
PR#0 : IN#0   : back to the screen and the PS/2 keyboard
```

With the card in slot 1 it behaves as the printer it was usually wired to: `PR#1`, `LIST`, `PR#0` sends a listing out, and a carriage return also feeds a line.

**ALSO CAPTURE TO SD CARD** in the picker additionally writes everything the Apple sends to `/printer/print-NNN.txt`, a new file each time the board powers up. The text is buffered and written out when a second passes with nothing more printed, so give it a moment before pulling the card out of the board.

What the emulated card gives the firmware is a 6551 that is always ready to send, has DCD and DSR asserted, and never raises an interrupt. That is enough for `PR#`/`IN#` and for printing; software that drives the 6551's interrupts itself will not work, because the CPU core has no IRQ line yet. The baud rate the Apple programs is remembered and read back but changes nothing: the USB port stays at 115200.

## Joystick

A PS/2 mouse in the board's second PS/2 jack stands in for the Apple II joystick. Plug it in before powering up: PS/2 devices are only detected at boot.

| Mouse | Apple II |
|---|---|
| move left / right | paddle 0, `PDL(0)` 0–255 |
| move up / down | paddle 1, `PDL(1)` 0 (top) – 255 (bottom) |
| left / right button | pushbuttons 0 and 1, same as Left / Right Alt |
| middle button (or **F3**) | centre the stick |

A mouse does not spring back to the middle like a joystick, so the stick stays where you leave it until you centre it.

**Without a mouse**, turn on **Setup > Joystick keys** in the F1 menu and the keyboard is the joystick:

| Key | Apple II |
|---|---|
| arrow keys | push the stick all the way; it springs back to the centre on release |
| **Right Ctrl** | pushbutton 0 (Left Alt works too) |
| **Right Alt** | pushbutton 1 |

While it is on, those keys move the stick and type nothing, so turn it off for programs that read the arrow keys. The setting is kept across power cycles. A mouse keeps working next to it. Holding Right Ctrl still counts as Ctrl for other keys you press, and on the non-US layouts Right Alt is still AltGr.

A short Applesoft program to check everything works is in [docs/JOYSTICK_TEST.md](JOYSTICK_TEST.md).

## Keyboard layouts

The keyboard starts on the US layout and can be switched in the F1 menu under **Setup > Keyboard**:

| Layout | Keyboard |
|---|---|
| `US` | the FabGL default |
| `LATIN AMERICAN` | Spanish (Latin American), the ISO keyboard sold across Latin America |
| `BRAZILIAN ABNT2` | Portuguese (Brazil), with the Ç key and the extra key beside the right Shift |

Picking the layout that matches your keyboard puts the punctuation Apple software needs — `/ ? ; : ' " ( ) [ ] { } @ \ | # &` and the rest — on the keys that are printed with it.

The Apple II character set has no accented letters, so a layout cannot make them print: **Ñ, Ç and the accented vowels type nothing at all**, and the acute and diaeresis keys stay dead keys. Where an accent key also carries a character the Apple does have — the tilde, the caret, the backtick — that character is typed outright rather than waiting for a vowel, since the Apple cannot compose accents anyway. The ][+ sends capitals only, as the real machine did.

## WiFi and the HTTP API

The board can join your WiFi network and serve an HTTP API for programs and AI assistants to drive the Apple: read and write memory and registers, type keys, mount disks, take screenshots. In **F1 > Setup > Network**:

- **Network** turns WiFi on or off. It takes effect at a restart, which the menu offers to do. With Network off, WiFi uses no memory at all.
- **WiFi** scans for networks. Pick yours, type the password (shown as stars) and press **Enter**. The row then shows the connection, and then the board's IP address. **Other network...** at the end of the list is for a network that hides its name.
- **Saved network** connects to the saved network again, or forgets it.
- **HTTP API** turns the API on or off, and shows its address once it runs.

The settings are kept in `/apple/network.cfg` on the SD card, and the board rejoins at every boot. The routes, and the file's format, are in [DEBUG_API.md](DEBUG_API.md). The API has no password: use it only on a network you trust.
