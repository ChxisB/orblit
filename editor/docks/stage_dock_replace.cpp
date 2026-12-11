/**************************************************************************/
/*  stage_dock_replace.cpp                                                */

#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/planar/entity_planar.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"

namespace {

struct ReplaceResets {
	bool position = true;
	bool rotation = false;
	bool scale = false;
};

void replace_apply_resets(Entity2D *in_entity, const ReplaceResets &in_resets) {
	if (in_resets.position) {
		in_entity->set_position(Vector2(0, 0));
	}
	if (in_resets.rotation) {
		in_entity->set_rotation(0);
	}
	if (in_resets.scale) {
		in_entity->set_scale(Size2(1, 1));
	}
}

void replace_apply_resets(Entity3D *in_entity, const ReplaceResets &in_resets) {
	if (in_resets.position) {
		in_entity->set_position(Vector3(0, 0, 0));
	}
	if (in_resets.rotation) {
		in_entity->set_rotation(Vector3(0, 0, 0));
	}
	if (in_resets.scale) {
		in_entity->set_scale(Vector3(1, 1, 1));
	}
}

} //namespace

void StageDock::replace_node(Entity *in_node_arg, Entity *in_by_node) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change type of node(s)"), UndoRedo::MERGE_DISABLE, in_node_arg);

	history->add_do_method(this, "replace_node", in_node_arg, in_by_node, true);
	history->add_do_reference(in_by_node);

	_replace_node(in_node_arg, in_by_node, true);

	history->add_undo_method(this, "replace_node", in_by_node, in_node_arg, false);
	history->add_undo_reference(in_node_arg);

	perform_node_replace(nullptr, in_node_arg, in_by_node);

	history->commit_action(false);
}

Entity *StageDock::_make_default_twin(const Entity *in_old, const Ref<Script> &in_custom_script) {
	Entity *twin = nullptr;

	// A custom type is compared with a fresh instance of the custom type, not of the native one.
	if (in_custom_script.is_valid()) {
		twin = Object::cast_to<Entity>(get_editor_data()->script_class_instance(in_custom_script->get_global_name()));
		if (twin) {
			twin->set_name(in_custom_script->get_global_name());
			get_editor_data()->instantiate_object_properties(twin);
		} else {
			// Custom types registered by path have no script class to instance.
			const EditorData::CustomType *custom_type = get_editor_data()->get_custom_type_by_path(in_custom_script->get_path());
			if (custom_type) {
				twin = Object::cast_to<Entity>(get_editor_data()->instantiate_custom_type(custom_type->name, in_custom_script->get_instance_base_type()));
			}
		}
	}

	if (!twin) {
		twin = Object::cast_to<Entity>(ClassRegistry::instantiate(in_old->get_class()));
	}
	return twin;
}

void StageDock::_copy_changed_properties(Entity *in_old, Entity *in_new, const Ref<Script> &in_custom_script) {
	Entity *twin = _make_default_twin(in_old, in_custom_script);

	List<PropertyInfo> infos;
	in_old->get_property_list(&infos);
	for (const PropertyInfo &info : infos) {
		if (!(info.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}

		bool valid;
		const Variant &default_val = twin->get(info.name, &valid);
		if (!valid || default_val != in_old->get(info.name)) {
			in_new->set(info.name, in_old->get(info.name));
		}
	}
	heap_delete(twin);
}

void StageDock::_carry_over_signals(Entity *in_old, Entity *in_new) {
	List<MethodInfo> signals;
	in_old->get_signal_list(&signals);
	for (const MethodInfo &signal_info : signals) {
		List<Object::Connection> signal_links;
		in_old->get_signal_connection_list(signal_info.name, &signal_links);

		for (const Object::Connection &connection : signal_links) {
			if (connection.flags & Object::CONNECT_PERSIST) {
				in_new->connect(connection.signal.get_name(), connection.callable, connection.flags);
			}
		}
	}
}

void StageDock::_replace_node(Entity *in_node_arg, Entity *in_by_node, bool in_keep_properties) {
	RETURN_IF_MSG(!in_node_arg->is_inside_stage(), "_replace_node() can't be called on a node outside of tree. You might have called it twice.");
	Entity *oldnode = in_node_arg;
	Entity *newnode = in_by_node;

	if (in_keep_properties) {
		Ref<Script> cts;
		if (oldnode->has_meta(SCENE_NAME(_custom_type_script))) {
			cts = PropertyUtils::get_custom_type_script(oldnode);
			RETURN_IF_MSG(cts.is_null(), "Invalid custom type script.");
		}
		_copy_changed_properties(oldnode, newnode, cts);
	}

	_push_item(nullptr);
	_carry_over_signals(oldnode, newnode);

	// An anchored control would lose its size when it changes parents.
	Control *old_control = Object::cast_to<Control>(oldnode);
	const Size2 old_size = old_control ? old_control->get_size() : Size2();

	const String newname = oldnode->get_name();
	if (oldnode == edited_scene) {
		EditorNode::get_singleton()->set_edited_scene_root(newnode, false);
	}
	oldnode->replace_by(newnode, true);

	Control *new_control = Object::cast_to<Control>(newnode);
	if (old_control && new_control) {
		new_control->set_size(old_size);
	}

	// Collision shapes and similar children only refresh once their transform is assigned again.
	for (int i = 0; i < newnode->get_child_count(); i++) {
		Entity *child = newnode->get_child(i);
		child->call("set_transform", child->call("get_transform"));
	}
	newnode->set_name(newname);

	_push_item(newnode);
}

void StageDock::_replace_in_property(Entity *in_base, const PropertyInfo &in_info, NodeSwap &io_swap) {
	const String propertyname = in_info.name;
	const Variant old_variant = in_base->get(propertyname);
	Variant updated_variant = old_variant;

	io_swap.warning = String();
	if (!_check_node_recursive(updated_variant, io_swap, in_info.hint_string)) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->add_do_property(in_base, propertyname, updated_variant);
	history->add_undo_property(in_base, propertyname, old_variant);
	if (!io_swap.warning.is_empty()) {
		const String node_path = (String(edited_scene->get_name()) + "/" + String(edited_scene->get_path_to(in_base))).trim_suffix("/.");
		PRINT_WARNING(io_swap.warning + vformat("Removing the node from variable \"%s\" on node \"%s\".", propertyname, node_path));
	}
}

void StageDock::perform_node_replace(Entity *in_base, Entity *in_node_arg, Entity *in_by_node) {
	NodeSwap swap;
	swap.old_node = in_node_arg;
	swap.new_node = in_by_node;
	_replace_in_tree(in_base ? in_base : edited_scene, swap);
}

void StageDock::_replace_in_tree(Entity *in_base, NodeSwap &io_swap) {
	if (!in_base) {
		return;
	}

	List<PropertyInfo> properties;
	in_base->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.usage & (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR)) {
			_replace_in_property(in_base, info, io_swap);
		}
	}

	for (int i = 0; i < in_base->get_child_count(); i++) {
		_replace_in_tree(in_base->get_child(i), io_swap);
	}
}

bool StageDock::_check_node_recursive(Variant &out_variant, NodeSwap &io_swap, const String &in_type_hint) {
	const Variant::Type kind = out_variant.get_type();
	if (kind == Variant::OBJECT) {
		return _swap_object_variant(out_variant, io_swap, in_type_hint);
	}
	if (kind != Variant::ARRAY) {
		return false;
	}

	Array items = out_variant;
	bool updated = false;
	for (int i = 0; i < items.size(); i++) {
		Variant value = items[i];
		if (!_check_node_recursive(value, io_swap, in_type_hint.get_slicec(':', 1))) {
			continue;
		}
		if (!updated) {
			items = items.duplicate(); // Undo and redo need their own copy of the array.
			updated = true;
		}
		items[i] = value;
	}
	if (updated) {
		out_variant = items;
	}
	return updated;
}

bool StageDock::_swap_object_variant(Variant &out_variant, NodeSwap &io_swap, const String &in_type_hint) {
	if (io_swap.old_node != out_variant) {
		return false;
	}

	Entity *replacement = io_swap.new_node;
	if (replacement->is_class(in_type_hint) || EditorNode::get_singleton()->is_object_of_custom_type(replacement, in_type_hint)) {
		out_variant = replacement;
		return true;
	}
	out_variant = heap_new(Object);
	io_swap.warning = vformat("The node's new type is incompatible with an exported variable (expected %s, but type is %s).", in_type_hint, replacement->get_class());
	return true;
}

Entity *StageDock::_duplicate_branch_for_scene(Entity *in_base) {
	HashMap<const Entity *, Entity *> duplimap;
	Entity *copy = in_base->duplicate_from_editor(duplimap);
	if (!copy) {
		return nullptr;
	}

	HashMap<const Entity *, Entity *> inverse_duplimap;
	for (const KeyValue<const Entity *, Entity *> &item : duplimap) {
		inverse_duplimap[item.value] = const_cast<Entity *>(item.key);
	}

	// Entities with a unique name keep their owner, so the name still resolves in the new scene.
	for (int i = 0; i < copy->get_child_count(false); i++) {
		_set_node_owner_recursive(copy->get_child(i, false), copy, inverse_duplimap);
	}
	// The root of a scene cannot have a unique name inside its own scene.
	copy->set_unique_name_in_owner(false);
	return copy;
}

void StageDock::_reset_branch_transform(Entity *in_copy) {
	const Dictionary dict = new_scene_from_dialog->get_selected_options();
	ReplaceResets resets;
	resets.position = dict.get(TTR("Reset Position"), true);
	resets.rotation = dict.get(TTR("Reset Rotation"), false);
	resets.scale = dict.get(TTR("Reset Scale"), false);

	if (Entity2D *planar = Object::cast_to<Entity2D>(in_copy)) {
		replace_apply_resets(planar, resets);
	}
	if (Entity3D *spatial = Object::cast_to<Entity3D>(in_copy)) {
		replace_apply_resets(spatial, resets);
	}
}

void StageDock::_new_scene_from(const String &in_file) {
	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (selection.size() != 1) {
		_notify(TTR("This operation requires a single selected node."));
		return;
	}
	if (EditorNode::get_singleton()->is_scene_open(in_file)) {
		_notify(TTR("Can't overwrite scene that is still open!"));
		return;
	}

	Entity *base = selection.front()->get();
	Entity *copy = _duplicate_branch_for_scene(base);
	if (!copy) {
		_notify(TTR("Error duplicating scene to save it."));
		return;
	}
	_reset_branch_transform(copy);

	Ref<Prefab> packed = heap_new(Prefab);
	const Error pack_error = packed->pack(copy);
	heap_delete(copy);
	if (pack_error != OK) {
		_notify(TTR("Couldn't save new scene. Likely dependencies (instances) couldn't be satisfied."));
		return;
	}

	int save_flags = 0;
	if (GET_EDITOR_SETTING("filesystem/on_save/compress_binary_resources")) {
		save_flags |= ResourceSaver::FLAG_COMPRESS;
	}
	if (ResourceSaver::save(packed, in_file, save_flags) != OK) {
		_notify(TTR("Error saving scene."));
		return;
	}
	_replace_with_branch_scene(in_file, base);
}

void StageDock::_set_node_owner_recursive(Entity *in_node_arg, Entity *in_owner, const HashMap<const Entity *, Entity *> &in_inverse_duplimap) {
	HashMap<const Entity *, Entity *>::ConstIterator found = in_inverse_duplimap.find(in_node_arg);
	if (found && found->value->get_owner()) {
		in_node_arg->set_owner(in_owner);
	}

	for (int i = 0; i < in_node_arg->get_child_count(false); i++) {
		_set_node_owner_recursive(in_node_arg->get_child(i, false), in_owner, in_inverse_duplimap);
	}
}
