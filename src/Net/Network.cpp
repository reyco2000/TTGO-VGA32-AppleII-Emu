/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : Network.cpp
 *  Module : Brings the network side up at boot, and the net task:
 *           a small task on core 1 (with the VGA interrupt; core 0
 *           is the emulator's) that ticks the WiFi station and the
 *           HTTP server four times a second. Only with Network On.
 * ============================================================
*/

#include "Network.h"
#include "../Platform/Platform.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const uint32_t NET_STACK = 3072;
static const uint32_t TICK_MS = 250;

static void NetTask(void*)
{
	for (;;)
	{
		WifiTick();
		DebugTick();
		vTaskDelay(pdMS_TO_TICKS(TICK_MS));
	}
}

void NetworkBegin(Apple2Machine* machine)
{
	NetWifi wifi;
	WifiCfg cfg;
	bool debug;
	bool on = NetConfigLoad(&wifi, &cfg, &debug);
	DebugBegin(machine, on, debug);
	WifiBegin(on, cfg, wifi);
	for (volatile char* p = wifi.password; p < wifi.password + sizeof wifi.password; p++)
		*p = 0;                 // the driver has its copy
	if (!on)
		return;
	if (xTaskCreatePinnedToCore(NetTask, "net", NET_STACK, nullptr, 2, nullptr, 1) != pdPASS)
		plat::console::println("[net] no RAM for the net task: no reconnects, no HTTP server");
	plat::console::printf("[net] internal free %u, largest block %u\n",
	                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
	                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}
