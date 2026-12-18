/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : debuglogic_test.cpp
 *  Module : Host test of src/Net/DebugLogic.h and WifiLogic.h:
 *           the HTTP API's parsing, JSON, request slot, 6502
 *           registers, key table, and the WiFi link's retries.
 * ============================================================
*/

#include <cstdio>
#include <cstring>

#include "DebugLogic.h"
#include "WifiLogic.h"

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

static void TestParse()
{
	uint32_t v = 0;
	check(dbgParseU32("123", &v) && v == 123, "decimal");
	check(dbgParseU32("0xC000", &v) && v == 0xC000, "hex");
	check(!dbgParseU32("0x", &v) && !dbgParseU32("-1", &v) && !dbgParseU32("4294967296", &v), "bad numbers");
	uint8_t b[4];
	check(dbgHexDecode("a9ff", b, 4) == 2 && b[0] == 0xA9 && b[1] == 0xFF, "hex decode");
	check(dbgHexDecode("a9f", b, 4) == -1 && dbgHexDecode("zz", b, 4) == -1, "bad hex");
	char out[32];
	DbgArgs args{"addr=0x300&data=20FE", "addr=0x400&resume=1&path=%2Fgames%2FA+B.dsk"};
	check(args.u32("addr", &v) == DbgArg::Ok && v == 0x300, "body before query");
	check(args.flag("resume"), "flag");
	check(args.get("path", out, sizeof out) == DbgArg::Ok && !strcmp(out, "/games/A B.dsk"), "url decode");
	check(args.get("none", out, sizeof out) == DbgArg::Absent, "absent");
	check(dbgMemRange(0xFFF0, 16, 0x10000) && !dbgMemRange(0xFFF0, 17, 0x10000) && !dbgMemRange(0, 0, 0x10000),
	      "memory range");
}

static void TestJson()
{
	char buf[128];
	DbgJson j(buf, sizeof buf);
	j.open('{').key("ok").b(true).key("name").s("A \"q\"\n").key("n").u(7).key("l").open('[').u(1).u(2).close(']').close('}');
	check(j.ok() && !strcmp(buf, "{\"ok\":true,\"name\":\"A \\\"q\\\"\\n\",\"n\":7,\"l\":[1,2]}"), "json");
	char tiny[6];
	DbgJson t(tiny, sizeof tiny);
	t.open('{').key("long").s("value").close('}');
	check(!t.ok() && strlen(tiny) < sizeof tiny, "json overflow stops");
}

static int ran = 0;
static void Bump(void* p) { ran += *(int*)p; }

static void TestSlot()
{
	DbgSlot s;
	int add = 5;
	check(s.submit(Bump, &add) && !s.submit(Bump, &add), "one at a time");
	check(s.cancel() && !s.done(), "a pending one cancels");
	check(s.submit(Bump, &add) && s.service() && s.done() && ran == 5, "serviced");
	check(!s.cancel(), "a done one does not cancel");
	s.release();
	check(!s.service() && s.submit(Bump, &add), "empty again");
}

static void TestRegs()
{
	DbgArgs args{nullptr, "a=0x55&sp=0xF0&pc=0x0300&p=0x30"};
	DbgRegWrite w;
	const char* bad = nullptr;
	check(dbgRegParse(args, &w, &bad) && w.mask == (kDbgRegA | kDbgRegS | kDbgRegPc | kDbgRegP), "parse");
	DbgRegs6502 r;
	r.x = 9;
	dbgRegApply(w, r);
	check(r.a == 0x55 && r.s == 0xF0 && r.pc == 0x300 && r.p == 0x30 && r.x == 9, "apply");
	DbgArgs big{nullptr, "a=256"};
	check(!dbgRegParse(big, &w, &bad) && !strcmp(bad, "a"), "too big refused");
	char buf[256];
	DbgJson j(buf, sizeof buf);
	r.p = 0x83;   // N, Z, C
	dbgRegsJson(r, true, 1234, j);
	check(j.ok() && strstr(buf, "\"pc\":768") && strstr(buf, "\"N\":1") && strstr(buf, "\"V\":0") &&
	      strstr(buf, "\"C\":1") && strstr(buf, "\"cpu\":\"65C02\"") && strstr(buf, "\"cycles\":1234"), "json");
}

static void TestKeys()
{
	check(dbgHidToApple(0x04, false, false, true) == 'a', "//e lower case");
	check(dbgHidToApple(0x04, false, false, false) == 'A', "][+ capitals");
	check(dbgHidToApple(0x04, true, false, true) == 'A', "shift");
	check(dbgHidToApple(0x06, false, true, true) == 0x03, "ctrl-C");
	check(dbgHidToApple(0x1E, true, false, true) == '!', "shift-1");
	check(dbgHidToApple(0x27, false, false, true) == '0', "0");
	check(dbgHidToApple(0x28, false, false, true) == 0x0D, "Return");
	check(dbgHidToApple(0x50, false, false, true) == 0x08 && dbgHidToApple(0x4F, false, false, true) == 0x15, "arrows");
	check(dbgHidToApple(0x34, true, false, true) == '"' && dbgHidToApple(0x31, false, false, true) == '\\', "symbols");
	check(dbgHidToApple(0x3A, false, false, true) == -1, "F1 has no code");
}

static void TestCfgJson()
{
	char buf[256];
	DbgJson j(buf, sizeof buf);
	dbgCfgJson("network=on\nssid=HomeNet\npassword=hunter22pass\n# note\nnetwork=off\n", j);
	check(j.ok() && !strstr(buf, "hunter22pass") && strstr(buf, "\"password\":\"set\"") &&
	      strstr(buf, "\"network\":\"off\"") && strstr(buf, "\"ssid\":\"HomeNet\""), "nvram hides the password");
}

static void TestWifiLink()
{
	WifiLink l;
	const uint8_t ip[4] = {192, 168, 1, 50};
	char t[24];
	l.connecting();
	l.disconnected(15, 1000);
	check(l.state() == WifiState::Failed && l.retrying() && !l.retryDue(1999) && l.retryDue(2000), "retry after 1 s");
	l.connecting();
	l.disconnected(15, 3000);
	check(!l.retryDue(4999) && l.retryDue(5000), "back-off doubles");
	l.connecting();
	l.gotIp(ip, 6000);
	l.text(t, sizeof t);
	check(l.state() == WifiState::Connected && !strcmp(t, "192.168.1.50"), "connected shows the IP");
	l.stop(7000);
	l.disconnected(8, 7100);
	check(l.state() == WifiState::Stopped && !l.retrying(), "a menu stop's leave is no failure");
	WifiNet nets[3];
	int n = 0;
	wifiNetAdd(nets, n, 3, (const uint8_t*)"A", 1, -70, true);
	wifiNetAdd(nets, n, 3, (const uint8_t*)"B", 1, -50, true);
	wifiNetAdd(nets, n, 3, (const uint8_t*)"A", 1, -40, true);
	wifiNetAdd(nets, n, 3, (const uint8_t*)"", 0, -10, false);
	check(n == 2 && !strcmp(nets[0].ssid, "A") && nets[0].rssi == -40, "scan list: strongest first, one per SSID");
}

int main()
{
	TestParse();
	TestJson();
	TestSlot();
	TestRegs();
	TestKeys();
	TestCfgJson();
	TestWifiLink();
	if (failures)
	{
		printf("FAIL %d of %d checks\n", failures, checks);
		return 1;
	}
	printf("PASS %d checks\n", checks);
	return 0;
}
