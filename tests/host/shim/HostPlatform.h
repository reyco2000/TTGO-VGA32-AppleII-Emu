/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : HostPlatform.h
 *  Module : Platform.h for the host tests: files live in a map the
 *           test can fill and inspect, the serial port is two
 *           queues, and the clock moves when the test says so.
 *           Included by Platform.h itself, so a test needs no
 *           extra source file.
 * ============================================================
*/

#pragma once

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>

// What the code under test has written to the UART
inline std::string& HostSerialTx() { static std::string tx; return tx; }
// What it will read from the UART, oldest first
inline std::deque<int>& HostSerialRx() { static std::deque<int> rx; return rx; }
// The clock millis() returns; tests move it by hand
inline unsigned long& HostMillis() { static unsigned long ms = 0; return ms; }
// The whole card: path -> contents
inline std::map<std::string, std::string>& HostFiles()
{
	static std::map<std::string, std::string> files;
	return files;
}
// How often each file was flushed to the card
inline std::map<std::string, int>& HostFlushes() { static std::map<std::string, int> n; return n; }
// Set to make the card refuse: flush() then reports failure
inline bool& HostFlushFails() { static bool fails = false; return fails; }

namespace plat
{

inline uint32_t millis() { return (uint32_t)HostMillis(); }
inline uint32_t micros() { return (uint32_t)HostMillis() * 1000; }
inline void delayMs(uint32_t) {}
inline void speakerFlip() {}
inline void speakerFlipAt(uint32_t) {}
inline void restart() {}

namespace console
{
inline void printf(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
}
inline void println(const char* s) { puts(s); }
inline void writeRaw(uint8_t b) { HostSerialTx().push_back((char)b); }
inline void ringPrintf(const char*, ...) {}
inline size_t logCopy(char* out, size_t n)
{
	if (n)
		out[0] = 0;
	return 0;
}
inline int  available() { return (int)HostSerialRx().size(); }
inline int  read()
{
	if (HostSerialRx().empty())
		return -1;
	int c = HostSerialRx().front();
	HostSerialRx().pop_front();
	return c;
}
}

struct File::Impl
{
	std::string path;
	bool writing;
	size_t pos;
};

inline File::File() {}
inline File::File(Impl* i) : impl(i) {}
inline File::~File() {}
inline File::File(File&& other) : impl(std::move(other.impl)) {}
inline File& File::operator=(File&& other) { impl = std::move(other.impl); return *this; }
inline File::operator bool() const { return (bool)impl; }

inline int File::read(uint8_t* buf, int len)
{
	if (!impl)
		return -1;
	const std::string& data = HostFiles()[impl->path];
	int n = 0;
	while (n < len && impl->pos < data.size())
		buf[n++] = (uint8_t)data[impl->pos++];
	return n;
}

inline size_t File::write(const uint8_t* buf, size_t len)
{
	if (!impl || !impl->writing)
		return 0;
	std::string& data = HostFiles()[impl->path];
	if (data.size() < impl->pos + len)
		data.resize(impl->pos + len);
	data.replace(impl->pos, len, (const char*)buf, len);
	impl->pos += len;
	return len;
}

inline bool File::seek(size_t pos)
{
	if (!impl)
		return false;
	impl->pos = pos;
	return true;
}

inline size_t File::size() { return impl ? HostFiles()[impl->path].size() : 0; }
inline bool File::flush()
{
	if (!impl || HostFlushFails())
		return false;
	HostFlushes()[impl->path]++;
	return true;
}
inline void File::close() { impl.reset(); }

struct Dir::Impl {};
inline Dir::Dir() {}
inline Dir::Dir(Impl* i) : impl(i) {}
inline Dir::~Dir() {}
inline Dir::Dir(Dir&& other) : impl(std::move(other.impl)) {}
inline Dir& Dir::operator=(Dir&& other) { impl = std::move(other.impl); return *this; }
inline Dir::operator bool() const { return (bool)impl; }
inline bool Dir::next(DirEntry&) { return false; }

namespace storage
{
inline File open(const char* path, const char* mode)
{
	bool append = mode[0] == 'a';
	if (mode[0] == 'w')
	{
		HostFiles()[path].clear();
		return File(new File::Impl{path, true, 0});
	}
	// reading, and updating in place, need the file to exist already
	if (!append && !HostFiles().count(path))
		return File();
	bool writing = append || strchr(mode, '+');
	return File(new File::Impl{path, writing, append ? HostFiles()[path].size() : 0});
}
inline bool remove(const char* path) { return HostFiles().erase(path) != 0; }
inline bool rename(const char* from, const char* to)
{
	if (!HostFiles().count(from) || HostFiles().count(to))
		return false;
	HostFiles()[to] = HostFiles()[from];
	HostFiles().erase(from);
	return true;
}
inline Dir  openDir(const char*) { return Dir(); }
inline bool exists(const char* path) { return HostFiles().count(path) != 0; }
inline bool mkdir(const char*) { return true; }
}

}
