/**************************************************************************/
/*  scene_import_settings_preview.cpp                                     */

#include "editor/import/spatial/scene_import_settings.h"
#include "editor/import/spatial/scene_import_settings_data.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "systems/display/display_system.h"

// Collision shapes are generated from importer meshes, so the drawn mesh is copied back into one.
static Ref<ImporterMesh> _to_importer_mesh(const Ref<Mesh> &in_mesh) {
	Ref<ImporterMesh> copy;
	copy.instantiate();
	if (in_mesh.is_null()) {
		return copy;
	}
	// Only array meshes have blend shapes and named surfaces.
	const Ref<ArrayMesh> arrays = in_mesh;
	copy->set_name(in_mesh->get_name());
	for (int32_t i = 0; arrays.is_valid() && i < arrays->get_blend_shape_count(); i++) {
		copy->add_blend_shape(arrays->get_blend_shape_name(i));
	}
	for (int32_t i = 0; i < in_mesh->get_surface_count(); i++) {
		const Ref<Material> material = in_mesh->surface_get_material(i);
		String name;
		TypedArray<Array> blend_shapes;
		if (arrays.is_valid()) {
			name = arrays->surface_get_name(i);
			blend_shapes = arrays->surface_get_blend_shape_arrays(i);
		} else if (material.is_valid()) {
			name = material->get_name();
		}
		copy->add_surface(in_mesh->surface_get_primitive_type(i), in_mesh->surface_get_arrays(i), blend_shapes, in_mesh->surface_get_lods(i), material, name, in_mesh->surface_get_format(i));
	}
	if (arrays.is_valid()) {
		copy->set_blend_shape_mode(arrays->get_blend_shape_mode());
	}
	return copy;
}

void SceneImportSettingsDialog::PreviewView::turn(const Vector2 &in_drag) {
	rot_x -= in_drag.y * 0.01 * EDSCALE;
	rot_y -= in_drag.x * 0.01 * EDSCALE;
	// Stops at straight up and straight down, so the view never flips over.
	rot_x = CLAMP(rot_x, -Math::PI / 2, Math::PI / 2);
}

void SceneImportSettingsDialog::PreviewView::set_zoom(double in_zoom) {
	zoom = CLAMP(in_zoom, 0.1, 10.0);
}

bool SceneImportSettingsDialog::_read_flag(const StringName &in_option, bool in_fallback) const {
	const Variant *shown = scene_import_settings_data->current.getptr(in_option);
	return shown ? bool(*shown) : in_fallback;
}

void SceneImportSettingsDialog::_update_view_gizmos() {
	if (!is_visible()) {
		return;
	}
	const bool as_skeleton = _read_flag("nodes/import_as_skeleton_bones", previous_import_as_skeleton);
	const bool rest_as_reset = _read_flag("animation/import_rest_as_RESET", previous_rest_as_reset);
	const bool rebuild = as_skeleton != previous_import_as_skeleton || rest_as_reset != previous_rest_as_reset;
	previous_import_as_skeleton = as_skeleton;
	previous_rest_as_reset = rest_as_reset;
	// These two options change which nodes the importer builds, so the file is opened again.
	if (rebuild) {
		_re_import();
		open_settings(base_path);
		return;
	}

	for (const KeyValue<String, NodeData> &e : node_map) {
		_update_collider_view(e.key, e.value);
	}
	generate_collider = false;
}

void SceneImportSettingsDialog::_update_collider_view(const String &in_id, const NodeData &in_node) {
	const MeshInstance3D *mesh_node = Object::cast_to<MeshInstance3D>(in_node.node);
	if (mesh_node == nullptr || mesh_node->get_mesh().is_null()) {
		return;
	}

	const Variant *physics = in_node.settings.getptr(CACHED_NAME("generate/physics"));
	const bool show_collider_view = physics && bool(*physics);

	TypedArray<Entity> descendants = mesh_node->find_children("collider_view", "MeshInstance3D", false);
	CRASH_IF_MSG(descendants.is_empty(), "This is unreachable, since the collider view is always created even when the collision is not used! If this is triggered there is a bug on the function `_fill_scene`.");
	MeshInstance3D *collider_view = Object::cast_to<MeshInstance3D>(descendants[0].operator Object *());

	// Shapes are costly, so they are only built for the edited node and for views being switched on.
	if ((generate_collider && in_id == selected_id) || (show_collider_view && !collider_view->is_visible())) {
		collider_view->set_mesh(_build_collider_mesh(mesh_node->get_mesh(), in_node.settings));
		collider_view->set_transform(ResourceImporterScene::get_collision_shapes_transform(in_node.settings));
	}
	collider_view->set_visible(show_collider_view);
}

// One wire surface per shape shows what physics will collide with.
Ref<ArrayMesh> SceneImportSettingsDialog::_build_collider_mesh(const Ref<Mesh> &in_mesh, const HashMap<StringName, Variant> &in_settings) const {
	const Vector<Ref<Shape3D>> shapes = ResourceImporterScene::get_collision_shapes(_to_importer_mesh(in_mesh), in_settings, 1.0);

	Ref<ArrayMesh> wires;
	wires.instantiate();
	for (const Ref<Shape3D> &shape : shapes) {
		if (shape.is_null()) {
			continue;
		}
		const Ref<ArrayMesh> debug_mesh = shape->get_debug_mesh();
		if (debug_mesh.is_valid()) {
			wires->add_surface_from_arrays(debug_mesh->surface_get_primitive_type(0), debug_mesh->surface_get_arrays(0));
			wires->surface_set_material(wires->get_surface_count() - 1, collider_mat);
		}
	}
	return wires;
}

// The whole file is framed, unless a single mesh or material is on show.
AABB SceneImportSettingsDialog::_get_framed_aabb() const {
	if (selected_type == "Entity" || selected_type == "Animation" || selected_type.is_empty()) {
		return contents_aabb;
	}
	if (mesh_preview->get_mesh().is_valid()) {
		return mesh_preview->get_transform().xform(mesh_preview->get_mesh()->get_aabb());
	}
	return AABB(Vector3(-1, -1, -1), Vector3(2, 2, 2));
}

SceneImportSettingsDialog::PreviewView &SceneImportSettingsDialog::_get_view() {
	if (selected_type == "Mesh" && mesh_map.has(selected_id)) {
		return mesh_map[selected_id].view;
	}
	if (selected_type == "Material" && material_map.has(selected_id)) {
		return material_map[selected_id].view;
	}
	return orbit;
}

void SceneImportSettingsDialog::_update_camera() {
	const PreviewView &view = _get_view();
	const AABB framed = _get_framed_aabb();
	const float longest_side = framed.get_longest_axis_size();

	camera->set_orthogonal(longest_side * view.zoom, 0.0001, longest_side * 2);

	Transform3D orbit_transform;
	orbit_transform.basis = Basis(Vector3(0, 1, 0), view.rot_y) * Basis(Vector3(1, 0, 0), view.rot_x);
	orbit_transform.origin = framed.get_center();
	orbit_transform.translate_local(0, 0, longest_side);
	camera->set_transform(orbit_transform);
}

void SceneImportSettingsDialog::_viewport_input(const Ref<InputEvent> &in_input) {
	PreviewView &view = _get_view();

	const Ref<InputEventMouseMotion> motion = in_input;
	if (motion.is_valid() && motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		view.turn(motion->get_relative());
		_update_camera();
	}
	if (motion.is_valid() && DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CURSOR_SHAPE)) {
		DisplaySystem::get_singleton()->cursor_set_shape(DisplaySystemEnums::CursorShape::CURSOR_ARROW);
	}

	const Ref<InputEventMouseButton> button = in_input;
	if (button.is_valid() && button->get_button_index() == MouseButton::WHEEL_DOWN) {
		view.set_zoom(view.zoom * 1.1);
		_update_camera();
	}
	if (button.is_valid() && button->get_button_index() == MouseButton::WHEEL_UP) {
		view.set_zoom(view.zoom / 1.1);
		_update_camera();
	}

	const Ref<InputEventMagnifyGesture> pinch = in_input;
	if (pinch.is_valid()) {
		const real_t factor = pinch->get_factor() == 0.0 ? real_t(1.0) : real_t(pinch->get_factor());
		view.set_zoom(view.zoom / factor);
		_update_camera();
	}
}

void SceneImportSettingsDialog::_on_light_1_switch_pressed() {
	light1->set_visible(light_1_switch->is_pressed());
}

void SceneImportSettingsDialog::_on_light_2_switch_pressed() {
	light2->set_visible(light_2_switch->is_pressed());
}

// The lights hang off the camera. Cutting them loose leaves them fixed in the world.
void SceneImportSettingsDialog::_on_light_rotate_switch_pressed() {
	const bool fixed_in_world = !light_rotate_switch->is_pressed();
	light1->set_as_top_level_keep_local(fixed_in_world);
	light2->set_as_top_level_keep_local(fixed_in_world);
}
