/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : Platform_arduino.cpp
 *  Module : Platform.h on the Arduino ESP32 core.
 * ============================================================
*/

#ifdef ARDUINO

#include "Platform.h"
#include <Arduino.h>
#include <SD.h>
#include <stdarg.h>

namespace plat
{

uint32_t millis() { return ::millis(); }
uint32_t micros() { return ::micros(); }
void delayMs(uint32_t ms) { ::delay(ms); }
void restart() { ESP.restart(); }

// GPIO 25 is the audio jack; setup() makes it an output
void speakerSet(bool high) { digitalWrite(25, high ? HIGH : LOW); }

namespace console
{
void printf(const char* fmt, ...)
{
	char line[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n < (int)sizeof(line))
	{
		Serial.print(line);
		return;
	}
	// longer than most: paths can be
	char* big = (char*)malloc(n + 1);
	if (!big)
	{
		Serial.print(line);
		return;
	}
	va_start(ap, fmt);
	vsnprintf(big, n + 1, fmt, ap);
	va_end(ap);
	Serial.print(big);
	free(big);
}

void println(const char* s) { Serial.println(s); }
void writeRaw(uint8_t b) { Serial.write(b); }
int  available() { return Serial.available(); }
int  read() { return Serial.read(); }
}

struct File::Impl { ::File f; };
struct Dir::Impl  { ::File d; };

File::File() {}
File::File(Impl* i) : impl(i) {}
File::~File() { close(); }
File::File(File&& other) : impl(std::move(other.impl)) {}
File& File::operator=(File&& other) { close(); impl = std::move(other.impl); return *this; }
File::operator bool() const { return (bool)impl; }
int    File::read(uint8_t* buf, int len) { return impl ? (int)impl->f.read(buf, len) : -1; }
size_t File::write(const uint8_t* buf, size_t len) { return impl ? impl->f.write(buf, len) : 0; }
bool   File::seek(size_t pos) { return impl && impl->f.seek(pos); }
size_t File::size() { return impl ? impl->f.size() : 0; }
// the core's flush is fflush + fsync, and does not say whether they worked
bool   File::flush() { if (!impl) return false; impl->f.flush(); return true; }
void   File::close() { if (impl) { impl->f.close(); impl.reset(); } }

Dir::Dir() {}
Dir::Dir(Impl* i) : impl(i) {}
Dir::~Dir() { if (impl) impl->d.close(); }
Dir::Dir(Dir&& other) : impl(std::move(other.impl)) {}
Dir& Dir::operator=(Dir&& other) { if (impl) impl->d.close(); impl = std::move(other.impl); return *this; }
Dir::operator bool() const { return (bool)impl; }
bool Dir::next(DirEntry& out)
{
	if (!impl)
		return false;
	::File f = impl->d.openNextFile();
	if (!f)
		return false;
	strlcpy(out.name, f.name(), sizeof(out.name));
	out.isDir = f.isDirectory();
	return true;
}

namespace storage
{
File open(const char* path, const char* mode)
{
	::File f = SD.open(path, mode);
	if (!f || f.isDirectory())
		return File();
	return File(new File::Impl{f});
}

Dir openDir(const char* path)
{
	::File d = SD.open(path);
	if (!d || !d.isDirectory())
		return Dir();
	return Dir(new Dir::Impl{d});
}

bool exists(const char* path) { return SD.exists(path); }
bool mkdir(const char* path) { return SD.mkdir(path); }
}

}

#endif
