/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : Platform.h
 *  Module : What the emulator needs of the system it runs on: time,
 *           the serial console, the SD card, the speaker pin and a
 *           restart. Nothing else in src/ may call an ESP-IDF driver
 *           for these. Two implementations: Platform_idf.cpp, and
 *           tests/host/shim/HostPlatform.h for the host tests.
 * ============================================================
*/

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <memory>

namespace plat
{

// Once, before anything else here: serial port, speaker pin, settings store.
void begin();

uint32_t millis();
uint32_t micros();
void delayMs(uint32_t ms);
// Flips the speaker line: now, dropping flips still waiting, or when micros()
// reaches us. Flips must be handed over in the order they are due.
void speakerFlip();
void speakerFlipAt(uint32_t us);
void restart();

// The USB serial port: the log, and the line of the Super Serial Card.
namespace console
{
void printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void println(const char* s = "");
// one byte exactly as given: no newline translation
void writeRaw(uint8_t b);
// Into the log ring only (see logCopy): a line while the Super Serial Card
// owns the port, which the HTTP API's /api/log can still read.
void ringPrintf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// The last lines printed, oldest first, NUL-terminated: what fits in out
// (n with the NUL) of a 4K ring in PSRAM. The bytes copied.
size_t logCopy(char* out, size_t n);
int  available();
int  read();                      // -1 when nothing is waiting
}

// A file on the SD card. Closed when it goes out of scope.
class File
{
public:
	File();
	~File();
	File(File&& other);
	File& operator=(File&& other);

	explicit operator bool() const;
	int    read(uint8_t* buf, int len);
	size_t write(const uint8_t* buf, size_t len);
	bool   seek(size_t pos);
	size_t size();
	// true once everything written is on the card, not in a buffer
	bool   flush();
	void   close();

	struct Impl;
	explicit File(Impl* i);

private:
	std::unique_ptr<Impl> impl;
};

struct DirEntry
{
	char name[256];               // without the folder
	bool isDir;
};

// The entries of a folder, in card order.
class Dir
{
public:
	Dir();
	~Dir();
	Dir(Dir&& other);
	Dir& operator=(Dir&& other);

	explicit operator bool() const;
	bool next(DirEntry& out);     // false after the last one

	struct Impl;
	explicit Dir(Impl* i);

private:
	std::unique_ptr<Impl> impl;
};

// Paths start at the root of the card: "/roms/ssc.rom".
namespace storage
{
// Once, before any of the others. False when there is no usable card.
bool mount();
// mode: "r", "r+" (update in place, the file must exist), "w" (created or
// emptied) or "a". A folder does not open as a file.
File open(const char* path, const char* mode = "r");
bool remove(const char* path);
// to must not exist
bool rename(const char* from, const char* to);
Dir  openDir(const char* path);
bool exists(const char* path);
bool mkdir(const char* path);
}

}

#ifndef ESP_PLATFORM
#include "HostPlatform.h"
#endif
