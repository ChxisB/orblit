/**************************************************************************/
/*  editor_property_array_drop.cpp                                        */

// What may be dragged onto an EditorPropertyArray: files, a resource or nodes of the edited scene.

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"

namespace {

// Every file has to satisfy every one of the comma separated types.
bool collection_files_match(const PackedStringArray &in_files, const String &in_types) {
	for (const String &file : in_files) {
		int position;
		const EditorFileSystemDirectory *folder = EditorFileSystem::get_singleton()->find_file(file, &position);
		if (!folder) {
			return false;
		}
		const StringName file_class = folder->get_file_type(position);
		const String script_class = folder->get_file_resource_script_class(position);
		for (const String &entry : in_types.split(",", false)) {
			const String type = entry.strip_edges();
			if (!ClassRegistry::is_parent_class(file_class, type) && !EditorNode::get_editor_data().script_class_is_parent(script_class, type)) {
				return false;
			}
		}
	}
	return true;
}

// A resource that is already loaded only has to satisfy one of the types.
bool collection_resource_matches(const Ref<Resource> &in_resource, const String &in_types) {
	if (in_resource.is_null()) {
		return false;
	}
	StringName script_class;
	if (in_resource->get_script()) {
		script_class = EditorNode::get_singleton()->get_object_custom_type_name(in_resource->get_script());
	}
	for (const String &entry : in_types.split(",", false)) {
		const String type = entry.strip_edges();
		if (in_resource->is_class(type) || EditorNode::get_editor_data().script_class_is_parent(script_class, type)) {
			return true;
		}
	}
	return false;
}

bool collection_node_is_a(const Entity *in_node, const String &in_type) {
	return in_node->is_class(in_type) || EditorNode::get_singleton()->is_object_of_custom_type(in_node, in_type);
}

// An EntityPath array can be limited to some classes with @export_node_path().
bool collection_node_is_any(const Entity *in_node, const PackedStringArray &in_types) {
	if (in_types.is_empty() || in_types.has(in_node->get_class_name())) {
		return true;
	}
	for (const String &type : in_types) {
		if (collection_node_is_a(in_node, type)) {
			return true;
		}
	}
	return false;
}

} // namespace

// Objects may name a class, such as Texture2D, that is narrower than plain Object.
String EditorPropertyArray::_allowed_types() const {
	if (subtype.type == Variant::OBJECT && !subtype.hint_string.is_empty()) {
		return subtype.hint_string;
	}
	return Variant::get_type_name(subtype.type);
}

bool EditorPropertyArray::_is_drop_valid(const Dictionary &in_drag_data) const {
	if (is_read_only()) {
		return false;
	}
	Dictionary drag_data = in_drag_data;
	const String kind = drag_data.get("type", "");
	if (kind == "files") {
		return collection_files_match(drag_data["files"], _allowed_types());
	}
	if (kind == "resource") {
		return collection_resource_matches(drag_data["resource"], _allowed_types());
	}
	return kind == "nodes" && _are_nodes_allowed(drag_data["nodes"]);
}

bool EditorPropertyArray::_are_nodes_allowed(const Array &in_paths) const {
	const String allowed_type = _allowed_types();
	const bool stores_paths = allowed_type == "EntityPath";
	if (stores_paths && subtype.hint_string == "EntityPath") {
		return true;
	}
	PackedStringArray path_classes;
	if (stores_paths) {
		for (const String &entry : subtype.hint_string.split(",", false)) {
			path_classes.append(entry.strip_edges());
		}
	}

	for (int i = 0; i < in_paths.size(); i++) {
		const Entity *dropped_node = get_entity_or_null(in_paths[i]);
		RETURN_VALUE_IF_NULL_MSG(dropped_node, false, "Could not get the dropped node by its path.");
		const bool fits = stores_paths ? collection_node_is_any(dropped_node, path_classes) : collection_node_is_a(dropped_node, allowed_type);
		if (!fits) {
			return false;
		}
	}
	return true;
}

bool EditorPropertyArray::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	return _is_drop_valid(in_data_arg);
}

void EditorPropertyArray::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	Dictionary drag_data = in_data_arg;
	const String kind = drag_data.get("type", "");
	Variant array = object->get_array();
	if (array.is_array()) {
		array = array.duplicate();
	} else {
		_initialize_array(array);
	}

	if (kind == "files") {
		const PackedStringArray files = drag_data["files"];
		for (const String &file : files) {
			const Ref<Resource> resource = ResourceLoader::load(file);
			if (resource.is_valid()) {
				array.call("push_back", resource);
			}
		}
	} else if (kind == "resource") {
		const Ref<Resource> resource = drag_data["resource"];
		if (resource.is_null()) {
			return;
		}
		array.call("push_back", resource);
	} else if (kind == "nodes") {
		_append_nodes(array, drag_data["nodes"]);
	} else {
		return;
	}
	emit_changed(get_edited_property(), array);
}

// Object arrays hold the nodes, and EntityPath arrays the paths from the edited node.
void EditorPropertyArray::_append_nodes(Variant &io_array, const Array &in_paths) {
	Entity *base = Object::cast_to<Entity>(InspectorDock::get_inspector_singleton()->get_edited_object());
	if (!base) {
		base = get_stage()->get_edited_scene_root();
	}
	for (int i = 0; i < in_paths.size(); i++) {
		const EntityPath path = in_paths[i];
		if (subtype.type == Variant::OBJECT) {
			io_array.call("push_back", get_entity(path));
		} else if (subtype.type == Variant::ENTITY_PATH) {
			io_array.call("push_back", base->get_path().rel_path_to(path));
		}
	}
}

void EditorPropertyArray::_set_drop_highlight(bool in_enabled) {
	dropping = in_enabled;
	edit->queue_redraw();
	if (body.add_button) {
		body.add_button->queue_redraw();
	}
}

void EditorPropertyArray::_draw_drop_outline(Button *in_button) {
	if (!dropping) {
		return;
	}
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	in_button->draw_rect(Rect2(Point2(), in_button->get_size()), accent, false);
}
