/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : Platform_idf.cpp
 *  Module : Platform.h on ESP-IDF, for the TTGO VGA32 v1.4.
 * ============================================================
*/

#ifdef ESP_PLATFORM

#include "Platform.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "fabgl.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdmmc_cmd.h"

static const gpio_num_t PIN_SPEAKER = GPIO_NUM_25;   // audio jack; 26 is the mouse port's clock
static const int PIN_SD_SCK = 14, PIN_SD_MISO = 2, PIN_SD_MOSI = 12;
static const gpio_num_t PIN_SD_CS = GPIO_NUM_13;

// where the card sits in the VFS; callers of Platform.h never see it
#define SD_ROOT "/sd"

static fabgl::UARTStream uart;

namespace plat
{

// The log ring: every line printed, 4K in PSRAM, for the HTTP API. Taken in
// begin(); until then, or without PSRAM, lines go to the port only.
static const size_t LOG_RING = 4096;
static struct
{
	portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
	char* buf = nullptr;
	size_t head = 0;                 // where the next byte goes
	bool wrapped = false;
} logRing;

static void RingAdd(const char* s, size_t n)
{
	if (!logRing.buf)
		return;
	portENTER_CRITICAL(&logRing.lock);
	for (size_t i = 0; i < n; i++)
	{
		logRing.buf[logRing.head] = s[i];
		if (++logRing.head == LOG_RING)
		{
			logRing.head = 0;
			logRing.wrapped = true;
		}
	}
	portEXIT_CRITICAL(&logRing.lock);
}

void begin()
{
	// A big receive buffer: the Super Serial Card takes one byte per frame
	// out of it, so a burst typed or pasted at the other end has to wait here.
	uart.begin(0, 115200, -1, -1, 1024);
	logRing.buf = (char*)heap_caps_malloc(LOG_RING, MALLOC_CAP_SPIRAM);

	gpio_reset_pin(PIN_SPEAKER);
	gpio_set_direction(PIN_SPEAKER, GPIO_MODE_OUTPUT);

	esp_err_t err = nvs_flash_init();
	if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
	{
		nvs_flash_erase();
		err = nvs_flash_init();
	}
	if (err != ESP_OK)
		console::printf("[nvs] %s: settings will not be kept\n", esp_err_to_name(err));
}

uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }
uint32_t micros() { return (uint32_t)esp_timer_get_time(); }
void delayMs(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

// Speaker flips waiting for their time, oldest first, played by a timer
// interrupt. One latency plus one frame of them fits up to some 20,000 a
// second; past that the emulation, which is ahead of real time, waits.
static const uint32_t FLIPS = 512;                 // a power of two
static struct
{
	portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
	gptimer_handle_t timer = nullptr;
	uint32_t due[FLIPS];
	volatile uint32_t head = 0, tail = 0;          // free-running; equal when empty
	bool level = false;
} spk;

static void FlipPin()
{
	spk.level = !spk.level;
	gpio_set_level(PIN_SPEAKER, spk.level);
}

// With the lock held: plays what is due and sets the timer for the next one
static void PlayFlips()
{
	uint32_t now = micros();
	while (spk.tail != spk.head && (int32_t)(spk.due[spk.tail % FLIPS] - now) <= 1)
	{
		FlipPin();
		spk.tail = spk.tail + 1;
	}
	if (spk.tail == spk.head)
		return;
	// the timer counts from when it was created: go by the distance
	uint64_t count;
	gptimer_get_raw_count(spk.timer, &count);
	gptimer_alarm_config_t alarm = {};
	uint32_t wait = spk.due[spk.tail % FLIPS] - now;
	alarm.alarm_count = count + (wait < 5 ? 5 : wait);   // never set it in the past
	gptimer_set_alarm_action(spk.timer, &alarm);
}

static bool OnFlipTimer(gptimer_handle_t, const gptimer_alarm_event_data_t*, void*)
{
	portENTER_CRITICAL_ISR(&spk.lock);
	PlayFlips();
	portEXIT_CRITICAL_ISR(&spk.lock);
	return false;
}

// From the first flip, so that the interrupt lands on the emulation task's
// core: the other one's video interrupt would make the tone rough.
static bool FlipTimerReady()
{
	static bool tried = false;
	if (tried)
		return spk.timer != nullptr;
	tried = true;
	gptimer_config_t cfg = {};
	cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
	cfg.direction = GPTIMER_COUNT_UP;
	cfg.resolution_hz = 1000000;
	gptimer_event_callbacks_t cb = {};
	cb.on_alarm = OnFlipTimer;
	gptimer_handle_t t = nullptr;
	if (gptimer_new_timer(&cfg, &t) != ESP_OK)
		return false;
	if (gptimer_register_event_callbacks(t, &cb, nullptr) != ESP_OK ||
	    gptimer_enable(t) != ESP_OK || gptimer_start(t) != ESP_OK)
		return false;
	spk.timer = t;
	return true;
}

void speakerFlip()
{
	portENTER_CRITICAL(&spk.lock);
	spk.tail = spk.head;
	FlipPin();
	portEXIT_CRITICAL(&spk.lock);
}

void speakerFlipAt(uint32_t us)
{
	if (!FlipTimerReady())
	{
		speakerFlip();
		return;
	}
	while (spk.head - spk.tail == FLIPS)
		;
	portENTER_CRITICAL(&spk.lock);
	bool idle = spk.head == spk.tail;
	spk.due[spk.head % FLIPS] = us;
	spk.head = spk.head + 1;
	if (idle)
		PlayFlips();
	portEXIT_CRITICAL(&spk.lock);
}

void restart()
{
	uart.flush();
	esp_restart();
}

namespace console
{
size_t logCopy(char* out, size_t n)
{
	if (n == 0)
		return 0;
	size_t w = 0;
	if (logRing.buf)
	{
		portENTER_CRITICAL(&logRing.lock);
		size_t have = logRing.wrapped ? LOG_RING : logRing.head;
		size_t take = have < n - 1 ? have : n - 1;
		size_t from = (logRing.head + LOG_RING - take) % LOG_RING;
		for (; w < take; w++)
			out[w] = logRing.buf[(from + w) % LOG_RING];
		portEXIT_CRITICAL(&logRing.lock);
	}
	out[w] = 0;
	return w;
}

void ringPrintf(const char* fmt, ...)
{
	char line[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n > 0)
		RingAdd(line, n < (int)sizeof(line) ? n : sizeof(line) - 1);
}

void printf(const char* fmt, ...)
{
	char line[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n < (int)sizeof(line))
	{
		RingAdd(line, n);
		uart.write((const uint8_t*)line, n);
		return;
	}
	RingAdd(line, sizeof(line) - 1);
	// longer than most: paths can be
	char* big = (char*)malloc(n + 1);
	if (!big)
	{
		uart.write((const uint8_t*)line, sizeof(line) - 1);
		return;
	}
	va_start(ap, fmt);
	vsnprintf(big, n + 1, fmt, ap);
	va_end(ap);
	uart.write((const uint8_t*)big, n);
	free(big);
}

void println(const char* s)
{
	RingAdd(s, strlen(s));
	RingAdd("\n", 1);
	uart.write((const uint8_t*)s, strlen(s));
	uart.write((const uint8_t*)"\r\n", 2);
}

void writeRaw(uint8_t b) { uart.write(b); }
int  available() { return uart.available(); }
int  read() { return uart.read(); }
}

// Plain descriptors rather than FILE*: every transfer here is a block or
// more, and a stdio buffer would cost internal RAM for as long as a hard
// disk image stays mounted.
struct File::Impl { int fd; };
struct Dir::Impl  { DIR* d; };

File::File() {}
File::File(Impl* i) : impl(i) {}
File::~File() { close(); }
File::File(File&& other) : impl(std::move(other.impl)) {}
File& File::operator=(File&& other) { close(); impl = std::move(other.impl); return *this; }
File::operator bool() const { return (bool)impl; }

int File::read(uint8_t* buf, int len)
{
	if (!impl)
		return -1;
	int got = 0;
	while (got < len)
	{
		ssize_t n = ::read(impl->fd, buf + got, len - got);
		if (n < 0)
			return got ? got : -1;
		if (n == 0)
			break;
		got += n;
	}
	return got;
}

size_t File::write(const uint8_t* buf, size_t len)
{
	if (!impl)
		return 0;
	size_t put = 0;
	while (put < len)
	{
		ssize_t n = ::write(impl->fd, buf + put, len - put);
		if (n <= 0)
			break;
		put += n;
	}
	return put;
}

bool File::seek(size_t pos) { return impl && lseek(impl->fd, pos, SEEK_SET) == (off_t)pos; }

size_t File::size()
{
	struct stat st;
	return impl && fstat(impl->fd, &st) == 0 ? (size_t)st.st_size : 0;
}

bool File::flush() { return impl && fsync(impl->fd) == 0; }

void File::close()
{
	if (impl)
	{
		::close(impl->fd);
		impl.reset();
	}
}

Dir::Dir() {}
Dir::Dir(Impl* i) : impl(i) {}
Dir::~Dir() { if (impl) closedir(impl->d); }
Dir::Dir(Dir&& other) : impl(std::move(other.impl)) {}
Dir& Dir::operator=(Dir&& other)
{
	if (impl)
		closedir(impl->d);
	impl = std::move(other.impl);
	return *this;
}
Dir::operator bool() const { return (bool)impl; }

bool Dir::next(DirEntry& out)
{
	dirent* e = impl ? readdir(impl->d) : nullptr;
	if (!e)
		return false;
	strlcpy(out.name, e->d_name, sizeof(out.name));
	out.isDir = e->d_type == DT_DIR;
	return true;
}

namespace storage
{
static std::string Full(const char* path) { return std::string(SD_ROOT) + path; }

bool mount()
{
	sdmmc_host_t host = SDSPI_HOST_DEFAULT();
	host.max_freq_khz = 4000;
	// Floppy images are read straight into PSRAM, which the SPI DMA cannot
	// reach, so they bounce through internal RAM: 4K at a time, half the
	// default, because a IIe leaves little of it.
	host.unaligned_multi_block_rw_max_chunk_size = 8;

	spi_bus_config_t bus = {};
	bus.sclk_io_num = PIN_SD_SCK;
	bus.miso_io_num = PIN_SD_MISO;
	bus.mosi_io_num = PIN_SD_MOSI;
	bus.quadwp_io_num = -1;
	bus.quadhd_io_num = -1;
	bus.max_transfer_sz = 4096;

	sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
	dev.gpio_cs = PIN_SD_CS;
	dev.host_id = (spi_host_device_t)host.slot;

	// at once: a hard disk image, a floppy or ROM, the print capture and the
	// file browser's folder, with room to spare
	esp_vfs_fat_sdmmc_mount_config_t cfg = {};
	cfg.max_files = 8;

	esp_err_t err = spi_bus_initialize(dev.host_id, &bus, SDSPI_DEFAULT_DMA);
	// The board has no pull-up on this line. Without one it never reads as
	// idle, and the driver waits out 40 ms before every command: a hard disk
	// block took 80 ms instead of 1.6.
	gpio_pullup_en((gpio_num_t)PIN_SD_MISO);
	sdmmc_card_t* card = nullptr;
	if (err == ESP_OK)
		err = esp_vfs_fat_sdspi_mount(SD_ROOT, &host, &dev, &cfg, &card);
	if (err != ESP_OK)
	{
		console::printf("[sd] no card: %s\n", esp_err_to_name(err));
		return false;
	}
	console::printf("[sd] mounted, %u MB at %d kHz\n",
	                (unsigned)((uint64_t)card->csd.capacity * card->csd.sector_size >> 20), card->real_freq_khz);
	return true;
}

File open(const char* path, const char* mode)
{
	int flags = mode[0] == 'a' ? O_WRONLY | O_CREAT | O_APPEND
	          : mode[0] == 'w' ? O_WRONLY | O_CREAT | O_TRUNC
	          : strchr(mode, '+') ? O_RDWR : O_RDONLY;
	int fd = ::open(Full(path).c_str(), flags, 0666);
	return fd < 0 ? File() : File(new File::Impl{fd});
}

Dir openDir(const char* path)
{
	DIR* d = opendir(Full(path).c_str());
	return d ? Dir(new Dir::Impl{d}) : Dir();
}

bool exists(const char* path)
{
	struct stat st;
	return stat(Full(path).c_str(), &st) == 0;
}

bool mkdir(const char* path) { return ::mkdir(Full(path).c_str(), 0777) == 0; }
bool remove(const char* path) { return ::unlink(Full(path).c_str()) == 0; }
bool rename(const char* from, const char* to) { return ::rename(Full(from).c_str(), Full(to).c_str()) == 0; }
}

}

#endif
