/**************************************************************************/
/*  ai_scene_tools.h                                                      */

#pragma once

#include "core/error/error_list.h"
#include "editor/ai/ai_tool.h"
#include "editor/ai/ai_undo.h"

class Entity;

// What the scene tools need from the editor: the open scene, and the three file actions.
struct AiSceneHooks {
	// The root of the open scene, or null when none is open.
	std::function<Entity *()> get_root;
	std::function<String()> get_scene_file;
	std::function<Error(const String &in_scene_arg)> open;
	std::function<Error(const String &in_scene_arg, const String &in_class)> create;
	std::function<Error()> save;
	// The name of the step undo would take back. Empty when there is none.
	std::function<String()> get_undo_name;
	std::function<bool()> undo;
};

// Where a new entity goes: under a parent, at a place among its siblings, with the entities the scene owns.
struct Placement {
	Entity *parent = nullptr;
	Entity *entity = nullptr;
	// The entities that take the scene root as their owner, so they are saved with the scene.
	Vector<Entity *> owned;
	// The place among the siblings. The end when negative.
	int index = -1;
};

class AiCatalogue;

// The tools that read and change the open scene, 2D or 3D. An entity is named by its path from the scene root and
// never by a handle. Each change goes to the undo recorder, and the catalog ends the step.
class AiSceneTools {
	AiUndo &undo;
	AiSceneHooks hooks;

	// The entity at a path. A failure says what is wrong with the path or the scene.
	Entity *_find(const String &in_path, AiResult &out_failure) const;
	static Array _describe_signals(Entity *in_root, Entity *in_entity);

	AiResult _outline(const AiArgs &) const;
	AiResult _open(const AiArgs &in_args) const;
	AiResult _create(const AiArgs &in_args) const;
	AiResult _save(const AiArgs &) const;
	AiResult _get(const AiArgs &in_args) const;
	AiResult _add(const AiArgs &in_args) const;
	AiResult _set(const AiArgs &in_args) const;
	AiResult _move(const AiArgs &in_args) const;
	AiResult _rename(const AiArgs &in_args) const;
	AiResult _remove(const AiArgs &in_args) const;
	AiResult _duplicate(const AiArgs &in_args) const;
	AiResult _instance(const AiArgs &in_args) const;
	AiResult _set_script(const AiArgs &in_args) const;
	AiResult _group(const AiArgs &in_args) const;
	AiResult _undo(const AiArgs &) const;
	AiResult _connect(const AiArgs &in_args, bool in_connect) const;
	AiResult _classes(const AiArgs &) const;

	AiResult _place(Entity *in_root, const Placement &in_placement) const;

public:
	AiSceneTools(AiUndo &in_undo, const AiSceneHooks &in_hooks) :
			undo(in_undo), hooks(in_hooks) {}

	// Adds each scene tool to the catalog.
	void add_tools(AiCatalogue &in_catalogue);

	// The classes entity_add can create, sorted. The guide lists them too.
	static Vector<String> get_addable_classes();
};
