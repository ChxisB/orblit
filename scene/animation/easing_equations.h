/**************************************************************************/
/*  easing_equations.h                                                    */

#pragma once

#include "core/math/math_funcs.h"

/*
 * Derived from Robert Penner's easing equations: http://robertpenner.com/easing/
 *
 * Copyright (c) 2001 Robert Penner
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// Every curve takes the elapsed time t, the start value b, the change c and the
// duration d, and returns the value at t. Most curves are written once, as they
// ease in or out. The other ways to ease follow from that one.
namespace Easing {

using Curve = real_t (*)(real_t t, real_t b, real_t c, real_t d);

// The ways to ease one curve, in the order in, out, in and out, out and in.
struct Family {
	Curve by_ease[4];
};

// The curve played backwards, which turns easing in into easing out.
template <Curve CURVE>
inline real_t mirrored(real_t t, real_t b, real_t c, real_t d) {
	return c - CURVE(d - t, 0, c, d) + b;
}

// FIRST covers the first half of the change in half the time, SECOND the rest.
template <Curve FIRST, Curve SECOND>
inline real_t halves(real_t t, real_t b, real_t c, real_t d) {
	const real_t half = c / 2;
	if (t < d / 2) {
		return FIRST(t * 2, b, half, d);
	}
	return SECOND(t * 2 - d, b + half, half, d);
}

// Windows headers define IN and OUT as empty macros, so the parameters need longer names.
template <Curve EASE_IN, Curve EASE_OUT, Curve EASE_IN_OUT = halves<EASE_IN, EASE_OUT>>
constexpr Family family() {
	return { { EASE_IN, EASE_OUT, EASE_IN_OUT, halves<EASE_OUT, EASE_IN> } };
}

inline real_t linear(real_t t, real_t b, real_t c, real_t d) {
	return c * t / d + b;
}

template <int POWER>
inline real_t power_in(real_t t, real_t b, real_t c, real_t d) {
	return c * Math::pow(t / d, (real_t)POWER) + b;
}

inline real_t sine_in(real_t t, real_t b, real_t c, real_t d) {
	return b + c * (1 - Math::cos(t / d * (Math::PI / 2)));
}

inline real_t circ_in(real_t t, real_t b, real_t c, real_t d) {
	const real_t progress = t / d;
	return b + c * (1 - Math::sqrt(1 - progress * progress));
}

// The exponential never reaches zero. These curves shift and stretch it by a
// thousandth so that they meet their end points.
inline real_t expo_in(real_t t, real_t b, real_t c, real_t d) {
	if (t == 0) {
		return b;
	}
	return b + c * (Math::pow(2, 10 * (t / d - 1)) - 0.001);
}

inline real_t expo_out(real_t t, real_t b, real_t c, real_t d) {
	if (t == d) {
		return b + c;
	}
	return b + c * 1.001 * (1 - Math::pow(2, -10 * t / d));
}

inline real_t expo_in_out(real_t t, real_t b, real_t c, real_t d) {
	if (t == 0) {
		return b;
	}
	if (t == d) {
		return b + c;
	}
	const real_t from_middle = t / d * 2 - 1;
	const real_t half = c / 2;
	if (from_middle < 0) {
		return b + half * (Math::pow(2, 10 * from_middle) - 0.001);
	}
	return b + half * 1.0005 * (2 - Math::pow(2, -10 * from_middle));
}

// A decaying swing. Easing both ways swings half again as slowly, so that each
// half still shows it.
template <bool BOTH_WAYS>
inline real_t elastic_in(real_t t, real_t b, real_t c, real_t d) {
	if (t == 0) {
		return b;
	}
	const real_t progress = t / d;
	if (progress == 1) {
		return b + c;
	}
	const real_t before_end = progress - 1;
	const float period = d * (BOTH_WAYS ? 0.3f * 1.5f : 0.3f);
	const float amplitude = c * Math::pow(2, 10 * before_end);
	return b - amplitude * Math::sin((before_end * d - period / 4) * (2 * Math::PI) / period);
}

// Pulls back before setting off. Easing both ways pulls back further.
template <bool BOTH_WAYS>
inline real_t back_in(real_t t, real_t b, real_t c, real_t d) {
	const float overshoot = 1.70158f * (BOTH_WAYS ? 1.525f : 1.0f);
	const real_t progress = t / d;
	return c * progress * progress * ((overshoot + 1) * progress - overshoot) + b;
}

// Four parabolas, each a lower hop than the one before.
inline real_t bounce_out(real_t t, real_t b, real_t c, real_t d) {
	struct Hop {
		float until;
		float middle;
		float low_point;
	};
	static constexpr Hop HOPS[] = {
		{ 1 / 2.75f, 0, 0 },
		{ 2 / 2.75f, 1.5f / 2.75f, 0.75f },
		{ 2.5f / 2.75f, 2.25f / 2.75f, 0.9375f },
		{ 1, 2.625f / 2.75f, 0.984375f },
	};
	const real_t progress = t / d;
	int hop = 0;
	while (hop < 3 && progress >= HOPS[hop].until) {
		hop++;
	}
	const real_t offset = progress - HOPS[hop].middle;
	return c * (7.5625f * offset * offset + HOPS[hop].low_point) + b;
}

inline real_t spring_out(real_t t, real_t b, real_t c, real_t d) {
	const real_t progress = t / d;
	const real_t left = 1.0 - progress;
	const real_t swing = Math::sin(progress * Math::PI * (0.2 + 2.5 * progress * progress * progress));
	const real_t position = (swing * Math::pow(left, (real_t)2.2) + progress) * (1.0 + (1.2 * left));
	return c * position + b;
}

template <int POWER>
constexpr Family power() {
	return family<power_in<POWER>, mirrored<power_in<POWER>>>();
}

// Linear looks the same however it is eased.
inline constexpr Family LINEAR = { { linear, linear, linear, linear } };
inline constexpr Family SINE = family<sine_in, mirrored<sine_in>>();
inline constexpr Family QUINT = power<5>();
inline constexpr Family QUART = power<4>();
inline constexpr Family QUAD = power<2>();
inline constexpr Family CUBIC = power<3>();
inline constexpr Family CIRC = family<circ_in, mirrored<circ_in>>();
inline constexpr Family EXPO = family<expo_in, expo_out, expo_in_out>();
inline constexpr Family ELASTIC = family<elastic_in<false>, mirrored<elastic_in<false>>, halves<elastic_in<true>, mirrored<elastic_in<true>>>>();
inline constexpr Family BACK = family<back_in<false>, mirrored<back_in<false>>, halves<back_in<true>, mirrored<back_in<true>>>>();
inline constexpr Family BOUNCE = family<mirrored<bounce_out>, bounce_out>();
inline constexpr Family SPRING = family<mirrored<spring_out>, spring_out>();

} // namespace Easing
