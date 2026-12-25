/**************************************************************************/
/*  stage_editor_drag.cpp                                                 */

#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/scene/stage_editor.h"
#include "editor/script/script_editor_base.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

namespace {

constexpr int DRAG_PREVIEW_ROWS = 10;

// A drop without a pointer passes a point at infinity, which stands for the selected row.
bool _stage_is_pointerless(const Point2 &in_point) {
	return in_point == Vector2(Math::INF, Math::INF);
}

TreeItem *_stage_drop_item(Tree *in_tree, const Point2 &in_point) {
	return _stage_is_pointerless(in_point) ? in_tree->get_selected() : in_tree->get_item_at_position(in_point);
}

// Where against the row the drop lands: -1 above it, 0 on it and 1 below it.
int _stage_drop_section(Tree *in_tree, TreeItem *in_item, const Point2 &in_point) {
	return in_tree->get_drop_section_at_position(_stage_is_pointerless(in_point) ? in_tree->get_item_rect(in_item).position : in_point);
}

// Scenes and sounds become entities, so they can also go between rows. Zero refuses the files.
int _stage_file_drop_modes(const Vector<String> &in_files) {
	bool all_scenes = true;
	bool all_sounds = true;
	for (const String &file : in_files) {
		const String type = EditorFileSystem::get_singleton()->get_file_type(file);
		all_scenes = all_scenes && type == "Prefab";
		all_sounds = all_sounds && ClassRegistry::is_parent_class(type, "AudioStream");
	}

	const bool single = in_files.size() == 1;
	if (all_scenes || (all_sounds && single)) {
		return Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM;
	}
	if (all_sounds) {
		return Tree::DROP_MODE_INBETWEEN;
	}
	return single ? Tree::DROP_MODE_ON_ITEM : 0;
}

} // namespace

Variant StageEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	// Rows are dragged in an editable tree only, and a press on a row button belongs to the button.
	if (!can_rename || tree->get_button_id_at_position(in_point) != -1) {
		return Variant();
	}

	Vector<Entity *> nodes;
	Vector<Ref<Texture2D>> icons;
	for (TreeItem *item = tree->get_next_selected(nullptr); item; item = tree->get_next_selected(item)) {
		Entity *node = _get_node(item->get_metadata(0));
		if (node) {
			nodes.push_back(node);
			icons.push_back(item->get_icon(0));
		}
	}
	if (nodes.is_empty()) {
		return Variant();
	}

	Array paths;
	for (const Entity *node : nodes) {
		paths.push_back(node->get_path());
	}
	set_drag_preview(_make_drag_preview(nodes, icons));

	Dictionary drag_data;
	drag_data["type"] = "nodes";
	drag_data["nodes"] = paths;
	drag_data["scene_root"] = get_stage()->get_edited_scene_root();

	tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
	emit_signal(CACHED_NAME("nodes_dragged"));
	return drag_data;
}

// The first few entities, fading out down the list.
Control *StageEditor::_make_drag_preview(const Vector<Entity *> &in_nodes, const Vector<Ref<Texture2D>> &in_icons) {
	const int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
	const int rows = MIN(int(in_nodes.size()), DRAG_PREVIEW_ROWS);
	const float opacity_step = 1.0f / DRAG_PREVIEW_ROWS;
	float opacity = 1.0f;

	VBoxContainer *column = heap_new(VBoxContainer);
	for (int i = 0; i < rows; i++) {
		HBoxContainer *row = heap_new(HBoxContainer);
		TextureRect *icon = heap_new(TextureRect);
		icon->set_custom_minimum_size(Size2(icon_size, icon_size));
		icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
		icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
		icon->set_texture(in_icons[i]);
		row->add_child(icon);

		Label *name = heap_new(Label(in_nodes[i]->get_name()));
		name->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		row->add_child(name);
		column->add_child(row);

		row->set_modulate(Color(1, 1, 1, opacity));
		opacity -= opacity_step;
	}
	return column;
}

bool StageEditor::_is_script_type(const StringName &in_type_arg) const {
	return script_types.has(in_type_arg);
}

// Null unless the dragged entry of the script list holds a script.
Ref<Resource> StageEditor::_listed_script(Dictionary in_data_arg) const {
	const ScriptEditorBase *editor = Object::cast_to<ScriptEditorBase>(in_data_arg["script_list_element"]);
	const Ref<Resource> resource = editor ? editor->get_edited_resource() : Ref<Resource>();
	return resource.is_valid() && _is_script_type(resource->get_class()) ? resource : Ref<Resource>();
}

bool StageEditor::_has_drop_selection(TreeItem *in_item, const Point2 &in_point) const {
	const int section = _stage_drop_section(tree, in_item, in_point);
	// The root takes no sibling above it.
	return section >= 0 || (section == -1 && in_item->get_parent());
}

bool StageEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (!can_rename) {
		return false;
	}

	Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type")) {
		return false;
	}
	// A drag that carries the root of another scene is refused.
	Object *data_root = drag_data.get("scene_root", (Object *)nullptr);
	if (data_root && get_stage()->get_edited_scene_root() != data_root) {
		return false;
	}
	TreeItem *item = _stage_drop_item(tree, in_point);
	if (!item) {
		return false;
	}

	const String type = drag_data["type"];
	if (type == "files") {
		return _can_drop_files(item, in_point, drag_data["files"]);
	}
	if (type == "script_list_element" && _listed_script(drag_data).is_valid()) {
		tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
		return _has_drop_selection(item, in_point);
	}
	// Rows move in the unfiltered tree only, where their order is the order of the entities.
	return filter.is_empty() && type == "nodes" && _can_drop_nodes(item, in_point, drag_data["nodes"]);
}

bool StageEditor::_can_drop_files(TreeItem *in_item, const Point2 &in_point, const Vector<String> &in_files) const {
	if (in_files.is_empty()) {
		return false;
	}
	// A script is attached to the row, whatever else was dragged with it.
	const bool script = _is_script_type(EditorFileSystem::get_singleton()->get_file_type(in_files[0]));
	const int modes = script ? int(Tree::DROP_MODE_ON_ITEM) : _stage_file_drop_modes(in_files);
	if (!modes) {
		return false;
	}
	tree->set_drop_mode_flags(modes);
	return _has_drop_selection(in_item, in_point);
}

bool StageEditor::_can_drop_nodes(TreeItem *in_item, const Point2 &in_point, const Array &in_nodes) const {
	for (const Variant &path : in_nodes) {
		const Entity *node = get_entity(path);
		// An entity that an instanced scene owns stays where that scene put it.
		if (node && node->get_owner() && node->get_owner() != get_scene_node() && node->get_owner()->is_instance()) {
			return false;
		}
	}
	return _has_drop_selection(in_item, in_point);
}

void StageEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}
	TreeItem *item = _stage_drop_item(tree, in_point);
	if (!item) {
		return;
	}
	const int section = _stage_drop_section(tree, item, in_point);
	if (section < -1) {
		return;
	}
	Entity *target = _get_node(item->get_metadata(0));
	if (!target) {
		return;
	}

	Dictionary drag_data = in_data_arg;
	const String type = drag_data["type"];
	if (type == "nodes") {
		const Array nodes = drag_data["nodes"];
		emit_signal(CACHED_NAME("nodes_rearranged"), nodes, target, section);
	} else if (type == "files") {
		const Vector<String> files = drag_data["files"];
		if (_is_script_type(EditorFileSystem::get_singleton()->get_file_type(files[0]))) {
			emit_signal(CACHED_NAME("script_dropped"), files[0], target);
		} else {
			emit_signal(CACHED_NAME("files_dropped"), files, target, section);
		}
	} else if (type == "script_list_element") {
		_drop_listed_script(_listed_script(drag_data), target);
	}
}

void StageEditor::_drop_listed_script(Ref<Resource> in_script, Entity *in_target) {
	if (in_script.is_null()) {
		return;
	}

	// A script built into another scene is copied, because that scene keeps the original.
	if (in_script->is_built_in()) {
		const Entity *edited = EditorNode::get_singleton()->get_edited_scene();
		const String scene_path = edited ? edited->get_scene_file_path() : "";
		if (in_script->get_path().get_slice("::", 0) != scene_path) {
			in_script = in_script->duplicate();
			EditorNode::setup_built_in_resource(in_script, scene_path);
		}
	}
	emit_signal(CACHED_NAME("script_dropped"), in_script->get_path(), in_target);
}
