/**************************************************************************/
/*  ai_scene_tools.h                                                      */

#pragma once

#include "engine/editor/ai/ai_tool.h"
#include "engine/editor/ai/ai_undo.h"

#include "core/error/error_list.h"

class Entity;

// What the scene tools need from the editor: the open scene, and the three file actions.
struct AiSceneHooks {
	// The root of the open scene, or null when none is open.
	std::function<Entity *()> get_root;
	std::function<String()> get_scene_file;
	std::function<Error(const String &p_scene)> open;
	std::function<Error(const String &p_scene, const String &p_class)> create;
	std::function<Error()> save;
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
	Entity *_find(const String &p_path, AiResult &r_failure) const;
	static Dictionary _describe_property(const PropertyInfo &p_info, const Variant &p_value);
	static Array _describe_signals(Entity *p_root, Entity *p_entity);

	AiResult _outline(const AiArgs &) const;
	AiResult _open(const AiArgs &p_args) const;
	AiResult _create(const AiArgs &p_args) const;
	AiResult _save(const AiArgs &) const;
	AiResult _get(const AiArgs &p_args) const;
	AiResult _add(const AiArgs &p_args) const;
	AiResult _set(const AiArgs &p_args) const;
	AiResult _move(const AiArgs &p_args) const;
	AiResult _rename(const AiArgs &p_args) const;
	AiResult _remove(const AiArgs &p_args) const;
	AiResult _duplicate(const AiArgs &p_args) const;
	AiResult _instance(const AiArgs &p_args) const;
	AiResult _set_script(const AiArgs &p_args) const;
	AiResult _connect(const AiArgs &p_args, bool p_connect) const;
	AiResult _classes(const AiArgs &) const;

	AiResult _place(Entity *p_root, const Placement &p_placement) const;

public:
	AiSceneTools(AiUndo &p_undo, const AiSceneHooks &p_hooks) :
			undo(p_undo), hooks(p_hooks) {}

	// Adds each scene tool to the catalog.
	void add_tools(AiCatalogue &p_catalogue);

	// The classes entity_add can create, sorted. The guide lists them too.
	static Vector<String> get_addable_classes();
};
