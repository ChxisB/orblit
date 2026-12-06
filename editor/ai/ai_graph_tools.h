/**************************************************************************/
/*  ai_graph_tools.h                                                      */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/resource.h"
#include "core/object/ref_counted.h"
#include "editor/ai/ai_tool.h"

class AiCatalogue;

struct AiGraphHooks {
	// Every graph script under res://, as paths.
	std::function<Vector<String>()> find_graphs;
	// Told when a file was written, so the file system lists it and an open tab on it is marked saved.
	std::function<void(const String &)> on_written;
};

// The tools that read and change graph scripts. A script is named by its res:// path. It stays open between calls,
// so many edits cost one load, and an edit stays in memory until the script is saved. A script a person has open in the
// editor is the same copy, because the loader hands out one per path. An edit the engine refuses leaves the script
// as it was. A graph script keeps its own history, so these tools never touch the scene's.
class AiGraphTools {
public:
	// The actions of one edit tool, which the cpp file defines.
	struct ActionList;

private:
	AiGraphHooks hooks;
	HashMap<String, Ref<Resource>> open;

	// The script at a path. A failure says what is wrong with the path.
	Ref<Resource> _open(const String &in_path, AiResult &out_failure);
	// Saves the script and tells the hook, which a failed save does not.
	Error _write(const Ref<Resource> &in_script, const String &in_path);
	AiResult _list(const AiArgs &) const;
	AiResult _create(const AiArgs &in_args);
	AiResult _read(const AiArgs &in_args);
	AiResult _find(const AiArgs &in_args);
	AiResult _check(const AiArgs &in_args);
	AiResult _save(const AiArgs &in_args);
	AiResult _edit(const AiArgs &in_args, const ActionList &in_actions);

	// Adds an edit tool. The head holds its name, description and own arguments, and this adds the common ones.
	void _add_editing(AiCatalogue &in_catalogue, const AiTool &in_head, const ActionList &in_actions);

public:
	explicit AiGraphTools(const AiGraphHooks &in_hooks) :
			hooks(in_hooks) {}

	void add_tools(AiCatalogue &in_catalogue);
};
