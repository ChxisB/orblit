/**************************************************************************/
/*  entity_spatial_editor_preview_panel.cpp                               */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/sky.h"
#include "scene/resources/spatial/sky_material.h" // IWYU pragma: keep. `Ref::instantiate` needs the type.
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/world_environment.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/center_container.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/label.h"
#include "scene/ui/popup.h"
#include "scene/ui/separator.h"

namespace {

const char *const SUN_DIRECTION_SHADER_CODE = R"(
// Shades a disc as the front of a sphere that is lit from the direction of the preview sun.

shader_type canvas_item;

uniform vec3 sun_color;
uniform vec3 sun_direction;

void fragment() {
	vec2 disc = UV * 2.0 - 1.0;
	float height = sqrt(max(0.0, 1.0 - dot(disc, disc)));
	vec3 sphere_normal = vec3(disc, height);

	COLOR.rgb = dot(sphere_normal, sun_direction) * sun_color;
	COLOR.a = 1.0 - smoothstep(0.99, 1.0, length(disc));
}
)";

Label *make_column_title(const char *in_text) {
	Label *title = heap_new(Label);
	title->set_theme_type_variation("HeaderMedium");
	title->set_text(in_text);
	title->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	return title;
}

// The text that replaces a column of controls when its preview is off.
Label *make_column_state_label() {
	Label *state = heap_new(Label);
	state->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	state->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	state->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	return state;
}

VBoxContainer *make_preview_column() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	column->hide();
	return column;
}

ColorPickerButton *make_preview_color_button(const Callable &in_on_changed) {
	ColorPickerButton *button = heap_new(ColorPickerButton);
	button->set_edit_alpha(false);
	button->connect("color_changed", in_on_changed);
	button->get_popup()->connect("about_to_popup", member_callable(EditorNode::get_singleton(), &EditorNode::setup_color_picker).bind(button->get_picker()));
	return button;
}

EditorSpinSlider *make_preview_slider(double in_min, double in_max, double in_step, const Callable &in_on_changed) {
	EditorSpinSlider *slider = heap_new(EditorSpinSlider);
	slider->set_max(in_max);
	slider->set_min(in_min);
	slider->set_step(in_step);
	slider->connect(SCENE_NAME(value_changed), in_on_changed);
	return slider;
}

VBoxContainer *make_angle_column(const char *in_label, EditorSpinSlider *in_slider) {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	Label *label = heap_new(Label);
	label->set_text(in_label);
	column->add_child(label);
	in_slider->set_suffix(U"\u00B0");
	column->add_child(in_slider);
	return column;
}

} // namespace

void Entity3DEditor::_build_sun_column(HBoxContainer *in_row) {
	sun_vb = make_preview_column();
	in_row->add_child(sun_vb);

	sun_title = make_column_title(TTRC("Preview Sun"));
	sun_vb->add_child(sun_title);

	CenterContainer *direction_center = heap_new(CenterContainer);
	sun_direction = heap_new(Control);
	sun_direction->set_custom_minimum_size(Size2(128, 128) * EDSCALE);
	sun_direction->set_default_cursor_shape(CURSOR_MOVE);
	sun_direction->connect(SCENE_NAME(gui_input), member_callable(this, &Entity3DEditor::_sun_direction_input));
	sun_direction->connect(SCENE_NAME(draw), member_callable(this, &Entity3DEditor::_sun_direction_draw));
	direction_center->add_child(sun_direction);
	sun_vb->add_margin_child(TTRC("Sun Direction"), direction_center);

	sun_direction_shader.instantiate();
	sun_direction_shader->set_code(SUN_DIRECTION_SHADER_CODE);
	sun_direction_material.instantiate();
	sun_direction_material->set_shader(sun_direction_shader);
	sun_direction_material->set_shader_parameter("sun_color", Vector3(1, 1, 1));
	sun_direction_material->set_shader_parameter("sun_direction", Vector3(0, 0, 1));
	sun_direction->set_material(sun_direction_material);

	sun_angle_altitude = make_preview_slider(-90, 90, 0.1, member_callable(this, &Entity3DEditor::_sun_direction_set_altitude));
	sun_angle_azimuth = make_preview_slider(-180, 180, 0.1, member_callable(this, &Entity3DEditor::_sun_direction_set_azimuth));
	sun_angle_azimuth->set_allow_greater(true);
	sun_angle_azimuth->set_allow_lesser(true);

	HBoxContainer *angles = heap_new(HBoxContainer);
	angles->set_h_size_flags(SIZE_EXPAND_FILL);
	angles->add_theme_constant_override("separation", 8);
	angles->add_child(make_angle_column(TTRC("Angular Altitude"), sun_angle_altitude));
	VBoxContainer *azimuth_column = make_angle_column(TTRC("Azimuth"), sun_angle_azimuth);
	azimuth_column->set_custom_minimum_size(Vector2(100, 0));
	angles->add_child(azimuth_column);
	sun_vb->add_child(angles);

	sun_color = make_preview_color_button(member_callable(this, &Entity3DEditor::_sun_set_color));
	sun_vb->add_margin_child(TTRC("Sun Color"), sun_color);

	sun_energy = make_preview_slider(0, 64.0, 0.05, member_callable(this, &Entity3DEditor::_sun_set_energy));
	sun_vb->add_margin_child(TTRC("Sun Energy"), sun_energy);

	sun_shadow_max_distance = make_preview_slider(1, 4096, 1, member_callable(this, &Entity3DEditor::_sun_set_shadow_max_distance));
	sun_vb->add_margin_child(TTRC("Shadow Max Distance"), sun_shadow_max_distance);

	sun_add_to_scene = heap_new(Button);
	sun_add_to_scene->set_text(TTRC("Add Sun to Scene"));
	sun_add_to_scene->set_tooltip_text(TTRC("Adds a DirectionalLight3D node matching the preview sun settings to the current scene.\nHold Shift while clicking to also add the preview environment to the current scene."));
	sun_add_to_scene->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_add_sun_to_scene).bind(false));
	sun_vb->add_spacer();
	sun_vb->add_child(sun_add_to_scene);

	sun_state = make_column_state_label();
	in_row->add_child(sun_state);
}

void Entity3DEditor::_build_environ_column(HBoxContainer *in_row) {
	VSeparator *divider = heap_new(VSeparator);
	divider->set_custom_minimum_size(Size2(10 * EDSCALE, 0));
	divider->set_v_size_flags(SIZE_EXPAND_FILL);
	in_row->add_child(divider);

	environ_vb = make_preview_column();
	in_row->add_child(environ_vb);

	environ_title = make_column_title(TTRC("Preview Environment"));
	environ_vb->add_child(environ_title);

	environ_sky_color = make_preview_color_button(member_callable(this, &Entity3DEditor::_environ_set_sky_color));
	environ_vb->add_margin_child(TTRC("Sky Color"), environ_sky_color);
	environ_ground_color = make_preview_color_button(member_callable(this, &Entity3DEditor::_environ_set_ground_color));
	environ_vb->add_margin_child(TTRC("Ground Color"), environ_ground_color);
	environ_energy = make_preview_slider(0, 8.0, 0.05, member_callable(this, &Entity3DEditor::_environ_set_sky_energy));
	environ_vb->add_margin_child(TTRC("Sky Energy"), environ_energy);

	struct EffectButton {
		Button **slot;
		const char *label;
		void (Entity3DEditor::*handler)();
	};
	const EffectButton effects[] = {
		{ &environ_ao_button, TTRC("AO"), &Entity3DEditor::_environ_set_ao },
		{ &environ_glow_button, TTRC("Glow"), &Entity3DEditor::_environ_set_glow },
		{ &environ_tonemap_button, TTRC("Tonemap"), &Entity3DEditor::_environ_set_tonemap },
		{ &environ_gi_button, TTRC("GI"), &Entity3DEditor::_environ_set_gi },
	};
	HBoxContainer *effect_row = heap_new(HBoxContainer);
	effect_row->set_h_size_flags(SIZE_EXPAND_FILL);
	for (const EffectButton &effect : effects) {
		Button *button = heap_new(Button);
		button->set_text(effect.label);
		button->set_h_size_flags(SIZE_EXPAND_FILL);
		button->set_toggle_mode(true);
		button->connect(SCENE_NAME(pressed), member_callable(this, effect.handler), CONNECT_DEFERRED);
		effect_row->add_child(button);
		*effect.slot = button;
	}
	environ_vb->add_margin_child(TTRC("Post Process"), effect_row);

	environ_add_to_scene = heap_new(Button);
	environ_add_to_scene->set_text(TTRC("Add Environment to Scene"));
	environ_add_to_scene->set_tooltip_text(TTRC("Adds a WorldEnvironment node matching the preview environment settings to the current scene.\nHold Shift while clicking to also add the preview sun to the current scene."));
	environ_add_to_scene->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_add_environment_to_scene).bind(false));
	environ_vb->add_spacer();
	environ_vb->add_child(environ_add_to_scene);

	environ_state = make_column_state_label();
	in_row->add_child(environ_state);
}

void Entity3DEditor::_init_preview_nodes() {
	preview_sun = heap_new(DirectionalLight3D);
	preview_sun->set_shadow(true);
	preview_sun->set_shadow_mode(DirectionalLight3D::SHADOW_PARALLEL_4_SPLITS);

	preview_environment = heap_new(WorldEnvironment);
	environment.instantiate();
	preview_environment->set_environment(environment);
	if (GET_PROJECT_SETTING("rendering/lights_and_shadows/use_physical_light_units")) {
		camera_attributes.instantiate();
		preview_environment->set_camera_attributes(camera_attributes);
	}

	sky_material.instantiate();
	Ref<Sky> sky;
	sky.instantiate();
	sky->set_material(sky_material);
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(sky);
}

void Entity3DEditor::_build_preview_popup() {
	sun_environ_popup = heap_new(PreviewSunEnvPopup);
	add_child(sun_environ_popup);

	HBoxContainer *row = heap_new(HBoxContainer);
	sun_environ_popup->add_child(row);

	_build_sun_column(row);
	_build_environ_column(row);
	_init_preview_nodes();

	sun_environ_popup->set_shortcut_input_enabled(true);

	_load_default_preview_settings();
	_preview_settings_changed();
}
