// Host stand-in for <citro2d.h>, used ONLY by the tests: the one colour
// helper ui_theme.c needs (settings.c links against the theme tables).
#pragma once
#include <3ds/types.h>

static inline u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a)
{
	return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}
