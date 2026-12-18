/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : NetConfig.h
 *  Module : /apple/network.cfg, the network settings: its format,
 *           read and written as text. Free of the board, so
 *           tests/host/netcfg_test.cpp runs it. Ported from the
 *           CoCo3 emulator's net_config.h, DriveWire left out.
 * ============================================================
 *
 * Plain text, a "key=value" a line:
 *
 *   network=on      start WiFi at boot (default off: no WiFi, no RAM for it)
 *   ssid=<name>     the network to join, 1 to 32 bytes
 *   password=<key>  its WPA2 passphrase, 8 to 63 bytes; none for an open network
 *   debug=on        the HTTP debug API (default off); used only with network=on
 *
 * The key in any case, blanks around it and the = allowed, CRLF or LF. The
 * value is the rest of the line after the first =, blanks trimmed at both
 * ends: a password may hold an =, not a leading or trailing blank. For each
 * key the last line counts (for network= and debug= the last with on or off).
 * Any other line is kept when the file is written: each save replaces only
 * its own keys.
*/

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The most of the file read or written; past it the file counts as unreadable.
constexpr size_t kNetCfgMax = 1024;
// What a save can add to the old text: ssid= and password= at their longest.
constexpr size_t kNetCfgSlack = 128;

// The 802.11 limits esp_wifi takes (wifi_sta_config_t).
constexpr size_t kWifiSsidMax = 32, kWifiPassMin = 8, kWifiPassMax = 63;

enum class WifiCfg : uint8_t { None, Ok, SsidTooLong, BadPassword };

struct NetWifi
{
	char ssid[kWifiSsidMax + 1];
	char password[kWifiPassMax + 1];  // "" for an open network
};

namespace netcfg_detail
{

inline bool blank(char c) { return c == ' ' || c == '\t'; }

// s (len bytes) starts with word, any case; word is in lower case
inline bool startsNoCase(const char* s, size_t len, const char* word)
{
	for (size_t i = 0; word[i]; i++)
	{
		char c = i < len ? s[i] : 0;
		if ((c >= 'A' && c <= 'Z' ? char(c + 32) : c) != word[i])
			return false;
	}
	return true;
}

// The line at text: its length without LF or CRLF, and where the next starts.
inline size_t lineAt(const char* text, const char** next)
{
	const char* eol = strchr(text, '\n');
	size_t len = eol ? size_t(eol - text) : strlen(text);
	*next = eol ? eol + 1 : text + len;
	if (len > 0 && text[len - 1] == '\r')
		len--;
	return len;
}

// A "<key> = <value>" line (key in lower case): true, with the value.
inline bool keyLine(const char* s, size_t len, const char* key, const char** value, size_t* vlen)
{
	const char* end = s + len;
	while (s < end && blank(*s))
		s++;
	size_t kl = strlen(key);
	if (size_t(end - s) < kl || !startsNoCase(s, kl, key))
		return false;
	s += kl;
	while (s < end && blank(*s))
		s++;
	if (s == end || *s != '=')
		return false;
	s++;
	while (s < end && blank(*s))
		s++;
	while (end > s && blank(end[-1]))
		end--;
	*value = s;
	*vlen = size_t(end - s);
	return true;
}

// The last on/off of key in text, def when there is none.
inline bool onOff(const char* text, const char* key, bool def)
{
	bool on = def;
	while (text && *text)
	{
		const char* next;
		size_t len = lineAt(text, &next);
		const char* v;
		size_t vlen;
		if (keyLine(text, len, key, &v, &vlen))
		{
			if (vlen == 2 && startsNoCase(v, vlen, "on"))
				on = true;
			else if (vlen == 3 && startsNoCase(v, vlen, "off"))
				on = false;
		}
		text = next;
	}
	return on;
}

// The lines of old into out at *off, but those of keys (null-terminated).
// False if out (n bytes) is too small.
inline bool copyLinesWithout(const char* old, const char* const* keys, char* out, size_t n, size_t* off)
{
	while (old && *old)
	{
		const char* next;
		size_t len = lineAt(old, &next);
		bool drop = false;
		for (const char* const* k = keys; *k && !drop; k++)
		{
			const char* v;
			size_t vlen;
			drop = keyLine(old, len, *k, &v, &vlen);
		}
		if (!drop)
		{
			if (*off + len + 1 >= n)
				return false;
			memcpy(out + *off, old, len);
			*off += len;
			out[(*off)++] = '\n';
		}
		old = next;
	}
	if (*off >= n)
		return false;
	out[*off] = 0;
	return true;
}

// line appended at *off; false if it does not fit
inline bool append(const char* line, char* out, size_t n, size_t* off)
{
	size_t l = strlen(line);
	if (*off + l >= n)
		return false;
	memcpy(out + *off, line, l + 1);
	*off += l;
	return true;
}

} // namespace netcfg_detail

// network= and debug=: off unless the file says on
inline bool netCfgNetwork(const char* text) { return netcfg_detail::onOff(text, "network", false); }
inline bool netCfgDebug(const char* text) { return netcfg_detail::onOff(text, "debug", false); }

// The ssid= and password= of text (null: no file) into *out. Ok only with an
// SSID that fits and a password of 0 or 8..63 bytes; otherwise *out is zeros.
// None: no ssid= line, or an empty one.
inline WifiCfg netCfgWifi(const char* text, NetWifi* out)
{
	using namespace netcfg_detail;
	memset(out, 0, sizeof *out);
	const char *ssid = nullptr, *pass = nullptr;
	size_t ssidLen = 0, passLen = 0;
	while (text && *text)
	{
		const char* next;
		size_t len = lineAt(text, &next);
		const char* v;
		size_t vlen;
		if (keyLine(text, len, "ssid", &v, &vlen))
		{
			ssid = v;
			ssidLen = vlen;
		}
		else if (keyLine(text, len, "password", &v, &vlen))
		{
			pass = v;
			passLen = vlen;
		}
		text = next;
	}
	if (!ssid || ssidLen == 0)
		return WifiCfg::None;
	if (ssidLen > kWifiSsidMax)
		return WifiCfg::SsidTooLong;
	if (passLen > kWifiPassMax || (passLen > 0 && passLen < kWifiPassMin))
		return WifiCfg::BadPassword;
	memcpy(out->ssid, ssid, ssidLen);
	if (pass)
		memcpy(out->password, pass, passLen);
	return WifiCfg::Ok;
}

// A value the file can hold as it is: no blank at either end, no line end.
inline bool netCfgValueKeeps(const char* v)
{
	size_t n = strlen(v);
	if (strchr(v, '\n') || strchr(v, '\r'))
		return false;
	return n == 0 || (!netcfg_detail::blank(v[0]) && !netcfg_detail::blank(v[n - 1]));
}

// The file to write for key=on|off (network or debug): old's lines but that
// key's, then the new line. False if out (n bytes) is too small.
inline bool netCfgSerializeOnOff(const char* key, bool on, const char* old, char* out, size_t n)
{
	using namespace netcfg_detail;
	const char* const keys[] = { key, nullptr };
	size_t off = 0;
	if (!copyLinesWithout(old, keys, out, n, &off))
		return false;
	char line[32];
	snprintf(line, sizeof line, "%s=%s\n", key, on ? "on" : "off");
	return append(line, out, n, &off);
}

// The file to write for the WiFi screen: old's lines but ssid= and password=,
// then "ssid=<ssid>" and, unless pass is empty, "password=<pass>". ssid null
// or "": only the removal (Forget). False if out is too small, or for values
// netCfgWifi would not read back as they are.
inline bool netCfgSerializeWifi(const char* ssid, const char* pass, const char* old, char* out, size_t n)
{
	using namespace netcfg_detail;
	bool set = ssid && ssid[0];
	if (!pass)
		pass = "";
	if (set)
	{
		size_t s = strlen(ssid), p = strlen(pass);
		if (s > kWifiSsidMax || p > kWifiPassMax || (p > 0 && p < kWifiPassMin))
			return false;
		if (!netCfgValueKeeps(ssid) || !netCfgValueKeeps(pass))
			return false;
	}
	const char* const keys[] = { "ssid", "password", nullptr };
	size_t off = 0;
	if (!copyLinesWithout(old, keys, out, n, &off))
		return false;
	if (!set)
		return true;
	char line[48 + kWifiPassMax];
	snprintf(line, sizeof line, "ssid=%s\n", ssid);
	if (!append(line, out, n, &off))
		return false;
	if (!pass[0])
		return true;
	snprintf(line, sizeof line, "password=%s\n", pass);
	return append(line, out, n, &off);
}
