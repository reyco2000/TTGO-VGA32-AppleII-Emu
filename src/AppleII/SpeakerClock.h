/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : SpeakerClock.h
 *  Module : When each flip of the Apple's speaker is due. A frame is
 *           emulated in a burst, several times faster than real
 *           time, so flips played as they happen come out several
 *           times too high with silence after them. Each is given
 *           its place in the frame's real time instead. No FabGL or
 *           ESP-IDF types: tests/host/pacer_test.cpp.
 * ============================================================
*/

#ifndef SPEAKER_CLOCK_H
#define SPEAKER_CLOCK_H

#include "FramePacer.h"

class SpeakerClock
{
public:
	// Added to every flip, so that a frame which starts a little late, after
	// a slow drawing, still has its first flips ahead of it.
	static constexpr uint32_t LATENCY_US = 6000;

	SpeakerClock() : paced(false), startUs(0), startTick(0) {}

	// Before emulating a frame: whether it is paced, when it is scheduled to
	// start and the CPU's cycle count at that point.
	void BeginFrame(bool isPaced, uint32_t frameStartUs, long long tick)
	{
		paced = isPaced;
		startUs = frameStartUs;
		startTick = tick;
	}

	// False when the flip has no real time to go by and belongs out at once:
	// running flat out, or the CPU was reset and counts from 0 again.
	bool DueAt(long long tick, uint32_t& us) const
	{
		if (!paced || tick < startTick)
			return false;
		us = startUs + LATENCY_US +
		     (uint32_t)((tick - startTick) * FramePacer::FRAME_US / FramePacer::CYCLES_PER_FRAME);
		return true;
	}

private:
	bool      paced;
	uint32_t  startUs;
	long long startTick;
};

#endif
