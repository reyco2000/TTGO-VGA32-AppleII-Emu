/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : Network.h
 *  Module : What the rest of the firmware calls of the network
 *           side: the settings file (NetConfig.cpp), the WiFi
 *           station (WifiSta.cpp) and the HTTP debug API
 *           (DebugServer.cpp). Network Off at boot: WiFi is
 *           never started and costs no RAM.
 * ============================================================
*/

#pragma once

#include <stddef.h>
#include <stdint.h>
#include "NetConfig.h"
#include "WifiLogic.h"

class Apple2Machine;

// --- /apple/network.cfg (NetConfig.cpp) -------------------------------------

// Once at boot, after the card is mounted: the file's settings. True when
// this boot runs the network (network=on).
bool NetConfigLoad(NetWifi* wifi, WifiCfg* cfg, bool* debug);
// Each save rewrites the file with its own keys changed, the rest kept.
// False when the card could not be written (or the file read).
bool NetConfigSaveNetwork(bool on);
bool NetConfigSaveDebug(bool on);
// ssid null: forget the network. why: a short reason on failure.
bool NetConfigSaveWifi(const char* ssid, const char* pass, char* why, size_t whyLen);
WifiCfg NetConfigReadWifi(NetWifi* wifi);
// The whole file, NUL-terminated: its length, 0 for none, -1 unreadable.
int NetConfigReadRaw(char* buf, size_t cap);

bool NetRunning();              // this boot started the network
bool NetSaved();                // network= as saved, for the next boot
bool NetDebugSaved();           // debug= as saved
const char* NetSavedSsid();     // the file's ssid=, "" for none

// --- the WiFi station (WifiSta.cpp) -----------------------------------------

// Once at boot, last of Setup(): starts the driver with Network On (even
// with no SSID, so the menu can scan) and connects to the saved network.
void WifiBegin(bool network, WifiCfg cfg, const NetWifi& wifi);
void WifiTick();                // retries and logging, from the net task
WifiState WifiGetState();
bool WifiIp(char* out, size_t n);
void WifiStatusText(char* out, size_t n);
bool WifiDriverUp();
bool WifiScanStart();
bool WifiScanDone();
int  WifiScanTake(WifiNet* out, int max);   // -1 on failure
void WifiScanCancel();
bool WifiConnectTo(const NetWifi& w);
void WifiForget();

// --- the HTTP debug API (DebugServer.cpp) -----------------------------------

void DebugBegin(Apple2Machine* machine, bool network, bool savedOn);
void DebugTick();               // starts or stops the server, from the net task
bool DebugSetEnabled(bool on);  // saves it and applies it
bool DebugEnabled();
void DebugStatusText(char* out, size_t n);
// The emulation task's side: run what the server asked for, between frames
// and while the menu waits for a key. Cheap when nothing waits.
void DebugService();
// The API holds the machine paused (POST /api/pause).
bool DebugPaused();
// The menu is open (it runs on the emulation task, and the slot with it).
void DebugMenuOpen(bool open);

// --- the net task (Network.cpp) ---------------------------------------------

// Everything above, in order, from Setup(). Starts a small task on core 1
// that ticks WiFi and the server, when the network runs.
void NetworkBegin(Apple2Machine* machine);
