/**************************************************************************/
/*  water_waves.cpp                                                       */

#include "water_waves.h"

#include "core/math/math_defs.h"
#include "core/math/math_funcs.h"

namespace {
// Each wave is this much shorter and lower than the one before.
constexpr float WAVELENGTH_FALLOFF = 0.62f;
constexpr float AMPLITUDE_FALLOFF = 0.55f;
// The turn of a wave from the wind, at most, and the golden ratio that spreads them out.
constexpr float MAX_SPREAD = 1.05f;
constexpr float GOLDEN = 0.618034f;
// The sideways shift is a contraction, so a few passes find the rest point of a world point.
constexpr int INVERSION_STEPS = 8;
// Meters. A pass that moves the rest point by less than this has found it.
constexpr float FOUND = 0.002f;
// The longest wave of a sea is this much longer than the peak, and the shortest this much shorter.
constexpr float OCEAN_LONGEST = 1.6f;
constexpr float OCEAN_SHORTEST = 1.0f / 30.0f;
// How fast waves longer than the peak die away.
constexpr float PEAK_FALLOFF = 0.625f;
// The turn from the wind of the longest and the shortest wave of a sea, at most. A long swell
// runs with the wind and short chop goes every way.
constexpr float SWELL_SPREAD = 0.35f;
constexpr float CHOP_SPREAD = 1.4f;
constexpr float GOLDEN_ANGLE = 2.399963f;

// The sea shader's drawn_weight. A wave needs two cells a length to be drawn at all and four
// to be drawn whole.
float drawn_share(float in_k, float in_cell) {
	return CLAMP(float(Math::PI) / (in_k * MAX(in_cell, CMP_EPSILON)) - 1.0f, 0.0f, 1.0f);
}
} //namespace

int WaterWaves::terms_for_renderer(const String &in_method) {
	if (in_method == "mobile") {
		return MAX_TERMS / 2;
	}
	if (in_method == "gl_compatibility") {
		return 3;
	}
	return MAX_TERMS;
}

Vector<WaterWaves::Term> WaterWaves::make_terms(const WaterWaveSettings &in_settings, int in_count) {
	const int count = CLAMP(in_count, 1, MAX_TERMS);
	const float steepness = CLAMP(in_settings.steepness, 0.0f, 1.0f);
	Vector<Term> made;
	for (int i = 0; i < count; i++) {
		Term term;
		const float length = MAX(in_settings.wavelength * Math::pow(WAVELENGTH_FALLOFF, float(i)), MIN_WAVELENGTH);
		const float spread = i == 0 ? 0.0f : (Math::fmod(i * GOLDEN, 1.0f) - 0.5f) * 2.0f * MAX_SPREAD;
		const float angle = in_settings.direction + spread;
		term.direction = Vector2(Math::cos(angle), Math::sin(angle));
		term.k = float(Math::TAU) / length;
		term.omega = MAX(in_settings.speed, 0.0f) * Math::sqrt(GRAVITY * term.k);
		term.amplitude = MAX(in_settings.height, 0.0f) * 0.5f * Math::pow(AMPLITUDE_FALLOFF, float(i));
		term.lean = steepness / (term.k * count);
		made.push_back(term);
	}
	return made;
}

int WaterWaves::ocean_terms_for_renderer(const String &in_method) {
	if (in_method == "mobile") {
		return MAX_OCEAN_TERMS / 2;
	}
	if (in_method == "gl_compatibility") {
		return MAX_OCEAN_TERMS / 4;
	}
	return MAX_OCEAN_TERMS;
}

Vector<WaterWaves::Term> WaterWaves::make_ocean_terms(const WaterWaveSettings &in_settings, int in_count, float in_cell) {
	const int count = CLAMP(in_count, 1, MAX_OCEAN_TERMS);
	const float peak = MAX(in_settings.wavelength, MIN_WAVELENGTH);
	const float ratio = Math::pow(OCEAN_SHORTEST / OCEAN_LONGEST, 1.0f / MAX(count - 1, 1));
	Vector<Term> made;
	float length = peak * OCEAN_LONGEST;
	float energy = 0.0f;
	for (int i = 0; i < count; i++, length *= ratio) {
		const float reach = Math::lerp(SWELL_SPREAD, CHOP_SPREAD, float(i) / MAX(count - 1, 1));
		const float spread = (Math::fmod(i * GOLDEN + 0.5f, 1.0f) - 0.5f) * 2.0f * reach;
		const float angle = in_settings.direction + spread;
		Term term;
		term.direction = Vector2(Math::cos(angle), Math::sin(angle));
		term.k = float(Math::TAU) / MAX(length, MIN_WAVELENGTH);
		term.omega = MAX(in_settings.speed, 0.0f) * Math::sqrt(GRAVITY * term.k);
		term.phase = Math::fmod(i * GOLDEN_ANGLE, float(Math::TAU));
		const float past_peak = length / peak;
		term.amplitude = length * Math::exp(-PEAK_FALLOFF * past_peak * past_peak);
		energy += 0.5f * term.amplitude * term.amplitude;
		made.push_back(term);
	}
	// The significant wave height is four times the root of the energy.
	const float scale = MAX(in_settings.height, 0.0f) / (4.0f * Math::sqrt(energy));
	float slopes = 0.0f;
	for (Term &term : made) {
		term.amplitude *= scale;
		slopes += term.amplitude * term.k;
	}
	// The reach is shared by amplitude, so the sum of k times reach is the steepness.
	const float lean = slopes > 0.0f ? CLAMP(in_settings.steepness, 0.0f, 1.0f) / slopes : 0.0f;
	for (Term &term : made) {
		term.lean = lean * term.amplitude;
		term.drawn = drawn_share(term.k, in_cell);
	}
	return made;
}

WaterWaves::WaterWaves(const WaterWaveSettings &in_settings, int in_count) :
		terms(make_terms(in_settings, in_count)) {}

WaterWaves WaterWaves::ocean(const WaterWaveSettings &in_settings, int in_count, float in_cell) {
	return WaterWaves(make_ocean_terms(in_settings, in_count, in_cell));
}

float WaterWaves::fold_spread(float in_cell) const {
	float sum = 0.0f;
	for (const Term &term : terms) {
		const float squeeze = term.k * term.lean * drawn_share(term.k, in_cell);
		sum += squeeze * squeeze;
	}
	return Math::sqrt(0.5f * sum);
}

WaterWaves::Clock WaterWaves::clock_at(double in_time) const {
	Clock clock;
	for (int i = 0; i < terms.size(); i++) {
		clock.turn[i] = terms[i].phase - float(Math::fmod(terms[i].omega * in_time, Math::TAU));
	}
	return clock;
}

Vector2 WaterWaves::sideways(const Vector2 &in_rest, const Clock &in_clock) const {
	Vector2 shift;
	const Term *term = terms.ptr();
	for (int i = 0; i < terms.size(); i++) {
		const float phase = term[i].k * term[i].direction.dot(in_rest) + in_clock.turn[i];
		shift += term[i].direction * (term[i].lean * term[i].drawn * Math::cos(phase));
	}
	return shift;
}

float WaterWaves::rise(const Vector2 &in_rest, const Clock &in_clock) const {
	float height = 0.0f;
	const Term *term = terms.ptr();
	for (int i = 0; i < terms.size(); i++) {
		height += term[i].amplitude * term[i].drawn * Math::sin(term[i].k * term[i].direction.dot(in_rest) + in_clock.turn[i]);
	}
	return height;
}

Vector3 WaterWaves::displacement(const Vector2 &in_rest, double in_time) const {
	const Clock clock = clock_at(in_time);
	const Vector2 shift = sideways(in_rest, clock);
	return Vector3(shift.x, rise(in_rest, clock), shift.y);
}

float WaterWaves::height_at(const Vector2 &in_point, double in_time) const {
	const Clock clock = clock_at(in_time);
	Vector2 rest = in_point;
	for (int i = 0; i < INVERSION_STEPS; i++) {
		const Vector2 next = in_point - sideways(rest, clock);
		const bool found = next.distance_squared_to(rest) < FOUND * FOUND;
		rest = next;
		if (found) {
			break;
		}
	}
	return rise(rest, clock);
}
