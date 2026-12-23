/**************************************************************************/
/*  entity_spatial_editor_preview_env.cpp                                 */

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/os/os.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/spatial/sky_material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/label.h"

using EntityPanelRules::get_sun_altitude_degrees;
using EntityPanelRules::get_sun_azimuth_degrees;

namespace {

// One change to a widget of the preview panel, with the value that undoes it.
struct PreviewEdit {
	Object *widget;
	const char *method;
	Variant new_value;
	Variant old_value;
	bool merge_ends;
};

// Every change to the preview is one undo step. The widgets get the new values, and the preview follows them.
// The first edit decides whether neighboring steps merge.
void record_preview_edit(Entity3DEditor *in_editor, const String &in_action, std::initializer_list<PreviewEdit> in_edits) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action, in_edits.begin()->merge_ends ? UndoRedo::MergeMode::MERGE_ENDS : UndoRedo::MergeMode::MERGE_DISABLE);
	for (const PreviewEdit &edit : in_edits) {
		undo_redo->add_do_method(edit.widget, edit.method, edit.new_value);
		undo_redo->add_undo_method(edit.widget, edit.method, edit.old_value);
	}
	undo_redo->add_do_method(in_editor, "_preview_settings_changed");
	undo_redo->add_undo_method(in_editor, "_preview_settings_changed");
	undo_redo->commit_action();
}

// A toggle button of the post processing row. Its undo step flips the button back.
void record_preview_toggle(Entity3DEditor *in_editor, const String &in_action, Button *in_button) {
	record_preview_edit(in_editor, in_action, { { in_button, "set_pressed", in_button->is_pressed(), !in_button->is_pressed(), false } });
}

// Gives the scene a root to add nodes to when it is empty.
Entity *get_or_create_scene_root(Stage *in_stage) {
	Entity *root = in_stage->get_edited_scene_root();
	if (!root) {
		StageDock::get_singleton()->add_root_entity(heap_new(Entity3D));
		root = in_stage->get_edited_scene_root();
	}
	return root;
}

// Global nodes such as lights and environments read best at the top of the scene tree.
void record_add_to_scene(Entity *in_root, Entity *in_node, const String &in_action) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action);
	undo_redo->add_do_method(in_root, "add_child", in_node, true);
	undo_redo->add_do_method(in_root, "move_child", in_node, 0);
	undo_redo->add_do_method(in_node, "set_owner", in_root);
	undo_redo->add_undo_method(in_root, "remove_child", in_node);
	undo_redo->add_do_reference(in_node);
	undo_redo->commit_action();
}

} // namespace

void Entity3DEditor::PreviewSunEnvPopup::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	// The popup takes the keyboard, so undo and redo have to be passed on to the editor.
	const bool is_undo = ED_IS_SHORTCUT("ui_undo", in_event);
	const bool is_redo = ED_IS_SHORTCUT("ui_redo", in_event);
	if (is_undo) {
		EditorNode::get_singleton()->undo();
	}
	if (is_redo) {
		EditorNode::get_singleton()->redo();
	}
	if (is_undo || is_redo) {
		set_input_as_handled();
	}
}

void Entity3DEditor::_sun_environ_settings_pressed() {
	const Vector2 below_button = sun_environ_settings->get_screen_position() + sun_environ_settings->get_size();
	sun_environ_popup->set_position(below_button - Vector2(sun_environ_popup->get_contents_minimum_size().width / 2, 0));
	sun_environ_popup->reset_size();
	sun_environ_popup->popup();
	// Only a focused popup sees the Shift key, which the Add buttons look at.
	sun_environ_popup->grab_focus();
}

void Entity3DEditor::_sun_direction_draw() {
	sun_direction->draw_rect(Rect2(Vector2(), sun_direction->get_size()), Color(1, 1, 1, 1));

	const Vector3 sun_axis = preview_sun->get_transform().basis.get_column(Vector3::AXIS_Z);
	const Vector3 in_camera_space = get_editor_viewport(0)->camera->get_camera_transform().basis.xform_inv(sun_axis);
	sun_direction_material->set_shader_parameter("sun_direction", Vector3(in_camera_space.x, -in_camera_space.y, in_camera_space.z));

	const Color lit_color = sun_color->get_pick_color() * sun_energy->get_value();
	sun_direction_material->set_shader_parameter("sun_color", Vector3(lit_color.r, lit_color.g, lit_color.b));
}

void Entity3DEditor::_sun_direction_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_null() || !motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		return;
	}
	sun_rotation = EntityPanelRules::drag_sun_rotation(sun_rotation, motion->get_relative(), EDSCALE);

	const double altitude = get_sun_altitude_degrees(sun_rotation);
	const double azimuth = get_sun_azimuth_degrees(sun_rotation);
	record_preview_edit(this, TTR("Set Preview Sun Direction"),
			{ { sun_angle_altitude, "set_value_no_signal", altitude, sun_angle_altitude->get_value(), true },
					{ sun_angle_azimuth, "set_value_no_signal", azimuth, sun_angle_azimuth->get_value(), true } });
}

void Entity3DEditor::_sun_direction_set_altitude(float in_altitude) {
	record_preview_edit(this, TTR("Set Preview Sun Altitude"), { { sun_angle_altitude, "set_value_no_signal", in_altitude, get_sun_altitude_degrees(sun_rotation), true } });
}

void Entity3DEditor::_sun_direction_set_azimuth(float in_azimuth) {
	record_preview_edit(this, TTR("Set Preview Sun Azimuth"), { { sun_angle_azimuth, "set_value_no_signal", in_azimuth, get_sun_azimuth_degrees(sun_rotation), true } });
}

void Entity3DEditor::_sun_set_color(const Color &in_color) {
	record_preview_edit(this, TTR("Set Preview Sun Color"), { { sun_color, "set_pick_color", in_color, preview_sun->get_color(), true } });
}

void Entity3DEditor::_sun_set_energy(float in_energy) {
	record_preview_edit(this, TTR("Set Preview Sun Energy"), { { sun_energy, "set_value_no_signal", in_energy, preview_sun->get_param(Light3D::PARAM_ENERGY), true } });
}

void Entity3DEditor::_sun_set_shadow_max_distance(float in_shadow_max_distance) {
	record_preview_edit(this, TTR("Set Preview Sun Max Shadow Distance"), { { sun_shadow_max_distance, "set_value_no_signal", in_shadow_max_distance, preview_sun->get_param(Light3D::PARAM_SHADOW_MAX_DISTANCE), true } });
}

void Entity3DEditor::_environ_set_sky_color(const Color &in_color) {
	record_preview_edit(this, TTR("Set Preview Environment Sky Color"), { { environ_sky_color, "set_pick_color", in_color, sky_material->get_sky_top_color(), true } });
}

void Entity3DEditor::_environ_set_ground_color(const Color &in_color) {
	record_preview_edit(this, TTR("Set Preview Environment Ground Color"), { { environ_ground_color, "set_pick_color", in_color, sky_material->get_ground_bottom_color(), true } });
}

void Entity3DEditor::_environ_set_sky_energy(float in_energy) {
	record_preview_edit(this, TTR("Set Preview Environment Energy"), { { environ_energy, "set_value_no_signal", in_energy, sky_material->get_energy_multiplier(), true } });
}

void Entity3DEditor::_environ_set_ao() {
	record_preview_toggle(this, TTR("Set Preview Environment Ambient Occlusion"), environ_ao_button);
}

void Entity3DEditor::_environ_set_glow() {
	record_preview_toggle(this, TTR("Set Preview Environment Glow"), environ_glow_button);
}

void Entity3DEditor::_environ_set_tonemap() {
	record_preview_toggle(this, TTR("Set Preview Environment Tonemap"), environ_tonemap_button);
}

void Entity3DEditor::_environ_set_gi() {
	record_preview_toggle(this, TTR("Set Preview Environment Global Illumination"), environ_gi_button);
}

void Entity3DEditor::_preview_settings_changed() {
	if (sun_environ_updating) {
		return;
	}

	sun_rotation = EntityPanelRules::get_sun_rotation(sun_angle_altitude->get_value(), sun_angle_azimuth->get_value());
	Transform3D sun_transform;
	sun_transform.basis = Basis::from_euler(Vector3(sun_rotation.x, sun_rotation.y, 0));
	preview_sun->set_transform(sun_transform);
	preview_sun->set_color(sun_color->get_pick_color());
	preview_sun->set_param(Light3D::PARAM_SHADOW_MAX_DISTANCE, sun_shadow_max_distance->get_value());
	preview_sun->set_param(Light3D::PARAM_ENERGY, sun_energy->get_value());
	sun_direction->queue_redraw();

	const Color sky_top = environ_sky_color->get_pick_color();
	const Color ground = environ_ground_color->get_pick_color();
	const Color horizon = EntityPanelRules::get_horizon_color(sky_top, ground);
	sky_material->set_energy_multiplier(environ_energy->get_value());
	sky_material->set_sky_top_color(sky_top);
	sky_material->set_sky_horizon_color(horizon);
	sky_material->set_ground_bottom_color(ground);
	sky_material->set_ground_horizon_color(horizon);

	const bool filmic = environ_tonemap_button->is_pressed();
	environment->set_tonemapper(filmic ? Environment::TONE_MAPPER_FILMIC : Environment::TONE_MAPPER_LINEAR);
	environment->set_sdfgi_enabled(environ_gi_button->is_pressed());
	environment->set_glow_enabled(environ_glow_button->is_pressed());
	environment->set_ssao_enabled(environ_ao_button->is_pressed());
}

void Entity3DEditor::_load_default_preview_settings() {
	sun_environ_updating = true;

	// The sun stands 60 degrees above the horizon, which is the mean height of a noon sun over a whole planet.
	// The azimuth is arbitrary. It only avoids the axes so the shading shows on all three of them.
	sun_rotation = EntityPanelRules::get_sun_rotation(60.0, 30.0);

	sun_angle_altitude->set_value_no_signal(get_sun_altitude_degrees(sun_rotation));
	sun_angle_azimuth->set_value_no_signal(get_sun_azimuth_degrees(sun_rotation));
	sun_direction->queue_redraw();
	sun_color->set_pick_color(Color(1, 1, 1));
	sun_energy->set_value_no_signal(1.0);
	sun_shadow_max_distance->set_value_no_signal(100);

	environ_energy->set_value_no_signal(1.0);
	environ_ground_color->set_pick_color(Color(0.2, 0.169, 0.133));
	environ_sky_color->set_pick_color(Color(0.385, 0.454, 0.55));
	environ_ao_button->set_pressed_no_signal(false);
	environ_gi_button->set_pressed_no_signal(false);
	environ_tonemap_button->set_pressed_no_signal(false);
	// The compatibility renderer and the dummy one have no glow.
	const String rendering_method = OS::get_singleton()->get_current_rendering_method();
	if (rendering_method != "gl_compatibility" && rendering_method != "dummy") {
		environ_glow_button->set_pressed_no_signal(true);
	}

	sun_environ_updating = false;
}

void Entity3DEditor::_update_preview_sun() {
	const bool scene_has_sun = directional_light_count > 0;
	sun_button->set_disabled(scene_has_sun);

	if (!scene_has_sun && sun_button->is_pressed()) {
		if (!preview_sun->get_parent()) {
			sun_vb->show();
			sun_state->hide();
			preview_sun_dangling = false;
			add_child(preview_sun, true);
		}
		return;
	}

	Entity *sun_parent = preview_sun->get_parent();
	if (sun_parent) {
		sun_vb->hide();
		sun_state->show();
		preview_sun_dangling = true;
		sun_parent->remove_child(preview_sun);
	}
	sun_state->set_text(scene_has_sun ? TTRC("Scene contains\nDirectionalLight3D.\nPreview disabled.") : TTRC("Preview disabled."));
}

void Entity3DEditor::_update_preview_world() {
	const bool scene_has_environment = world_env_count > 0;
	environ_button->set_disabled(scene_has_environment);

	if (!scene_has_environment && environ_button->is_pressed()) {
		if (!preview_environment->get_parent()) {
			environ_vb->show();
			environ_state->hide();
			preview_env_dangling = false;
			add_child(preview_environment);
		}
		return;
	}

	Entity *environment_parent = preview_environment->get_parent();
	if (environment_parent) {
		environ_vb->hide();
		environ_state->show();
		preview_env_dangling = true;
		environment_parent->remove_child(preview_environment);
	}
	environ_state->set_text(scene_has_environment ? TTRC("Scene contains\nWorldEnvironment.\nPreview disabled.") : TTRC("Preview disabled."));
}

void Entity3DEditor::_update_preview_environment() {
	_update_preview_sun();

	sun_angle_altitude->set_value_no_signal(get_sun_altitude_degrees(sun_rotation));
	sun_angle_azimuth->set_value_no_signal(get_sun_azimuth_degrees(sun_rotation));

	_update_preview_world();
}

void Entity3DEditor::_track_preview_blocker(Entity *in_node, bool in_added) {
	uint32_t *count = nullptr;
	if (Object::cast_to<WorldEnvironment>(in_node)) {
		count = &world_env_count;
	} else if (Object::cast_to<DirectionalLight3D>(in_node)) {
		count = &directional_light_count;
	}
	if (!count) {
		return;
	}

	if (in_added) {
		++*count;
	} else {
		--*count;
	}
	// The preview only changes when the first blocker comes or the last one leaves.
	const uint32_t changing_count = in_added ? 1 : 0;
	if (*count == changing_count) {
		_update_preview_environment();
	}
}

void Entity3DEditor::_node_added(Entity *in_node_arg) {
	if (EditorNode::get_singleton()->get_scene_root()->is_ancestor_of(in_node_arg)) {
		_track_preview_blocker(in_node_arg, true);
	}
}

void Entity3DEditor::_node_removed(Entity *in_node_arg) {
	if (EditorNode::get_singleton()->get_scene_root()->is_ancestor_of(in_node_arg)) {
		_track_preview_blocker(in_node_arg, false);
	}

	if (in_node_arg != selected) {
		return;
	}
	_forget_subgizmos(selected);
	selected = nullptr;
	update_transform_gizmo();
}

void Entity3DEditor::_add_sun_to_scene(bool in_already_added_environment) {
	sun_environ_popup->hide();

	// Shift adds the other half too. The flag stops the two functions from calling each other forever.
	if (!in_already_added_environment && world_env_count == 0 && Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		_add_environment_to_scene(true);
	}

	Entity *root = get_or_create_scene_root(get_stage());
	RETURN_IF_NULL(root);
	record_add_to_scene(root, preview_sun->duplicate(), TTR("Add Preview Sun to Scene"));
}

void Entity3DEditor::_add_environment_to_scene(bool in_already_added_sun) {
	sun_environ_popup->hide();

	if (!in_already_added_sun && directional_light_count == 0 && Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		_add_sun_to_scene(true);
	}

	Entity *root = get_or_create_scene_root(get_stage());
	RETURN_IF_NULL(root);

	WorldEnvironment *copy = heap_new(WorldEnvironment);
	copy->set_environment(preview_environment->get_environment()->duplicate(true));
	if (GET_PROJECT_SETTING("rendering/lights_and_shadows/use_physical_light_units")) {
		copy->set_camera_attributes(preview_environment->get_camera_attributes()->duplicate(true));
	}
	record_add_to_scene(root, copy, TTR("Add Preview Environment to Scene"));
}
