/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : main.cpp
 *  Module : Entry point. app_main() brings up the SD card, FabGL2's
 *           VGA DisplayController and the PS/2 keyboard and mouse,
 *           creates the machine and hands it to a task of its own,
 *           which emulates, renders and measures frames.
 * ============================================================
*/

#include "fabgl.h"
#include "../src/AppleII/Apple2Machine.h"
#include "../src/AppleII/RomLoader.h"
#include "../src/Tools/Settings.h"
#include "../src/Tools/KeyboardLayouts.h"
#include "../src/VGA/VGA.h"
#include "../src/Tools/Log.h"
#include "../src/Supervisor/Supervisor.h"
#include "../src/Supervisor/SupervisorUI.h"
#include "../src/Tools/Bootloader.h"
#include "../src/BuildConfig.h"
#include "../src/Version.h"
#include "../src/AppleII/FramePacer.h"
#include "../src/Platform/Platform.h"
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <string>
#if WIFI_PROBE
#include <esp_wifi.h>
#include <esp_netif.h>
#include <esp_event.h>
#endif

// Global pointer to keyboard for Apple2Device to read from
fabgl::Keyboard *keyboard_ptr = nullptr;
// PS/2 mouse on the second port, read by Apple2Device as the joystick
fabgl::Mouse *mouse_ptr = nullptr;
fabgl::PS2Controller PS2Controller;
AppleVGAController DisplayController;       // see src/VGA/VGA.h
fabgl::Canvas Canvas(&DisplayController);

VGA *vga;
Apple2Machine *machine;
Supervisor *supervisor;
static FramePacer pacer;

// Internal RAM at one point of the boot: what is free, the largest block
// (what WiFi and the DMA buffers actually need) and the DMA-capable part.
static void LogHeap(const char* where)
{
    const uint32_t in = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    plat::console::printf("[heap] %-10s internal %6u largest %6u dma %6u iram32 %6u\n", where,
                  (unsigned)heap_caps_get_free_size(in),
                  (unsigned)heap_caps_get_largest_free_block(in),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_32BIT | MALLOC_CAP_EXEC));
}

static void ListDir(const char* path)
{
    plat::console::printf("Listing directory: %s\n", path);
    plat::Dir dir = plat::storage::openDir(path);
    if (!dir)
    {
        plat::console::println("- failed to open directory");
        return;
    }
    plat::DirEntry e;
    while (dir.next(e))
        plat::console::printf("  %s %s\n", e.isDir ? "DIR :" : "FILE:", e.name);
}

static void EmulationTask(void*);
// set when there was no internal RAM for EmulationTask's stack
static bool emulationInMain = false;

static void Setup()
{
    // ESP32_Bootloader builds: hand the next power-up back to its menu. First,
    // before anything else can fail or hang. A no-op in the standalone build.
    Bootloader::ReleaseOtadata();

    plat::begin();
    plat::console::printf("\nESP32-AppleII v%s (%s build)\n", FW_VERSION_STR, Bootloader::TargetName());
    plat::console::printf("PSRAM: %u bytes\n", (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    LogHeap("start");

    if (plat::storage::mount())
        ListDir("/");

    // Initialize FabGL VGA controller
    DisplayController.begin();
    // 640x200 in 16 colours (from 64): wide enough for the IIe's 560-dot
    // 80-column text and double hi-res. The mode is 640x240 line-doubled,
    // i.e. standard 640x480@60Hz timing; 640x200@70Hz is not accepted by
    // every monitor. FabGL centres the 200-line viewport in the 240 lines.
    // At 4 bits per pixel the framebuffer is the same 64K of internal RAM
    // the old 320x200 8-bit one took.
    DisplayController.setResolution(VGA_640x240_60Hz, 640, 200);
    LogHeap("vga");

    // Print VGA timing and resolution diagnostics
    plat::console::println("\n=== FabGL Video Mode Diagnostics ===");
    plat::console::printf("Physical Screen Width: %d pixels\n", DisplayController.getScreenWidth());
    plat::console::printf("Physical Screen Height: %d pixels\n", DisplayController.getScreenHeight());
    plat::console::printf("Active Viewport Width: %d pixels\n", DisplayController.getViewPortWidth());
    plat::console::printf("Active Viewport Height: %d pixels\n", DisplayController.getViewPortHeight());
    auto timings = DisplayController.getResolutionTimings();
    if (timings) {
        plat::console::printf("Signal Clock Frequency: %.2f MHz\n", timings->frequency / 1000000.0);
    }
    plat::console::println("====================================\n");


    // Initialize FabGL PS2 controller: keyboard on port 0 (GPIO 33/32), mouse
    // on port 1 (GPIO 26/27) as the joystick. With no mouse plugged in, its
    // reset retries for about 1.7 s and the joystick stays centred.
    PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1);
    keyboard_ptr = PS2Controller.keyboard();
    mouse_ptr = PS2Controller.mouse();
    plat::console::printf("[mouse] joystick: %s\n",
                  mouse_ptr && mouse_ptr->isMouseAvailable() ? "present" : "absent");

    // Keyboard layout from NVS. FabGL starts on US, so this only has to run
    // when something else was chosen, but applying it unconditionally keeps
    // the boot log honest about which layout is live.
    const KeyboardLayoutProfile* kbd =
        ApplyKeyboardLayout(Settings::LoadKeyboard(KEYBOARD_LAYOUT_US), keyboard_ptr);
    plat::console::printf("[kbd] layout: %s\n", kbd->name);
    LogHeap("ps2");

    // Machine model from NVS. A model with no built-in ROM can only boot when
    // its ROMs are on the card; otherwise fall back to the ][+ and say why.
    const MachineProfile* profile = &GetMachineProfile(Settings::LoadMachine(MACHINE_APPLE2PLUS));
    const char* bootNote = "";
    const char* missing = RomLoader::FirstMissing(*profile);
    if (missing)
    {
        plat::console::printf("[rom] %s needs %s/%s - booting the ][+\n", profile->name, ROM_DIR, missing);
        bootNote = "ROMS MISSING - BOOTED APPLE ][+";
        profile = &GetMachineProfile(MACHINE_APPLE2PLUS);
    }
    plat::console::printf("Machine: %s\n", profile->name);

    // Create objects
    machine = new Apple2Machine(*profile);
    machine->bootNote = bootNote;
    vga = new VGA();
    vga->setCanvas(&Canvas);

    DEBUG_PRINTLN("===> INIT Machine");
    machine->InitMachine();
    LogHeap("machine");
    // speed as the user last left it; a measurement build runs flat out
    // unless built with -DPERF_SPEED=0 (1X)
#if PERF_TRACE
#ifdef PERF_SPEED
    machine->device.speedMode = PERF_SPEED;
#else
    machine->device.speedMode = FramePacer::SPEED_MAX;
#endif
#else
    machine->device.speedMode = Settings::LoadSpeed(FramePacer::SPEED_1X);
#endif
    pacer.SetSpeed((FramePacer::Speed)machine->device.speedMode);
    machine->device.joystick.SetKeyStick(Settings::LoadKeyStick(false));
    // menu trace and serial keys; a development build can start with them on
#ifndef SUP_DEBUG_DEFAULT
#define SUP_DEBUG_DEFAULT 0
#endif
    SupUI::debugOn = Settings::LoadDebug(SUP_DEBUG_DEFAULT);
    supervisor = new Supervisor(machine);

    // Disks that were mounted when the machine was switched: the switch
    // restarts the ESP32, so mount them again, once, and boot from them.
    bool remounted = false;
    for (int drive = 0; drive < 2; drive++)
    {
        std::string path = Settings::LoadDisk(drive);
        if (path.length() == 0)
            continue;
        Settings::SaveDisk(drive, "");
        remounted |= machine->Mount(path.c_str(), drive);
    }
    std::string hd = Settings::LoadHardDisk();
    if (hd.length() > 0)
    {
        Settings::SaveHardDisk("");
        remounted |= machine->MountHardDisk(hd.c_str());
    }
    if (remounted)
        machine->Reset();

    // a model that could not boot says why
    if (bootNote[0])
        supervisor->Open();

    // VGA16Controller converts every scanline in an ISR pinned to core 1,
    // where app_main() runs; sharing that core cost the emulator about
    // a third of its speed. Core 0 has nothing else to do (no WiFi or BT),
    // so the emulator gets a task of its own there. The task never yields,
    // so sdkconfig.defaults turns core 0's idle-task watchdog off. The 8K
    // stack comes from internal RAM, of which a IIe leaves little.
    plat::console::printf("[mem] internal free %u, largest block %u\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (xTaskCreatePinnedToCore(EmulationTask, "emulation", 8192, NULL, 1, NULL, 0) != pdPASS)
    {
        // slower, sharing core 1 with the VGA interrupt, but running
        plat::console::println("[emu] no RAM for the emulation task: running in app_main() on core 1");
        emulationInMain = true;
    }
    LogHeap("task");
}

int frame = 0;
int fpscount = 0;
uint32_t fpsMillis = 0;
uint32_t heapCheckMillis = 0;

#if PERF_TRACE
// Measurement build (BuildConfig.h): mount Karateka 20 s after boot and log
// each drive motor change, which tools/capture-log.py turns into a load time.
static void PerfTrace()
{
    static bool mounted = false;
    static bool lastMotor = false;
    if (!mounted && plat::millis() > 20000)
    {
        mounted = true;
        // the card has held the image in either place
        static const char* const paths[] = { "/karateka.nib", "/AppleII/karateka.nib" };
        bool ok = false;
        for (const char* path : paths)
            if (!ok && plat::storage::exists(path))
                ok = machine->Mount(path, 0);
        if (!ok)
            ListDir("/AppleII");
        plat::console::printf("[perf] mount %s at %u\n", ok ? "ok" : "FAILED", (unsigned)plat::millis());
        machine->Reset();
    }
    bool motor = machine->device.GetDiskMotorState();
    if (motor != lastMotor)
    {
        lastMotor = motor;
        plat::console::printf("[perf] motor %s at %u PC=%04X\n", motor ? "ON" : "off", (unsigned)plat::millis(), machine->cpu.PC);
    }
}

static uint32_t perfRenderUs = 0, perfRenderMax = 0, perfRenders = 0;
#endif

// Sleeps the whole milliseconds, which lets core 0's idle task run, then
// spins the last part for an exact deadline (the FreeRTOS tick is 1 ms).
static void WaitMicros(uint32_t us)
{
    if (us == 0)
        return;
    int64_t until = esp_timer_get_time() + us;
    if (us > 2000)
        vTaskDelay(pdMS_TO_TICKS((us - 1000) / 1000));
    while (esp_timer_get_time() < until)
        ;
}

// F1 typed at a serial terminal, which opens the supervisor like the key
// does. Only looked for with the debug setting on and no Super Serial Card,
// whose data the port otherwise carries.
static bool SerialMenuKey()
{
    static SerialKeyDecoder decoder;
    static uint32_t lastByte = 0;
    // a sequence cut short long ago must not pair up with this byte
    decoder.Idle(plat::millis() - lastByte);
    lastByte = plat::millis();
    while (plat::console::available())
        if (decoder.Feed((uint8_t)plat::console::read()) == K_F1)
            return true;
    return false;
}

// One video frame: emulate (or run the supervisor), render, count FPS.
// Runs in EmulationTask on core 0, see Setup().
static void RunFrame()
{
    bool drew = true;
    bool paced = false;
    if (SupUI::debugOn && machine->device.SerialSlot() == 0 && plat::console::available() && SerialMenuKey())
        supervisor->Open();
    if (supervisor->Requested())
    {
        // The menu draws in the Apple's palette over the Apple's picture:
        // make sure both are on screen, even on the very first frame.
        machine->Render(vga, frame);
        supervisor->Run();               // returns when the menu is closed
        // a new schedule, rather than catching up on the time in the menu
        pacer.SetSpeed((FramePacer::Speed)machine->device.speedMode);
        fpsMillis = plat::millis();
        fpscount = 0;
        return;
    }
    {
        // F4 changed the speed: apply it, and keep it for the next boot
        if (pacer.GetSpeed() != machine->device.speedMode)
        {
            pacer.SetSpeed((FramePacer::Speed)machine->device.speedMode);
#if !PERF_TRACE
            Settings::SaveSpeed(machine->device.speedMode);
#endif
        }

        FrameStep step = pacer.Begin((uint32_t)esp_timer_get_time(), machine->device.GetDiskMotorState());
        machine->device.speakerClock.BeginFrame(pacer.Paced(), pacer.FrameStart(), machine->cpu.tick);
        machine->Run((long long)FramePacer::CYCLES_PER_FRAME * step.frames);
        if (machine->device.supervisorRequested)
        {
            machine->device.supervisorRequested = false;
            supervisor->Open();
        }
        drew = step.render;
        paced = true;
        if (step.render)
        {
#if PERF_TRACE
            PerfTrace();
            uint32_t t0 = plat::micros();
#endif
            machine->Render(vga, frame);
#if PERF_TRACE
            uint32_t dt = plat::micros() - t0;
            perfRenderUs += dt;
            perfRenders++;
            if (dt > perfRenderMax)
                perfRenderMax = dt;
#endif
        }
#if PERF_TRACE
        else
            PerfTrace();
#endif
    }
    vga->show();

    if (frame++ > TARGET_FRAME)
        frame = 0;

    if(plat::millis() - heapCheckMillis > 15000)
    {
        heapCheckMillis = plat::millis();
        LOGF("Heap : %u / %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
        LOGF("PSRam : %u / %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
        if (Log::On())
        {
            LogHeap("running");
            plat::console::printf("[heap] emulation stack unused %u bytes\n",
                          (unsigned)uxTaskGetStackHighWaterMark(NULL));
        }
    }

    // FPS counts frames actually drawn; speed is emulated cycles against a
    // real Apple II's 1.020484 MHz
    if (drew)
        fpscount++;
    uint32_t elapsed = plat::millis() - fpsMillis;
    if (elapsed > 1000)
    {
        static long long lastTick = 0;
        long long ticks = machine->cpu.tick - lastTick;
        lastTick = machine->cpu.tick;
        if (ticks < 0)                     // the CPU was reset
            ticks = 0;
        int percent = (int)(ticks * 100000LL / ((long long)elapsed * 1020484LL));
        fpsMillis = plat::millis();
        LOGF("FPS : %d speed : %d%%\n", fpscount, percent);
#if PERF_TRACE
        if (perfRenders)
            plat::console::printf("[perf] render avg %u us max %u us\n",
                          (unsigned)(perfRenderUs / perfRenders), (unsigned)perfRenderMax);
        perfRenderUs = perfRenderMax = perfRenders = 0;
#endif
        // feeds the F2 on-screen counter (drawn by Apple2Device::Render)
        machine->device.fpsValue = fpscount;
        fpscount = 0;
    }

    if (paced)
        WaitMicros(pacer.End((uint32_t)esp_timer_get_time()));
}

static void EmulationTask(void*)
{
    for (;;)
        RunFrame();
}

#if WIFI_PROBE
// Measurement only: joins the network in main/wifi_secrets.h (git-ignored)
// as a station, then pings the gateway 50 times every 10 s and logs the
// internal RAM it leaves, while the emulator runs on core 0.
#include "wifi_secrets.h"
#include <freertos/event_groups.h>
#include <ping/ping_sock.h>
#include <lwip/inet.h>

static EventGroupHandle_t wifiEvents;
static esp_ip4_addr_t gateway;
static volatile uint32_t pingReplies, pingTimeouts, pingTotalMs, pingMaxMs;

static void OnWifiEvent(void*, esp_event_base_t base, int32_t id, void* data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
    {
        plat::console::printf("[wifi] disconnected, reason %d\n",
                      ((wifi_event_sta_disconnected_t*)data)->reason);
        xEventGroupClearBits(wifiEvents, 1);
        esp_wifi_connect();
    }
    else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
    {
        auto* ev = (ip_event_got_ip_t*)data;
        gateway = ev->ip_info.gw;
        plat::console::printf("[wifi] ip " IPSTR " gw " IPSTR "\n",
                      IP2STR(&ev->ip_info.ip), IP2STR(&ev->ip_info.gw));
        xEventGroupSetBits(wifiEvents, 1);
    }
}

static void OnPingReply(esp_ping_handle_t h, void*)
{
    uint32_t ms = 0;
    esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &ms, sizeof(ms));
    pingReplies = pingReplies + 1;
    pingTotalMs = pingTotalMs + ms;
    if (ms > pingMaxMs)
        pingMaxMs = ms;
}

static void OnPingTimeout(esp_ping_handle_t, void*)
{
    pingTimeouts = pingTimeouts + 1;
}

static void OnPingEnd(esp_ping_handle_t, void*)
{
    xEventGroupSetBits(wifiEvents, 2);
}

static void WifiProbe()
{
    LogHeap("pre-wifi");
    wifiEvents = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&cfg);
    plat::console::printf("[wifi] init: %s\n", esp_err_to_name(err));
    LogHeap("wifi-init");
    if (err != ESP_OK)
        return;
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, OnWifiEvent, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, OnWifiEvent, nullptr);
    wifi_config_t sta = {};
    strncpy((char*)sta.sta.ssid, WIFI_PROBE_SSID, sizeof(sta.sta.ssid));
    strncpy((char*)sta.sta.password, WIFI_PROBE_PASS, sizeof(sta.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    // started without a network first, to see how the target one is set up
    err = esp_wifi_start();
    {
        uint16_t n = 24;
        auto* aps = (wifi_ap_record_t*)heap_caps_malloc(n * sizeof(wifi_ap_record_t), MALLOC_CAP_SPIRAM);
        esp_wifi_scan_start(nullptr, true);
        esp_wifi_scan_get_ap_records(&n, aps);
        for (int i = 0; i < n; i++)
            if (strcmp((const char*)aps[i].ssid, WIFI_PROBE_SSID) == 0)
                plat::console::printf("[wifi] found %s: auth %d, pairwise %d, channel %d, rssi %d\n",
                              WIFI_PROBE_SSID, aps[i].authmode, aps[i].pairwise_cipher,
                              aps[i].primary, aps[i].rssi);
        heap_caps_free(aps);
    }
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    esp_wifi_connect();
    plat::console::printf("[wifi] start: %s\n", esp_err_to_name(err));
    LogHeap("wifi-start");
    for (;;)
    {
        xEventGroupWaitBits(wifiEvents, 1, pdFALSE, pdTRUE, portMAX_DELAY);
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
            plat::console::printf("[wifi] rssi %d dBm\n", ap.rssi);
        LogHeap("wifi-conn");

        esp_ping_config_t pc = ESP_PING_DEFAULT_CONFIG();
        pc.target_addr.type = IPADDR_TYPE_V4;
        pc.target_addr.u_addr.ip4.addr = gateway.addr;
        pc.count = 50;
        pc.interval_ms = 100;
        pc.data_size = 1000;
        esp_ping_callbacks_t cbs = {};
        cbs.on_ping_success = OnPingReply;
        cbs.on_ping_timeout = OnPingTimeout;
        cbs.on_ping_end = OnPingEnd;
        esp_ping_handle_t ping;
        pingReplies = 0; pingTimeouts = 0; pingTotalMs = 0; pingMaxMs = 0;
        xEventGroupClearBits(wifiEvents, 2);
        if (esp_ping_new_session(&pc, &cbs, &ping) == ESP_OK)
        {
            esp_ping_start(ping);
            xEventGroupWaitBits(wifiEvents, 2, pdTRUE, pdTRUE, pdMS_TO_TICKS(30000));
            LogHeap("wifi-ping");
            esp_ping_delete_session(ping);
            plat::console::printf("[wifi] ping 1000 B: %u replies, %u lost, avg %u ms, max %u ms\n",
                          (unsigned)pingReplies, (unsigned)pingTimeouts,
                          (unsigned)(pingReplies ? pingTotalMs / pingReplies : 0), (unsigned)pingMaxMs);
        }
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
#endif

extern "C" void app_main()
{
    Setup();
#if WIFI_PROBE
    if (!emulationInMain)
        WifiProbe();
#endif
    if (emulationInMain)
        EmulationTask(nullptr);
    // otherwise everything runs in EmulationTask, and this task ends here
}
