/**************************************************************************/
/*  entity_spatial_editor_gizmo_selection.cpp                             */

#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Only the gizmos of the one selected node show their handles.
void mark_gizmos_selected(Entity3D *in_node, bool in_selected) {
	for (const Ref<Entity3DGizmo> &gizmo : in_node->get_gizmos()) {
		const Ref<EditorEntity3DGizmo> editor_gizmo = gizmo;
		if (editor_gizmo.is_valid()) {
			editor_gizmo->set_selected(in_selected);
		}
	}
}

void update_gizmos_below(Entity *in_node) {
	for (int i = in_node->get_child_count() - 1; i >= 0; --i) {
		Entity *child = in_node->get_child(i);
		Entity3D *spatial_child = Object::cast_to<Entity3D>(child);
		if (spatial_child) {
			spatial_child->update_gizmos();
		}
		update_gizmos_below(child);
	}
}

// Selection boxes are shared meshes. A node switches to the other mesh when it gains or loses the active state.
void set_selection_box_meshes(const Entity3DEditorSelectedItem *in_item, const Ref<ArrayMesh> &in_solid, const Ref<ArrayMesh> &in_xray) {
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->instance_set_base(in_item->sbox_instance, in_solid->get_rid());
	rendering->instance_set_base(in_item->sbox_instance_xray, in_xray->get_rid());
	rendering->instance_set_base(in_item->sbox_instance_offset, in_solid->get_rid());
	rendering->instance_set_base(in_item->sbox_instance_xray_offset, in_xray->get_rid());
}

} // namespace

void Entity3DEditor::update_all_gizmos(Entity *in_node_arg) {
	if (!in_node_arg && is_inside_stage()) {
		in_node_arg = get_stage()->get_edited_scene_root();
	}
	// Without an edited scene there is nothing to update.
	if (in_node_arg) {
		update_gizmos_below(in_node_arg);
	}
}

Entity3DEditorSelectedItem *Entity3DEditor::_get_selected_item() const {
	return selected ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(selected) : nullptr;
}

void Entity3DEditor::_forget_subgizmos(Entity3D *in_node) {
	Entity3DEditorSelectedItem *item = editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(in_node);
	if (item) {
		item->gizmo.unref();
		item->subgizmos.clear();
	}
}

void Entity3DEditor::edit(Entity3D *in_spatial) {
	if (in_spatial == selected) {
		return;
	}

	if (selected) {
		mark_gizmos_selected(selected, false);
		_forget_subgizmos(selected);
		selected->update_gizmos();
	}

	selected = in_spatial;
	current_hover_gizmo = Ref<EditorEntity3DGizmo>();
	current_hover_gizmo_handle = -1;
	current_hover_gizmo_handle_secondary = false;

	if (selected) {
		mark_gizmos_selected(selected, true);
		selected->update_gizmos();
	}
}

void Entity3DEditor::_selection_changed() {
	_refresh_menu_icons();

	const List<Entity *> &top_selected = editor_selection->get_top_selected_node_list();
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Entity3D *node = ObjectRegistry::get_instance<Entity3D>(entry.key);
		Entity3DEditorSelectedItem *item = node ? editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(node) : nullptr;
		if (!item) {
			continue;
		}

		if (node == top_selected.back()->get()) {
			set_selection_box_meshes(item, active_selection_box, active_selection_box_xray);
		} else {
			set_selection_box_meshes(item, selection_box, selection_box_xray);
		}
	}

	// The handles belong to one node. With several selected nodes there is none to show.
	if (selected && top_selected.size() != 1) {
		mark_gizmos_selected(selected, false);
		_forget_subgizmos(selected);
		selected->update_gizmos();
		selected = nullptr;
	}

	// A selection made while the 3D view is hidden is applied when the view is shown again.
	if (!is_visible() && top_selected.size() == 1 && Object::cast_to<Entity3D>(top_selected.back()->get()) != selected) {
		gizmos_dirty = true;
	}

	update_transform_gizmo();
}

void Entity3DEditor::refresh_dirty_gizmos() {
	if (!gizmos_dirty) {
		return;
	}

	const List<Entity *> &top_selected = editor_selection->get_top_selected_node_list();
	if (top_selected.size() == 1) {
		Entity3D *picked = Object::cast_to<Entity3D>(top_selected.back()->get());
		if (picked != selected) {
			edit(picked);
		}
	}
	gizmos_dirty = false;
}

bool Entity3DEditor::is_subgizmo_selected(int in_id_arg) {
	const Entity3DEditorSelectedItem *item = _get_selected_item();
	return item && item->subgizmos.has(in_id_arg);
}

bool Entity3DEditor::is_current_selected_gizmo(const EditorEntity3DGizmo *in_gizmo) {
	const Entity3DEditorSelectedItem *item = _get_selected_item();
	return item && item->gizmo == in_gizmo;
}

Vector<int> Entity3DEditor::get_subgizmo_selection() {
	Vector<int> ids;
	const Entity3DEditorSelectedItem *item = _get_selected_item();
	if (item) {
		for (const KeyValue<int, Transform3D> &entry : item->subgizmos) {
			ids.push_back(entry.key);
		}
	}
	return ids;
}

void Entity3DEditor::clear_subgizmo_selection(Object *in_obj) {
	_clear_subgizmo_selection(in_obj);
}

void Entity3DEditor::_set_subgizmo_selection(Object *in_obj, Ref<Entity3DGizmo> in_gizmo, int in_id_arg, Transform3D in_transform) {
	if (in_id_arg == -1) {
		_clear_subgizmo_selection(in_obj);
		return;
	}

	Entity3D *node = in_obj ? Object::cast_to<Entity3D>(in_obj) : selected;
	if (!node) {
		return;
	}

	Entity3DEditorSelectedItem *item = editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(node);
	if (!item) {
		return;
	}
	item->subgizmos.clear();
	item->subgizmos.insert(in_id_arg, in_transform);
	item->gizmo = in_gizmo;
	node->update_gizmos();
	update_transform_gizmo();
}

void Entity3DEditor::_clear_subgizmo_selection(Object *in_obj) {
	Entity3D *node = in_obj ? Object::cast_to<Entity3D>(in_obj) : selected;
	if (!node) {
		return;
	}

	Entity3DEditorSelectedItem *item = editor_selection->get_node_editor_data<Entity3DEditorSelectedItem>(node);
	if (!item) {
		return;
	}
	item->subgizmos.clear();
	item->gizmo.unref();
	node->update_gizmos();
	update_transform_gizmo();
}
