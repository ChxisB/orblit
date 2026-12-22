/**************************************************************************/
/*  fbx_names.cpp                                                         */

#include "fbx_names.h"

#include "scene/resources/animation_library.h"

namespace FBXNames {

static String claim(HashSet<String> &r_used, const String &in_name) {
	String candidate = in_name;
	for (int suffix = 2; r_used.has(candidate); suffix++) {
		candidate = in_name + itos(suffix);
	}
	r_used.insert(candidate);
	return candidate;
}

String claim_entity_name(HashSet<String> &r_used, const String &in_name) {
	return claim(r_used, in_name.validate_node_name());
}

String claim_animation_name(HashSet<String> &r_used, const String &in_name) {
	return claim(r_used, AnimationLibrary::validate_library_name(in_name.validate_node_name()));
}

bool is_looping_clip_name(const String &in_name) {
	static const char *const markers[] = { "loop", "cycle" };
	const String lower = in_name.to_lower();
	for (const char *marker : markers) {
		if (lower.begins_with(marker) || lower.ends_with(marker)) {
			return true;
		}
	}
	return false;
}

} // namespace FBXNames
