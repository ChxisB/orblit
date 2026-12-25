/**************************************************************************/
/*  ai_project_tools.h                                                    */

#pragma once

#include "core/error/error_list.h"
#include "editor/ai/ai_tool.h"

class AiCatalogue;

struct AiProjectHooks {
	// The open scene file, or an empty string when none is open.
	std::function<String()> get_open_scene;
	// Every file under res:// with this extension, without the dot.
	std::function<Vector<String>(const String &)> find_files;
	std::function<String()> get_engine_version;
	// Writes project.orblit.
	std::function<Error()> save_settings;
};

// The tools that describe the project and change its settings, input actions and autoloads.
class AiProjectTools {
	AiProjectHooks hooks;

	AiResult _info(const AiArgs &) const;
	AiResult _settings(const AiArgs &in_args) const;
	AiResult _list(const AiArgs &in_args) const;
	AiResult _set(const AiArgs &in_args) const;
	AiResult _reset(const AiArgs &in_args) const;
	AiResult _input_map(const AiArgs &in_args) const;
	AiResult _set_action(const String &in_name, const AiArgs &in_args) const;
	AiResult _remove_action(const String &in_name) const;
	AiResult _autoload(const AiArgs &in_args) const;
	AiResult _save(const Dictionary &in_answer) const;

public:
	explicit AiProjectTools(const AiProjectHooks &in_hooks) :
			hooks(in_hooks) {}

	void add_tools(AiCatalogue &in_catalogue);
};
