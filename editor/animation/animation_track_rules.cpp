/**************************************************************************/
/*  animation_track_rules.cpp                                             */

#include "animation_track_rules.h"

#include "core/string/translation_system.h"

namespace AnimationTrackRules {

namespace {

// The menu lists makima beside cubic. The enum cannot be reordered because
// its values are saved in animations, so the menu maps onto it.
const Animation::InterpolationType MENU_TO_INTERPOLATION[] = {
	Animation::INTERPOLATION_NEAREST,
	Animation::INTERPOLATION_LINEAR,
	Animation::INTERPOLATION_CUBIC,
	Animation::INTERPOLATION_MAKIMA,
	Animation::INTERPOLATION_LINEAR_ANGLE,
	Animation::INTERPOLATION_CUBIC_ANGLE,
	Animation::INTERPOLATION_MAKIMA_ANGLE,
};

// Indexed by enum value.
const int INTERPOLATION_TO_MENU[] = { 0, 1, 2, 4, 5, 3, 6 };

} //namespace

bool has_interpolation(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_VALUE:
		case Animation::TYPE_BLEND_SHAPE:
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_SCALE_3D:
		case Animation::TYPE_ROTATION_3D:
			return true;
		default:
			return false;
	}
}

bool is_resettable(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_VALUE:
		case Animation::TYPE_BLEND_SHAPE:
		case Animation::TYPE_BEZIER:
		case Animation::TYPE_POSITION_3D:
		case Animation::TYPE_ROTATION_3D:
		case Animation::TYPE_SCALE_3D:
			return true;
		default:
			return false;
	}
}

String get_copy_dialog_type_label(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			return TTR("Position");
		case Animation::TYPE_ROTATION_3D:
			return TTR("Rotation");
		case Animation::TYPE_SCALE_3D:
			return TTR("Scale");
		case Animation::TYPE_BLEND_SHAPE:
			return TTR("BlendShape");
		case Animation::TYPE_METHOD:
			return TTR("Methods");
		case Animation::TYPE_BEZIER:
			return TTR("Bezier");
		case Animation::TYPE_AUDIO:
			return TTR("Audio");
		default:
			return String();
	}
}

int get_interpolation_menu_index(Animation::InterpolationType in_type) {
	return INTERPOLATION_TO_MENU[in_type];
}

Animation::InterpolationType get_interpolation_for_menu_index(int in_index) {
	return MENU_TO_INTERPOLATION[in_index];
}

String format_method_call(const Dictionary &in_key) {
	String call = in_key.has("method") ? String(in_key["method"]) : String();
	call += "(";
	if (in_key.has("args")) {
		const Vector<Variant> args = in_key["args"];
		for (int i = 0; i < args.size(); i++) {
			call += (i > 0 ? ", " : "") + args[i].get_construct_string();
		}
	}
	return call + ")";
}

String get_track_group_path(const EntityPath &in_path) {
	return String(in_path).get_slicec(':', 0);
}

String get_handle_mode_label(int in_mode) {
	switch (in_mode) {
		case Animation::HANDLE_MODE_FREE:
			return TTR("Free", "Bezier Handle Mode");
		case Animation::HANDLE_MODE_LINEAR:
			return TTR("Linear", "Bezier Handle Mode");
		case Animation::HANDLE_MODE_BALANCED:
			return TTR("Balanced", "Bezier Handle Mode");
		case Animation::HANDLE_MODE_MIRRORED:
			return TTR("Mirrored", "Bezier Handle Mode");
		default:
			return itos(in_mode);
	}
}

String get_stream_label(const Ref<Resource> &in_stream) {
	if (in_stream.is_null()) {
		return "null";
	}
	if (in_stream->get_path().is_resource_file()) {
		return in_stream->get_path().get_file();
	}
	if (!in_stream->get_name().is_empty()) {
		return in_stream->get_name();
	}
	return in_stream->get_class();
}

} //namespace AnimationTrackRules
