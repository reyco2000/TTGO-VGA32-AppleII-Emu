/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : DebugServer.cpp
 *  Module : The HTTP debug API on port 80, on ESP-IDF's
 *           esp_http_server. Routes and JSON field names are the
 *           CoCo3 emulator's (and TTGO-VGA32-COCO's), so its MCP
 *           bridge drives this machine too. docs/DEBUG_API.md
 *           lists them.
 * ============================================================
 *
 * One httpd task on core 1, one socket (a new client replaces an idle one),
 * its buffers one block in PSRAM taken at start and freed at stop. Off is
 * nothing: no task, no socket, no buffer.
 *
 * Anything that touches the machine runs on the emulation task through one
 * DbgSlot: between frames, while the API holds the machine paused, and while
 * the menu waits for a key. So requests answer with the menu open too.
 *
 * No authentication, no TLS: for a trusted LAN only.
*/

#include "Network.h"
#include "DebugLogic.h"
#include "PngIndexed.h"
#include "../AppleII/Apple2Machine.h"
#include "../AppleII/RomLoader.h"
#include "../Platform/Platform.h"
#include "../Supervisor/SupervisorUI.h"
#include "../Tools/Bootloader.h"
#include "../Tools/Log.h"
#include "../Tools/Settings.h"
#include "../VGA/VGA.h"
#include "../Version.h"
#include <atomic>
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace
{

const uint32_t STACK = 4096;
const UBaseType_t PRIORITY = 2;
const BaseType_t CORE = 1;
const uint16_t MAX_URI_HANDLERS = 20;
const uint32_t EMU_TIMEOUT_MS = 1000;       // then 504
const uint32_t PAUSE_WAIT_MS = 500;
const uint32_t TOGGLE_WAIT_MS = 500;
const uint32_t RESTART_DELAY_MS = 500;      // after a machine switch's reply
const uint32_t API_VERSION = 1;
// The screenshot goes out a TCP segment at a time with a yield between:
// one large write lets lwIP queue more internal-RAM buffers than WiFi spares.
const size_t SHOT_CHUNK = 1460;
const uint16_t SHOT_W = VGA_WIDTH, SHOT_H = VGA_HEIGHT;
const uint32_t SHOT_LIMIT_MS = 30000;
const int SHOT_TIMEOUTS = 2;

const size_t QUERY_MAX = CONFIG_HTTPD_MAX_URI_LEN;
const size_t BODY_MAX = 2 * kDbgMaxXfer + 512;      // data= as hex, and the rest
const size_t VAL_MAX = 2 * kDbgMaxXfer;
const size_t OUT_MAX = 2 * kDbgMaxXfer + 256;       // /api/mem's reply, the largest

struct Work
{
	char query[QUERY_MAX + 1];
	char body[BODY_MAX + 1];        // also network.cfg for /api/nvram
	char val[VAL_MAX + 1];
	uint8_t data[kDbgMaxXfer];
	char out[OUT_MAX];
};
static_assert(BODY_MAX >= kNetCfgMax, "nvram reads the file into body");
static_assert(OUT_MAX >= SHOT_CHUNK && VAL_MAX >= SHOT_W, "the screenshot's send buffer and row");

const char* const HTTP_503 = "503 Service Unavailable";
const char* const HTTP_504 = "504 Gateway Timeout";

Apple2Machine* machine;
SemaphoreHandle_t lock;             // start and stop
bool network;
bool startFailed;
std::atomic<bool> enabled{false};
std::atomic<bool> running{false};   // the server is up: the emulation task services the slot
std::atomic<bool> paused{false};    // POST /api/pause holds the machine
std::atomic<bool> menuOpen{false};
std::atomic<uint32_t> restartAt{0}; // a machine switch restarts the board then (0: none)
httpd_handle_t server;
Work* work;
char url[32];
DbgSlot slot;

struct Lock
{
	Lock() { if (lock) xSemaphoreTake(lock, portMAX_DELAY); }
	~Lock() { if (lock) xSemaphoreGive(lock); }
};

// fn(ctx) on the emulation task. False if it did not take it in time (then
// it never ran).
bool RunOnEmu(DbgSlot::Fn fn, void* ctx)
{
	if (!slot.submit(fn, ctx))
		return false;
	uint32_t t0 = plat::millis();
	while (!slot.done())
	{
		if (plat::millis() - t0 >= EMU_TIMEOUT_MS)
		{
			if (slot.cancel())
				return false;
			// taken: it runs now and is short
			while (!slot.done())
				vTaskDelay(1);
			break;
		}
		vTaskDelay(1);
	}
	slot.release();
	return true;
}

// --- replies -------------------------------------------------------------------

esp_err_t SendJson(httpd_req_t* req, const char* status, const char* body, size_t len)
{
	httpd_resp_set_status(req, status);
	httpd_resp_set_type(req, HTTPD_TYPE_JSON);
	return httpd_resp_send(req, body, (ssize_t)len);
}

esp_err_t SendErr(httpd_req_t* req, const char* status, const char* msg)
{
	char b[128];
	DbgJson j(b, sizeof b);
	j.open('{').key("error").s(msg).close('}');
	return SendJson(req, status, b, j.size());
}

esp_err_t SendOut(httpd_req_t* req, const DbgJson& j)
{
	if (!j.ok())
		return SendErr(req, HTTPD_500, "reply too big");
	return SendJson(req, HTTPD_200, j.c_str(), j.size());
}

esp_err_t SendTimeout(httpd_req_t* req) { return SendErr(req, HTTP_504, "rpc timeout"); }

// The server is to stop: a stream or a body read ends at its next piece.
bool ServerWanted()
{
	return enabled.load(std::memory_order_relaxed) && WifiGetState() == WifiState::Connected;
}

// The query string and the form body into work, as *a. False once a 400 went.
bool ReadArgs(httpd_req_t* req, DbgArgs* a)
{
	Work& w = *work;
	a->body = a->query = nullptr;
	size_t ql = httpd_req_get_url_query_len(req);
	if (ql)
	{
		if (ql > QUERY_MAX || httpd_req_get_url_query_str(req, w.query, sizeof w.query) != ESP_OK)
		{
			SendErr(req, HTTPD_400, "query too long");
			return false;
		}
		a->query = w.query;
	}
	size_t len = req->content_len;
	if (len)
	{
		if (len > BODY_MAX)
		{
			SendErr(req, HTTPD_400, "body too big");
			return false;
		}
		size_t got = 0;
		for (int timeouts = 0; got < len;)
		{
			int r = httpd_req_recv(req, w.body + got, len - got);
			if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3 && ServerWanted())
				continue;
			if (r <= 0)
			{
				SendErr(req, HTTPD_400, "body cut short");
				return false;
			}
			got += (size_t)r;
		}
		w.body[got] = 0;
		a->body = w.body;
	}
	return true;
}

// A number argument: true with *v (left alone when absent), false once a 400 went.
bool ArgU32(httpd_req_t* req, const DbgArgs& a, const char* key, uint32_t* v, uint32_t max)
{
	uint32_t n = *v;
	DbgArg r = a.u32(key, &n);
	if (r == DbgArg::Bad || (r == DbgArg::Ok && n > max))
	{
		char msg[40];
		snprintf(msg, sizeof msg, "bad %s", key);
		SendErr(req, HTTPD_400, msg);
		return false;
	}
	*v = n;
	return true;
}

// --- pause ---------------------------------------------------------------------

esp_err_t PausedReply(httpd_req_t* req)
{
	char b[32];
	DbgJson j(b, sizeof b);
	j.open('{').key("paused").b(paused.load() || menuOpen.load()).close('}');
	return SendOut(req, j);
}

// The emulation task acknowledges a pause at its next frame: waiting for
// one slot call is waiting for that.
void Nop(void*) {}

esp_err_t HPause(httpd_req_t* req)
{
	paused.store(true);
	RunOnEmu(Nop, nullptr);
	return PausedReply(req);
}

esp_err_t HResume(httpd_req_t* req)
{
	paused.store(false);
	return PausedReply(req);
}

// --- status and machine -----------------------------------------------------------

void MachineJson(DbgJson& j)
{
	const MachineProfile& p = machine->profile;
	j.key("machine_type").u(p.id).key("machine").s(p.name);
	j.key("cpu").s(machine->cpu.cmos ? "65C02" : "6502");
	j.key("apple_ram_kb").u(machine->mem.iie ? 128 : 64);
}

esp_err_t HStatus(httpd_req_t* req)
{
	DbgJson j(work->out, OUT_MAX);
	j.open('{');
	MachineJson(j);
	j.key("paused").b(paused.load() || menuOpen.load());
	j.key("firmware").s(FW_VERSION_STR).key("build").s(Bootloader::TargetName()).key("api").u(API_VERSION);
	// int_* counts the IRAM heap too, which only 32-bit accesses can use;
	// int8_* is what malloc can have
	j.key("int_free").u(heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
	j.key("int_min").u(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
	j.key("int_largest").u(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
	const uint32_t k8 = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
	j.key("int8_free").u(heap_caps_get_free_size(k8));
	j.key("int8_min").u(heap_caps_get_minimum_free_size(k8));
	j.key("int8_largest").u(heap_caps_get_largest_free_block(k8));
	j.key("psram_free").u(heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
	j.key("fps").i(paused.load() || menuOpen.load() ? 0 : machine->device.fpsValue);
	j.key("speed").s(machine->device.speedMode ? "MAX" : "1X");
	j.key("srv_stack_free").u(uxTaskGetStackHighWaterMark(nullptr));
	j.key("osd_state").u(menuOpen.load() ? 1 : 0);
	j.key("key_joy").s(machine->device.joystick.KeyStick() ? "on" : "off");
	j.key("serial_slot").u(machine->device.SerialSlot());
	j.close('}');
	return SendOut(req, j);
}

esp_err_t HLog(httpd_req_t* req)
{
	size_t n = plat::console::logCopy(work->out, OUT_MAX);
	httpd_resp_set_status(req, HTTPD_200);
	httpd_resp_set_type(req, "text/plain; charset=utf-8");
	return httpd_resp_send(req, work->out, (ssize_t)n);
}

esp_err_t HGetMachine(httpd_req_t* req)
{
	char b[160];
	DbgJson j(b, sizeof b);
	j.open('{');
	MachineJson(j);
	j.close('}');
	return SendOut(req, j);
}

// The disks to mount again after the restart, as the menu's machine switch.
void SaveForSwitch(void*)
{
	Settings::SaveDisk(0, machine->device.GetDiskName(0).c_str());
	Settings::SaveDisk(1, machine->device.GetDiskName(1).c_str());
	Settings::SaveHardDisk(machine->device.hdd7.ImageName());
	Settings::SaveSpeed(machine->device.speedMode);
}

esp_err_t HPostMachine(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	uint32_t type = 0;
	DbgArg t = a.u32("type", &type);
	if (t == DbgArg::Absent)
		return SendErr(req, HTTPD_400, "missing type (0=Apple ][+, 1=Apple //e)");
	if (t == DbgArg::Bad || type >= MACHINE_COUNT)
		return SendErr(req, HTTPD_400, "type must be 0 (Apple ][+) or 1 (Apple //e)");
	bool change = type != machine->profile.id;
	if (change)
	{
		const char* missing = RomLoader::FirstMissing(GetMachineProfile(type));
		if (missing)
		{
			char msg[80];
			snprintf(msg, sizeof msg, "ROM missing: " ROM_DIR "/%s", missing);
			return SendErr(req, HTTPD_400, msg);
		}
		if (!Settings::SaveMachine((uint8_t)type))
			return SendErr(req, HTTPD_500, "cannot write settings (NVS)");
		if (!RunOnEmu(SaveForSwitch, nullptr))
			return SendTimeout(req);
	}
	char b[200];
	DbgJson j(b, sizeof b);
	j.open('{').key("rebooting").b(change);
	const MachineProfile& p = GetMachineProfile(type);
	j.key("machine_type").u(p.id).key("machine").s(p.name).close('}');
	esp_err_t e = SendOut(req, j);
	// the restart comes from the net task, once the reply is out
	if (change)
	{
		uint32_t at = plat::millis() + RESTART_DELAY_MS;
		restartAt.store(at ? at : 1);
		LOGF("[debug] restarting as %s\n", p.name);
	}
	return e;
}

esp_err_t HNvram(httpd_req_t* req)
{
	Work& w = *work;
	int n = NetConfigReadRaw(w.body, kNetCfgMax + 1);
	DbgJson j(w.out, OUT_MAX);
	if (n >= 0)
		dbgCfgJson(n > 0 ? w.body : nullptr, j);
	for (volatile char* p = w.body; p < w.body + kNetCfgMax + 1; p++)
		*p = 0;                 // the password was there
	if (n < 0)
		return SendErr(req, HTTPD_500, "cannot read network.cfg");
	return SendOut(req, j);
}

// --- registers -----------------------------------------------------------------

struct RegCtx
{
	DbgRegWrite w;
	bool write = false;
	DbgRegs6502 r;
	uint64_t cycles = 0;
};

void RegsOnEmu(void* p)
{
	RegCtx& c = *(RegCtx*)p;
	CPU& cpu = machine->cpu;
	if (c.write)
	{
		DbgRegs6502 r;
		r.a = cpu.A; r.x = cpu.X; r.y = cpu.Y; r.s = cpu.SP; r.pc = cpu.PC; r.p = cpu._PS;
		dbgRegApply(c.w, r);
		cpu.A = r.a; cpu.X = r.x; cpu.Y = r.y; cpu.SP = r.s; cpu.PC = r.pc; cpu._PS = r.p;
	}
	c.r.a = cpu.A; c.r.x = cpu.X; c.r.y = cpu.Y; c.r.s = cpu.SP; c.r.pc = cpu.PC; c.r.p = cpu._PS;
	c.cycles = (uint64_t)cpu.tick;
}

esp_err_t RegsReply(httpd_req_t* req, RegCtx& c)
{
	if (!RunOnEmu(RegsOnEmu, &c))
		return SendTimeout(req);
	DbgJson j(work->out, OUT_MAX);
	dbgRegsJson(c.r, machine->cpu.cmos, c.cycles, j);
	return SendOut(req, j);
}

esp_err_t HGetRegisters(httpd_req_t* req)
{
	RegCtx c;
	return RegsReply(req, c);
}

esp_err_t HPostRegisters(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	RegCtx c;
	const char* bad = "";
	if (!dbgRegParse(a, &c.w, &bad))
	{
		char msg[40];
		snprintf(msg, sizeof msg, "bad %s", bad);
		return SendErr(req, HTTPD_400, msg);
	}
	if (c.w.mask == 0)
		return SendErr(req, HTTPD_400, "no registers given (a x y s pc p)");
	c.write = true;
	return RegsReply(req, c);
}

// --- memory --------------------------------------------------------------------

// space: cpu (as the 6502 sees it now, soft switches included), main or aux
// (the RAM at $0000-$BFFF itself; aux on the //e only).
enum class Space : uint8_t { Cpu, Main, Aux };

struct MemCtx
{
	uint32_t addr, len;
	uint8_t* buf;
	Space space;
	bool write;
	bool setPc = false;
	uint16_t pc = 0;
	bool inRange = false;
};

void MemOnEmu(void* p)
{
	MemCtx& c = *(MemCtx*)p;
	Memory& mem = machine->mem;
	BYTE* raw = c.space == Space::Main ? mem.ram : c.space == Space::Aux ? mem.auxRam : nullptr;
	uint32_t limit = c.space == Space::Cpu ? 0x10000 : RAMSIZE;
	c.inRange = dbgMemRange(c.addr, c.len, limit) && (c.space == Space::Cpu || raw);
	if (!c.inRange)
		return;
	if (raw)
	{
		if (c.write)
			memcpy(raw + c.addr, c.buf, c.len);
		else
			memcpy(c.buf, raw + c.addr, c.len);
	}
	else if (c.write)
	{
		for (uint32_t i = 0; i < c.len; i++)
			mem.WriteByte((int)(c.addr + i), c.buf[i]);
	}
	else
	{
		// $C000-$C0FF included: a read there acts on the soft switches, as
		// the 6502's would
		for (uint32_t i = 0; i < c.len; i++)
			c.buf[i] = mem.ReadByte((int)(c.addr + i));
	}
	if (c.setPc)
		machine->cpu.PC = c.pc;
}

bool ArgSpace(httpd_req_t* req, const DbgArgs& a, Space* space)
{
	char s[8];
	DbgArg r = a.get("space", s, sizeof s);
	*space = Space::Cpu;
	if (r == DbgArg::Absent || (r == DbgArg::Ok && !strcmp(s, "cpu")))
		return true;
	if (r == DbgArg::Ok && !strcmp(s, "main"))
	{
		*space = Space::Main;
		return true;
	}
	if (r == DbgArg::Ok && !strcmp(s, "aux"))
	{
		*space = Space::Aux;
		return true;
	}
	SendErr(req, HTTPD_400, "space must be cpu, main or aux");
	return false;
}

const char* SpaceName(Space s) { return s == Space::Main ? "main" : s == Space::Aux ? "aux" : "cpu"; }

// data= as hex into work->data: the byte count, or -1 once a 400 went.
int ArgData(httpd_req_t* req, const DbgArgs& a)
{
	Work& w = *work;
	DbgArg r = a.get("data", w.val, sizeof w.val);
	if (r == DbgArg::Absent || (r == DbgArg::Ok && !w.val[0]))
	{
		SendErr(req, HTTPD_400, "missing data (hex)");
		return -1;
	}
	int n = r == DbgArg::Ok ? dbgHexDecode(w.val, w.data, kDbgMaxXfer) : -1;
	if (n <= 0)
	{
		SendErr(req, HTTPD_400, "bad hex / too long");
		return -1;
	}
	return n;
}

bool MemRun(httpd_req_t* req, MemCtx& c)
{
	if (!RunOnEmu(MemOnEmu, &c))
	{
		SendTimeout(req);
		return false;
	}
	if (!c.inRange)
	{
		SendErr(req, HTTPD_400, c.space == Space::Aux && !machine->mem.auxRam ? "no aux memory (Apple ][+)" : "range");
		return false;
	}
	return true;
}

esp_err_t HGetMem(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	uint32_t addr = 0, len = 1;
	Space space;
	if (!ArgU32(req, a, "addr", &addr, UINT32_MAX) || !ArgU32(req, a, "len", &len, UINT32_MAX) ||
	    !ArgSpace(req, a, &space))
		return ESP_OK;
	if (len == 0 || len > kDbgMaxXfer)
		return SendErr(req, HTTPD_400, "len out of range (1..4096)");
	Work& w = *work;
	MemCtx c{addr, len, w.data, space, false};
	if (!MemRun(req, c))
		return ESP_OK;
	dbgHexEncode(w.data, len, w.val, sizeof w.val);
	DbgJson j(w.out, OUT_MAX);
	j.open('{').key("addr").u(addr).key("len").u(len).key("space").s(SpaceName(space));
	j.key("data").s(w.val).close('}');
	return SendOut(req, j);
}

esp_err_t HPostMem(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	uint32_t addr = 0;
	Space space;
	if (!ArgU32(req, a, "addr", &addr, UINT32_MAX) || !ArgSpace(req, a, &space))
		return ESP_OK;
	int n = ArgData(req, a);
	if (n < 0)
		return ESP_OK;
	MemCtx c{addr, (uint32_t)n, work->data, space, true};
	if (!MemRun(req, c))
		return ESP_OK;
	char b[64];
	DbgJson j(b, sizeof b);
	j.open('{').key("addr").u(addr).key("written").u((uint32_t)n).close('}');
	return SendOut(req, j);
}

esp_err_t HInject(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	uint32_t addr = 0, pc = 0;
	if (!ArgU32(req, a, "addr", &addr, UINT32_MAX) || !ArgU32(req, a, "pc", &pc, 0xFFFF))
		return ESP_OK;
	int n = ArgData(req, a);
	if (n < 0)
		return ESP_OK;
	MemCtx c{addr, (uint32_t)n, work->data, Space::Cpu, true};
	c.setPc = a.has("pc");
	c.pc = (uint16_t)pc;
	if (!MemRun(req, c))
		return ESP_OK;
	bool resume = a.flag("resume");
	if (resume)
		paused.store(false);
	char b[96];
	DbgJson j(b, sizeof b);
	j.open('{').key("addr").u(addr).key("written").u((uint32_t)n).key("pc_set").b(c.setPc);
	j.key("resumed").b(resume && !menuOpen.load()).close('}');
	return SendOut(req, j);
}

// --- reset ---------------------------------------------------------------------

void HardReset(void*) { machine->Reset(); }
void SoftReset(void*) { machine->WarmReset(); }

esp_err_t HReset(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	bool hard = a.flag("hard");
	if (!RunOnEmu(hard ? HardReset : SoftReset, nullptr))
		return SendTimeout(req);
	char b[48];
	DbgJson j(b, sizeof b);
	j.open('{').key("reset").b(true).key("hard").b(hard).close('}');
	return SendOut(req, j);
}

// --- keys ----------------------------------------------------------------------

struct KeyCtx
{
	uint8_t code;
	bool queued;
};

void KeyOnEmu(void* p)
{
	KeyCtx& k = *(KeyCtx*)p;
	k.queued = machine->device.InjectKey(k.code);
}

void OpenMenu(void*) { machine->device.supervisorRequested = true; }

esp_err_t HKey(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	char b[64];
	DbgJson j(b, sizeof b);
	if (a.flag("toggle"))
	{
		// F1 for the menu: it opens; closing it is the menu's own (Esc, F1)
		if (!menuOpen.load())
		{
			if (!RunOnEmu(OpenMenu, nullptr))
				return SendTimeout(req);
			uint32_t t0 = plat::millis();
			while (!menuOpen.load() && plat::millis() - t0 < TOGGLE_WAIT_MS)
				vTaskDelay(pdMS_TO_TICKS(5));
		}
		j.open('{').key("ok").b(true).key("hid").u(0xFF).key("osd_state").u(menuOpen.load() ? 1 : 0).close('}');
		return SendOut(req, j);
	}
	uint32_t hid = 0, ascii = 0;
	if (!ArgU32(req, a, "hid", &hid, 0xFF) || !ArgU32(req, a, "ascii", &ascii, 0x7F))
		return ESP_OK;
	int code;
	if (a.has("ascii"))
		code = (int)ascii;
	else if (hid)
		code = dbgHidToApple((uint8_t)hid, a.flag("shift"), a.flag("ctrl"), machine->mem.iie);
	else
		return SendErr(req, HTTPD_400, "hid=<usage>, ascii=<code> or toggle=1");
	if (code < 0)
		return SendErr(req, HTTPD_400, "hid not known, or no Apple key");
	KeyCtx k{(uint8_t)code, false};
	if (!RunOnEmu(KeyOnEmu, &k))
		return SendTimeout(req);
	if (!k.queued)
		return SendErr(req, HTTP_503, "key queue full");
	j.open('{').key("ok").b(true).key("hid").u(hid).key("code").u((uint32_t)code).close('}');
	return SendOut(req, j);
}

// --- disks ---------------------------------------------------------------------

struct DiskCtx
{
	char d0[256], d1[256], hd[256];
};

void DiskInfoOnEmu(void* p)
{
	DiskCtx& c = *(DiskCtx*)p;
	strlcpy(c.d0, machine->device.GetDiskName(0).c_str(), sizeof c.d0);
	strlcpy(c.d1, machine->device.GetDiskName(1).c_str(), sizeof c.d1);
	strlcpy(c.hd, machine->device.hdd7.ImageName(), sizeof c.hd);
}

esp_err_t HGetDisk(httpd_req_t* req)
{
	DiskCtx* c = (DiskCtx*)work->val;      // a scratch area of the right size
	static_assert(sizeof(DiskCtx) <= VAL_MAX + 1, "disk info in val");
	if (!RunOnEmu(DiskInfoOnEmu, c))
		return SendTimeout(req);
	DbgJson j(work->out, OUT_MAX);
	j.open('{').key("drives").open('[');
	const char* names[2] = { c->d0, c->d1 };
	for (int d = 0; d < 2; d++)
	{
		j.open('{').key("drive").u(d).key("mounted").b(names[d][0] != 0);
		if (names[d][0])
			j.key("path").s(names[d]);
		j.close('}');
	}
	j.close(']').key("hd_enabled").b(true).key("hard_disks").open('[');
	j.open('{').key("drive").s("hd0").key("mounted").b(c->hd[0] != 0);
	if (c->hd[0])
		j.key("path").s(c->hd);
	j.close('}').close(']').close('}');
	return SendOut(req, j);
}

struct MountCtx
{
	const char* path;
	int drive;          // 0, 1: Disk II; 2: the hard disk
	int op;             // 0 mount, 1 eject, 2 flush
	bool ok;
};

void MountOnEmu(void* p)
{
	MountCtx& c = *(MountCtx*)p;
	c.ok = true;
	if (c.op == 0)
		c.ok = c.drive == 2 ? machine->MountHardDisk(c.path) : machine->Mount(c.path, c.drive);
	else if (c.op == 1)
	{
		if (c.drive == 2)
			machine->UnmountHardDisk();
		else
			machine->Unmount(c.drive);
	}
	else
	{
		machine->device.disk6.Flush(0);
		machine->device.disk6.Flush(1);
	}
}

esp_err_t HPostDisk(httpd_req_t* req)
{
	DbgArgs a;
	if (!ReadArgs(req, &a))
		return ESP_OK;
	char op[8], drive[8];
	if (a.get("op", op, sizeof op) != DbgArg::Ok)
		op[0] = 0;
	int o = !strcmp(op, "mount") ? 0 : !strcmp(op, "eject") ? 1 : !strcmp(op, "flush") ? 2 : -1;
	if (o < 0)
		return SendErr(req, HTTPD_400, "op must be mount|eject|flush");
	// drive: 0 and 1 are the Disk II's, hd0 (or 2) the hard disk in slot 7
	uint32_t n = 0;
	DbgArg da = a.get("drive", drive, sizeof drive);
	if (da == DbgArg::Bad)
		return SendErr(req, HTTPD_400, "bad drive");
	if (da == DbgArg::Ok)
	{
		if (!strcmp(drive, "hd0"))
			n = 2;
		else if (!dbgParseU32(drive, &n) || n > 2)
			return SendErr(req, HTTPD_400, "bad drive (0, 1 or hd0)");
	}
	Work& w = *work;
	MountCtx c{nullptr, (int)n, o, false};
	if (o == 0)
	{
		// a path on the card: "/disks/A.DSK"; a leading /sdcard comes off
		char* raw = w.val;
		if (a.get("path", raw, VAL_MAX + 1) != DbgArg::Ok || !raw[0])
			return SendErr(req, HTTPD_400, "mount needs path");
		const char* p = raw;
		if (!strncmp(p, "/sdcard/", 8))
			p += 7;
		if (p[0] != '/')
			return SendErr(req, HTTPD_400, "path must start with /");
		if (!plat::storage::exists(p))
			return SendErr(req, HTTPD_400, "mount failed: no such file");
		c.path = p;
	}
	if (!RunOnEmu(MountOnEmu, &c))
		return SendTimeout(req);
	if (!c.ok)
		return SendErr(req, HTTPD_400, "mount failed: not a disk image this drive takes");
	char b[80];
	DbgJson j(b, sizeof b);
	j.open('{').key("ok").b(true).key("op").s(op).key("drive").u(n).close('}');
	return SendOut(req, j);
}

// --- screenshot ----------------------------------------------------------------

struct ShotCtx
{
	uint8_t* frame;         // VGA_HEIGHT rows of VGA_WIDTH/2 bytes, PSRAM
	VGAColor pal[16];
};

// Between frames, so the picture is one frame's
void ShotOnEmu(void* p)
{
	ShotCtx& c = *(ShotCtx*)p;
	for (int y = 0; y < VGA_HEIGHT; y++)
		memcpy(c.frame + y * (VGA_WIDTH / 2), DisplayController.getScanline(y), VGA_WIDTH / 2);
	if (menuOpen.load())
		for (int i = 0; i < 16; i++)
			c.pal[i] = VGAColor{SupUI::menuPalette[i][0], SupUI::menuPalette[i][1], SupUI::menuPalette[i][2]};
	else
		memcpy(c.pal, VGA::palette, sizeof c.pal);
}

struct ShotSink
{
	httpd_req_t* req;
	DbgSendGuard guard;
	size_t fill = 0;
	bool failed = false;
};

bool SendAll(httpd_req_t* req, DbgSendGuard& g, const char* p, size_t n)
{
	while (n)
	{
		if (!g.live(plat::millis(), ServerWanted()))
			return false;
		int r = httpd_send(req, p, n);
		DbgSendGuard::Act a = g.onSend(r, r == HTTPD_SOCK_ERR_TIMEOUT);
		if (a == DbgSendGuard::Act::Fail)
			return false;
		if (a == DbgSendGuard::Act::Retry)
			continue;
		p += r;
		n -= (size_t)r;
	}
	return true;
}

bool ShotFlush(ShotSink& k)
{
	if (k.failed || !k.fill)
		return !k.failed;
	k.failed = !SendAll(k.req, k.guard, work->out, k.fill);
	k.fill = 0;
	vTaskDelay(1);
	return !k.failed;
}

bool ShotPut(void* ctx, const uint8_t* p, size_t n)
{
	ShotSink& k = *(ShotSink*)ctx;
	while (n && !k.failed)
	{
		size_t room = SHOT_CHUNK - k.fill;
		size_t m = n < room ? n : room;
		memcpy(work->out + k.fill, p, m);
		k.fill += m;
		p += m;
		n -= m;
		if (k.fill == SHOT_CHUNK)
			ShotFlush(k);
	}
	return !k.failed;
}

esp_err_t HScreenshot(httpd_req_t* req)
{
	ShotCtx c;
	c.frame = (uint8_t*)heap_caps_malloc(VGA_HEIGHT * (VGA_WIDTH / 2), MALLOC_CAP_SPIRAM);
	if (!c.frame)
		return SendErr(req, HTTPD_500, "no memory for the copy");
	if (!RunOnEmu(ShotOnEmu, &c))
	{
		heap_caps_free(c.frame);
		return SendTimeout(req);
	}
	uint8_t (*rgb)[3] = (uint8_t (*)[3])work->data;
	for (int i = 0; i < 16; i++)
	{
		rgb[i][0] = c.pal[i].r;
		rgb[i][1] = c.pal[i].g;
		rgb[i][2] = c.pal[i].b;
	}
	size_t size = pngIndexedSize(SHOT_W, SHOT_H, 16);
	char hdr[128];
	int hl = snprintf(hdr, sizeof hdr,
	                  "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: %u\r\n\r\n", (unsigned)size);
	ShotSink sink{req, DbgSendGuard(plat::millis(), SHOT_LIMIT_MS, SHOT_TIMEOUTS)};
	PngIndexed png;
	bool sent = SendAll(req, sink.guard, hdr, (size_t)hl) && png.begin(SHOT_W, SHOT_H, rgb, 16, ShotPut, &sink);
	uint8_t* idx = (uint8_t*)work->val;
	for (int y = 0; sent && y < SHOT_H; y++)
	{
		const uint8_t* row = c.frame + y * (VGA_WIDTH / 2);
		for (int x = 0; x < SHOT_W; x += 2)
		{
			idx[x] = row[x >> 1] >> 4;
			idx[x + 1] = row[x >> 1] & 0x0F;
		}
		sent = png.row(idx);
	}
	sent = sent && png.end() && ShotFlush(sink);
	heap_caps_free(c.frame);
	// headers are gone: a broken stream can only be closed
	return sent ? ESP_OK : ESP_FAIL;
}

// unknown routes and wrong methods: 404, as TTGO's
esp_err_t HNotFound(httpd_req_t* req, httpd_err_code_t)
{
	return SendErr(req, HTTPD_404, "not found");
}

struct Route
{
	const char* uri;
	httpd_method_t method;
	esp_err_t (*fn)(httpd_req_t*);
};

const Route routes[] = {
	{"/api/status", HTTP_GET, HStatus},
	{"/api/log", HTTP_GET, HLog},
	{"/api/pause", HTTP_POST, HPause},
	{"/api/resume", HTTP_POST, HResume},
	{"/api/registers", HTTP_GET, HGetRegisters},
	{"/api/registers", HTTP_POST, HPostRegisters},
	{"/api/mem", HTTP_GET, HGetMem},
	{"/api/mem", HTTP_POST, HPostMem},
	{"/api/inject", HTTP_POST, HInject},
	{"/api/reset", HTTP_POST, HReset},
	{"/api/machine", HTTP_GET, HGetMachine},
	{"/api/machine", HTTP_POST, HPostMachine},
	{"/api/nvram", HTTP_GET, HNvram},
	{"/api/screenshot.png", HTTP_GET, HScreenshot},
	{"/api/key", HTTP_POST, HKey},
	{"/api/disk", HTTP_GET, HGetDisk},
	{"/api/disk", HTTP_POST, HPostDisk},
};
static_assert(sizeof routes / sizeof routes[0] <= MAX_URI_HANDLERS, "MAX_URI_HANDLERS");

// --- lifecycle (under lock) ------------------------------------------------------

void LogUrl()
{
	char ip[16];
	if (!WifiIp(ip, sizeof ip))
		return;
	char u[sizeof url];
	snprintf(u, sizeof u, "http://%s/", ip);
	if (!strcmp(u, url))
		return;
	strcpy(url, u);
	LOGF("[debug] API at %s\n", url);
}

bool Start()
{
	work = (Work*)heap_caps_malloc(sizeof(Work), MALLOC_CAP_SPIRAM);
	if (!work)
	{
		LOGLN("[debug] no PSRAM for the server: not started");
		return false;
	}
	httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
	cfg.task_priority = PRIORITY;
	cfg.stack_size = STACK;
	cfg.core_id = CORE;
	cfg.max_open_sockets = 1;
	cfg.max_uri_handlers = MAX_URI_HANDLERS;
	cfg.backlog_conn = 3;
	cfg.lru_purge_enable = true;
	running.store(true);
	esp_err_t e = httpd_start(&server, &cfg);
	if (e != ESP_OK)
	{
		running.store(false);
		server = nullptr;
		heap_caps_free(work);
		work = nullptr;
		LOGF("[debug] server start failed: %s\n", esp_err_to_name(e));
		return false;
	}
	for (const Route& r : routes)
	{
		httpd_uri_t u = {};
		u.uri = r.uri;
		u.method = r.method;
		u.handler = r.fn;
		httpd_register_uri_handler(server, &u);
	}
	httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, HNotFound);
	httpd_register_err_handler(server, HTTPD_405_METHOD_NOT_ALLOWED, HNotFound);
	url[0] = 0;
	LogUrl();
	return true;
}

void Stop(const char* why)
{
	httpd_stop(server);         // waits for the request in flight
	server = nullptr;
	running.store(false);
	for (volatile uint8_t* p = (uint8_t*)work; p < (uint8_t*)(work + 1); p++)
		*p = 0;                 // request bodies and the last nvram read passed through it
	heap_caps_free(work);
	work = nullptr;
	url[0] = 0;
	// no client is left to resume it
	bool held = paused.exchange(false);
	LOGF("[debug] stopped (%s)%s\n", why, held ? ", API pause dropped" : "");
}

// Brings the server to what the setting and WiFi say
void Apply()
{
	bool on = enabled.load() && network;
	bool wifi = WifiGetState() == WifiState::Connected;
	if (on && wifi)
	{
		if (server)
			LogUrl();               // a new address after a reconnect
		else if (!startFailed)
			startFailed = !Start();
		return;
	}
	startFailed = false;
	if (server)
		Stop(on ? "WiFi down" : "off");
}

} // namespace

void DebugBegin(Apple2Machine* m, bool net, bool savedOn)
{
	machine = m;
	lock = xSemaphoreCreateMutex();
	network = net;
	enabled.store(savedOn);
	if (savedOn && !net)
		plat::console::println("[debug] on in network.cfg, but network off: not started");
}

void DebugTick()
{
	uint32_t at = restartAt.load();
	if (at && (int32_t)(plat::millis() - at) >= 0)
		Bootloader::Restart();
	if (!lock)
		return;
	Lock l;
	Apply();
}

bool DebugSetEnabled(bool on)
{
	if (!NetConfigSaveDebug(on))
		return false;
	Lock l;
	enabled.store(on);
	startFailed = false;
	Apply();
	return true;
}

bool DebugEnabled() { return enabled.load(); }

void DebugStatusText(char* out, size_t n)
{
	if (!enabled.load())
	{
		snprintf(out, n, "Off");
		return;
	}
	char ip[16];
	if (running.load() && WifiIp(ip, sizeof ip))
		snprintf(out, n, "http://%s", ip);
	else if (!network)
		snprintf(out, n, "On (Network Off)");
	else if (startFailed)
		snprintf(out, n, "On (failed)");
	else
		snprintf(out, n, "On (no WiFi)");
}

void DebugService() { slot.service(); }
bool DebugPaused() { return paused.load(std::memory_order_relaxed); }
void DebugMenuOpen(bool open) { menuOpen.store(open); }
