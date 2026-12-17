// Feasibility spike for the FabGL2 migration: VGA16 + PS/2 + SD on the TTGO VGA32 v1.4.
#include <dirent.h>
#include <string.h>
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_heap_caps.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "fabgl.h"

static fabgl::VGA16Controller display;
static fabgl::PS2Controller ps2;

static void heapReport(const char * when)
{
  printf("[mem] %-10s internal free %u, largest %u, psram free %u\n", when,
         (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

static void mountSD()
{
  spi_bus_config_t bus = {};
  bus.mosi_io_num     = 12;
  bus.miso_io_num     = 2;
  bus.sclk_io_num     = 14;
  bus.quadwp_io_num   = -1;
  bus.quadhd_io_num   = -1;
  bus.max_transfer_sz = 4096;
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.max_freq_khz = 4000;
  esp_err_t err = spi_bus_initialize((spi_host_device_t) host.slot, &bus, SDSPI_DEFAULT_DMA);
  if (err != ESP_OK) {
    printf("[sd] bus: %s\n", esp_err_to_name(err));
    return;
  }
  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.gpio_cs = GPIO_NUM_13;
  slot.host_id = (spi_host_device_t) host.slot;
  esp_vfs_fat_sdmmc_mount_config_t cfg = {};
  cfg.max_files = 8;
  sdmmc_card_t * card = nullptr;
  err = esp_vfs_fat_sdspi_mount("/sd", &host, &slot, &cfg, &card);
  if (err != ESP_OK) {
    printf("[sd] mount: %s\n", esp_err_to_name(err));
    return;
  }
  DIR * dir = opendir("/sd");
  int count = 0;
  while (dir) {
    dirent * e = readdir(dir);
    if (!e)
      break;
    printf("[sd]   %s%s\n", e->d_name, e->d_type == DT_DIR ? "/" : "");
    ++count;
  }
  if (dir)
    closedir(dir);
  printf("[sd] mounted, %d entries in /\n", count);
}

extern "C" void app_main()
{
  heapReport("boot");
  mountSD();
  heapReport("sd");

  display.begin();
  display.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  display.setResolution(VGA_640x240_60Hz, 640, 200);
  printf("[vga] viewport %dx%d, framebuffer in %s\n", display.getViewPortWidth(), display.getViewPortHeight(),
         display.isFrameBufferInPSRAM() ? "PSRAM" : "internal RAM");
  for (int y = 0; y < display.getViewPortHeight(); ++y) {
    uint8_t * row = display.getScanline(y);
    for (int bar = 0; bar < 16; ++bar)
      memset(row + bar * 20, bar << 4 | bar, 20);
  }
  heapReport("vga");

  ps2.begin(fabgl::PS2Preset::KeyboardPort0_MousePort1);
  auto keyboard = ps2.keyboard();
  auto mouse    = ps2.mouse();
  printf("[ps2] keyboard %s, mouse %s\n",
         keyboard && keyboard->isKeyboardAvailable() ? "found" : "absent",
         mouse && mouse->isMouseAvailable() ? "found" : "absent");
  heapReport("ps2");

  int64_t nextReport = 0;
  for (;;) {
    fabgl::VirtualKeyItem key;
    while (keyboard && keyboard->getNextVirtualKey(&key, 0))
      printf("[key] %s %s ascii=%02X\n", fabgl::Keyboard::virtualKeyToString(key.vk), key.down ? "down" : "up", key.ASCII);
    while (mouse && mouse->isMouseAvailable() && mouse->deltaAvailable()) {
      fabgl::MouseDelta d;
      if (mouse->getNextDelta(&d, 0))
        printf("[mouse] dx=%d dy=%d buttons=%d%d%d\n", d.deltaX, d.deltaY, d.buttons.left, d.buttons.middle, d.buttons.right);
    }
    if (esp_timer_get_time() > nextReport) {
      nextReport = esp_timer_get_time() + 10000000;
      heapReport("running");
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
