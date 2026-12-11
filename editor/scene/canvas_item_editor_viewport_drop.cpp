/**************************************************************************/
/*  canvas_item_editor_viewport_drop.cpp                                  */

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/planar/audio_stream_player_planar.h"
#include "scene/planar/mesh_instance_planar.h"
#include "scene/planar/physics/touch_screen_button.h"
#include "scene/planar/polygon_planar.h"
#include "scene/planar/sprite_planar.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/stage/viewport.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/texture_button.h"

namespace {

using namespace CanvasItemEditorRules;

[[nodiscard]] bool is_file_drop(const Variant &in_data) {
	Dictionary payload = in_data;
	return payload.has("type") && String(payload["type"]) == "files";
}

// Dropped nodes take the file name, cased the way the project asks for.
void name_from_file(Entity *io_node, const String &in_path) {
	const String node_name = Entity::adjust_name_casing(in_path.get_file().get_basename());
	if (!node_name.is_empty()) {
		io_node->set_name(node_name);
	}
}

[[nodiscard]] Point2 scene_point(CanvasItemEditor *in_editor, const Point2 &in_point) {
	return in_editor->get_canvas_transform().affine_inverse().xform(in_point);
}

// With nothing to measure from, snapping works as absolute when it is on.
[[nodiscard]] Point2 snapped_scene_point(CanvasItemEditor *in_editor, const Point2 &in_point) {
	return in_editor->get_canvas_item_manipulator()->snap_point(scene_point(in_editor, in_point));
}

[[nodiscard]] Transform2D parent_screen_transform(Entity *in_parent) {
	if (const CanvasItem *item = Object::cast_to<CanvasItem>(in_parent)) {
		return item->get_screen_transform();
	}
	if (const SubViewport *sub_viewport = Object::cast_to<SubViewport>(in_parent)) {
		return sub_viewport->get_popup_base_transform();
	}
	return Transform2D();
}

// The undo steps that hang a dropped node under its parent.
void add_attach_steps(Entity *in_parent, Entity *in_node) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(in_parent, "add_child", in_node, true);
	undo_redo->add_do_method(in_node, "set_owner", EditorNode::get_singleton()->get_edited_scene());
	undo_redo->add_do_reference(in_node);
	undo_redo->add_undo_method(in_parent, "remove_child", in_node);
}

// Running games learn about the new node through the debugger.
void add_live_debug_steps(Entity *in_parent, Entity *in_node, const StringName &in_do_method, const Variant &in_do_arg) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	const String new_name = in_parent->validate_child_name(in_node);
	undo_redo->add_do_method(debugger, in_do_method, edited_scene->get_path_to(in_parent), in_do_arg, new_name);
	undo_redo->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(in_parent)) + "/" + new_name));
}

// Nodes that sit by their top left corner are moved so the texture centers on the drop point.
[[nodiscard]] bool is_placed_by_corner(Entity *in_node) {
	return Object::cast_to<Control>(in_node) || Object::cast_to<TouchScreenButton>(in_node) || Object::cast_to<Polygon2D>(in_node);
}

[[nodiscard]] bool takes_normal_texture(Entity *in_node) {
	return Object::cast_to<TouchScreenButton>(in_node) || Object::cast_to<TextureButton>(in_node);
}

[[nodiscard]] Vector<Vector2> corners_of(const Size2 &in_size) {
	return { Vector2(0, 0), Vector2(in_size.width, 0), Vector2(in_size.width, in_size.height), Vector2(0, in_size.height) };
}

[[nodiscard]] Sprite2D *new_ghost_sprite(const Ref<Texture2D> &in_texture) {
	Sprite2D *sprite = heap_new(Sprite2D);
	sprite->set_texture(in_texture);
	sprite->set_modulate(Color(1, 1, 1, 0.7f));
	return sprite;
}

// Icons are drawn above the drop point so they do not hide what is under the cursor.
[[nodiscard]] Sprite2D *new_raised_ghost_sprite(const Ref<Texture2D> &in_icon) {
	Sprite2D *sprite = new_ghost_sprite(in_icon);
	sprite->set_position(Vector2(0, -in_icon->get_size().height) * EDSCALE);
	return sprite;
}

// Reads what a drop holds, so the hint can say what will happen.
class DropScanner final {
	const Entity *edited_scene;
	const CanvasItemEditor *editor;
	bool stopped = false;

	void add_scene(const Ref<Prefab> &in_scene, const String &in_path);
	void add_script(const Ref<Script> &in_script);

public:
	int kinds = 0;
	String error;
	StringName script_node_type;

	DropScanner(const Entity *in_edited_scene, const CanvasItemEditor *in_editor) :
			edited_scene(in_edited_scene), editor(in_editor) {}

	void scan(const Vector<String> &in_files);
};

void DropScanner::add_scene(const Ref<Prefab> &in_scene, const String &in_path) {
	Entity *probe = in_scene->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!probe) {
		return;
	}
	const bool nested = edited_scene && !edited_scene->get_scene_file_path().is_empty() && editor->cyclical_dependency_exists(edited_scene->get_scene_file_path(), probe);
	heap_delete(probe);
	if (nested) {
		error = vformat(TTR("Circular dependency found at %s."), in_path.get_file());
		stopped = true;
		return;
	}
	kinds |= DROP_SCENE;
}

void DropScanner::add_script(const Ref<Script> &in_script) {
	const StringName base_type = in_script->get_instance_base_type();
	if (!ClassRegistry::is_parent_class(base_type, "Entity")) {
		error = TTR("This script is not a valid node.");
		return;
	}
	const StringName global_name = in_script->get_global_name();
	script_node_type = global_name.is_empty() ? base_type : global_name;
	kinds |= DROP_SCRIPT;
}

void DropScanner::scan(const Vector<String> &in_files) {
	for (const String &path : in_files) {
		const StringName res_type = ResourceLoader::get_resource_type(path);
		if (ClassRegistry::is_parent_class(res_type, CACHED_NAME("Prefab"))) {
			Ref<Prefab> scene = ResourceLoader::load(path);
			CONTINUE_IF(scene.is_null());
			add_scene(scene, path);
		} else if (ClassRegistry::is_parent_class(res_type, CACHED_NAME("Texture2D"))) {
			kinds |= DROP_TEXTURE;
		} else if (ClassRegistry::is_parent_class(res_type, CACHED_NAME("AudioStream"))) {
			kinds |= DROP_AUDIO;
		} else if (ClassRegistry::is_parent_class(res_type, CACHED_NAME("Mesh"))) {
			kinds |= DROP_MESH;
		} else if (ClassRegistry::is_parent_class(res_type, CACHED_NAME("Script"))) {
			Ref<Script> script = ResourceLoader::load(path);
			CONTINUE_IF(script.is_null());
			add_script(script);
		}
		if (stopped) {
			break;
		}
	}
}

[[nodiscard]] String heading_text(DropHeading in_heading, const String &in_fallback, const String &in_texture_type, const StringName &in_script_type) {
	switch (in_heading) {
		case DropHeading::MULTIPLE:
			return TTR("Dropping multiple files...");
		case DropHeading::SCENE:
			return TTR("Dropping a Scene file...");
		case DropHeading::AUDIO:
			return TTR("Dropping an Audio file...");
		case DropHeading::TEXTURE:
			// TRANSLATORS: The placeholders are the types of nodes being instantiated.
			return vformat(TTR("Dropping a Texture file as a %s node..."), in_texture_type);
		case DropHeading::MESH:
			return TTR("Dropping a Mesh file...");
		case DropHeading::SCRIPT:
			return vformat(TTR("Dropping a Script as a %s node..."), in_script_type);
		case DropHeading::NONE:
			break;
	}
	return in_fallback;
}

[[nodiscard]] String hint_text(int in_file_count, bool in_has_texture) {
	const String alt = keycode_get_string((Key)KeyModifierMask::ALT);
	String text = "[ul]" + TPL(in_file_count, TTR("[b]Default:[/b] Add as sibling of selected node (except when root is selected)."), TTR("[b]Default:[/b] Add as siblings of selected node (except when root is selected).")) + "\n";
	text += TPL(in_file_count, TTR("[b]Hold Shift:[/b] Add as child of selected node."), TTR("[b]Hold Shift:[/b] Add as children of selected node.")) + "\n";
	text += vformat(TPL(in_file_count, TTR("[b]Hold %s:[/b] Add as child of root node."), TTR("[b]Hold %s:[/b] Add as children of root node.")), alt);
	if (in_has_texture) {
		text += "\n" + vformat(TTR("[b]Hold %s + Shift:[/b] Add Texture as a different node type."), alt);
	}
	return text + "[/ul]";
}

// The message under the viewport says where the dropped node will land.
[[nodiscard]] String drop_message(const Control *in_preview, bool in_opens_scene, const String &in_lang) {
	if (in_opens_scene) {
		// TRANSLATORS: The placeholder is the file path of the scene being instantiated.
		return vformat(TTR("Creating inherited scene from: %s"), in_preview->get_child(0)->get_scene_file_path());
	}
	const double step = GET_EDITOR_SETTING("interface/inspector/default_float_step");
	const int decimals = Math::range_step_decimals(step);
	const Vector2 position = in_preview->get_global_position();
	const auto formatted = [&](real_t in_value) {
		return TranslationSystem::get_singleton()->format_number(String::num(in_value, decimals), in_lang);
	};
	return TTR("Instantiating: ") + "(" + formatted(position.x) + ", " + formatted(position.y) + ") px";
}

// Picks the node a drop lands under. Alt means the root, Shift the selected node itself.
[[nodiscard]] Entity *pick_drop_target(bool in_alt, bool in_shift) {
	EditorNode *editor = EditorNode::get_singleton();
	Entity *root_node = editor->get_edited_scene();
	const List<Entity *> &selected = editor->get_editor_selection()->get_top_selected_node_list();
	if (selected.is_empty() || in_alt) {
		return root_node;
	}
	Entity *selected_node = selected.front()->get();
	if (in_shift) {
		return selected_node;
	}
	return selected_node != root_node ? selected_node->get_parent() : root_node;
}

} // namespace

void CanvasItemEditorViewport::_create_preview(const Vector<String> &files) const {
	bool add_preview = false;
	for (const String &file : files) {
		Ref<Resource> res = ResourceLoader::load(file);
		CONTINUE_IF(res.is_null());
		add_preview = _add_preview_children(res) || add_preview;
	}
	if (add_preview) {
		EditorNode::get_singleton()->get_scene_root()->add_child(preview_node);
	}
}

bool CanvasItemEditorViewport::_add_preview_children(const Ref<Resource> &in_res) const {
	bool added = false;
	if (Ref<Texture2D> texture = in_res; texture.is_valid()) {
		preview_node->add_child(new_ghost_sprite(texture));
		added = true;
	}
	if (Ref<Prefab> scene = in_res; scene.is_valid()) {
		if (Entity *instance = scene->instantiate()) {
			preview_node->add_child(instance);
		}
		added = true;
	}
	if (Ref<Mesh> mesh = in_res; mesh.is_valid()) {
		MeshInstance2D *mesh_instance = heap_new(MeshInstance2D);
		mesh_instance->set_mesh(mesh);
		preview_node->add_child(mesh_instance);
		added = true;
	}
	if (Ref<AudioStream> audio = in_res; audio.is_valid()) {
		preview_node->add_child(new_raised_ghost_sprite(get_editor_theme_icon(CACHED_NAME("AudioStreamPlayer2D"))));
		added = true;
	}
	if (Ref<Script> script = in_res; script.is_valid()) {
		const String class_name = script->get_global_name();
		const String icon_name = class_name.is_empty() ? String(script->get_instance_base_type()) : class_name;
		preview_node->add_child(new_raised_ghost_sprite(EditorNode::get_singleton()->get_class_icon(icon_name)));
		added = true;
	}
	return added;
}

void CanvasItemEditorViewport::_remove_preview() {
	if (!canvas_item_editor->message.is_empty()) {
		canvas_item_editor->message = "";
		canvas_item_editor->update_viewport();
	}
	tooltip_panel->hide();
	if (!preview_node->get_parent()) {
		return;
	}
	for (int i = preview_node->get_child_count() - 1; i >= 0; i--) {
		Entity *child = preview_node->get_child(i);
		child->queue_destroy();
		preview_node->remove_child(child);
	}
	EditorNode::get_singleton()->get_scene_root()->remove_child(preview_node);
}

void CanvasItemEditorViewport::_add_named_node(Entity *in_parent, Entity *in_child, const String &in_path, const Point2 &in_scene_pos) {
	name_from_file(in_child, in_path);
	canvas_item_editor->add_node_to_scene(in_parent, in_child, in_scene_pos);
}

void CanvasItemEditorViewport::_create_texture_node(Entity *in_parent, Entity *in_child, const String &in_path, const Point2 &in_point) {
	Ref<Texture2D> texture = ResourceCache::get_ref(in_path);
	Point2 position = scene_point(canvas_item_editor, in_point);
	if (is_placed_by_corner(in_child)) {
		position -= texture->get_size() / 2;
	}
	_add_named_node(in_parent, in_child, in_path, position);

	// Properties go through undo and redo so live editing sees them.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_property(in_child, takes_normal_texture(in_child) ? "texture_normal" : "texture", texture);

	// A bare control or polygon has no size, so give it the texture's.
	if (Object::cast_to<Control>(in_child)) {
		undo_redo->add_do_property(in_child, "size", texture->get_size());
	} else if (Object::cast_to<Polygon2D>(in_child)) {
		undo_redo->add_do_property(in_child, "polygon", corners_of(texture->get_size()));
	}
}

void CanvasItemEditorViewport::_create_audio_node(Entity *in_parent, const String &in_path, const Point2 &in_point) {
	AudioStreamPlayer2D *player = heap_new(AudioStreamPlayer2D);
	_add_named_node(in_parent, player, in_path, scene_point(canvas_item_editor, in_point));
	EditorUndoRedoManager::get_singleton()->add_do_property(player, "stream", ResourceCache::get_ref(in_path));
}

void CanvasItemEditorViewport::_create_mesh_node(Entity *in_parent, const String &in_path, const Point2 &in_point) {
	MeshInstance2D *mesh_node = heap_new(MeshInstance2D);
	_add_named_node(in_parent, mesh_node, in_path, scene_point(canvas_item_editor, in_point));
	EditorUndoRedoManager::get_singleton()->add_do_property(mesh_node, "mesh", ResourceCache::get_ref(in_path));
}

bool CanvasItemEditorViewport::_create_instance(Entity *in_parent, const String &in_path, const Point2 &in_point) {
	Ref<Prefab> prefab = ResourceLoader::load(in_path);
	if (prefab.is_null()) {
		return false;
	}
	Entity *instance = prefab->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!instance) {
		return false;
	}

	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	const String edited_path = edited_scene->get_scene_file_path();
	if (!edited_path.is_empty() && canvas_item_editor->cyclical_dependency_exists(edited_path, instance)) {
		heap_delete(instance);
		return false;
	}
	instance->set_scene_file_path(ProjectSettings::get_singleton()->localize_path(in_path));

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	add_attach_steps(in_parent, instance);
	undo_redo->add_do_method(EditorNode::get_singleton()->get_editor_selection(), "add_entity", instance);
	add_live_debug_steps(in_parent, instance, "live_debug_instantiate_node", in_path);

	if (CanvasItem *item = Object::cast_to<CanvasItem>(instance)) {
		Vector2 position = snapped_scene_point(canvas_item_editor, in_point);
		position = parent_screen_transform(in_parent).affine_inverse().xform(position);
		// The scene keeps the position it was saved with.
		position += item->_edit_get_position();
		undo_redo->add_do_method(instance, "set_position", position);
	}
	return true;
}

void CanvasItemEditorViewport::_create_script_node(Entity *in_parent, const String &in_path, const Point2 &in_point) {
	Ref<Script> script = ResourceLoader::load(in_path);
	if (script.is_null()) {
		return;
	}

	const String class_name = script->get_global_name();
	Object *created = ClassRegistry::instantiate(script->get_instance_base_type());
	Entity *node = Object::cast_to<Entity>(created);
	if (!node) {
		return;
	}
	if (class_name.is_empty()) {
		name_from_file(node, in_path);
	} else {
		node->set_name(class_name);
		PropertyUtils::assign_custom_type_script(created, script);
	}
	node->set_script(script);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (in_parent) {
		add_attach_steps(in_parent, node);
		add_live_debug_steps(in_parent, node, "live_debug_create_node", node->get_class());
	} else { // With no parent selected, the new node becomes the scene root.
		undo_redo->add_do_method(EditorNode::get_singleton(), "set_edited_scene", node);
		undo_redo->add_do_method(node, "set_owner", EditorNode::get_singleton()->get_edited_scene());
		undo_redo->add_do_reference(node);
		undo_redo->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
	}

	const Point2 snapped = snapped_scene_point(canvas_item_editor, in_point);
	const CanvasItem *parent_item = Object::cast_to<CanvasItem>(in_parent);
	const Point2 local_position = parent_item ? parent_item->get_global_transform().affine_inverse().xform(snapped) : snapped;
	if (ClassRegistry::has_property(node->get_class(), "position")) {
		undo_redo->add_do_method(node, "set_position", local_position);
	}
	undo_redo->add_do_method(EditorNode::get_singleton()->get_editor_selection(), "add_entity", node);
}

// Without a root, a lone scene opens as an inherited scene. Returns true when the drop is finished.
bool CanvasItemEditorViewport::_open_dropped_scene() {
	const String path = selected_files[0];
	Ref<Resource> res = ResourceLoader::load(path);
	if (res.is_null()) {
		return true;
	}
	if (!Object::cast_to<Prefab>(res.ptr())) {
		return false;
	}
	const Error err = EditorNode::get_singleton()->open_scene(path, false, true);
	if (err != OK) {
		accept->set_text(vformat(TTR("Error instantiating scene from %s."), path.get_file()));
		accept->popup_centered();
	}
	return true;
}

void CanvasItemEditorViewport::_drop_file(const String &in_path, PackedStringArray &out_error_files) {
	Ref<Resource> res = ResourceLoader::load(in_path);
	if (res.is_null()) {
		return;
	}
	if (Object::cast_to<Prefab>(res.ptr())) {
		if (!_create_instance(target_node, in_path, drop_pos)) {
			out_error_files.push_back(in_path.get_file());
		}
		return;
	}
	if (Object::cast_to<Texture2D>(res.ptr())) {
		Entity *child = Object::cast_to<Entity>(ClassRegistry::instantiate(default_texture_node_type));
		_create_texture_node(target_node, child, in_path, drop_pos);
	}
	if (Object::cast_to<AudioStream>(res.ptr())) {
		_create_audio_node(target_node, in_path, drop_pos);
	}
	if (Object::cast_to<Mesh>(res.ptr())) {
		_create_mesh_node(target_node, in_path, drop_pos);
	}
	if (Object::cast_to<Script>(res.ptr())) {
		_create_script_node(target_node, in_path, drop_pos);
	}
}

void CanvasItemEditorViewport::_perform_drop_data() {
	RETURN_IF(selected_files.is_empty());
	_remove_preview();

	if (!target_node) {
		// Should already be handled by `can_drop_data`.
		RETURN_IF_MSG(selected_files.size() > 1, "Can't instantiate multiple nodes without root.");
		if (_open_dropped_scene()) {
			return;
		}
	}

	PackedStringArray error_files;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(TTR("Create Node"), EditorNode::get_editor_data().get_current_edited_scene_history_id());
	undo_redo->add_do_method(EditorNode::get_singleton()->get_editor_selection(), "clear");
	for (const String &path : selected_files) {
		_drop_file(path, error_files);
	}
	undo_redo->commit_action();

	if (error_files.size() > 0) {
		accept->set_text(vformat(TTR("Error instantiating scene from %s."), String(", ").join(error_files)));
		accept->popup_centered();
	}
}

bool CanvasItemEditorViewport::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	if (in_point == Vector2(Math::INF, Math::INF) || !is_file_drop(in_data_arg)) {
		tooltip_panel->hide();
		return false;
	}
	Dictionary payload = in_data_arg;
	const Vector<String> files = payload["files"];

	const Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene && files.size() > 1) {
		canvas_item_editor->message = TTR("Can't instantiate multiple nodes without root.");
		canvas_item_editor->update_viewport();
		return false;
	}

	DropScanner scanner(edited_scene, canvas_item_editor);
	scanner.scan(files);

	const String refusal = TPL(files.size(), TTR("Can't drop the file..."), TTR("Can't drop the files..."));
	if (!scanner.error.is_empty()) {
		set_hint_label(refusal, scanner.error);
		canvas_item_editor->update_viewport();
		return false;
	}
	if (scanner.kinds == 0) {
		set_hint_label(refusal, TTR("This file format is not supported."));
		return false;
	}

	// The preview is built once and then follows the cursor.
	if (!preview_node->get_parent()) {
		_create_preview(files);
	}
	RETURN_VALUE_IF(preview_node->get_child_count() == 0, false);

	const Transform2D trans = canvas_item_editor->get_canvas_transform();
	preview_node->set_position((in_point - trans.get_origin()) / trans.get_scale().x);
	canvas_item_editor->message = drop_message(preview_node, !edited_scene && (scanner.kinds & DROP_SCENE), _get_locale());
	canvas_item_editor->update_viewport();

	const DropHeading heading = drop_heading(scanner.kinds, files.size());
	set_hint_label(heading_text(heading, refusal, default_texture_node_type, scanner.script_node_type), hint_text(files.size(), scanner.kinds & DROP_TEXTURE));
	return true;
}

void CanvasItemEditorViewport::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return;
	}
	const bool is_shift = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	const bool is_alt = Input::get_singleton()->is_key_pressed(Key::ALT);

	selected_files.clear();
	if (is_file_drop(in_data_arg)) {
		Dictionary payload = in_data_arg;
		selected_files = payload["files"];
	}
	if (selected_files.is_empty()) {
		return;
	}

	target_node = pick_drop_target(is_alt, is_shift);
	drop_pos = in_point;

	if (is_alt && is_shift && _is_any_texture_selected()) {
		_show_texture_node_type_selector();
	} else {
		_perform_drop_data();
	}
}
