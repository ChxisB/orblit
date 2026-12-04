/**************************************************************************/
/*  audio_bus_rules.cpp                                                   */

#include "audio_bus_rules.h"

#include "core/math/math_funcs.h"
#include "core/variant/variant.h"

namespace audio_bus_rules {

float normalized_to_db(float in_normalized) {
	if (in_normalized > 0.6f) {
		return 22.22f * in_normalized - 16.2f;
	}
	if (in_normalized < 0.05f) {
		return 830.72 * in_normalized - 80.0f;
	}
	return 45.0f * Math::pow(in_normalized - 1.0, 3);
}

float db_to_normalized(float in_db) {
	if (in_db > -2.88) {
		return (in_db + 16.2f) / 22.22f;
	}
	if (in_db < -38.602f) {
		return (in_db + 80.00f) / 830.72f;
	}
	// Only negative values reach the cube segment, and a root of a negative number is NaN.
	// So take the root of the magnitude and mirror the result around 1.
	const float mirrored = Math::pow(Math::abs(in_db) / 45.0f, 1.0f / 3.0f) + 1.0f;
	return 1.0f + (1.0f - mirrored);
}

String volume_text(float in_db) {
	// Avoids `-0.0 dB`. The leading space lines the zero up with signed values.
	if (Math::is_zero_approx(Math::snapped(in_db, 0.1))) {
		return " 0.0 dB";
	}
	return vformat("%+.1f dB", in_db);
}

bool is_labeled_notch(float in_db) {
	return in_db >= -6.0f || in_db == -24.0f || in_db == -72.0f;
}

String notch_text(float in_db) {
	const char sign = in_db >= 0 ? '+' : '-';
	return sign + String::num(Math::abs(in_db), 0) + " dB";
}

String unused_bus_name(const String &in_wanted, const LocalVector<String> &in_taken) {
	String candidate = in_wanted;
	for (int number = 2; in_taken.has(candidate); number++) {
		candidate = in_wanted + " " + itos(number);
	}
	return candidate;
}

int effect_drop_position(int in_target, bool in_below, int in_vacated) {
	const int position = in_below ? in_target + 1 : in_target;
	const bool shifts_down = in_vacated >= 0 && position > in_vacated;
	return shifts_down ? position - 1 : position;
}

BusMove reverse_of(const BusMove &in_move) {
	if (in_move.to_index > in_move.bus) {
		return { in_move.to_index - 1, in_move.bus };
	}
	return { in_move.to_index, in_move.bus + 1 };
}

} // namespace audio_bus_rules
