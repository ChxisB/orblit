/**************************************************************************/
/*  animation_insert_rules.cpp                                            */

#include "animation_insert_rules.h"

#include "core/string/translation_system.h"
#include "editor/animation/animation_track_rules.h"

namespace AnimationInsertRules {

namespace {

Vector<String> make_suffixes(std::initializer_list<const char *> in_list) {
	Vector<String> suffixes;
	for (const char *suffix : in_list) {
		suffixes.push_back(suffix);
	}
	return suffixes;
}

} //namespace

Vector<Variant::Type> get_bezier_value_types() {
	Vector<Variant::Type> types;
	for (const Variant::Type type : { Variant::INT, Variant::FLOAT, Variant::VECTOR2, Variant::VECTOR3, Variant::QUATERNION, Variant::PLANE, Variant::COLOR }) {
		types.push_back(type);
	}
	return types;
}

bool is_bezier_value_type(Variant::Type in_type) {
	return get_bezier_value_types().has(in_type);
}

bool is_continuous_value_type(Variant::Type in_type) {
	switch (in_type) {
		case Variant::FLOAT:
		case Variant::VECTOR2:
		case Variant::RECT2:
		case Variant::VECTOR3:
		case Variant::TRANSFORM2D:
		case Variant::VECTOR4:
		case Variant::PLANE:
		case Variant::QUATERNION:
		case Variant::AABB:
		case Variant::BASIS:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
		case Variant::COLOR:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_COLOR_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
			return true;
		default:
			return false;
	}
}

Vector<String> get_bezier_subindices(Variant::Type in_type, bool &out_valid) {
	out_valid = true;
	switch (in_type) {
		case Variant::INT:
		case Variant::FLOAT:
		// A property of unknown type is most likely a float, because the picker only offers numeric ones.
		case Variant::NIL:
			return make_suffixes({ "" });
		case Variant::VECTOR2:
			return make_suffixes({ ":x", ":y" });
		case Variant::VECTOR3:
			return make_suffixes({ ":x", ":y", ":z" });
		case Variant::QUATERNION:
			return make_suffixes({ ":x", ":y", ":z", ":w" });
		case Variant::COLOR:
			return make_suffixes({ ":r", ":g", ":b", ":a" });
		case Variant::PLANE:
			return make_suffixes({ ":x", ":y", ":z", ":d" });
		default:
			out_valid = false;
			return Vector<String>();
	}
}

bool get_bezier_component(const String &in_track_path, const String &in_property_path, const Variant &in_value, Variant &out_component) {
	if (in_track_path == in_property_path) {
		out_component = in_value;
		return true;
	}

	const int separator = in_track_path.rfind_char(':');
	if (separator == -1 || in_track_path.substr(0, separator) != in_property_path) {
		return false;
	}
	out_component = in_value.get(in_track_path.substr(separator + 1));
	return true;
}

InsertSummary summarize_inserts(const Vector<InsertCandidate> &in_candidates) {
	InsertSummary summary;
	for (const InsertCandidate &candidate : in_candidates) {
		if (candidate.creates_track) {
			summary.new_track_count++;
			summary.last_new_track_query = candidate.query;
		}
		summary.any_resettable = summary.any_resettable || AnimationTrackRules::is_resettable(candidate.type);

		// A bezier key already is one. A value key needs a value type that has a bezier form.
		const bool fits = candidate.type == Animation::TYPE_BEZIER || (candidate.type == Animation::TYPE_VALUE && is_bezier_value_type(candidate.value_type));
		summary.all_bezier = summary.all_bezier && fits;
	}
	return summary;
}

bool needs_insert_confirmation(bool in_shift_held, bool in_confirm_setting, int in_new_track_count) {
	return in_shift_held != in_confirm_setting && in_new_track_count > 0;
}

String get_insert_dialog_text(const InsertSummary &in_summary, bool in_confirm_setting) {
	String text;
	if (in_summary.new_track_count == 1) {
		// TRANSLATORS: %s will be replaced by a phrase describing the target of track.
		text = vformat(TTR("Create new track for %s and insert key?"), in_summary.last_new_track_query);
	} else {
		text = vformat(TTR("Create %d new tracks and insert keys?"), in_summary.new_track_count);
	}
	if (in_confirm_setting) {
		text += "\n\n" + TTR("Hold Shift when clicking the key icon to skip this dialog.");
	}
	return text;
}

Dictionary make_method_key(const MethodInfo &in_method) {
	Array arguments;
	const int64_t first_default = in_method.arguments.size() - in_method.default_arguments.size();
	for (int64_t i = 0; i < in_method.arguments.size(); ++i) {
		if (i >= first_default) {
			arguments.push_back(in_method.default_arguments[i - first_default]);
			continue;
		}
		Callable::CallError error;
		Variant argument;
		Variant::construct(in_method.arguments[i].type, argument, nullptr, 0, error);
		arguments.push_back(argument);
	}

	Dictionary key;
	key["method"] = in_method.name;
	key["args"] = arguments;
	return key;
}

int pick_search_result(const Vector<String> &in_names, const String &in_filter) {
	if (in_names.is_empty()) {
		return -1;
	}
	const String prefix = in_filter.to_lower();
	for (int i = 0; i < in_names.size(); i++) {
		if (in_names[i].to_lower().begins_with(prefix)) {
			return i;
		}
	}
	return 0;
}

TrackTarget get_track_target(Animation::TrackType in_type) {
	TrackTarget target;
	target.pick_title = TTRC("Pick a node to animate:");
	switch (in_type) {
		case Animation::TYPE_BLEND_SHAPE:
			target.classes.push_back("MeshInstance3D");
			target.wrong_node_warning = TTR("Blend Shape tracks only apply to MeshInstance3D nodes.");
			break;
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			target.classes.push_back("Entity3D");
			target.wrong_node_warning = TTR("Position/Rotation/Scale 3D tracks only apply to 3D-based nodes.");
			break;
		case Animation::TYPE_METHOD:
			target.pick_title = TTRC("Pick a node to select method:");
			break;
		case Animation::TYPE_AUDIO:
			target.classes.push_back("AudioStreamPlayer");
			target.classes.push_back("AudioStreamPlayer2D");
			target.classes.push_back("AudioStreamPlayer3D");
			target.pick_title = TTRC("Pick a node to play audio:");
			target.wrong_node_warning = TTR("Audio tracks can only point to nodes of type:\n-AudioStreamPlayer\n-AudioStreamPlayer2D\n-AudioStreamPlayer3D");
			break;
		case Animation::TYPE_ANIMATION:
			target.classes.push_back("AnimationPlayer");
			target.pick_title = TTRC("Pick a node to play animation:");
			target.wrong_node_warning = TTR("Animation tracks can only point to AnimationPlayer nodes.");
			break;
		default:
			break;
	}
	return target;
}

bool is_track_target_node(const TrackTarget &in_target, const Object &in_node) {
	if (in_target.classes.is_empty()) {
		return true;
	}
	for (const StringName &class_name : in_target.classes) {
		if (in_node.is_class(class_name)) {
			return true;
		}
	}
	return false;
}

} //namespace AnimationInsertRules
