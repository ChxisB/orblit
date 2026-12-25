/**************************************************************************/
/*  water_waves.h                                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"

// What the author sets. The wave table is built from these and never edited.
struct WaterWaveSettings {
	float height = 0.5f;
	float wavelength = 12.0f;
	float steepness = 0.5f;
	float direction = 0.0f;
	float speed = 1.0f;
};

// A sum of Gerstner waves. The vertex shader and the lookup run this one table, so a boat
// floats where the surface is drawn. Waves run from long to short. The sum of the steepness
// terms stays at or under the steepness setting, so the surface never folds over itself.
class WaterWaves final {
public:
	// The most waves of a lake and of an ocean.
	static constexpr int MAX_TERMS = 8;
	static constexpr int MAX_OCEAN_TERMS = 32;
	static constexpr float MIN_WAVELENGTH = 0.25f;
	static constexpr float GRAVITY = 9.81f;

	struct Term {
		Vector2 direction;
		float k = 0.0f;
		float omega = 0.0f;
		float amplitude = 0.0f;
		// The sideways reach of the wave, which is what makes a crest sharp.
		float lean = 0.0f;
		// Where the wave starts, so that many waves do not rise together.
		float phase = 0.0f;
		// How much of the wave the grid near the camera draws, from 0 to 1.
		float drawn = 1.0f;
	};

	// Forward+ draws all the terms, mobile half and the compatibility renderer three.
	static int terms_for_renderer(const String &in_method);
	// The same for an ocean: all, half and a quarter.
	static int ocean_terms_for_renderer(const String &in_method);

	// A sea. `height` is the significant wave height and `wavelength` the peak of the spectrum.
	static WaterWaves ocean(const WaterWaveSettings &in_settings, int in_count, float in_cell);

private:
	Vector<Term> terms;

	// How far each wave has run at one time, kept under a turn so the sums stay in floats.
	struct Clock {
		float turn[MAX_OCEAN_TERMS];
	};

	static Vector<Term> make_terms(const WaterWaveSettings &in_settings, int in_count);
	static Vector<Term> make_ocean_terms(const WaterWaveSettings &in_settings, int in_count, float in_cell);
	Clock clock_at(double in_time) const;
	Vector2 sideways(const Vector2 &in_rest, const Clock &in_clock) const;
	float rise(const Vector2 &in_rest, const Clock &in_clock) const;

	explicit WaterWaves(const Vector<Term> &in_terms) :
			terms(in_terms) {}

public:
	WaterWaves(const WaterWaveSettings &in_settings, int in_count);

	const Vector<Term> &get_terms() const { return terms; }
	// The standard deviation of the squeeze, which is one minus the up part of the slope the
	// shader sums, over the waves a grid of `in_cell` draws. Zero takes every wave.
	float fold_spread(float in_cell) const;
	// Where a point at rest ends up. The result is an offset from the rest point.
	Vector3 displacement(const Vector2 &in_rest, double in_time) const;
	// The height of the surface above a point of the ground plane, after the sideways shift.
	float height_at(const Vector2 &in_point, double in_time) const;
};
