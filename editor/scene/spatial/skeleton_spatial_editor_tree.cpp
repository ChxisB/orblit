/**************************************************************************/
/*  skeleton_spatial_editor_tree.cpp                                      */

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_properties.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

namespace {

// The properties of a bone that the joint tree can revert.
const char *const BONE_PROPERTIES[] = {
	"enabled",
	"parent",
	"name",
	"position",
	"rotation",
	"scale",
	"rest",
	"skin_scale",
};

bool is_bone_path(const String &in_path) {
	return in_path.begins_with("bones/");
}

} //namespace

TreeItem *Skeleton3DEditor::_find(TreeItem *in_node_arg, const EntityPath &in_path) {
	if (!in_node_arg) {
		return nullptr;
	}
	if (EntityPath(in_node_arg->get_metadata(0)) == in_path) {
		return in_node_arg;
	}
	for (TreeItem *child = in_node_arg->get_first_child(); child; child = child->get_next()) {
		TreeItem *found = _find(child, in_path);
		if (found) {
			return found;
		}
	}
	return nullptr;
}

void Skeleton3DEditor::select_bone(int in_idx_arg) {
	if (in_idx_arg < 0) {
		// No bone: the selection is cleared and everything that depends on it follows.
		joint_tree->deselect_all();
		selected_bone = -1;
		_joint_tree_selection_changed();
		return;
	}

	TreeItem *item = _find(joint_tree->get_root(), "bones/" + itos(in_idx_arg));
	if (!item) {
		return;
	}
	// A bone inside a folded branch is shown by opening the branch.
	for (TreeItem *ancestor = item->get_parent(); ancestor && ancestor != joint_tree->get_root(); ancestor = ancestor->get_parent()) {
		ancestor->set_collapsed(false);
	}
	item->select(0);
	joint_tree->scroll_to_item(item);
}

void Skeleton3DEditor::_joint_tree_selection_changed() {
	// A selected item that is not a bone leaves everything as it was.
	TreeItem *selected = joint_tree->get_selected();
	if (selected) {
		const String path = selected->get_metadata(0);
		if (!is_bone_path(path)) {
			return;
		}
		selected_bone = path.get_slicec('/', 1).to_int();
		if (pose_editor) {
			pose_editor->set_target("bones/" + itos(selected_bone) + "/");
			pose_editor->set_keyable(keyable);
		}
	}

	// The pose editor and the bone menu entries exist only while a bone is selected.
	if (pose_editor && pose_editor->is_inside_stage()) {
		pose_editor->set_visible(selected);
	}
	set_bone_options_enabled(selected);

	// The properties and the gizmo show the new bone.
	_update_properties();
	_update_gizmo_visible();
}

// May be not used with single select mode.
void Skeleton3DEditor::_joint_tree_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button) {
}

void Skeleton3DEditor::_joint_tree_button_clicked(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	TreeItem *tree_item = Object::cast_to<TreeItem>(in_item);
	if (!skeleton || !tree_item) {
		return;
	}
	const String bone_path = tree_item->get_metadata(0);

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Revert Bone"));
	// Every property that differs from its default goes back to the default.
	for (const char *name : BONE_PROPERTIES) {
		const String property = bone_path + "/" + name;
		Variant current = skeleton->get(property);
		if (!EditorPropertyRevert::can_property_revert(skeleton, property, &current)) {
			continue;
		}
		bool is_valid = false;
		const Variant reverted = EditorPropertyRevert::get_property_revert_value(skeleton, property, &is_valid);
		if (is_valid) {
			ur->add_undo_method(skeleton, "set", property, current);
			ur->add_do_method(skeleton, "set", property, reverted);
		}
	}

	// The properties and the tree are refreshed both ways.
	ur->add_do_method(this, "update_all");
	ur->add_undo_method(this, "update_all");
	ur->commit_action();
}

void Skeleton3DEditor::_update_properties() {
	// The pose editor is refreshed first, then the transform gizmo of the 3D editor.
	if (pose_editor) {
		pose_editor->_update_properties();
	}
	const bool in_scene = skeleton && skeleton->is_inside_stage();
	if (!in_scene) {
		return;
	}
	Entity3DEditor::get_singleton()->update_transform_gizmo();
}

bool Skeleton3DEditor::_can_revert_bone(int in_bone) const {
	for (const char *name : BONE_PROPERTIES) {
		const String property = "bones/" + itos(in_bone) + "/" + name;
		Variant current = skeleton->get(property);
		if (EditorPropertyRevert::can_property_revert(skeleton, property, &current)) {
			return true;
		}
	}
	return false;
}

void Skeleton3DEditor::update_joint_tree() {
	joint_tree->clear();
	// Without a skeleton the tree stays empty.
	if (!skeleton) {
		return;
	}

	HashMap<int, TreeItem *> items;
	items.insert(-1, joint_tree->create_item());

	const Ref<Texture> bone_icon = get_editor_theme_icon(CACHED_NAME("Bone"));

	// The bones are added parents first, so a bone always finds its parent item.
	Vector<int> queue = skeleton->get_parentless_bones();
	for (int next = 0; next < queue.size(); next++) {
		const int bone = queue[next];
		TreeItem *item = joint_tree->create_item(items.find(skeleton->get_bone_parent(bone))->value);
		items.insert(bone, item);

		item->set_text(0, skeleton->get_bone_name(bone));
		item->set_icon(0, bone_icon);
		item->set_selectable(0, true);
		item->set_metadata(0, "bones/" + itos(bone));

		if (_can_revert_bone(bone)) {
			item->add_button(0, get_editor_theme_icon(CACHED_NAME("ReloadSmall")), JOINT_BUTTON_REVERT, false, TTR("Revert"));
		}
		for (const int child : skeleton->get_bone_children(bone)) {
			queue.push_back(child);
		}
		if (bone == selected_bone) {
			item->select(0);
		}
	}
}

void Skeleton3DEditor::update_all() {
	// The properties first, because the tree rebuild selects the bone again.
	_update_properties();
	update_joint_tree();
}

// Moving bones in the tree

Variant Skeleton3DEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	// Only the selected bone can be dragged.
	TreeItem *selected = joint_tree->get_selected();
	if (!selected) {
		return Variant();
	}

	// The drag shows the icon and the name of the bone.
	HBoxContainer *row = heap_new(HBoxContainer);
	TextureRect *icon = heap_new(TextureRect);
	icon->set_texture(selected->get_icon(0));
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	row->add_child(icon);
	Label *name = heap_new(Label(selected->get_text(0)));
	name->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	row->add_child(name);
	row->set_modulate(Color(1, 1, 1, 1));

	VBoxContainer *preview = heap_new(VBoxContainer);
	preview->add_child(row);
	set_drag_preview(preview);

	// The drop handlers find the item again by its instance id.
	Dictionary drag_data;
	drag_data["source"] = selected->get_instance_id();
	drag_data["type"] = "skeleton_bone";
	return drag_data;
}

bool Skeleton3DEditor::_resolve_drop(const Point2 &in_point, const Variant &in_data_arg, TreeItem *&out_target, TreeItem *&out_source) const {
	const Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type") || drag_data["type"] != "skeleton_bone" || !drag_data.has("source")) {
		return false;
	}

	// An infinite point means the keyboard drop, which targets the selected item.
	out_target = (in_point == Vector2(Math::INF, Math::INF)) ? joint_tree->get_selected() : joint_tree->get_item_at_position(in_point);
	if (!out_target || !is_bone_path(out_target->get_metadata(0))) {
		return false;
	}

	out_source = ObjectRegistry::get_instance<TreeItem>(drag_data["source"]);
	if (!out_source || out_source->get_tree() != joint_tree || out_target == out_source) {
		return false;
	}
	return is_bone_path(out_source->get_metadata(0));
}

bool Skeleton3DEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	TreeItem *target = nullptr;
	TreeItem *source = nullptr;
	return _resolve_drop(in_point, in_data_arg, target, source);
}

void Skeleton3DEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	TreeItem *target = nullptr;
	TreeItem *source = nullptr;
	if (!_resolve_drop(in_point, in_data_arg, target, source) || !skeleton) {
		return;
	}

	const String target_path = target->get_metadata(0);
	const String source_path = source->get_metadata(0);
	move_skeleton_bone(skeleton->get_path(), source_path.get_slicec('/', 1).to_int(), target_path.get_slicec('/', 1).to_int());
}

void Skeleton3DEditor::move_skeleton_bone(EntityPath in_skeleton_path, int32_t in_selected_boneidx, int32_t in_target_boneidx) {
	Skeleton3D *skeleton_node = Object::cast_to<Skeleton3D>(get_entity_or_null(in_skeleton_path));
	RETURN_IF_NULL(skeleton_node);

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Set Bone Parentage"));
	// Dropping a bone on one of its own children moves only the bone. Its children go up to its parent.
	if (skeleton_node->is_bone_parent_of(in_target_boneidx, in_selected_boneidx)) {
		const BoneId parent_idx = skeleton_node->get_bone_parent(in_selected_boneidx);
		for (BoneId i = 0; i < skeleton_node->get_bone_count(); ++i) {
			if (skeleton_node->get_bone_parent(i) != in_selected_boneidx) {
				continue;
			}
			ur->add_do_method(skeleton_node, "set_bone_parent", i, parent_idx);
			ur->add_undo_method(skeleton_node, "set_bone_parent", i, skeleton_node->get_bone_parent(i));
			// The child moves at once, so the next test sees the new tree.
			skeleton_node->set_bone_parent(i, parent_idx);
		}
	}
	ur->add_undo_method(skeleton_node, "set_bone_parent", in_selected_boneidx, skeleton_node->get_bone_parent(in_selected_boneidx));
	ur->add_do_method(skeleton_node, "set_bone_parent", in_selected_boneidx, in_target_boneidx);

	ur->add_undo_method(this, "update_joint_tree");
	ur->add_do_method(this, "update_joint_tree");

	skeleton_node->set_bone_parent(in_selected_boneidx, in_target_boneidx);

	ur->commit_action();
}
