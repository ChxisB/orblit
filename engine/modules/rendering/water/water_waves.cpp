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
} //namespace

int WaterWaves::terms_for_renderer(const String &p_method) {
	if (p_method == "mobile") {
		return MAX_TERMS / 2;
	}
	if (p_method == "gl_compatibility") {
		return 3;
	}
	return MAX_TERMS;
}

Vector<WaterWaves::Term> WaterWaves::make_terms(const WaterWaveSettings &p_settings, int p_count) {
	const int count = CLAMP(p_count, 1, MAX_TERMS);
	const float steepness = CLAMP(p_settings.steepness, 0.0f, 1.0f);
	Vector<Term> made;
	for (int i = 0; i < count; i++) {
		Term term;
		const float length = MAX(p_settings.wavelength * Math::pow(WAVELENGTH_FALLOFF, float(i)), MIN_WAVELENGTH);
		const float spread = i == 0 ? 0.0f : (Math::fmod(i * GOLDEN, 1.0f) - 0.5f) * 2.0f * MAX_SPREAD;
		const float angle = p_settings.direction + spread;
		term.direction = Vector2(Math::cos(angle), Math::sin(angle));
		term.k = float(Math::TAU) / length;
		term.omega = MAX(p_settings.speed, 0.0f) * Math::sqrt(GRAVITY * term.k);
		term.amplitude = MAX(p_settings.height, 0.0f) * 0.5f * Math::pow(AMPLITUDE_FALLOFF, float(i));
		term.lean = steepness / (term.k * count);
		made.push_back(term);
	}
	return made;
}

WaterWaves::WaterWaves(const WaterWaveSettings &p_settings, int p_count) :
		terms(make_terms(p_settings, p_count)) {}

Vector2 WaterWaves::sideways(const Vector2 &p_rest, double p_time) const {
	Vector2 shift;
	for (const Term &term : terms) {
		const double phase = term.k * term.direction.dot(p_rest) - term.omega * p_time;
		shift += term.direction * (term.lean * float(Math::cos(phase)));
	}
	return shift;
}

Vector3 WaterWaves::displacement(const Vector2 &p_rest, double p_time) const {
	float rise = 0.0f;
	for (const Term &term : terms) {
		const double phase = term.k * term.direction.dot(p_rest) - term.omega * p_time;
		rise += term.amplitude * float(Math::sin(phase));
	}
	const Vector2 shift = sideways(p_rest, p_time);
	return Vector3(shift.x, rise, shift.y);
}

float WaterWaves::height_at(const Vector2 &p_point, double p_time) const {
	Vector2 rest = p_point;
	for (int i = 0; i < INVERSION_STEPS; i++) {
		rest = p_point - sideways(rest, p_time);
	}
	return displacement(rest, p_time).y;
}
