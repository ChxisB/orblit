/**************************************************************************/
/*  animation_library_folding.cpp                                         */

#include "animation_library_folding.h"

#include "core/io/config_file.h"

namespace animation_library_folding {

static void animation_library_write_folding(const Ref<ConfigFile> &p_config, const String &p_file) {
	const Error err = p_config->save(p_file);
	if (err != OK) {
		PRINT_ERROR("Error saving lib_folding.cfg: " + itos(err));
	}
}

// The entry that lists the same libraries and animations was this mixer's,
// under its old scene or node path.
static void animation_library_adopt_folding(const Ref<ConfigFile> &p_config, const Entry &p_entry, const String &p_signature) {
	for (const String &section : p_config->get_sections()) {
		if (p_config->get_value(section, "mixer_signature") != p_signature) {
			continue;
		}
		p_config->set_value(p_entry.key, "mixer_signature", p_signature);
		p_config->set_value(p_entry.key, "folding", p_config->get_value(section, "folding", PackedStringArray()));
		p_config->erase_section(section);
		animation_library_write_folding(p_config, p_entry.file);
		return;
	}
}

String signature(const AnimationMixer *p_mixer) {
	LocalVector<StringName> libraries;
	p_mixer->get_animation_library_list(&libraries);
	libraries.sort_custom<StringName::AlphCompare>();

	// Sorted, so the order libraries were added in does not count.
	String text;
	for (const StringName &library_name : libraries) {
		text += "::" + String(library_name);
		const Ref<AnimationLibrary> library = p_mixer->get_animation_library(library_name);
		if (library.is_null()) {
			continue;
		}
		LocalVector<StringName> animations;
		library->get_animation_list(&animations);
		animations.sort_custom<StringName::AlphCompare>();
		for (const StringName &animation : animations) {
			text += "," + String(animation);
		}
	}
	return text.md5_text();
}

Vector<String> restore(const Entry &p_entry, const AnimationMixer *p_mixer) {
	Ref<ConfigFile> config;
	config.instantiate();
	const Error err = config->load(p_entry.file);
	RETURN_VALUE_IF_MSG(err != OK && err != ERR_FILE_NOT_FOUND, Vector<String>(), "Error loading lib_folding.cfg: " + itos(err));

	if (!config->has_section(p_entry.key)) {
		animation_library_adopt_folding(config, p_entry, signature(p_mixer));
	}
	return config->get_value(p_entry.key, "folding", PackedStringArray());
}

void store(const Entry &p_entry, const AnimationMixer *p_mixer, const String &p_library, bool p_folded) {
	Ref<ConfigFile> config;
	config.instantiate();
	const Error err = config->load(p_entry.file);
	if (err != OK && err != ERR_FILE_NOT_FOUND) {
		PRINT_ERROR("Error loading lib_folding.cfg: " + itos(err));
	}

	Vector<String> folded;
	if (config->has_section_key(p_entry.key, "folding")) {
		folded = config->get_value(p_entry.key, "folding");
	}
	// Libraries that are gone are forgotten here.
	for (int i = folded.size() - 1; i >= 0; i--) {
		if (!p_mixer->has_animation_library(folded[i])) {
			folded.remove_at(i);
		}
	}
	if (!p_folded) {
		folded.erase(p_library);
	} else if (!folded.has(p_library)) {
		folded.append(p_library);
	}

	config->set_value(p_entry.key, "mixer_signature", signature(p_mixer));
	config->set_value(p_entry.key, "folding", folded);
	animation_library_write_folding(config, p_entry.file);
}

} // namespace animation_library_folding
