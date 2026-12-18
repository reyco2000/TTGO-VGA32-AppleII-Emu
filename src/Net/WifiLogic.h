/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   MIT License
 * ============================================================
 *  File   : WifiLogic.h
 *  Module : The WiFi station's state, free of the driver so the
 *           host tests can run it: WifiLink (the connection's
 *           state, retries with back-off from 1 s to 30 s, the
 *           menu's status text) and the scanned network list.
 *           Ported from the CoCo3 emulator's wifi_logic.h.
 * ============================================================
 *
 * States: Off (Network Off), NoConfig (no SSID, or a bad one), Connecting,
 * Connected (with an IP), Failed (with the driver's reason; a retry waits
 * unless the driver could not start), Stopped (the menu disconnected: no
 * retries until the next connect from the menu, or the next boot).
*/

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "NetConfig.h"

enum class WifiState : uint8_t { Off, NoConfig, Connecting, Connected, Failed, Stopped };

class WifiLink {
public:
    static constexpr uint32_t kFirstRetryMs = 1000, kMaxRetryMs = 30000, kHeapReportMs = 10000;
    // WIFI_REASON_ASSOC_LEAVE: the station itself left, which is what esp_wifi_disconnect gives.
    static constexpr uint8_t kReasonLeave = 8;
    // How long after a stop() its leave event is still expected. Past it a reason 8 is an
    // ordinary failure, so a leave that never came cannot hide a later one.
    static constexpr uint32_t kLeaveWaitMs = 3000;

    void off() { set(WifiState::Off); }
    void noConfig(bool invalid)
    {
        invalid_ = invalid;
        set(WifiState::NoConfig);
    }
    // The driver could not be brought up: Failed for good, no retries.
    void startFailed()
    {
        reason_ = 0;
        retry_ = false;
        set(WifiState::Failed);
    }
    // esp_wifi_connect was called (the first time, or a retry).
    void connecting() { set(WifiState::Connecting); }
    // A connect from the menu: the backoff starts again from 1 s.
    void userConnect()
    {
        delayMs_ = kFirstRetryMs;
        retry_ = false;
        set(WifiState::Connecting);
    }
    // The caller is about to call esp_wifi_disconnect: no retries from here. If the station
    // was associated or trying, the driver's own "left" event (kReasonLeave) is still to
    // come, maybe after a new connect: that one event, within kLeaveWaitMs, is not a failure.
    void stop(uint32_t nowMs)
    {
        // A stop on a stop keeps the one still to come (Disconnect, then Connect).
        if (state_ == WifiState::Connecting || state_ == WifiState::Connected) {
            leavePending_ = true;
            leaveUntil_ = nowMs + kLeaveWaitMs;
        }
        retry_ = false;
        set(WifiState::Stopped);
    }
    void gotIp(const uint8_t ip[4], uint32_t nowMs)
    {
        if (state_ == WifiState::Off || state_ == WifiState::NoConfig || state_ == WifiState::Stopped) return;
        for (int i = 0; i < 4; i++) ip_[i] = ip[i];
        delayMs_ = kFirstRetryMs;
        retry_ = false;
        leavePending_ = false;
        if (!everConnected_) {
            everConnected_ = true;
            connectedAt_ = nowMs;
        }
        set(WifiState::Connected);
    }
    // WIFI_EVENT_STA_DISCONNECTED. A second one while a retry waits only updates the reason.
    void disconnected(uint8_t reason, uint32_t nowMs)
    {
        if (leavePending_ && int32_t(nowMs - leaveUntil_) >= 0) leavePending_ = false;    // never came
        if (reason == kReasonLeave && leavePending_) {
            leavePending_ = false;      // the one stop() said was coming
            return;
        }
        if (state_ != WifiState::Connecting && state_ != WifiState::Connected && !(state_ == WifiState::Failed && retry_))
            return;
        reason_ = reason;
        if (state_ == WifiState::Failed) {
            changes_++;
            return;
        }
        retry_ = true;
        retryAt_ = nowMs + delayMs_;
        lastDelayMs_ = delayMs_;
        delayMs_ = delayMs_ * 2 > kMaxRetryMs ? kMaxRetryMs : delayMs_ * 2;
        set(WifiState::Failed);
    }
    // A leave event still to come (for the tests).
    bool leavePending() const { return leavePending_; }
    // From the poll: true once the retry is due. The caller then calls esp_wifi_connect
    // and connecting().
    bool retryDue(uint32_t nowMs)
    {
        if (state_ != WifiState::Failed || !retry_ || int32_t(nowMs - retryAt_) < 0) return false;
        retry_ = false;
        return true;
    }
    // Once a boot, kHeapReportMs after the first IP.
    bool heapReportDue(uint32_t nowMs)
    {
        if (!everConnected_ || reported_ || int32_t(nowMs - connectedAt_) < int32_t(kHeapReportMs)) return false;
        reported_ = true;
        return true;
    }

    WifiState state() const { return state_; }
    uint8_t reason() const { return reason_; }
    bool invalid() const { return invalid_; }
    bool retrying() const { return retry_; }
    uint32_t lastRetryDelayMs() const { return lastDelayMs_; }
    // Goes up on every change, for whoever logs them.
    uint32_t changes() const { return changes_; }

    // "a.b.c.d" while Connected; false and "" otherwise.
    bool ip(char* out, size_t n) const
    {
        if (n) out[0] = 0;
        if (state_ != WifiState::Connected) return false;
        snprintf(out, n, "%u.%u.%u.%u", ip_[0], ip_[1], ip_[2], ip_[3]);
        return true;
    }
    // The menu's line: Off, No SSID, Bad network.cfg, Connecting, the IP, Failed (201),
    // Failed (retry), Not started.
    void text(char* out, size_t n) const
    {
        switch (state_) {
        case WifiState::Off:        snprintf(out, n, "Off"); break;
        case WifiState::NoConfig:   snprintf(out, n, invalid_ ? "Bad network.cfg" : "No SSID"); break;
        case WifiState::Connecting: snprintf(out, n, "Connecting"); break;
        case WifiState::Connected:  ip(out, n); break;
        case WifiState::Stopped:    snprintf(out, n, "Disconnected"); break;
        default:
            if (reason_) snprintf(out, n, "Failed (%u)", reason_);
            else snprintf(out, n, retry_ ? "Failed (retry)" : "Not started");
            break;
        }
    }

    // The WiFi screen's State line: text(), but "Connected" where that has the IP (the
    // panel has a line of its own for it).
    void stateText(char* out, size_t n) const
    {
        if (state_ == WifiState::Connected) snprintf(out, n, "Connected");
        else text(out, n);
    }

private:
    void set(WifiState s)
    {
        state_ = s;
        changes_++;
    }

    WifiState state_ = WifiState::Off;
    bool invalid_ = false, retry_ = false, everConnected_ = false, reported_ = false, leavePending_ = false;
    uint8_t reason_ = 0;
    uint8_t ip_[4] = {};
    uint32_t leaveUntil_ = 0;
    uint32_t retryAt_ = 0, delayMs_ = kFirstRetryMs, lastDelayMs_ = 0, connectedAt_ = 0, changes_ = 0;
};

// --- the scanned networks --------------------------------------------------------------

// One network of the Config WiFi list: the SSID, the strongest signal seen for it and
// whether it asks for a password.
struct WifiNet {
    char ssid[kWifiSsidMax + 1];
    int8_t rssi;
    bool secure;
};
// The list's size, as TTGO-VGA32-COCO's NETS_MAX.
constexpr int kWifiNetsMax = 24;

// Adds one scan record to list (count of max in use), kept strongest first: an SSID already
// there keeps the stronger of the two, an empty one (a hidden network) or one over 32 bytes
// is skipped, and a full list drops its weakest for a stronger one. ssid is the record's
// field: up to len bytes, or to a NUL before that.
inline void wifiNetAdd(WifiNet* list, int& count, int max, const uint8_t* ssid, size_t len, int rssi, bool secure)
{
    size_t n = 0;
    while (n < len && ssid[n]) n++;
    if (n == 0 || n > kWifiSsidMax || max <= 0) return;
    const int8_t r = int8_t(rssi < -128 ? -128 : rssi > 127 ? 127 : rssi);
    for (int i = 0; i < count; i++) {
        if (strncmp(list[i].ssid, reinterpret_cast<const char*>(ssid), n) != 0 || list[i].ssid[n] != 0) continue;
        if (r <= list[i].rssi) return;
        for (int k = i; k + 1 < count; k++) list[k] = list[k + 1];      // taken out, put back below
        count--;
        break;
    }
    int at = count;
    while (at > 0 && list[at - 1].rssi < r) at--;      // after those as strong
    if (at >= max) return;
    if (count == max) count--;                          // the weakest goes
    for (int k = count; k > at; k--) list[k] = list[k - 1];
    WifiNet& w = list[at];
    memset(&w, 0, sizeof w);
    memcpy(w.ssid, ssid, n);
    w.rssi = r;
    w.secure = secure;
    count++;
}
