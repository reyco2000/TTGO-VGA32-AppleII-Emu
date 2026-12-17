/*
 * ============================================================
 *        APPLE II Emulator for ESP32-TTGO-VGA
 *   (C) 2026 Reinaldo Torres / CoCo Byte Club
 *   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
 *   Based on codesafe/ESP32-VGA_AppleII_Emulator , co-developed with Claude Code
 *   MIT License
 * ============================================================
 *  File   : Joystick.cpp
 *  Module : Apple II joystick. A mouse does not spring back like
 *           a real stick, so the position simply stays where the
 *           mouse left it until Center() (middle button, F3). Keys
 *           do spring back, when they are released.
 * ============================================================
*/

#include "Joystick.h"

static const int MAX_POS = 255 * Joystick::SUBUNITS;

static int Clamp(int v)
{
	return v < 0 ? 0 : (v > MAX_POS ? MAX_POS : v);
}

void Joystick::Reset()
{
	Center();
	btn[0] = btn[1] = false;
	keyStick = false;
	held = 0;
	// long ago: every timer has already run out until the first trigger
	trigTick = -(1LL << 40);
}

void Joystick::Center()
{
	pos[0] = pos[1] = CENTER * SUBUNITS;
}

void Joystick::AddMotion(int dx, int dy)
{
	pos[0] = Clamp(pos[0] + dx * MOUSE_STEPS);
	pos[1] = Clamp(pos[1] - dy * MOUSE_STEPS);
}

void Joystick::SetKeyStick(bool on)
{
	ReleaseKeys();
	keyStick = on;
}

bool Joystick::KeyDown(Key k)
{
	if (!keyStick || k == KEY_NONE)
		return false;
	if (Held(k))
		return true;                            // the keyboard's auto-repeat
	held |= 1 << k;
	if (k < KEY_FIRE0)
		pos[k >> 1] = (k & 1) ? MAX_POS : 0;
	return true;
}

bool Joystick::KeyUp(Key k)
{
	if (!keyStick || k == KEY_NONE)
		return false;
	if (!Held(k))
		return true;                            // let go by ReleaseKeys() already
	held &= ~(1 << k);
	if (k < KEY_FIRE0)
	{
		int& p = pos[k >> 1];
		int other = k ^ 1;
		if (Held(other))
			p = (other & 1) ? MAX_POS : 0;
		// the mouse may have taken the axis to the other side since
		else if ((k & 1) ? p > CENTER * SUBUNITS : p < CENTER * SUBUNITS)
			p = CENTER * SUBUNITS;
	}
	return true;
}

void Joystick::ReleaseKeys()
{
	if (Held(KEY_LEFT) || Held(KEY_RIGHT))
		pos[0] = CENTER * SUBUNITS;
	if (Held(KEY_UP) || Held(KEY_DOWN))
		pos[1] = CENTER * SUBUNITS;
	held = 0;
}

int Joystick::Axis(int n) const
{
	return (n == 0 || n == 1) ? pos[n] / SUBUNITS : 0;
}

uint8_t Joystick::ReadPaddle(int n, long long tick) const
{
	return tick - trigTick < (long long)Axis(n) * PDL_CYCLES_PER_UNIT ? 0x80 : 0;
}
