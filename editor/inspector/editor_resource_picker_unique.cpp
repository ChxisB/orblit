/**************************************************************************/
/*  editor_resource_picker_unique.cpp                                     */

// Making a resource private to its user, alone or together with the resources inside it.

#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

// Used by another scene or file, or by more than one entity.
static bool _picker_is_shared(const Ref<Resource> &p_resource) {
	EditorNode *editor = EditorNode::get_singleton();
	return !editor->is_resource_internal_to_scene(p_resource) || editor->get_resource_count(p_resource) > 1;
}

// Source assets are large and seldom edited per user, so they stay shared unless asked for.
static bool _picker_starts_unchecked(const Ref<Resource> &p_resource) {
	static const Vector<String> kept_shared = { "Image", "Shader", "Mesh", "FontFile" };
	return kept_shared.has(p_resource->get_class());
}

static void _picker_setup_duplicate_row(TreeItem *p_item, const Ref<Resource> &p_resource, const String &p_type_name) {
	p_item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);

	String name = p_resource->get_name();
	if (name.is_empty() && !p_resource->is_built_in()) {
		name = p_resource->get_path().get_file();
	}
	p_item->set_text(0, name.is_empty() ? p_type_name : vformat("%s (%s)", p_type_name, name));
	p_item->set_icon(0, EditorNode::get_singleton()->get_object_icon(p_resource.ptr()));
	p_item->set_editable(0, true);
	p_item->set_checked(0, !_picker_starts_unchecked(p_resource));

	// The resource comes first. A child also records where it sits inside its owner.
	const Array meta = { p_resource };
	p_item->set_metadata(0, meta);
}

// Stores a copy in a dictionary, as a key or as a value.
static void _picker_replace_in_dictionary(Dictionary p_dictionary, const Array &p_meta, Array p_owner_meta, const Ref<Resource> &p_copy) {
	const LocalVector<Variant> keys = p_dictionary.get_key_list();
	if (keys.has(p_meta[2])) {
		p_dictionary[p_copy] = p_dictionary[p_meta[2]];
		p_dictionary.erase(p_meta[2]);
		p_owner_meta.push_back(p_copy);
		return;
	}
	// A value carries its key too. A key that was just copied has left its copy at the end of the notes.
	const Variant key = keys.has(p_meta[3]) ? p_meta[3] : p_owner_meta.back();
	p_dictionary[key] = p_copy;
}

// Puts a copy where its original was held. `p_meta` is the copied row, `p_owner_meta` the row above it.
static void _picker_replace_in_owner(const Array &p_meta, Array p_owner_meta, const Ref<Resource> &p_copy) {
	const Ref<Resource> owner = p_owner_meta[0];
	const Variant::Type property_type = owner->get(p_meta[1]).get_type();
	if (property_type == Variant::OBJECT) {
		owner->set(p_meta[1], p_copy);
		return;
	}

	// A container is copied once, noted on the owner's row, and then edited in place.
	Variant property = owner->get(p_meta[1]);
	if (!p_owner_meta.has(property)) {
		property = property.duplicate();
		owner->set(p_meta[1], property);
		p_owner_meta.push_back(property);
	}

	if (property_type == Variant::ARRAY) {
		Array array = property;
		array[p_meta[2]] = p_copy;
	} else {
		_picker_replace_in_dictionary(property, p_meta, p_owner_meta, p_copy);
	}
}

// The resource whose property row contains this picker, if the picker is nested in one.
Ref<Resource> EditorResourcePicker::_find_parent_resource() const {
	for (Entity *ancestor = get_parent(); ancestor; ancestor = ancestor->get_parent()) {
		EditorProperty *row = Object::cast_to<EditorProperty>(ancestor);
		Resource *resource = row ? Object::cast_to<Resource>(row->get_edited_object()) : nullptr;
		if (resource) {
			return resource;
		}
	}
	return Ref<Resource>();
}

// Whether making the value unique would change anything.
bool EditorResourcePicker::_is_uniqueness_enabled(bool p_check_recursive) const {
	if (force_allow_unique) {
		return true;
	}
	const Ref<Resource> parent = _find_parent_resource();
	EditorNode *editor = EditorNode::get_singleton();
	const bool internal = editor->is_resource_internal_to_scene(edited_resource);

	// With several entities selected, a value used by exactly those is already private to them.
	const int selected = editor->get_editor_selection()->get_full_selected_node_list().size();
	if (selected > 1 && !p_check_recursive) {
		return selected != editor->get_resource_count(edited_resource) || !internal;
	}

	if (!internal) {
		// A copy inside a shared parent would be shared along with it.
		if (parent.is_valid() && _picker_is_shared(parent)) {
			return !parent->is_built_in();
		}
		if (!p_check_recursive) {
			return true;
		}
	}

	const bool parent_is_private = editor->get_resource_count(parent) <= 1;
	if (!p_check_recursive) {
		return parent_is_private && editor->get_resource_count(edited_resource) > 1;
	}
	return parent_is_private && _has_shared_nested_resource();
}

bool EditorResourcePicker::_has_shared_nested_resource() const {
	List<Ref<Resource>> nested;
	HashSet<Object *> scanned;
	EditorNode::get_singleton()->gather_resources(edited_resource, nested, scanned, true, true);

	for (const Ref<Resource> &resource : nested) {
		if (_picker_is_shared(resource)) {
			return true;
		}
	}
	return false;
}

void EditorResourcePicker::_build_duplicate_dialog() {
	duplicate_resources_dialog = heap_new(ConfirmationDialog);
	duplicate_resources_dialog->set_title(TTR("Make Unique (Recursive)"));
	add_child(duplicate_resources_dialog);
	duplicate_resources_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorResourcePicker::_duplicate_selected_resources));

	VBoxContainer *column = heap_new(VBoxContainer);
	duplicate_resources_dialog->add_child(column);
	column->add_child(heap_new(Label(TTR("Select resources to make unique:"))));

	duplicate_resources_tree = heap_new(Tree);
	duplicate_resources_tree->set_accessibility_name(TTRC("Duplicate resources"));
	duplicate_resources_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	duplicate_resources_tree->set_columns(2);
	duplicate_resources_tree->set_v_size_flags(SIZE_EXPAND_FILL);
	column->add_child(duplicate_resources_tree);
}

void EditorResourcePicker::_show_duplicate_dialog() {
	if (edited_resource.is_null()) {
		return;
	}
	if (!duplicate_resources_dialog) {
		_build_duplicate_dialog();
	}

	duplicate_resources_tree->clear();
	_gather_resources_to_duplicate(edited_resource, duplicate_resources_tree->create_item());

	duplicate_resources_dialog->reset_size();
	duplicate_resources_dialog->popup_centered(Vector2(500, 400) * EDSCALE);
}

// The path holds the property, then the index or key inside it.
TreeItem *EditorResourcePicker::_add_duplicate_child(TreeItem *p_parent, const Ref<Resource> &p_resource, const Array &p_path) const {
	TreeItem *child = p_parent->create_child();
	_gather_resources_to_duplicate(p_resource, child, p_path[0]);
	Array meta = child->get_metadata(0);
	meta.append_array(p_path);
	return child;
}

void EditorResourcePicker::_add_array_rows(TreeItem *p_item, const String &p_property_name, const Array &p_array) const {
	for (int i = 0; i < p_array.size(); i++) {
		const Ref<Resource> element = p_array[i];
		if (element.is_valid()) {
			_add_duplicate_child(p_item, element, { p_property_name, i });
		}
	}
}

void EditorResourcePicker::_add_dictionary_rows(TreeItem *p_item, const String &p_property_name, const Dictionary &p_dictionary) const {
	for (const KeyValue<Variant, Variant> &entry : p_dictionary) {
		const Ref<Resource> key = entry.key;
		const Ref<Resource> value = entry.value;
		if (key.is_valid()) {
			_add_duplicate_child(p_item, key, { p_property_name, key });
		}
		if (value.is_valid()) {
			_add_duplicate_child(p_item, value, { p_property_name, value, entry.key });
		}
	}
}

void EditorResourcePicker::_add_object_row(TreeItem *p_item, const PropertyInfo &p_property, const Ref<Resource> &p_value) const {
	if (p_value.is_null()) {
		return;
	}
	TreeItem *child = _add_duplicate_child(p_item, p_value, { p_property.name });
	if (p_property.usage & PROPERTY_USAGE_NEVER_DUPLICATE) {
		// Listed so the user sees it, but it cannot be copied.
		child->set_checked(0, false);
		child->set_editable(0, false);
	}
}

// Fills the row for a resource, with one child for each resource stored in its properties.
void EditorResourcePicker::_gather_resources_to_duplicate(const Ref<Resource> &p_resource, TreeItem *p_item, const String &p_property_name) const {
	_picker_setup_duplicate_row(p_item, p_resource, _get_resource_type(p_resource));
	if (!p_property_name.is_empty()) {
		p_item->set_text(1, p_property_name);
	}

	List<PropertyInfo> properties;
	p_resource->get_property_list(&properties);

	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}
		if (property.type == Variant::ARRAY) {
			_add_array_rows(p_item, property.name, p_resource->get(property.name));
		} else if (property.type == Variant::DICTIONARY) {
			_add_dictionary_rows(p_item, property.name, p_resource->get(property.name));
		} else if (property.type == Variant::OBJECT) {
			_add_object_row(p_item, property, p_resource->get(property.name));
		}
	}
}

void EditorResourcePicker::_duplicate_selected_resources() {
	for (TreeItem *item = duplicate_resources_tree->get_root(); item; item = item->get_next_in_tree()) {
		if (!item->is_checked(0)) {
			continue;
		}

		Array meta = item->get_metadata(0);
		const Ref<Resource> original = meta[0];
		const Ref<Resource> unique_resource = original->duplicate();
		RETURN_IF(unique_resource.is_null()); // duplicate() may fail.
		// The rows below look here for their owner, so they write into the copy.
		meta[0] = unique_resource;

		if (meta.size() == 1) {
			edited_resource = unique_resource; // The root row.
		} else {
			_picker_replace_in_owner(meta, item->get_parent()->get_metadata(0), unique_resource);
		}
	}
	_resource_changed();
}
