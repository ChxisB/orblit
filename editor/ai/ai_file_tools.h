/**************************************************************************/
/*  ai_file_tools.h                                                       */

#pragma once

#include "core/error/error_list.h"
#include "editor/ai/ai_tool.h"

class AiCatalogue;

// What the file tools need from the editor.
struct AiFileHooks {
	// The folder res:// stands for.
	std::function<String()> get_project_folder;
	// Tells the editor that a file was written or removed.
	std::function<void(const String &in_path)> on_written;
	std::function<Error(const String &in_absolute)> trash;
	std::function<void()> rescan;
};

// The tools that read and change the project's files. Scenes and graph scripts have their own tools.
class AiFileTools {
	AiFileHooks hooks;

	String _get_absolute(const String &in_path) const;
	AiResult _list(const AiArgs &in_args) const;
	AiResult _read(const AiArgs &in_args) const;
	AiResult _write(const AiArgs &in_args) const;
	AiResult _delete(const AiArgs &in_args) const;
	AiResult _rescan(const AiArgs &) const;
	AiResult _get_resource(const AiArgs &in_args) const;
	AiResult _save_resource(const AiArgs &in_args) const;

public:
	explicit AiFileTools(const AiFileHooks &in_hooks) :
			hooks(in_hooks) {}

	// Adds each file tool to the catalog.
	void add_tools(AiCatalogue &in_catalogue);
};
