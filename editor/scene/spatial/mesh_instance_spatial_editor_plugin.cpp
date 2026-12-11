/**************************************************************************/
/*  mesh_instance_spatial_editor_plugin.cpp                                    */

#include "mesh_instance_spatial_editor_plugin.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/mesh_uv_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/navigation/navigation_region_spatial.h"
#include "scene/stage/stage.h"
#include "scene/ui/aspect_ratio_container.h"
#include "scene/ui/box_container.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/spin_box.h"

void MeshInstance3DEditor::edit(MeshInstance3D *in_mesh) {
	node = in_mesh;
}

void MeshInstance3DEditor::_show_error(const String &in_message) {
	err_dialog->set_text(in_message);
	err_dialog->popup_centered();
}

void MeshInstance3DEditor::_menu_option(int in_option) {
	if (node->get_mesh().is_null()) {
		_show_error(TTR("Mesh is empty!"));
		return;
	}

	switch (in_option) {
		case MENU_OPTION_CREATE_COLLISION_SHAPE:
			shape_dialog->popup_centered();
			break;
		case MENU_OPTION_CREATE_NAVMESH:
			navigation_mesh_dialog->popup_centered(Vector2(200, 90));
			break;
		case MENU_OPTION_CREATE_OUTLINE_MESH:
			outline_dialog->popup_centered(Vector2(200, 90));
			break;
		case MENU_OPTION_CREATE_DEBUG_TANGENTS:
			_create_debug_tangents();
			break;
		case MENU_OPTION_CREATE_UV2:
			_unwrap_uv2();
			break;
		case MENU_OPTION_DEBUG_UV1:
			_create_uv_lines(0);
			break;
		case MENU_OPTION_DEBUG_UV2:
			_create_uv_lines(1);
			break;
	}
}

void MeshInstance3DEditor::_create_debug_tangents() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Debug Tangents"));

	MeshInstance3D *tangents = node->create_debug_tangents_node();
	if (tangents) {
		Entity *scene_root = get_stage()->get_edited_scene_root();
		// The first object recorded picks the undo history. Keep this call first.
		undo_redo->add_do_reference(tangents);
		undo_redo->add_do_method(node, "add_child", tangents, true);
		undo_redo->add_do_method(tangents, "set_owner", scene_root);
		undo_redo->add_undo_method(node, "remove_child", tangents);
	}

	undo_redo->commit_action();
}

void MeshInstance3DEditor::_commit_child(const String &in_action, Entity *in_child) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action);
	undo_redo->add_do_method(node, "add_child", in_child, true);
	_record_added(in_child);
	undo_redo->add_do_reference(in_child);
	undo_redo->add_undo_method(node, "remove_child", in_child);
	undo_redo->commit_action();
}

String MeshInstance3DEditor::_get_unwrap_location_refusal(const String &in_path) const {
	// A built-in resource is addressed as "file::id".
	const int separator = in_path.find("::");
	const String owner_file = separator == -1 ? String() : in_path.substr(0, separator);

	if (separator != -1 && ResourceLoader::get_resource_type(owner_file) == "Prefab") {
		const Entity *scene_root = get_stage()->get_edited_scene_root();
		if (!scene_root || scene_root->get_scene_file_path() != owner_file) {
			return TTR("Mesh cannot unwrap UVs because it does not belong to the edited scene. Make it unique first.");
		}
		return String();
	}

	if (!FileAccess::exists(in_path + ".import")) {
		return String();
	}
	if (separator != -1) {
		return TTR("Mesh cannot unwrap UVs because it belongs to another resource which was imported from another file type. Make it unique first.");
	}
	return TTR("Mesh cannot unwrap UVs because it was imported from another file type. Make it unique first.");
}

void MeshInstance3DEditor::_unwrap_uv2() {
	const Ref<Mesh> mesh = node->get_mesh();
	if (mesh.is_null()) {
		_show_error(TTR("No mesh to unwrap."));
		return;
	}

	const String refusal = _get_unwrap_location_refusal(mesh->get_path());
	if (!refusal.is_empty()) {
		_show_error(refusal);
		return;
	}

	const Ref<PrimitiveMesh> primitive_mesh = mesh;
	if (primitive_mesh.is_valid()) {
		_add_uv2(primitive_mesh);
		return;
	}

	const Ref<ArrayMesh> array_mesh = mesh;
	if (array_mesh.is_null()) {
		_show_error(TTR("Contained Mesh is not of type ArrayMesh."));
		return;
	}
	_unwrap_array_mesh(array_mesh);
}

// A primitive builds its own UV2 once asked to.
void MeshInstance3DEditor::_add_uv2(const Ref<PrimitiveMesh> &in_mesh) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Unwrap UV2"));
	undo_redo->add_do_method(*in_mesh, "set_add_uv2", true);
	undo_redo->add_undo_method(*in_mesh, "set_add_uv2", in_mesh->get_add_uv2());
	undo_redo->commit_action();
}

void MeshInstance3DEditor::_unwrap_array_mesh(const Ref<ArrayMesh> &in_mesh) {
	const String refusal = MeshUVRules::get_unwrap_refusal(in_mesh);
	if (!refusal.is_empty()) {
		_show_error(refusal);
		return;
	}

	// Unwrap a copy, so that undo can put the original back.
	Ref<ArrayMesh> unwrapped = in_mesh->duplicate(false);
	if (unwrapped->lightmap_unwrap(node->get_global_transform()) != OK) {
		_show_error(TTR("UV Unwrap failed, mesh may not be manifold?"));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Unwrap UV2"));
	undo_redo->add_do_method(node, "set_mesh", unwrapped);
	undo_redo->add_do_reference(unwrapped.ptr());
	undo_redo->add_undo_method(node, "set_mesh", in_mesh);
	undo_redo->commit_action();
}

void MeshInstance3DEditor::_create_uv_lines(int in_layer) {
	const Ref<Mesh> mesh = node->get_mesh();
	if (mesh.is_null()) {
		_show_error(TTR("No mesh to debug."));
		return;
	}

	MeshUVOutline outline;
	uv_lines.clear();
	for (int surface = 0; surface < mesh->get_surface_count(); surface++) {
		if (mesh->surface_get_primitive_type(surface) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Array arrays = mesh->surface_get_arrays(surface);
		const Vector<Vector2> uv = arrays[in_layer == 0 ? Mesh::ARRAY_TEX_UV : Mesh::ARRAY_TEX_UV2];
		if (uv.is_empty()) {
			_show_error(vformat(TTR("Mesh has no UV in layer %d."), in_layer + 1));
			return;
		}
		outline.add_surface(uv, arrays[Mesh::ARRAY_INDEX], uv_lines);
	}

	debug_uv_dialog->popup_centered();
}

void MeshInstance3DEditor::_debug_uv_draw() {
	if (uv_lines.is_empty()) {
		return;
	}

	const Size2 size = debug_uv->get_size();
	const Color ink = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));
	const Color guide = ink * Color(1, 1, 1, 0.125);
	const float width = Math::round(EDSCALE);

	debug_uv->set_clip_contents(true);
	debug_uv->draw_rect(Rect2(Vector2(), size), get_theme_color(CACHED_NAME("dark_color_3"), EditorStringName(Editor)));
	// The UV square's border starts at (1, 1), or clipping would drop its top and left lines.
	debug_uv->draw_rect(Rect2(Vector2(1, 1), size - Vector2(1, 1)), guide, false, width);
	for (int eighth = 1; eighth < 8; eighth++) {
		const Vector2 at = size * (0.125 * eighth);
		debug_uv->draw_line(Vector2(at.x, 0), Vector2(at.x, size.y), guide, width);
		debug_uv->draw_line(Vector2(0, at.y), Vector2(size.x, at.y), guide, width);
	}

	// Draw in UV units. The aspect ratio container keeps the control square, so one width scale fits both axes.
	debug_uv->draw_set_transform(Vector2(), 0, size);
	// Translucent, so that overlapping triangles stay visible.
	debug_uv->draw_multiline(uv_lines, ink * Color(1, 1, 1, 0.5), width / size.x);
}

void MeshInstance3DEditor::_create_navigation_mesh() {
	const Ref<Mesh> mesh = node->get_mesh();
	if (mesh.is_null()) {
		return;
	}

	Ref<NavigationMesh> navigation_mesh = heap_new(NavigationMesh);
	if (navigation_mesh.is_null()) {
		return;
	}
	navigation_mesh->create_from_mesh(mesh);

	NavigationRegion3D *region = heap_new(NavigationRegion3D);
	region->set_navigation_mesh(navigation_mesh);
	_commit_child(TTR("Create Navigation Mesh"), region);
}

void MeshInstance3DEditor::_create_outline_mesh() {
	const Ref<Mesh> mesh = node->get_mesh();
	if (mesh.is_null()) {
		_show_error(TTR("MeshInstance3D lacks a Mesh."));
		return;
	}
	if (mesh->get_surface_count() == 0) {
		_show_error(TTR("Mesh has no surface to create outlines from."));
		return;
	}
	if (mesh->get_surface_count() == 1 && mesh->surface_get_primitive_type(0) != Mesh::PRIMITIVE_TRIANGLES) {
		_show_error(TTR("Mesh primitive type is not PRIMITIVE_TRIANGLES."));
		return;
	}

	const Ref<Mesh> outline_mesh = mesh->create_outline(outline_size->get_value());
	if (outline_mesh.is_null()) {
		_show_error(TTR("Could not create outline."));
		return;
	}

	MeshInstance3D *outline = heap_new(MeshInstance3D);
	outline->set_mesh(outline_mesh);

	// The outline sits one level below the mesh, so the skeleton path goes up once.
	const Entity *skeleton = node->get_entity_or_null(node->get_skeleton_path());
	if (skeleton && node->get_skin().is_valid()) {
		outline->set_skin(node->get_skin());
		outline->set_skeleton_path("../" + String(node->get_path_to(skeleton)));
	}

	_commit_child(TTR("Create Outline"), outline);
}

void MeshInstance3DEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		options->set_button_icon(get_editor_theme_icon(CACHED_NAME("MeshInstance3D")));
	}
}

ConfirmationDialog *MeshInstance3DEditor::_new_create_dialog(const String &in_title) const {
	ConfirmationDialog *dialog = heap_new(ConfirmationDialog);
	dialog->set_title(in_title);
	dialog->set_ok_button_text(TTR("Create"));
	return dialog;
}

void MeshInstance3DEditor::_add_menu() {
	options = heap_new(MenuButton);
	options->set_text(TTR("Mesh"));
	options->set_switch_on_hover(true);
	options->set_flat(false);
	options->set_theme_type_variation("FlatMenuButtonNoIconTint");
	Entity3DEditor::get_singleton()->add_control_to_menu_panel(options);

	PopupMenu *popup = options->get_popup();
	popup->add_item(TTR("Create Collision Shape..."), MENU_OPTION_CREATE_COLLISION_SHAPE);
	popup->add_item(TTR("Create Navigation Mesh"), MENU_OPTION_CREATE_NAVMESH);
	popup->add_separator();
	popup->add_item(TTR("Create Outline Mesh..."), MENU_OPTION_CREATE_OUTLINE_MESH);
	popup->set_item_tooltip(-1, TTR("Creates a static outline mesh. The outline mesh will have its normals flipped automatically.\nThis can be used instead of the StandardMaterial Grow property when using that property isn't possible."));
	popup->add_item(TTR("Create Debug Tangents"), MENU_OPTION_CREATE_DEBUG_TANGENTS);
	popup->add_separator();
	popup->add_item(TTR("View UV1"), MENU_OPTION_DEBUG_UV1);
	popup->add_item(TTR("View UV2"), MENU_OPTION_DEBUG_UV2);
	popup->add_item(TTR("Unwrap UV2 for Lightmap/AO"), MENU_OPTION_CREATE_UV2);
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &MeshInstance3DEditor::_menu_option));
}

void MeshInstance3DEditor::_add_outline_dialog() {
	outline_dialog = _new_create_dialog(TTR("Create Outline Mesh"));
	outline_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &MeshInstance3DEditor::_create_outline_mesh));

	outline_size = heap_new(SpinBox);
	outline_size->set_accessibility_name(TTRC("Outline Size:"));
	outline_size->set_min(0.001);
	outline_size->set_max(1024);
	outline_size->set_step(0.001);
	outline_size->set_value(0.05);

	VBoxContainer *rows = heap_new(VBoxContainer);
	rows->add_margin_child(TTR("Outline Size:"), outline_size);
	outline_dialog->add_child(rows);
}

void MeshInstance3DEditor::_add_uv_dialog() {
	debug_uv_dialog = heap_new(AcceptDialog);
	debug_uv_dialog->set_title(TTR("UV Channel Debug"));

	AspectRatioContainer *square = heap_new(AspectRatioContainer);
	debug_uv_dialog->add_child(square);

	debug_uv = heap_new(Control);
	debug_uv->set_custom_minimum_size(Size2(600, 600) * EDSCALE);
	debug_uv->connect(SCENE_NAME(draw), member_callable(this, &MeshInstance3DEditor::_debug_uv_draw));
	square->add_child(debug_uv);
}

void MeshInstance3DEditor::_add_navigation_mesh_dialog() {
	navigation_mesh_dialog = _new_create_dialog(TTR("Create NavigationMesh"));
	navigation_mesh_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &MeshInstance3DEditor::_create_navigation_mesh));

	Label *warning = heap_new(Label);
	warning->set_focus_mode(FOCUS_ACCESSIBILITY);
	warning->set_text(TTR("Before converting a rendering mesh to a navigation mesh, please verify:\n\n- The mesh is two-dimensional.\n- The mesh has no surface overlap.\n- The mesh has no self-intersection.\n- The mesh surfaces have indices.\n\nIf the mesh does not fulfill these requirements, the pathfinding will be broken."));

	VBoxContainer *rows = heap_new(VBoxContainer);
	rows->add_child(warning);
	navigation_mesh_dialog->add_child(rows);
}

MeshInstance3DEditor::MeshInstance3DEditor() {
	_add_menu();

	_add_outline_dialog();
	add_child(outline_dialog);

	_add_shape_dialog();
	add_child(shape_dialog);

	err_dialog = heap_new(AcceptDialog);
	err_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(err_dialog);

	_add_uv_dialog();
	add_child(debug_uv_dialog);

	_add_navigation_mesh_dialog();
	add_child(navigation_mesh_dialog);
}

// The single mesh selected, or the first of a multiple selection.
static MeshInstance3D *find_edited_mesh(Object *in_object) {
	MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_object);
	if (instance) {
		return instance;
	}

	const Ref<MultiEntityEdit> multiple = Ref<MultiEntityEdit>(in_object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (multiple.is_null() || !edited_scene) {
		return nullptr;
	}
	for (int i = 0; i < multiple->get_entity_count(); i++) {
		instance = Object::cast_to<MeshInstance3D>(edited_scene->get_entity(multiple->get_entity(i)));
		if (instance) {
			return instance;
		}
	}
	return nullptr;
}

static int count_selected_meshes(Object *in_object) {
	const Ref<MultiEntityEdit> multiple = Ref<MultiEntityEdit>(in_object);
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (multiple.is_null() || !edited_scene) {
		return 0;
	}
	int meshes = 0;
	for (int i = 0; i < multiple->get_entity_count(); i++) {
		if (Object::cast_to<MeshInstance3D>(edited_scene->get_entity(multiple->get_entity(i)))) {
			meshes++;
		}
	}
	return meshes;
}

void MeshInstance3DEditorPlugin::edit(Object *in_object) {
	mesh_editor->edit(find_edited_mesh(in_object));
}

bool MeshInstance3DEditorPlugin::handles(Object *in_object) const {
	// A multiple selection is only about meshes when it holds more than one.
	return Object::cast_to<MeshInstance3D>(in_object) || count_selected_meshes(in_object) > 1;
}

void MeshInstance3DEditorPlugin::make_visible(bool in_visible) {
	mesh_editor->options->set_visible(in_visible);
	if (!in_visible) {
		mesh_editor->edit(nullptr);
	}
}

MeshInstance3DEditorPlugin::MeshInstance3DEditorPlugin() {
	mesh_editor = heap_new(MeshInstance3DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(mesh_editor);
	mesh_editor->options->hide();
}
