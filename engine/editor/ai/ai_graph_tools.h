/**************************************************************************/
/*  ai_graph_tools.h                                                      */

#pragma once

#include "engine/editor/ai/ai_tool.h"

#include "core/containers/hash_map.h"
#include "core/io/resource.h"
#include "core/object/ref_counted.h"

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
	Ref<Resource> _open(const String &p_path, AiResult &r_failure);
	// Saves the script and tells the hook, which a failed save does not.
	Error _write(const Ref<Resource> &p_script, const String &p_path);
	AiResult _list(const AiArgs &) const;
	AiResult _create(const AiArgs &p_args);
	AiResult _read(const AiArgs &p_args);
	AiResult _find(const AiArgs &p_args);
	AiResult _check(const AiArgs &p_args);
	AiResult _save(const AiArgs &p_args);
	AiResult _edit(const AiArgs &p_args, const ActionList &p_actions);

	// Adds an edit tool. The head holds its name, description and own arguments, and this adds the common ones.
	void _add_editing(AiCatalogue &p_catalogue, const AiTool &p_head, const ActionList &p_actions);

public:
	explicit AiGraphTools(const AiGraphHooks &p_hooks) :
			hooks(p_hooks) {}

	void add_tools(AiCatalogue &p_catalogue);
};
