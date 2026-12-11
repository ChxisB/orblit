/**************************************************************************/
/*  animation_library_rules.cpp                                           */

#include "animation_library_rules.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"

namespace animation_library_rules {

// The file that holds a built-in resource, or empty for one with no holder yet.
static String animation_library_holder(const String &p_path) {
	const int at = p_path.find("::");
	return at == -1 ? String() : p_path.substr(0, at);
}

static bool animation_library_is_imported(const String &p_path) {
	return FileAccess::exists(p_path + ".import");
}

Storage storage_of(const String &p_path, const String &p_scene_path) {
	if (p_path.is_resource_file()) {
		return animation_library_is_imported(p_path) ? Storage::IMPORTED : Storage::ON_DISK;
	}
	const String holder = animation_library_holder(p_path);
	if (holder.is_empty()) {
		return Storage::BUILT_IN;
	}
	if (ResourceLoader::get_resource_type(holder) == "Prefab") {
		return holder == p_scene_path ? Storage::BUILT_IN : Storage::FOREIGN;
	}
	return animation_library_is_imported(holder) ? Storage::IMPORTED : Storage::BUILT_IN;
}

SaveBlock save_block(const String &p_path, const String &p_scene_path) {
	if (p_path.is_resource_file()) {
		return animation_library_is_imported(p_path) ? SaveBlock::IMPORTED : SaveBlock::NONE;
	}
	const String holder = animation_library_holder(p_path);
	return holder.is_empty() || holder == p_scene_path ? SaveBlock::NONE : SaveBlock::NOT_OWNED;
}

bool has_own_file(const String &p_path) {
	return p_path.is_resource_file() && !animation_library_is_imported(p_path);
}

String animation_name_error(const Ref<AnimationLibrary> &p_library, const String &p_name) {
	if (p_name.is_empty()) {
		return TTR("Animation name can't be empty.");
	}
	if (!AnimationLibrary::is_valid_animation_name(p_name)) {
		return TTR("Animation name contains invalid characters: '/', ':', ',' or '['.");
	}
	if (p_library->has_animation(p_name)) {
		return TTR("Animation with the same name already exists.");
	}
	return String();
}

String library_name_error(const AnimationMixer *p_mixer, const String &p_name) {
	// The empty name is the global library, and there is only one.
	if (p_name.is_empty() && p_mixer->has_animation_library("")) {
		return TTR("Enter a library name.");
	}
	if (!AnimationLibrary::is_valid_library_name(p_name)) {
		return TTR("Library name contains invalid characters: '/', ':', ',' or '['.");
	}
	if (p_mixer->has_animation_library(p_name)) {
		return TTR("Library with the same name already exists.");
	}
	return String();
}

String name_from_file(const String &p_path) {
	// Animations and libraries refuse the same characters.
	return AnimationLibrary::validate_library_name(p_path.get_file().get_basename());
}

bool has_path_characters(const String &p_name) {
	return p_name.contains_char('/') || p_name.contains_char(':') || p_name.contains_char(',') || p_name.contains_char('[');
}

bool mixer_holds(const AnimationMixer *p_mixer, const Ref<AnimationLibrary> &p_library) {
	LocalVector<StringName> names;
	p_mixer->get_animation_library_list(&names);
	for (const StringName &name : names) {
		if (p_mixer->get_animation_library(name) == p_library) {
			return true;
		}
	}
	return false;
}

bool library_holds(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation) {
	LocalVector<StringName> names;
	p_library->get_animation_list(&names);
	for (const StringName &name : names) {
		if (p_library->get_animation(name) == p_animation) {
			return true;
		}
	}
	return false;
}

} // namespace animation_library_rules
