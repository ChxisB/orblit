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
// floats where the surface is drawn. Each wave is shorter, lower and turned a little from the
// last. The sum of the steepness terms stays at or under the steepness setting, so the
// surface never folds over itself.
class WaterWaves final {
public:
	static constexpr int MAX_TERMS = 8;
	static constexpr float MIN_WAVELENGTH = 0.25f;
	static constexpr float GRAVITY = 9.81f;

	struct Term {
		Vector2 direction;
		float k = 0.0f;
		float omega = 0.0f;
		float amplitude = 0.0f;
		// The sideways reach of the wave, which is what makes a crest sharp.
		float lean = 0.0f;
	};

	// Forward+ draws all the terms, mobile half and the compatibility renderer three.
	static int terms_for_renderer(const String &in_method);

private:
	Vector<Term> terms;

	static Vector<Term> make_terms(const WaterWaveSettings &in_settings, int in_count);
	Vector2 sideways(const Vector2 &in_rest, double in_time) const;

public:
	WaterWaves(const WaterWaveSettings &in_settings, int in_count);

	const Vector<Term> &get_terms() const { return terms; }
	// Where a point at rest ends up. The result is an offset from the rest point.
	Vector3 displacement(const Vector2 &in_rest, double in_time) const;
	// The height of the surface above a point of the ground plane, after the sideways shift.
	float height_at(const Vector2 &in_point, double in_time) const;
};
