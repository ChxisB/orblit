/**************************************************************************/
/*  editor_property_rules.cpp                                             */

#include "editor_property_rules.h"

#include "core/containers/hash_map.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

namespace EditorPropertyRules {

Vector<FlagOption> parse_flag_options(const Vector<String> &in_options) {
	Vector<FlagOption> flags;
	for (int i = 0; i < in_options.size(); i++) {
		const String option = in_options[i].strip_edges();
		if (option.is_empty()) {
			continue;
		}

		const Vector<String> parts = option.split(":");
		FlagOption flag;
		flag.name = parts[0];
		if (parts.size() == 1) {
			flag.value = 1u << i;
		} else {
			flag.value = parts[1].to_int();
			if (flag.value == 0) {
				continue;
			}
		}
		flags.push_back(flag);
	}
	return flags;
}

Vector<EnumChoice> group_enum_options(const Vector<String> &in_options) {
	HashMap<int64_t, Vector<String>> names_by_value;
	int64_t next_value = 0;
	for (const String &option : in_options) {
		if (option.get_slice_count(":") != 1) {
			next_value = option.get_slicec(':', 1).to_int();
		}
		names_by_value[next_value].push_back(option.get_slicec(':', 0));
		next_value++;
	}

	Vector<EnumChoice> choices;
	for (const KeyValue<int64_t, Vector<String>> &entry : names_by_value) {
		EnumChoice choice;
		choice.label = String(", ").join(entry.value);
		choice.value = entry.key;
		choices.push_back(choice);
	}
	return choices;
}

bool accepts_path_drag_type(const String &in_drag_type, bool in_folder) {
	return in_drag_type == (in_folder ? "files_and_dirs" : "files");
}

bool can_drop_paths(const Vector<String> &in_files, bool in_folder, const Vector<String> &in_extensions) {
	if (in_folder) {
		if (in_files.size() > 1) {
			for (const String &path : in_files) {
				if (!path.ends_with("/")) {
					return false;
				}
			}
		}
		return true;
	}

	if (in_files.is_empty()) {
		return false;
	}
	for (const String &extension : in_extensions) {
		if (in_files[0].ends_with(extension.substr(1))) {
			return true;
		}
	}
	return false;
}

uint32_t toggle_layer_cell(uint32_t in_mask, uint32_t in_cell, bool in_replace) {
	const uint32_t bit = 1u << in_cell;
	if (!in_replace) {
		return in_mask ^ bit;
	}
	// Clicking the only active cell again turns the picture around: everything else becomes active.
	return in_mask == bit ? ~in_mask : bit;
}

LayersGridLayout layout_layers_grid(const Size2 &in_size, int in_group_size, uint32_t in_count, bool in_expanded) {
	LayersGridLayout layout;
	const int cell = int((in_size.height * 80 / 100) / 2);
	const int top = int((in_size.height - (cell * 2 + 1)) / 2);
	const int block_height = 2 * (cell + 1) + 3;

	const auto remember_arrow = [&layout]() {
		if (!layout.cells.is_empty() && layout.expansion_rows == 0) {
			layout.arrow_position = layout.cells[layout.cells.size() - 1].get_end();
		}
	};

	Point2 origin(4, top);
	while (true) {
		Point2 at = origin;
		for (int row = 0; row < 2; row++) {
			for (int column = 0; column < in_group_size; column++) {
				layout.cells.push_back(Rect2(at, Size2(cell, cell)));
				at.x += cell + 1;
				layout.laid_out++;
			}
			at.x = origin.x;
			at.y += cell + 1;
		}

		if (layout.laid_out >= in_count) {
			remember_arrow();
			break;
		}

		const int block_width = in_group_size * (cell + 1);
		origin.x += block_width + 3;
		if (origin.x + block_width + 12 > in_size.width) {
			remember_arrow();
			layout.expansion_rows++;
			if (!in_expanded) {
				break;
			}
			origin.x = 4;
			origin.y += block_height;
		}
	}
	return layout;
}

float drag_easing_exponent(float in_exponent, float in_delta_x, bool in_flip) {
	const float delta = in_flip ? -in_delta_x : in_delta_x;
	const bool negative = in_exponent < 0;

	float value = Math::abs(in_exponent);
	value = Math::log(value) / Math::log((float)2.0);
	value += delta * 0.05;
	value = Math::pow(2.0f, value);
	if (negative) {
		value = -value;
	}

	// Zero is a singularity of the log scale, but both signs are allowed, so stay just off it.
	if (Math::is_zero_approx(value)) {
		value = 0.00001;
	}

	// A huge exponent flattens the curve to infinity, which has crashed the drawing code.
	return CLAMP(value, -1'000'000, 1'000'000);
}

int get_easing_decimals(float in_exponent) {
	static const struct {
		double limit;
		int decimals;
	} steps[] = { { 0.1, 4 }, { 1, 3 }, { 10, 2 } };

	for (const auto &step : steps) {
		if (Math::abs(in_exponent) < step.limit - CMP_EPSILON) {
			return step.decimals;
		}
	}
	return 1;
}

Vector<Point2> sample_easing_curve(float in_exponent, bool in_flip, const Size2 &in_size, int in_segments) {
	Vector<Point2> points;
	for (int i = 0; i <= in_segments; i++) {
		float x = i / float(in_segments);
		const float y = 1.0 - Math::ease(x, in_exponent);
		if (in_flip) {
			x = 1.0 - x;
		}
		points.push_back(Point2(x * in_size.width, y * in_size.height));
	}
	return points;
}

namespace {

// Flags that a RANGE hint can list after the step.
struct RangeToken {
	const char *token;
	bool EditorPropertyRangeHint::*field;
};

const RangeToken range_tokens[] = {
	{ "or_greater", &EditorPropertyRangeHint::or_greater },
	{ "or_less", &EditorPropertyRangeHint::or_less },
	{ "prefer_slider", &EditorPropertyRangeHint::prefer_slider },
	{ "hide_control", &EditorPropertyRangeHint::hide_control },
	{ "exp", &EditorPropertyRangeHint::exp_range },
};

// Reads "min,max[,step][,flag...]". The caller has checked that min and max exist.
void rules_read_range_slices(const Vector<String> &in_slices, EditorPropertyRangeHint &r_hint) {
	r_hint.or_greater = false;
	r_hint.or_less = false;
	r_hint.min = in_slices[0].to_float();
	r_hint.max = in_slices[1].to_float();

	// The third slice is a step only when it is a number.
	if (in_slices.size() >= 3 && in_slices[2].is_valid_float()) {
		r_hint.step = in_slices[2].to_float();
	}

	r_hint.hide_control = false;
	for (int i = 2; i < in_slices.size(); i++) {
		const String token = in_slices[i].strip_edges();
		for (const RangeToken &known : range_tokens) {
			if (token == known.token) {
				r_hint.*(known.field) = true;
			}
		}
	}
}

// Unit related tokens apply to every hint kind, not only to ranges.
void rules_read_unit_slices(const Vector<String> &in_slices, EditorPropertyRangeHint &r_hint) {
	bool degrees = false;
	for (const String &raw : in_slices) {
		const String token = raw.strip_edges();
		if (token == "radians_as_degrees") {
			r_hint.radians_as_degrees = true;
		} else if (token == "degrees") {
			degrees = true;
		} else if (token.begins_with("suffix:")) {
			r_hint.suffix = " " + token.replace_first("suffix:", "").strip_edges();
		}
	}

	if ((r_hint.radians_as_degrees || degrees) && r_hint.suffix.is_empty()) {
		r_hint.suffix = U"\u00B0";
	}
}

} //namespace

EditorPropertyRangeHint parse_range_hint(PropertyHint in_hint, const String &in_hint_text, double in_default_step, bool in_is_int) {
	EditorPropertyRangeHint hint;
	hint.step = in_default_step;
	if (in_is_int) {
		hint.hide_control = false; // Integers show their controls unless the hint hides them.
	}

	const Vector<String> slices = in_hint_text.split(",");
	if (in_hint == PROPERTY_HINT_RANGE) {
		RETURN_VALUE_IF_MSG(slices.size() < 2, hint,
				vformat("Invalid PROPERTY_HINT_RANGE with hint \"%s\": Missing required min and/or max values.", in_hint_text));
		rules_read_range_slices(slices, hint);
	}
	rules_read_unit_slices(slices, hint);

	RETURN_VALUE_IF_MSG(hint.step == 0, hint,
			vformat("Invalid PROPERTY_HINT_RANGE with hint \"%s\": Step cannot be 0.", in_hint_text));
	return hint;
}

Vector3 quaternion_to_euler_degrees(const Quaternion &in_quaternion) {
	const Vector3 radians = in_quaternion.normalized().get_euler();
	return Vector3(Math::rad_to_deg(radians.x), Math::rad_to_deg(radians.y), Math::rad_to_deg(radians.z));
}

Quaternion euler_degrees_to_quaternion(const Vector3 &in_degrees) {
	return Quaternion::from_euler(Vector3(Math::deg_to_rad(in_degrees.x), Math::deg_to_rad(in_degrees.y), Math::deg_to_rad(in_degrees.z)));
}

String format_color_tooltip(const Color &in_color, bool in_with_alpha) {
	const auto channel = [](float in_value) { return rtos(in_value).pad_decimals(2); };
	String text = vformat("R: %s\nG: %s\nB: %s", channel(in_color.r), channel(in_color.g), channel(in_color.b));
	if (in_with_alpha) {
		text += vformat("\nA: %s", channel(in_color.a));
	}
	return text;
}

} //namespace EditorPropertyRules
