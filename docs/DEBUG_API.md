# HTTP debug API

With WiFi on, the board can serve a small HTTP/JSON API on port 80. You can read and write the 6502's registers and memory, pause and reset the machine, type keys, mount disks, switch between the ][+ and the //e, and take a screenshot.

The routes and JSON field names are the ones the [CoCo3 emulator](https://github.com/reyco2000/TTGO-VGA32-COCO) uses, so its MCP bridge can drive the Apple too. The code is in `src/Net/DebugServer.cpp`.

There is no password and no encryption. Turn it on only on a network you trust.

## Turning it on

In the F1 menu, **Network** tile of the F1 menu:

1. **Network**: turn it **ON**. The board restarts, and WiFi starts with it from then on.
2. **WiFi**: press Enter to scan, pick your network, then type its password and press Enter. The row then shows the board's IP address.
3. **HTTP API**: press Enter to turn it on. The row shows the address to use, such as `http://192.168.1.50`.

All of this is saved in `/apple/network.cfg` on the SD card (see [Network settings file](#network-settings-file)), so the board joins your network and starts the API at every boot.

| HTTP API row | Meaning |
|---|---|
| `Off` | turned off |
| `On (Network Off)` | turned on, but Network is off, so nothing runs |
| `On (no WiFi)` | waiting for the WiFi connection |
| `On (failed)` | the server could not start (out of memory) |
| `http://<ip>` | running at that address |

The server handles one client at a time. A new client takes over from an idle one, and up to three more wait their turn.

## Routes

Replies are JSON. Numbers can be decimal or `0x` hex. For POST, the arguments can go in the URL or in a form body. In the examples, `$H` is the board's address:

```
H=http://192.168.1.50
```

Errors come back as `{"error":"..."}` with one of these HTTP codes:

- 400: a bad argument.
- 404: an unknown route, or the wrong method.
- 500: the board could not build the reply.
- 503: the key queue is full.
- 504: the emulator did not answer within 1 s.

### GET /api/status

The machine, its state, the firmware and the free memory.

```
curl $H/api/status
```

The fields:

- `machine_type` (0 for the ][+, 1 for the //e), `machine`, `cpu` ("6502" or "65C02") and `apple_ram_kb`.
- `paused`: true while the API or the menu holds the machine.
- `firmware`, `build` ("standalone" or "bootloader") and `api`.
- `int_free`, `int_min` and `int_largest`: internal RAM free now, the lowest it has been, and the largest free block. The `int8_*` fields are the same for the part of it that `malloc` can use, and `psram_free` is the free PSRAM.
- `fps` (0 while paused), `speed` ("1X" or "MAX") and `srv_stack_free`.
- `osd_state`: 1 while the F1 menu is open.
- `key_joy` ("on" or "off") and `serial_slot` (0 when no Super Serial Card is installed).

### GET /api/log

The last 4 KB the firmware logged, as plain text, oldest first. While the Super Serial Card is installed, the log no longer goes to the USB port, and this is the only place to read it.

### POST /api/pause, POST /api/resume

```
curl -X POST $H/api/pause
curl -X POST $H/api/resume
```

Reply: `{"paused":true}`. While paused the screen still shows memory writes, typed keys wait in the queue, and F1 still opens the menu. Closing the menu does not undo an API pause.

### GET /api/registers, POST /api/registers

```
curl $H/api/registers
curl -X POST "$H/api/registers?pc=0x300&a=0x55"
```

The reply holds `a`, `x`, `y`, `s` (also given as `sp`), `pc` and `p` (the status byte), then `flags` (`N V B D I Z C` as 0 or 1), `cpu` and `cycles`, the cycles since the last reset. A POST sets any of `a x y s pc p`. `sp` is accepted for `s`, and `cc` for `p`. A value too big for its register is a 400.

### GET /api/mem, POST /api/mem

```
curl "$H/api/mem?addr=0xFFFC&len=2"
curl -X POST "$H/api/mem?addr=0x300&data=a9c18d0004"
curl "$H/api/mem?addr=0x400&len=40&space=aux"
```

`len` is 1 to 4096 bytes, and `data` is hex, up to 4096 bytes. `space` picks what is read or written:

- `cpu` (the default): memory as the 6502 sees it right now. Reading `$C000-$C0FF` acts on the soft switches, just as a 6502 read would.
- `main`: the 48K of main RAM at `$0000-$BFFF`, whatever the banking.
- `aux`: the //e's 48K of auxiliary RAM (a 400 on the ][+).

A read replies with `addr len space data`, and a write with `addr written`.

### POST /api/inject

Writes code into memory, and can set PC and resume the machine in the same call.

```
curl -X POST "$H/api/inject?addr=0x300&data=a9c18d00044c0503&pc=0x300&resume=1"
```

Reply: `addr written pc_set resumed`. `resumed` is false while the menu is open, because the menu keeps the machine paused.

### POST /api/reset

```
curl -X POST $H/api/reset              # Ctrl-Reset: memory kept
curl -X POST "$H/api/reset?hard=1"     # power-on reset: memory cleared
```

### GET /api/machine, POST /api/machine

```
curl $H/api/machine
curl -X POST "$H/api/machine?type=0"   # Apple ][+
curl -X POST "$H/api/machine?type=1"   # Apple //e
```

A change does what **Setup > Machine** does: it saves the choice and the mounted disks, then restarts the board. It replies `{"rebooting":true,...}` and restarts half a second later. If the //e's ROMs are missing from the SD card, it replies 400 and names the missing file.

### GET /api/nvram

The keys of `/apple/network.cfg` as a JSON object. The password is only ever shown as `"set"` or `""`.

### GET /api/screenshot.png

```
curl -o shot.png $H/api/screenshot.png
```

A 640x200 PNG with 16 indexed colours. It is about 130 KB and takes about 8 s over WiFi. The picture is copied between two frames, so the machine keeps running while it is sent. With the menu open, the screenshot shows the menu.

### POST /api/key

```
curl -X POST "$H/api/key?ascii=65"              # A
curl -X POST "$H/api/key?hid=0x04&shift=1"      # A, as a USB keyboard code
curl -X POST "$H/api/key?hid=0x28"              # Return
curl -X POST "$H/api/key?toggle=1"              # open the F1 menu
```

A key goes into the Apple's type-ahead queue, as if typed on the keyboard:

- `ascii` is the code the Apple sees (0-127).
- `hid` is a USB HID keyboard code on the US layout, with optional `shift=1` and `ctrl=1`. The arrows, Return, Esc, Tab, Backspace and Delete become their Apple codes. On the ][+ letters are capitals, as its own keyboard gives them.
- `toggle=1` opens the menu. Close it with keys typed on the board, or by restarting it.

Keys sent while the menu is open wait until it closes. The queue holds 16 keys; when it is full the reply is 503.

### GET /api/disk, POST /api/disk

```
curl $H/api/disk
curl -X POST "$H/api/disk?op=mount&drive=0&path=/AppleII/karateka.nib"
curl -X POST "$H/api/disk?op=mount&drive=hd0&path=/disks/PRODOS.po"
curl -X POST "$H/api/disk?op=eject&drive=0"
curl -X POST "$H/api/disk?op=flush"
```

Drives 0 and 1 are the Disk II drives (D1 and D2). `hd0` (or `2`) is the hard disk in slot 7. Paths start at the root of the SD card; a leading `/sdcard` is dropped. `flush` writes back any changes the program made to the floppies.

## Network settings file

`/apple/network.cfg`, plain text, one `key=value` per line. The menu writes it, but you can also edit it on a computer:

```
network=on
ssid=MyNetwork
password=my wifi password
debug=on
```

- `network=on` starts WiFi at boot. The default is off, and then WiFi uses no memory at all.
- `ssid` is the network to join, up to 32 bytes.
- `password` is its WPA2 password, 8 to 63 characters. Leave the line out for an open network.
- `debug=on` turns this API on. It needs `network=on`.

Keys can be in upper or lower case, and other lines are kept when the menu saves the file. Each save first writes `network.tmp`, then renames it, so a power cut leaves one complete copy.

## Memory and speed

With WiFi connected and the API running, a //e leaves about 15 KB of internal RAM free. The emulator still runs at 61 FPS and 100% speed at 1X with the API polled twice a second (measured 2026-12-18). WiFi and the server run on core 1, next to the VGA interrupt; the emulator keeps core 0 to itself.

## Differences from the CoCo3 emulator

- 6502 registers (`a x y s pc p`) in place of the 6809's.
- Memory spaces are `cpu`, `main` and `aux`, not `phys`.
- `machine_type` is 0 or 1, and changing it restarts the board.
- `/api/key` also takes `ascii=`, and `toggle=1` only opens the menu.
- There is no `/api/bus`, `/api/becker` or `/api/video` (there is no DriveWire, and the video is different).
