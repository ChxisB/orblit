/**************************************************************************/
/*  entity_spatial_editor_textures.cpp                                    */

#include "editor/scene/spatial/entity_spatial_editor_plugin.h"

#ifdef MODULE_TEXTURE_STREAMING_ENABLED

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/popup.h"
#include "scene/ui/separator.h"

#include "modules/rendering/texture_streaming/texture_streaming.h"

namespace {

// The deepest level a texture can be cut down to.
constexpr int HIGHEST_TEXTURE_LOD = 13;

const char *const TEXTURE_PRESET_LABELS[EntityPanelRules::TEXTURE_PRESET_COUNT] = {
	TTRC("Very Low"),
	TTRC("Low"),
	TTRC("Medium"),
	TTRC("High"),
	TTRC("Very High"),
	TTRC("Max"),
};

EditorSpinSlider *make_lod_slider(const char *in_label) {
	EditorSpinSlider *slider = heap_new(EditorSpinSlider);
	slider->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	slider->set_min(0);
	slider->set_max(HIGHEST_TEXTURE_LOD);
	slider->set_step(1);
	slider->set_label(in_label);
	return slider;
}

} // namespace

void Entity3DEditor::_build_textures_button(FlowContainer *in_toolbar) {
	textures_button = heap_new(Button);
	textures_button_separator = heap_new(VSeparator);
	textures_button->set_text(TTRC("Textures"));
	textures_button->set_tooltip_text(TTRC("Edit texture streaming quality settings."));
	textures_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	textures_button->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_textures_button_pressed));

	in_toolbar->add_child(textures_button);
	in_toolbar->add_child(textures_button_separator);
}

void Entity3DEditor::_build_textures_popup() {
	textures_popup = heap_new(PopupPanel);
	add_child(textures_popup);

	VBoxContainer *content = heap_new(VBoxContainer);
	content->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	content->add_theme_constant_override("separation", 8);
	textures_popup->add_child(content);

	HBoxContainer *preset_row = heap_new(HBoxContainer);
	preset_row->set_h_size_flags(SIZE_EXPAND_FILL);
	for (int preset = 0; preset < EntityPanelRules::TEXTURE_PRESET_COUNT; preset++) {
		Button *button = heap_new(Button);
		button->set_text(TEXTURE_PRESET_LABELS[preset]);
		button->set_theme_type_variation(SCENE_NAME(FlatButton));
		button->set_h_size_flags(SIZE_EXPAND_FILL);
		button->set_toggle_mode(true);
		button->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_textures_preset_pressed).bind(preset), CONNECT_DEFERRED);
		preset_row->add_child(button);
		textures_presets[preset] = button;
	}
	content->add_margin_child(TTRC("Quality Presets"), preset_row);

	textures_max_lod_slider = make_lod_slider(TTRC("Max LOD"));
	textures_max_lod_slider->connect(SCENE_NAME(value_changed), member_callable(this, &Entity3DEditor::_textures_max_lod_changed), CONNECT_DEFERRED);
	content->add_child(textures_max_lod_slider);

	textures_min_lod_slider = make_lod_slider(TTRC("Min LOD"));
	textures_min_lod_slider->connect(SCENE_NAME(value_changed), member_callable(this, &Entity3DEditor::_textures_min_lod_changed), CONNECT_DEFERRED);
	content->add_child(textures_min_lod_slider);

	VBoxContainer *budget_box = heap_new(VBoxContainer);
	budget_box->set_h_size_flags(SIZE_EXPAND_FILL);

	textures_budget_enable = heap_new(CheckBox);
	textures_budget_enable->set_text(TTRC("Limit Maximum Texture Memory Budget"));
	textures_budget_enable->set_h_size_flags(SIZE_EXPAND_FILL);
	textures_budget_enable->connect(SCENE_NAME(toggled), member_callable(this, &Entity3DEditor::_textures_budget_toggled), CONNECT_DEFERRED);
	budget_box->add_child(textures_budget_enable);

	textures_budget_slider = heap_new(EditorSpinSlider);
	textures_budget_slider->set_h_size_flags(SIZE_EXPAND_FILL);
	textures_budget_slider->set_min(0);
	textures_budget_slider->set_max(8192); // 8 GB.
	textures_budget_slider->set_label(TTRC("Memory Budget:"));
	textures_budget_slider->set_step(1);
	textures_budget_slider->set_suffix(" MiB");
	textures_budget_slider->set_tooltip_text(TTRC("0 sizes the budget from this computer's memory."));
	textures_budget_slider->connect(SCENE_NAME(value_changed), member_callable(this, &Entity3DEditor::_textures_budget_changed), CONNECT_DEFERRED);
	budget_box->add_child(textures_budget_slider);
	content->add_margin_child(TTRC("Memory Budget:"), budget_box);

	Button *save_button = heap_new(Button);
	save_button->set_text(TTRC("Save to Project Settings"));
	save_button->set_anchors_preset(LayoutPreset::PRESET_CENTER_RIGHT);
	save_button->connect(SCENE_NAME(pressed), member_callable(this, &Entity3DEditor::_textures_save_pressed), CONNECT_DEFERRED);
	content->add_child(save_button);

	// The button hides itself when the project does not stream textures.
	_textures_button_update_state();
	// The sliders start from the project settings, and the streamer follows them.
	_textures_load_settings();
	_textures_apply_settings();
}

void Entity3DEditor::_textures_button_pressed() {
	if (textures_button->is_disabled()) {
		return;
	}

	Vector2 below_button = textures_button->get_screen_position();
	below_button.y += textures_button->get_size().y;
	textures_popup->set_position(below_button);
	textures_popup->reset_size();
	textures_popup->popup();
}

void Entity3DEditor::_textures_button_update_state() {
	if (GET_PROJECT_SETTING("rendering/textures/streaming/enabled")) {
		return;
	}
	textures_popup->hide();
	textures_button_separator->hide();
	textures_button->hide();
}

void Entity3DEditor::_mark_texture_preset(int in_preset) {
	for (int i = 0; i < EntityPanelRules::TEXTURE_PRESET_COUNT; i++) {
		textures_presets[i]->set_pressed(i == in_preset);
	}
}

void Entity3DEditor::_textures_preset_pressed(int in_preset) {
	EntityPanelRules::LodRange range;
	const bool known = EntityPanelRules::find_texture_preset_lods(in_preset, range);

	_mark_texture_preset(known ? in_preset : -1);
	if (known) {
		textures_min_lod_slider->set_value(range.min_lod);
		textures_max_lod_slider->set_value(range.max_lod);
	}
}

// The two sliders keep the minimum from passing the maximum. Moving one past the other pulls the other along.
void Entity3DEditor::_textures_max_lod_changed(float in_value) {
	if (in_value < textures_min_lod_slider->get_value()) {
		textures_min_lod_slider->set_value(in_value);
	}
	_textures_apply_settings();
}

void Entity3DEditor::_textures_min_lod_changed(float in_value) {
	if (in_value > textures_max_lod_slider->get_value()) {
		textures_max_lod_slider->set_value(in_value);
	}
	_textures_apply_settings();
}

void Entity3DEditor::_textures_budget_toggled(bool in_enabled) {
	textures_budget_slider->set_read_only(!in_enabled);
	_textures_apply_settings();
}

void Entity3DEditor::_textures_budget_changed(float in_value) {
	_textures_apply_settings();
}

void Entity3DEditor::_textures_save_pressed() {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set_setting("rendering/textures/streaming/min_lod", int(textures_min_lod_slider->get_value()));
	settings->set_setting("rendering/textures/streaming/max_lod", int(textures_max_lod_slider->get_value()));
	settings->set_setting("rendering/textures/streaming/memory_budget_mb", int(textures_budget_slider->get_value()));
	settings->set_setting("rendering/textures/streaming/memory_budget_enabled", textures_budget_enable->is_pressed());
	settings->save();
	textures_popup->hide();
}

void Entity3DEditor::_textures_load_settings() {
	const int min_lod = GET_PROJECT_SETTING("rendering/textures/streaming/min_lod");
	const int max_lod = GET_PROJECT_SETTING("rendering/textures/streaming/max_lod");

	textures_max_lod_slider->set_value(max_lod);
	textures_min_lod_slider->set_value(min_lod);
	textures_budget_slider->set_value(int(GET_PROJECT_SETTING("rendering/textures/streaming/memory_budget_mb")));
	textures_budget_enable->set_pressed(GET_PROJECT_SETTING("rendering/textures/streaming/memory_budget_enabled"));

	// A level outside the range of the other slider pulls that slider along, as it does when the user drags.
	_textures_max_lod_changed(textures_max_lod_slider->get_value());
	_textures_min_lod_changed(textures_min_lod_slider->get_value());
	// The budget has no partner. It only has to reach the streamer.
	_textures_budget_changed(textures_budget_slider->get_value());

	_mark_texture_preset(EntityPanelRules::find_texture_preset(min_lod, max_lod));
}

void Entity3DEditor::_textures_apply_settings() {
	TextureStreaming *streaming = TextureStreaming::get_singleton();
	streaming->set_min_lod_override(int(textures_min_lod_slider->get_value()));
	streaming->set_max_lod_override(int(textures_max_lod_slider->get_value()));
	const int budget_mb = textures_budget_slider->get_value();
	// A slider at 0 sets no override, so the project's own budget stays in charge.
	const uint32_t enabled_budget = budget_mb > 0 ? uint32_t(budget_mb) : UINT32_MAX;
	streaming->set_memory_budget_mb_override(textures_budget_enable->is_pressed() ? enabled_budget : 0);
}

#endif // MODULE_TEXTURE_STREAMING_ENABLED
