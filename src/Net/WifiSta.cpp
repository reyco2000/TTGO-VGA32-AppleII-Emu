/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : WifiSta.cpp
 *  Module : The WiFi station on plain ESP-IDF, ported from the
 *           CoCo3 emulator's wifi_sta.cpp.
 * ============================================================
 *
 * Started once, last of Setup(), with Network On; with no SSID saved it is
 * started all the same, so the menu can scan and join one. The driver takes
 * about 35K of internal RAM (sdkconfig.defaults sizes its buffers: 4 RX,
 * 6 TX), which a //e leaves since ROM and language cards went to PSRAM.
 *
 * Its tasks run on core 1 with the VGA interrupt: core 0 is the emulator's.
 * After the start, the driver is never stopped, started or re-initialised
 * again (each can recalibrate the PHY and write flash): connect, disconnect
 * and scan only. Power save is off, for the HTTP API's latency.
 *
 * The event handlers only update WifiLink under a mutex (lock); WifiTick,
 * on the net task, logs and retries. A second mutex (api) is held across a
 * decision and the driver call it leads to, so a retry cannot rejoin after
 * the menu's Forget. Always api first, then lock.
*/

#include "Network.h"
#include "../Platform/Platform.h"
#include "../Tools/Log.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static WifiLink wifiLink;
static SemaphoreHandle_t lock, api;
static char curSsid[kWifiSsidMax + 1];  // the network the driver has; never the password
// scans started, and SCAN_DONE events seen: the scan has ended when equal
static uint32_t scansStarted, scansDone;
static bool driver;
static SemaphoreHandle_t staStart;
static const uint16_t SCAN_RECORDS_MAX = 32;
static const uint32_t START_WAIT_MS = 5000;

struct Lock
{
	Lock() { if (lock) xSemaphoreTake(lock, portMAX_DELAY); }
	~Lock() { if (lock) xSemaphoreGive(lock); }
};
struct Api
{
	Api() { if (api) xSemaphoreTake(api, portMAX_DELAY); }
	~Api() { if (api) xSemaphoreGive(api); }
};

static void OnEvent(void*, esp_event_base_t base, int32_t id, void* data)
{
	uint32_t now = plat::millis();
	Lock l;
	if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START)
	{
		if (staStart)
			xSemaphoreGive(staStart);
	}
	else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
		wifiLink.disconnected(((wifi_event_sta_disconnected_t*)data)->reason, now);
	else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE)
		scansDone++;
	else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
	{
		// network order: the bytes in memory are a.b.c.d
		const ip_event_got_ip_t* e = (const ip_event_got_ip_t*)data;
		wifiLink.gotIp((const uint8_t*)&e->ip_info.ip.addr, now);
	}
}

static bool Ok(esp_err_t e, const char* what)
{
	if (e == ESP_OK)
		return true;
	plat::console::printf("[wifi] %s failed: %s, WiFi off\n", what, esp_err_to_name(e));
	return false;
}

static void LogHeap(const char* when)
{
	const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
	LOGF("[wifi] heap %s: internal free %u, low-water %u, largest %u\n", when,
	     (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_minimum_free_size(caps),
	     (unsigned)heap_caps_get_largest_free_block(caps));
}

// The station's config for w (storage RAM: no flash write)
static esp_err_t SetConfig(const NetWifi& w)
{
	wifi_config_t wc = {};
	memcpy(wc.sta.ssid, w.ssid, strlen(w.ssid));            // 32 bytes, no NUL needed
	memcpy(wc.sta.password, w.password, strlen(w.password));
	wc.sta.threshold.authmode = w.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
	wc.sta.pmf_cfg.capable = true;
	esp_err_t set = esp_wifi_set_config(WIFI_IF_STA, &wc);
	for (volatile uint8_t* p = (uint8_t*)&wc; p < (uint8_t*)&wc + sizeof wc; p++)
		*p = 0;                     // the driver has its copy
	return set;
}

static bool StartDriver(const NetWifi& cfg)
{
	if (!Ok(esp_wifi_set_storage(WIFI_STORAGE_RAM), "esp_wifi_set_storage") ||
	    !Ok(esp_wifi_set_mode(WIFI_MODE_STA), "esp_wifi_set_mode"))
		return false;
	if (cfg.ssid[0] && !Ok(SetConfig(cfg), "esp_wifi_set_config"))
		return false;
	if (!Ok(esp_wifi_start(), "esp_wifi_start"))
	{
		esp_wifi_stop();
		return false;
	}
	// connect only once the driver says it has started
	if (xSemaphoreTake(staStart, pdMS_TO_TICKS(START_WAIT_MS)) != pdTRUE)
	{
		plat::console::printf("[wifi] no STA_START in %u ms, WiFi off\n", (unsigned)START_WAIT_MS);
		esp_wifi_stop();
		return false;
	}
	Ok(esp_wifi_set_ps(WIFI_PS_NONE), "esp_wifi_set_ps");
	return true;
}

static bool Start(const NetWifi& cfg)
{
	LogHeap("before");
	if (!Ok(esp_netif_init(), "esp_netif_init"))
		return false;
	esp_err_t loop = esp_event_loop_create_default();
	if (loop != ESP_ERR_INVALID_STATE && !Ok(loop, "esp_event_loop_create_default"))
		return false;
	if (!esp_netif_create_default_wifi_sta())
	{
		plat::console::println("[wifi] esp_netif_create_default_wifi_sta failed, WiFi off");
		return false;
	}
	staStart = xSemaphoreCreateBinary();
	if (!staStart)
		return false;
	if (!Ok(esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_START, OnEvent, nullptr, nullptr), "register") ||
	    !Ok(esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, OnEvent, nullptr, nullptr), "register") ||
	    !Ok(esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, OnEvent, nullptr, nullptr), "register") ||
	    !Ok(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, OnEvent, nullptr, nullptr), "register"))
		return false;

	// The buffers are sdkconfig.defaults' (measured 2026-12-18 on a //e).
	// No WiFi NVS: nothing it would keep there is wanted, and no flash writes.
	wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
	init.nvs_enable = 0;
	init.wifi_task_core_id = 1;
	if (!Ok(esp_wifi_init(&init), "esp_wifi_init"))
		return false;
	if (StartDriver(cfg))
	{
		LogHeap("after start");
		return true;
	}
	Ok(esp_wifi_deinit(), "esp_wifi_deinit");
	return false;
}

void WifiBegin(bool network, WifiCfg cfg, const NetWifi& wifi)
{
	if (!network)
	{
		wifiLink.off();
		return;
	}
	lock = xSemaphoreCreateMutex();
	api = xSemaphoreCreateMutex();
	if (!lock || !api)
	{
		wifiLink.startFailed();
		return;
	}
	static const NetWifi none = {};
	if (!Start(cfg == WifiCfg::Ok ? wifi : none))
	{
		Lock l;
		wifiLink.startFailed();
		return;
	}
	driver = true;
	if (cfg != WifiCfg::Ok)
	{
		Lock l;
		wifiLink.noConfig(cfg != WifiCfg::None);
		plat::console::println(cfg == WifiCfg::None ? "[wifi] no ssid saved, not connecting"
		                                            : "[wifi] bad network.cfg, not connecting");
		return;
	}
	{
		Lock l;
		strcpy(curSsid, wifi.ssid);
		wifiLink.connecting();
	}
	plat::console::printf("[wifi] connecting to \"%s\"\n", wifi.ssid);
	if (esp_wifi_connect() != ESP_OK)
	{
		Lock l;
		wifiLink.disconnected(0, plat::millis());
	}
}

void WifiTick()
{
	static uint32_t logged = 0;
	uint32_t now = plat::millis();
	bool retry, report;
	WifiLink snap;
	char ssid[kWifiSsidMax + 1];
	{
		Api a;
		{
			Lock l;
			retry = wifiLink.retryDue(now);
			if (retry)
				wifiLink.connecting();
			report = wifiLink.heapReportDue(now);
		}
		if (retry && esp_wifi_connect() != ESP_OK)
		{
			Lock l;
			wifiLink.disconnected(0, now);
		}
		Lock l;
		snap = wifiLink;
		strcpy(ssid, curSsid);
	}
	if (snap.changes() != logged)
	{
		logged = snap.changes();
		char ip[16];
		switch (snap.state())
		{
			case WifiState::Connected:
				snap.ip(ip, sizeof ip);
				LOGF("[wifi] connected to \"%s\", ip %s\n", ssid, ip);
				break;
			case WifiState::Failed:
				if (snap.retrying())
					LOGF("[wifi] disconnected, reason %u, retry in %u s\n", (unsigned)snap.reason(),
					     (unsigned)(snap.lastRetryDelayMs() / 1000));
				break;
			case WifiState::Stopped:
				LOGLN("[wifi] stopped, no retries");
				break;
			default:
				break;
		}
	}
	if (report)
		LogHeap("10 s after connecting");
}

WifiState WifiGetState()
{
	Lock l;
	return wifiLink.state();
}

bool WifiIp(char* out, size_t n)
{
	Lock l;
	return wifiLink.ip(out, n);
}

void WifiStatusText(char* out, size_t n)
{
	Lock l;
	wifiLink.text(out, n);
}

bool WifiDriverUp() { return driver; }

bool WifiScanStart()
{
	if (!driver)
		return false;
	Api a;
	bool leave = false;
	{
		Lock l;
		// a connection being tried makes the scan fail: stop it, the user is
		// about to pick a network anyway
		WifiState st = wifiLink.state();
		if (st == WifiState::Connecting || (st == WifiState::Failed && wifiLink.retrying()))
		{
			wifiLink.stop(plat::millis());
			leave = true;
		}
	}
	if (leave)
		esp_wifi_disconnect();
	esp_err_t e = ESP_FAIL;
	for (int i = 0; i < 10; i++)            // the driver may still be leaving
	{
		e = esp_wifi_scan_start(nullptr, false);
		if (e != ESP_ERR_WIFI_STATE)
			break;
		vTaskDelay(pdMS_TO_TICKS(50));
	}
	if (e != ESP_OK)
	{
		LOGF("[wifi] esp_wifi_scan_start: %s\n", esp_err_to_name(e));
		return false;
	}
	Lock l;
	scansStarted++;
	return true;
}

bool WifiScanDone()
{
	Lock l;
	return scansStarted != 0 && scansDone == scansStarted;
}

int WifiScanTake(WifiNet* out, int max)
{
	if (!driver)
		return -1;
	Api a;
	uint16_t found = 0;
	if (esp_wifi_scan_get_ap_num(&found) != ESP_OK)
	{
		esp_wifi_clear_ap_list();
		return -1;
	}
	uint16_t n = found < SCAN_RECORDS_MAX ? found : SCAN_RECORDS_MAX;
	wifi_ap_record_t* rec = n ? (wifi_ap_record_t*)heap_caps_malloc(n * sizeof(wifi_ap_record_t), MALLOC_CAP_SPIRAM) : nullptr;
	if (n && !rec)
	{
		esp_wifi_clear_ap_list();
		return -1;
	}
	esp_err_t e = n ? esp_wifi_scan_get_ap_records(&n, rec) : ESP_OK;
	esp_wifi_clear_ap_list();
	int count = 0;
	if (e == ESP_OK)
		for (uint16_t i = 0; i < n; i++)
			wifiNetAdd(out, count, max, rec[i].ssid, sizeof rec[i].ssid, rec[i].rssi, rec[i].authmode != WIFI_AUTH_OPEN);
	heap_caps_free(rec);
	if (e != ESP_OK)
		return -1;
	LOGF("[wifi] scan found %u, listed %d\n", (unsigned)found, count);
	return count;
}

void WifiScanCancel()
{
	if (!driver)
		return;
	Api a;
	esp_wifi_scan_stop();
	// its SCAN_DONE comes through the event loop: wait a little for it
	for (int i = 0; i < 20; i++)
	{
		{
			Lock l;
			if (scansDone == scansStarted)
				break;
		}
		vTaskDelay(pdMS_TO_TICKS(10));
	}
	esp_wifi_clear_ap_list();
	Lock l;
	scansDone = scansStarted;
}

bool WifiConnectTo(const NetWifi& w)
{
	if (!driver)
		return false;
	Api a;
	{
		Lock l;
		wifiLink.stop(plat::millis());      // a connection there now: its leave is no failure
	}
	esp_wifi_disconnect();
	if (SetConfig(w) != ESP_OK)
		return false;
	{
		Lock l;
		strcpy(curSsid, w.ssid);
		wifiLink.userConnect();
	}
	LOGF("[wifi] connecting to \"%s\" (menu)\n", w.ssid);
	if (esp_wifi_connect() != ESP_OK)
	{
		Lock l;
		wifiLink.disconnected(0, plat::millis());
	}
	return true;
}

void WifiForget()
{
	if (!driver)
		return;
	Api a;
	{
		Lock l;
		wifiLink.stop(plat::millis());
		curSsid[0] = 0;
	}
	esp_wifi_disconnect();
	wifi_config_t wc = {};
	esp_wifi_set_config(WIFI_IF_STA, &wc);
	LOGLN("[wifi] network forgotten");
}
