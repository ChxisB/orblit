/**************************************************************************/
/*  stage_visibility_drag.cpp                                             */

#include "editor/scene/stage_visibility_drag.h"

#include "core/object/object.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/scene_string_names.h"
#include "scene/stage/entity.h"

void StageVisibilityDrag::arm(Entity *in_node_arg, const Vector2 &in_pos_arg) {
	value = !in_node_arg->call(SCENE_NAME(is_visible));
	start = in_pos_arg;
	origin = in_node_arg->get_instance_id();
}

void StageVisibilityDrag::paint(Entity *in_node_arg) {
	if (!in_node_arg || (bool)in_node_arg->call(SCENE_NAME(is_visible)) == value) {
		return;
	}
	in_node_arg->call("set_visible", value);
	painted.push_back(in_node_arg->get_instance_id());
}

void StageVisibilityDrag::paint_origin() {
	paint(ObjectRegistry::get_instance<Entity>(origin));
}

void StageVisibilityDrag::commit() const {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Toggle Visibility of %d Nodes"), painted.size()));
	for (const ObjectID id : painted) {
		Entity *node = ObjectRegistry::get_instance<Entity>(id);
		if (node) {
			undo_redo->add_do_method(node, "set_visible", value);
			undo_redo->add_undo_method(node, "set_visible", !value);
		}
	}
	// The drag has changed the entities already.
	undo_redo->commit_action(false);
}

void StageVisibilityDrag::reset() {
	value = false;
	start = Vector2();
	origin = ObjectID();
	painted.clear();
}
