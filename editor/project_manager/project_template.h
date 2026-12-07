/**************************************************************************/
/*  project_template.h                                                    */

#pragma once

#include "core/config/project_settings.h"
#include "core/error/error_list.h"
#include "core/string/ustring.h"

// The starting points on the New project page. Each one builds a scene from
// the engine's own nodes and saves it as `main.oscn`, the scene format every
// project already uses.
class ProjectTemplates {
public:
	enum Tone {
		TONE_ACCENT,
		TONE_INFO,
		TONE_SUCCESS,
		TONE_WARNING,
	};

	struct Entry {
		const char *id;
		const char *title;
		const char *blurb;
		const char *icon;
		Tone tone;
	};

	// The template that is a finished scene to explore, not a blank start.
	static constexpr const char *SAMPLE_ID = "lantern_cove";

	static int get_count();
	static const Entry &get_entry(int in_index);
	// Returns -1 for an id that no template has.
	static int find_index(const String &in_id_arg);

	// Writes `main.oscn` into the project folder and adds the settings the
	// template needs: the main scene, and any input actions it reads.
	static Error apply(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings);
};
