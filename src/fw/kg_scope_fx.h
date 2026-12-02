/* karabas: the scope sample macros of ft2-clone (scopes/ft2_scope_macros.h, BSD-3, Copyright (c) 8bitbubsy)
   in fixed point: the board has no FPU, the float of the scopes was ~4/5 of the software float time (docs/PLAN.md
   Ф0). Included by ft2_scopedraw.c right after the original header (prep.py): only the macros that touch float are
   replaced, the rest (positions, loops, drawing) stays the original.

   fSample = 6 x the sample value in Q15 (an 8-bit sample shifted up by 8), fVolume = volume x SCOPE_HEIGHT / 12:
   sample = floor(fSample x fVolume / 2^30) = floor(value x volume x (SCOPE_HEIGHT / 2) / 32768^2), the formula of the
   original. Linear: x in Q15, cubic B-spline: x in Q11 (Horner in int32). Against the float of the original on
   20 M random and extreme inputs (the scratch test of Ф2): 8-bit without interpolation bit for bit, else at most
   1 pixel off in < 0.1 % (16-bit: the float product itself is rounded, ours is exact). */
#pragma once

#if SCOPE_HEIGHT % 12
#error "kg_scope_fx.h: SCOPE_HEIGHT / 12 must be whole"
#endif

#undef SCOPE_INIT
#undef SCOPE_INIT_PINGPONG
#undef NO_INTERPOLATION8
#undef NO_INTERPOLATION16
#undef LINEAR_INTERPOLATION
#undef CUBIC_BSPLINE_INTERPOLATION
#undef INTERPOLATE_SMP8
#undef INTERPOLATE_SMP16
#undef INTERPOLATE_SMP8_LOOP
#undef INTERPOLATE_SMP16_LOOP
#undef SCOPE_GET_SMP8
#undef SCOPE_GET_SMP16
#undef SCOPE_GET_SMP8_PINGPONG
#undef SCOPE_GET_SMP16_PINGPONG

#define KG_SCOPE_OUT \
	sample = (int32_t)(((int64_t)fSample * fVolume) >> 30);

#define SCOPE_INIT \
	const uint32_t color = video.palette[PAL_PATTEXT]; \
	uint32_t width = sx + w; \
	int32_t sample, position = s->position; \
	uint64_t positionFrac = s->positionFrac; \
	int32_t fSample; \
	const int32_t fVolume = s->volume * (SCOPE_HEIGHT / 12);

#define SCOPE_INIT_PINGPONG \
	const uint32_t color = video.palette[PAL_PATTEXT]; \
	uint32_t width = sx + w; \
	int32_t sample, actualPos, position = s->position; \
	uint64_t positionFrac = s->positionFrac; \
	bool samplingBackwards = s->samplingBackwards; \
	int32_t fSample; \
	const int32_t fVolume = s->volume * (SCOPE_HEIGHT / 12);

#define NO_INTERPOLATION8 \
	fSample = s8[0] * (6 << 8);

#define NO_INTERPOLATION16 \
	fSample = s16[0] * 6;

/* |p2 - p1| <= 65535, x15 <= 32767: the product < 2^31 (the margin is thin: keep x in Q15, p in Q15) */
#define LINEAR_INTERPOLATION(s, f, smpBits) \
{ \
	const int32_t x15 = (uint32_t)(f) >> (SCOPE_FRAC_BITS-15); \
	const int32_t p1 = (int32_t)s[0] << (16-smpBits), p2 = (int32_t)s[1] << (16-smpBits); \
	\
	fSample = (p1 + (((p2 - p1) * x15) >> 15)) * 6; \
}

/* 6 x the B-spline: a, b, c, d below are 6 x those of the original; |t| < 2^20, t * x11 < 2^31 */
#define CUBIC_BSPLINE_INTERPOLATION(s, f, smpBits) \
{ \
	const int32_t x11 = (uint32_t)(f) >> (SCOPE_FRAC_BITS-11); \
	const int32_t p1 = (int32_t)s[-1] << (16-smpBits), p2 = (int32_t)s[0] << (16-smpBits); \
	const int32_t p3 = (int32_t)s[1] << (16-smpBits), p4 = (int32_t)s[2] << (16-smpBits); \
	\
	const int32_t a = (p4 - p1) + 3 * (p2 - p3); \
	const int32_t b = 3 * (p1 + p3) - 6 * p2; \
	const int32_t c = 3 * (p3 - p1); \
	const int32_t d = (p1 + p3) + 4 * p2; \
	\
	int32_t t = ((a * x11) >> 11) + b; \
	t = ((t * x11) >> 11) + c; \
	fSample = ((t * x11) >> 11) + d; \
}

#define INTERPOLATE_SMP8(pos, f) \
	const int8_t *s8 = s->base8 + pos; \
	if (config.interpolation == INTERPOLATION_DISABLED) \
	{ \
		NO_INTERPOLATION8 \
	} \
	else if (config.interpolation == INTERPOLATION_LINEAR) \
	{ \
		LINEAR_INTERPOLATION8(f) \
	} \
	else \
	{ \
		CUBIC_BSPLINE_INTERPOLATION8(f) \
	} \
	KG_SCOPE_OUT

#define INTERPOLATE_SMP16(pos, f) \
	const int16_t *s16 = s->base16 + pos; \
	if (config.interpolation == INTERPOLATION_DISABLED) \
	{ \
		NO_INTERPOLATION16 \
	} \
	else if (config.interpolation == INTERPOLATION_LINEAR) \
	{ \
		LINEAR_INTERPOLATION16(f) \
	} \
	else \
	{ \
		CUBIC_BSPLINE_INTERPOLATION16(f) \
	} \
	KG_SCOPE_OUT

#define INTERPOLATE_SMP8_LOOP(pos, f) \
	const int8_t *s8 = s->base8 + pos; \
	if (config.interpolation == INTERPOLATION_DISABLED) \
	{ \
		NO_INTERPOLATION8 \
	} \
	else if (config.interpolation == INTERPOLATION_LINEAR) \
	{ \
		LINEAR_INTERPOLATION8(f) \
	} \
	else \
	{ \
		CUBIC_BSPLINE_INTERPOLATION8_LOOP(pos, f) \
	} \
	KG_SCOPE_OUT

#define INTERPOLATE_SMP16_LOOP(pos, f) \
	const int16_t *s16 = s->base16 + pos; \
	if (config.interpolation == INTERPOLATION_DISABLED) \
	{ \
		NO_INTERPOLATION16 \
	} \
	else if (config.interpolation == INTERPOLATION_LINEAR) \
	{ \
		LINEAR_INTERPOLATION16(f) \
	} \
	else \
	{ \
		CUBIC_BSPLINE_INTERPOLATION16_LOOP(pos, f) \
	} \
	KG_SCOPE_OUT

#define SCOPE_GET_SMP8 \
	if (s->active) \
	{ \
		fSample = s->base8[position] * (6 << 8); \
		KG_SCOPE_OUT \
	} \
	else \
	{ \
		sample = 0; \
	}

#define SCOPE_GET_SMP16 \
	if (s->active) \
	{ \
		fSample = s->base16[position] * 6; \
		KG_SCOPE_OUT \
	} \
	else \
	{ \
		sample = 0; \
	}

#define SCOPE_GET_SMP8_PINGPONG \
	if (s->active) \
	{ \
		GET_PINGPONG_POSITION \
		fSample = s->base8[actualPos] * (6 << 8); \
		KG_SCOPE_OUT \
	} \
	else \
	{ \
		sample = 0; \
	}

#define SCOPE_GET_SMP16_PINGPONG \
	if (s->active) \
	{ \
		GET_PINGPONG_POSITION \
		fSample = s->base16[actualPos] * 6; \
		KG_SCOPE_OUT \
	} \
	else \
	{ \
		sample = 0; \
	}
