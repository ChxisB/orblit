/**************************************************************************/
/*  project_template.h                                                    */

#pragma once

#include "core/config/project_settings.h"
#include "core/error/error_list.h"
#include "core/string/ustring.h"

// The starting points on the New project page. Most build a scene from the
// engine's own nodes and save it as `main.oscn`, the scene format every
// project already uses. A starter kit is a game or a scene in a public
// repository and is downloaded when the project is made.
class ProjectTemplates {
public:
	enum Tone {
		TONE_ACCENT,
		TONE_INFO,
		TONE_SUCCESS,
		TONE_WARNING,
	};

	// The group a template is listed under on the New project page, in page order.
	enum Section {
		SECTION_BASICS,
		SECTION_GAMES,
		SECTION_SCENES,
	};

	struct Entry {
		const char *id;
		const char *title;
		const char *blurb;
		const char *icon;
		Tone tone;
		// The name of the starter kit's repository under ChxisB on GitHub. Null for a template built here.
		const char *repo = nullptr;
		Section section = SECTION_BASICS;
	};

	// The template that is a finished scene to explore, not a blank start.
	static constexpr const char *SAMPLE_ID = "lantern_cove";

	static int get_count();
	static const Entry &get_entry(int in_index);
	// Returns -1 for an id that no template has.
	static int find_index(const String &in_id_arg);

	// True for a starter kit, which is downloaded and not built.
	static bool is_download(const String &in_id_arg);
	// The address of a starter kit's latest release zip. Empty for a template built here.
	static String get_download_url(const String &in_id_arg);

	// Writes `main.oscn` into the project folder and adds the settings the
	// template needs: the main scene, and any input actions it reads. A starter
	// kit has no scene to write, so it returns ERR_UNAVAILABLE.
	static Error apply(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings);
};
