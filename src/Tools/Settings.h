/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : Settings.h
 *  Module : Persistent user settings in the ESP32 NVS partition,
 *           under the keys v0.10 and earlier used. Holds the selected
 *           machine model, the keyboard layout and the two mounted
 *           disk paths, so that a
 *           machine switch - which restarts the ESP32 - comes back
 *           up as the chosen model with the same disks mounted.
 * ============================================================
*/

#pragma once

#include <nvs.h>
#include <stdint.h>
#include <string>

class Settings
{
public:
	// Every Load returns def (or "") when nothing has been saved yet, every
	// Save returns false when NVS could not be written.

	// Machine model id (MachineProfile.h). The caller also treats an id it
	// does not know as def.
	static uint8_t LoadMachine(uint8_t def) { return GetU8("machine", def); }
	static bool SaveMachine(uint8_t id) { return SetU8("machine", id); }

	// PS/2 keyboard layout id (KeyboardLayouts.h)
	static uint8_t LoadKeyboard(uint8_t def) { return GetU8("kbd", def); }
	static bool SaveKeyboard(uint8_t id) { return SetU8("kbd", id); }

	// Slot the Super Serial Card sits in: 0 = not installed, 1-7 a slot.
	static uint8_t LoadSerial(uint8_t def)
	{
		uint8_t slot = GetU8("ssc", def);
		return slot > 7 ? def : slot;
	}
	static bool SaveSerial(uint8_t slot) { return SetU8("ssc", slot); }

	// Whether the serial card also writes what it sends to a file on the SD
	// card (/printer/print-NNN.txt).
	static bool LoadPrintCapture(bool def) { return GetU8("sscsd", def) != 0; }
	static bool SavePrintCapture(bool on) { return SetU8("sscsd", on); }

	// Emulation speed, a FramePacer::Speed: 0 = 1X, 1 = MAX.
	static uint8_t LoadSpeed(uint8_t def)
	{
		uint8_t s = GetU8("speed", def);
		return s > 1 ? def : s;
	}
	static bool SaveSpeed(uint8_t s) { return SetU8("speed", s); }

	// The keyboard as the joystick: arrows, Right Ctrl and Right Alt.
	static bool LoadKeyStick(bool def) { return GetU8("kjoy", def) != 0; }
	static bool SaveKeyStick(bool on) { return SetU8("kjoy", on); }

	// Menu trace on the serial port, and terminal keys for the menu from it.
	static bool LoadDebug(bool def) { return GetU8("debug", def) != 0; }
	static bool SaveDebug(bool on) { return SetU8("debug", on); }

	// Mounted disk image path for drive 0 or 1, "" when the drive is empty.
	static std::string LoadDisk(int drive) { return GetStr(DiskKey(drive)); }
	static bool SaveDisk(int drive, const char* path) { return SetStr(DiskKey(drive), path); }

	// Hard disk image in slot 7, "" when none: saved across a machine switch
	static std::string LoadHardDisk() { return GetStr("hd"); }
	static bool SaveHardDisk(const char* path) { return SetStr("hd", path); }

private:
	static const char* DiskKey(int drive) { return drive == 0 ? "d1" : "d2"; }

	// The namespace, open for as long as this is in scope. Opening it
	// read-only fails until something has been saved.
	struct Store
	{
		nvs_handle_t h;
		bool ok;
		explicit Store(nvs_open_mode_t mode) { ok = nvs_open("apple2", mode, &h) == ESP_OK; }
		~Store() { if (ok) nvs_close(h); }
	};

	static uint8_t GetU8(const char* key, uint8_t def)
	{
		Store s(NVS_READONLY);
		uint8_t v;
		return s.ok && nvs_get_u8(s.h, key, &v) == ESP_OK ? v : def;
	}

	static bool SetU8(const char* key, uint8_t v)
	{
		Store s(NVS_READWRITE);
		return s.ok && nvs_set_u8(s.h, key, v) == ESP_OK && nvs_commit(s.h) == ESP_OK;
	}

	static std::string GetStr(const char* key)
	{
		Store s(NVS_READONLY);
		size_t len = 0;                  // with the terminating zero
		if (!s.ok || nvs_get_str(s.h, key, NULL, &len) != ESP_OK || len < 2)
			return std::string();
		std::string v(len, '\0');
		if (nvs_get_str(s.h, key, &v[0], &len) != ESP_OK)
			return std::string();
		v.resize(len - 1);
		return v;
	}

	static bool SetStr(const char* key, const char* v)
	{
		Store s(NVS_READWRITE);
		return s.ok && nvs_set_str(s.h, key, v ? v : "") == ESP_OK && nvs_commit(s.h) == ESP_OK;
	}
};
