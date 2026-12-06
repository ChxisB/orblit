/**************************************************************************/
/*  ai_project_tools.h                                                    */

#pragma once

#include "engine/editor/ai/ai_tool.h"

#include "core/error/error_list.h"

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

// The tools that describe the project and read or change its settings.
class AiProjectTools {
	AiProjectHooks hooks;

	AiResult _info(const AiArgs &) const;
	AiResult _settings(const AiArgs &p_args) const;
	AiResult _list(const AiArgs &p_args) const;
	AiResult _set(const AiArgs &p_args) const;
	AiResult _reset(const AiArgs &p_args) const;

public:
	explicit AiProjectTools(const AiProjectHooks &p_hooks) :
			hooks(p_hooks) {}

	void add_tools(AiCatalogue &p_catalogue);
};
