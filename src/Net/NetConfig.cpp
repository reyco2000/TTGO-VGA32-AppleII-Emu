/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : NetConfig.cpp
 *  Module : Reads and writes /apple/network.cfg (the format is
 *           NetConfig.h's). A save writes network.tmp, then
 *           replaces the file with it, so a power cut leaves one
 *           whole copy: a boot that finds only the .tmp reads it.
 *           The menu (emulation task) and the HTTP task may both
 *           save: one lock around each read-modify-write. The
 *           buffers come from the heap for the call and are
 *           zeroed before they go back, as they held the password.
 * ============================================================
*/

#include "Network.h"
#include "../Platform/Platform.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char* const CFG_DIR = "/apple";
static const char* const CFG_PATH = "/apple/network.cfg";
static const char* const TMP_PATH = "/apple/network.tmp";

static bool running, saved, debugSaved;
static char savedSsid[kWifiSsidMax + 1];

static StaticSemaphore_t lockMem;
static SemaphoreHandle_t lock;

struct CfgLock
{
	CfgLock() { xSemaphoreTake(lock, portMAX_DELAY); }
	~CfgLock() { xSemaphoreGive(lock); }
};

static void WipeFree(char* p, size_t n)
{
	for (volatile char* q = p; p && q < p + n; q++)
		*q = 0;
	free(p);
}

// The file into buf (cap with the NUL): its length, 0 when there is none,
// -1 when it cannot be read or is bigger than cap - 1.
static int ReadFile(const char* path, char* buf, size_t cap)
{
	buf[0] = 0;
	if (!plat::storage::exists(path))
		return 0;
	plat::File f = plat::storage::open(path, "r");
	if (!f)
		return -1;
	size_t size = f.size();
	if (size >= cap)
		return -1;
	int n = size ? f.read((uint8_t*)buf, (int)size) : 0;
	if (n != (int)size)
		return -1;
	buf[n] = 0;
	return n;
}

static int ReadCfg(char* buf, size_t cap)
{
	int n = ReadFile(CFG_PATH, buf, cap);
	// a save cut short between the remove and the rename
	if (n == 0 && plat::storage::exists(TMP_PATH))
		n = ReadFile(TMP_PATH, buf, cap);
	return n;
}

static bool WriteCfg(const char* text)
{
	plat::storage::mkdir(CFG_DIR);          // there already is fine
	{
		plat::File f = plat::storage::open(TMP_PATH, "w");
		if (!f)
			return false;
		size_t n = strlen(text);
		if (f.write((const uint8_t*)text, n) != n || !f.flush())
			return false;
	}
	plat::storage::remove(CFG_PATH);
	return plat::storage::rename(TMP_PATH, CFG_PATH);
}

// A save: serialize(old, out, n) makes the new file from the old one. A file
// that cannot be read is left alone: replacing it would lose its other lines.
template <class F>
static bool Save(F serialize)
{
	CfgLock l;
	char* old = (char*)malloc(kNetCfgMax + 1);
	char* out = (char*)malloc(kNetCfgMax + kNetCfgSlack);
	bool ok = false;
	if (old && out)
	{
		int n = ReadCfg(old, kNetCfgMax + 1);
		ok = n >= 0 && serialize(n > 0 ? old : nullptr, out, kNetCfgMax + kNetCfgSlack) && WriteCfg(out);
	}
	WipeFree(old, kNetCfgMax + 1);
	WipeFree(out, kNetCfgMax + kNetCfgSlack);
	return ok;
}

bool NetConfigLoad(NetWifi* wifi, WifiCfg* cfg, bool* debug)
{
	if (!lock)
		lock = xSemaphoreCreateMutexStatic(&lockMem);
	running = saved = debugSaved = false;
	*debug = false;
	*cfg = netCfgWifi(nullptr, wifi);
	char* buf = (char*)malloc(kNetCfgMax + 1);
	if (!buf)
		return false;
	int n = ReadCfg(buf, kNetCfgMax + 1);
	if (n == 0)
		plat::console::println("[net] no /apple/network.cfg: network off");
	else if (n < 0)
		plat::console::println("[net] /apple/network.cfg unreadable: network off");
	else
	{
		running = saved = netCfgNetwork(buf);
		debugSaved = *debug = netCfgDebug(buf);
		*cfg = netCfgWifi(buf, wifi);
		if (*cfg == WifiCfg::Ok)
			strcpy(savedSsid, wifi->ssid);
		// the SSID may be shown; the password only as set or not
		plat::console::printf("[net] network %s, debug %s, %s%s%s\n", running ? "on" : "off", *debug ? "on" : "off",
		                      *cfg == WifiCfg::Ok ? "ssid \"" : *cfg == WifiCfg::None ? "no ssid" : "bad ssid or password",
		                      *cfg == WifiCfg::Ok ? wifi->ssid : "",
		                      *cfg == WifiCfg::Ok ? (wifi->password[0] ? "\", password set" : "\", open") : "");
	}
	WipeFree(buf, kNetCfgMax + 1);
	return running;
}

bool NetConfigSaveNetwork(bool on)
{
	bool ok = Save([on](const char* old, char* out, size_t n) {
		return netCfgSerializeOnOff("network", on, old, out, n);
	});
	if (ok)
		saved = on;
	plat::console::printf("[net] network %s for the next boot%s\n", on ? "on" : "off", ok ? "" : ": save FAILED");
	return ok;
}

bool NetConfigSaveDebug(bool on)
{
	bool ok = Save([on](const char* old, char* out, size_t n) {
		return netCfgSerializeOnOff("debug", on, old, out, n);
	});
	if (ok)
		debugSaved = on;
	plat::console::printf("[net] debug %s%s\n", on ? "on" : "off", ok ? "" : ": save FAILED");
	return ok;
}

bool NetConfigSaveWifi(const char* ssid, const char* pass, char* why, size_t whyLen)
{
	bool set = ssid && ssid[0];
	snprintf(why, whyLen, "%s", "");
	if (set && !netCfgValueKeeps(ssid))
	{
		snprintf(why, whyLen, "spaces at the name's ends");
		return false;
	}
	bool ok = Save([&](const char* old, char* out, size_t n) {
		return netCfgSerializeWifi(ssid, pass, old, out, n);
	});
	if (!ok)
		snprintf(why, whyLen, "cannot write the card");
	else
		snprintf(savedSsid, sizeof savedSsid, "%s", set ? ssid : "");
	plat::console::printf("[net] wifi %s%s%s\n", set ? "saved: " : "forgotten", set ? ssid : "", ok ? "" : ", save FAILED");
	return ok;
}

WifiCfg NetConfigReadWifi(NetWifi* wifi)
{
	CfgLock l;
	WifiCfg cfg = netCfgWifi(nullptr, wifi);
	char* buf = (char*)malloc(kNetCfgMax + 1);
	if (!buf)
		return cfg;
	if (ReadCfg(buf, kNetCfgMax + 1) > 0)
		cfg = netCfgWifi(buf, wifi);
	WipeFree(buf, kNetCfgMax + 1);
	return cfg;
}

int NetConfigReadRaw(char* buf, size_t cap)
{
	CfgLock l;
	return ReadCfg(buf, cap);
}

bool NetRunning() { return running; }
bool NetSaved() { return saved; }
bool NetDebugSaved() { return debugSaved; }
const char* NetSavedSsid() { return savedSsid; }
