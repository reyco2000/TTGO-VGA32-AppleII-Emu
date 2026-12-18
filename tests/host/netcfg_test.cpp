/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : netcfg_test.cpp
 *  Module : Host test of src/Net/NetConfig.h: reading the keys
 *           of /apple/network.cfg and writing them back.
 * ============================================================
*/

#include <cstdio>
#include <cstring>

#include "NetConfig.h"

static int failures = 0, checks = 0;

static void check(bool ok, const char* what)
{
	checks++;
	if (!ok)
	{
		printf("  FAIL %s\n", what);
		failures++;
	}
}

static void TestOnOff()
{
	check(!netCfgNetwork(nullptr), "no file: network off");
	check(!netCfgNetwork(""), "empty file: network off");
	check(netCfgNetwork("network=on\n"), "network=on");
	check(netCfgNetwork("  NETWORK = On \r\n"), "any case, blanks, CRLF");
	check(!netCfgNetwork("network=on\nnetwork=off\n"), "the last line counts");
	check(netCfgNetwork("network=on\nnetwork=maybe\n"), "an unknown value is skipped");
	check(!netCfgNetwork("networks=on\n"), "a longer key is not network");
	check(netCfgDebug("network=on\ndebug=on"), "debug=on, no final newline");
	check(!netCfgDebug("network=on\n"), "no debug line: off");
}

static void TestWifi()
{
	NetWifi w;
	check(netCfgWifi(nullptr, &w) == WifiCfg::None, "no file: none");
	check(netCfgWifi("ssid=\n", &w) == WifiCfg::None, "empty ssid: none");
	check(netCfgWifi("ssid=HomeNet\npassword=hunter22pass\n", &w) == WifiCfg::Ok &&
	      !strcmp(w.ssid, "HomeNet") && !strcmp(w.password, "hunter22pass"), "ssid and password");
	check(netCfgWifi("ssid = My Net \npassword= a=b=c=d=e \n", &w) == WifiCfg::Ok &&
	      !strcmp(w.ssid, "My Net") && !strcmp(w.password, "a=b=c=d=e"), "inner blanks and = kept, ends trimmed");
	check(netCfgWifi("ssid=Open\n", &w) == WifiCfg::Ok && w.password[0] == 0, "open network");
	check(netCfgWifi("ssid=x\npassword=short\n", &w) == WifiCfg::BadPassword && w.ssid[0] == 0, "short password");
	check(netCfgWifi("ssid=123456789012345678901234567890123\n", &w) == WifiCfg::SsidTooLong, "33-byte ssid");
	check(netCfgWifi("ssid=a\nssid=b\n", &w) == WifiCfg::Ok && !strcmp(w.ssid, "b"), "last ssid counts");
}

static void TestSerialize()
{
	char out[kNetCfgMax + kNetCfgSlack];
	const char* old = "# my notes\nnetwork=off\nssid=Old\npassword=oldpass99\ndebug=on\n";

	check(netCfgSerializeOnOff("network", true, old, out, sizeof out), "network on fits");
	check(!strcmp(out, "# my notes\nssid=Old\npassword=oldpass99\ndebug=on\nnetwork=on\n"), "network replaced, rest kept");
	check(netCfgNetwork(out), "network reads back on");

	check(netCfgSerializeWifi("HomeNet", "hunter22pass", old, out, sizeof out), "wifi fits");
	NetWifi w;
	check(netCfgWifi(out, &w) == WifiCfg::Ok && !strcmp(w.ssid, "HomeNet") && !strcmp(w.password, "hunter22pass"),
	      "wifi reads back");
	check(strstr(out, "Old") == nullptr && strstr(out, "# my notes") != nullptr, "old ssid gone, notes kept");

	check(netCfgSerializeWifi("Open", "", old, out, sizeof out) && !strstr(out, "password"), "open: no password line");
	check(netCfgSerializeWifi(nullptr, nullptr, old, out, sizeof out) &&
	      netCfgWifi(out, &w) == WifiCfg::None, "forget");
	check(!netCfgSerializeWifi(" lead", "hunter22pass", old, out, sizeof out), "a leading blank refused");
	check(!netCfgSerializeWifi("x", "short", old, out, sizeof out), "a short password refused");
	check(!netCfgSerializeWifi("x", "line\nbreak", old, out, sizeof out), "a line end refused");

	check(netCfgSerializeOnOff("debug", false, nullptr, out, sizeof out) && !strcmp(out, "debug=off\n"), "from no file");
	char tiny[8];
	check(!netCfgSerializeOnOff("debug", true, old, tiny, sizeof tiny), "too small refused");
}

int main()
{
	TestOnOff();
	TestWifi();
	TestSerialize();
	if (failures)
	{
		printf("FAIL %d of %d checks\n", failures, checks);
		return 1;
	}
	printf("PASS %d checks\n", checks);
	return 0;
}
