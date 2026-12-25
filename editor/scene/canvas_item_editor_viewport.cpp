/**************************************************************************/
/*  canvas_item_editor_viewport.cpp                                       */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_editor_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/gradient.h"
#include "scene/stage/viewport.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/rich_text_label.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Node types a dropped texture can become. The first one is the default.
constexpr const char *TEXTURE_NODE_TYPES[] = {
	// Planar nodes.
	"Sprite2D",
	"PointLight2D",
	"CPUParticles2D",
	"GPUParticles2D",
	"Polygon2D",
	"TouchScreenButton",
	// Controls.
	"TextureRect",
	"TextureButton",
	"NinePatchRect",
};

// Until real data arrives the history reads as 120 FPS, so the first averages stay sensible.
constexpr double INITIAL_FRAME_TIME_MS = 8.333333;

// Frame times at or above this many milliseconds paint fully red.
constexpr double SLOWEST_FRAME_MS = 30.0;

template <class Visit>
void for_each_check_box(const Ref<ButtonGroup> &in_group, Visit &&in_visit) {
	List<BaseButton *> buttons;
	in_group->get_buttons(&buttons);
	for (BaseButton *button : buttons) {
		in_visit(Object::cast_to<CheckBox>(button));
	}
}

// Text on the dark info panels must not follow the light theme.
void use_dark_background_colors(Control *io_control) {
	struct ColorSlot {
		const char *slot;
		const char *source;
	};
	static constexpr ColorSlot SLOTS[] = {
		{ "font_color", "font_dark_background_color" },
		{ "font_hover_color", "font_dark_background_hover_color" },
		{ "font_focus_color", "font_dark_background_focus_color" },
		{ "font_pressed_color", "font_dark_background_pressed_color" },
		{ "font_hover_pressed_color", "font_dark_background_hover_pressed_color" },
	};
	io_control->begin_bulk_theme_override();
	for (const ColorSlot &entry : SLOTS) {
		io_control->add_theme_color_override(entry.slot, io_control->get_theme_color(entry.source, EditorStringName(Editor)));
	}
	io_control->end_bulk_theme_override();
}

void show_load(Label *io_label, const String &in_text, const Ref<Gradient> &in_gradient, double in_offset) {
	io_label->set_text(in_text);
	io_label->add_theme_color_override(SCENE_NAME(font_color), in_gradient->get_color_at_offset(in_offset));
}

} // namespace

void CanvasItemEditorViewport::_on_mouse_exit() {
	if (!texture_node_type_selector->is_visible() && preview_node->get_parent()) {
		_remove_preview();
	}
}

void CanvasItemEditorViewport::_on_select_texture_node_type(Object *selected) {
	const String type = Object::cast_to<CheckBox>(selected)->get_text();
	texture_node_type_selector->set_title(vformat(TTR("Add %s"), type));
	tooltip_panel->set_text(vformat(TTR("Adding %s..."), type));
}

void CanvasItemEditorViewport::_on_change_type_confirmed() {
	BaseButton *pressed = button_group->get_pressed_button();
	if (!pressed) {
		return;
	}
	default_texture_node_type = Object::cast_to<CheckBox>(pressed)->get_text();
	_perform_drop_data();
	texture_node_type_selector->hide();
}

void CanvasItemEditorViewport::_show_texture_node_type_selector() {
	_remove_preview();
	for_each_check_box(button_group, [this](CheckBox *io_check) {
		io_check->set_pressed(io_check->get_text() == default_texture_node_type);
	});
	texture_node_type_selector->set_title(vformat(TTR("Add %s"), default_texture_node_type));
	texture_node_type_selector->popup_centered();
}

bool CanvasItemEditorViewport::_is_any_texture_selected() const {
	for (const String &file : selected_files) {
		if (ClassRegistry::is_parent_class(ResourceLoader::get_resource_type(file), CACHED_NAME("Texture2D"))) {
			return true;
		}
	}
	return false;
}

void CanvasItemEditorViewport::set_hint_label(const String &in_title, const String &in_description) const {
	if (in_title.is_empty() && in_description.is_empty()) {
		tooltip_panel->hide();
		return;
	}
	const String accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)).to_html(false);
	tooltip_panel->set_text(vformat("[font_size=%s][b][color=%s]%s[/color][/b][/font_size]\n%s", get_theme_default_font_size() + 2, accent, in_title, in_description));
	tooltip_panel->show();
}

void CanvasItemEditorViewport::set_show_information(bool in_enable) {
	show_information = in_enable;
	set_frame_enabled(show_information || show_frame_time);
	info_panel->set_visible(show_information);
}

bool CanvasItemEditorViewport::is_showing_information() const {
	return show_information;
}

void CanvasItemEditorViewport::set_show_frame_time(bool in_enable) {
	show_frame_time = in_enable;
	set_frame_enabled(show_information || show_frame_time);
	if (!show_frame_time) {
		frame_time_panel->hide();
		return;
	}

	frame_time_panel->show();
	RS::get_singleton()->viewport_set_measure_render_time(EditorNode::get_singleton()->get_scene_root()->get_viewport_rid(), true);
	for (int i = 0; i < FRAME_TIME_HISTORY; i++) {
		cpu_time_history[i] = INITIAL_FRAME_TIME_MS;
		gpu_time_history[i] = INITIAL_FRAME_TIME_MS;
	}
	cpu_time_history_index = 0;
	gpu_time_history_index = 0;
}

bool CanvasItemEditorViewport::is_showing_frame_time() const {
	return show_frame_time;
}

void CanvasItemEditorViewport::_update_theme() {
	for_each_check_box(button_group, [this](CheckBox *io_check) {
		io_check->set_button_icon(get_editor_theme_icon(io_check->get_text()));
	});

	const Ref<StyleBox> &panel_style = EditorNode::get_singleton()->get_gui_base()->get_theme_stylebox(CACHED_NAME("Information3dViewport"), EditorStringName(EditorStyles));
	tooltip_panel->add_theme_style_override(CoreStringName(normal), panel_style);
	info_panel->add_theme_style_override(SCENE_NAME(panel), panel_style);
	frame_time_panel->add_theme_style_override(SCENE_NAME(panel), panel_style);
	use_dark_background_colors(info_label);

	frame_time_gradient->set_color(0, get_theme_color(CACHED_NAME("success_color_dark_background"), EditorStringName(Editor)));
	frame_time_gradient->set_color(1, get_theme_color(CACHED_NAME("warning_color_dark_background"), EditorStringName(Editor)));
	frame_time_gradient->set_color(2, get_theme_color(CACHED_NAME("error_color_dark_background"), EditorStringName(Editor)));

	// Numbers change fast, so the panel keeps the width of the widest reading, 999.99 ms in the
	// current language, to stop it from jumping around.
	const Ref<Font> font = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts));
	const float widest = font->get_string_size(vformat(TTR("GPU Time: %s ms"), 999.99)).x;
	frame_time_panel->set_custom_minimum_size(Size2(widest, 0) * EDSCALE);
	frame_time_vbox->add_theme_constant_override("separation", Math::round(-1 * EDSCALE));
}

void CanvasItemEditorViewport::_update_info_text() {
	Viewport *scene_view = EditorNode::get_singleton()->get_scene_root();
	const auto canvas_count = [scene_view](Viewport::RenderInfo in_info) {
		return scene_view->get_render_info(Viewport::RENDER_INFO_TYPE_CANVAS, in_info);
	};
	const String size_text = vformat(U"%d × %d", get_size().x, get_size().y);
	const double megapixels = get_size().x * get_size().y * 0.000001;

	String text = vformat(TTR("Size: %s (%.1fMP)"), size_text, megapixels) + "\n\n";
	text += vformat(TTR("Objects: %d"), canvas_count(Viewport::RENDER_INFO_OBJECTS_IN_FRAME)) + "\n";
	text += vformat(TTR("Primitives: %d"), canvas_count(Viewport::RENDER_INFO_PRIMITIVES_IN_FRAME)) + "\n";
	text += vformat(TTR("Draw Calls: %d"), canvas_count(Viewport::RENDER_INFO_DRAW_CALLS_IN_FRAME));
	info_label->set_text(text);
}

void CanvasItemEditorViewport::_update_frame_time() {
	const RID view_rid = EditorNode::get_singleton()->get_scene_root()->get_viewport_rid();
	RenderingSystem *rendering = RS::get_singleton();

	const double cpu_mean = CanvasItemEditorRules::push_and_average(cpu_time_history, FRAME_TIME_HISTORY, cpu_time_history_index, rendering->viewport_get_measured_render_time_cpu(view_rid));
	const double gpu_mean = CanvasItemEditorRules::push_and_average(gpu_time_history, FRAME_TIME_HISTORY, gpu_time_history_index, rendering->viewport_get_measured_render_time_gpu(view_rid));
	// Readings under 0.01 ms are noise. The floor also keeps the FPS division finite and caps the
	// reported rate at 100000.
	const double cpu_time = MAX(0.01, cpu_mean);
	const double gpu_time = MAX(0.01, gpu_mean);
	const double fps = 1000.0 / gpu_time;

	// Green is fast, yellow is the middle point and red is slow. The middle is 15 ms, or 60 FPS.
	show_load(cpu_time_label, vformat(TTR("CPU Time: %s ms"), rtos(cpu_time).pad_decimals(2)), frame_time_gradient, Math::remap(cpu_time, 0, SLOWEST_FRAME_MS, 0, 1));
	show_load(gpu_time_label, vformat(TTR("GPU Time: %s ms"), rtos(gpu_time).pad_decimals(2)), frame_time_gradient, Math::remap(gpu_time, 0, SLOWEST_FRAME_MS, 0, 1));
	show_load(fps_label, vformat(TTR("FPS: %d"), fps), frame_time_gradient, Math::remap(fps, 110, 10, 0, 1));
}

void CanvasItemEditorViewport::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_update_theme();
			connect(SCENE_NAME(mouse_exited), member_callable(this, &CanvasItemEditorViewport::_on_mouse_exit));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			disconnect(SCENE_NAME(mouse_exited), member_callable(this, &CanvasItemEditorViewport::_on_mouse_exit));
		} break;

		case NOTIFICATION_DRAG_END: {
			_remove_preview();
		} break;

		case NOTIFICATION_FRAME: {
			if (show_information) {
				_update_info_text();
			}
			if (show_frame_time) {
				_update_frame_time();
			}
		} break;
	}
}

void CanvasItemEditorViewport::_build_type_selector() {
	for (const char *type : TEXTURE_NODE_TYPES) {
		texture_node_types.push_back(type);
	}
	default_texture_node_type = TEXTURE_NODE_TYPES[0];

	texture_node_type_selector = heap_new(AcceptDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(texture_node_type_selector);
	texture_node_type_selector->connect(SCENE_NAME(confirmed), member_callable(this, &CanvasItemEditorViewport::_on_change_type_confirmed));
	texture_node_type_selector->connect("canceled", member_callable(this, &CanvasItemEditorViewport::_remove_preview));

	VBoxContainer *content = heap_new(VBoxContainer);
	texture_node_type_selector->add_child(content);
	content->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	content->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	content->set_custom_minimum_size(Size2(240, 260) * EDSCALE);

	VBoxContainer *choices = heap_new(VBoxContainer);
	content->add_child(choices);
	choices->set_h_size_flags(SIZE_EXPAND_FILL);

	button_group.instantiate();
	for (const String &type : texture_node_types) {
		CheckBox *check = heap_new(CheckBox);
		check->set_text(type);
		check->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		check->set_button_group(button_group);
		choices->add_child(check);
		check->connect("button_down", member_callable(this, &CanvasItemEditorViewport::_on_select_texture_node_type).bind(check));
	}
}

void CanvasItemEditorViewport::_build_tooltip_panel() {
	tooltip_panel = heap_new(RichTextLabel);
	canvas_item_editor->get_controls_container()->add_child(tooltip_panel);
	tooltip_panel->hide();
	tooltip_panel->set_h_grow_direction(GROW_DIRECTION_BEGIN);
	tooltip_panel->set_v_grow_direction(GROW_DIRECTION_BEGIN);
	tooltip_panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	tooltip_panel->set_focus_mode(FOCUS_ACCESSIBILITY);
	tooltip_panel->set_use_bbcode(true);
	tooltip_panel->set_fit_content(true);
	tooltip_panel->set_scroll_active(false);
	tooltip_panel->set_tab_size(0);
	tooltip_panel->set_autowrap_mode(TextSystem::AUTOWRAP_OFF);
	tooltip_panel->set_anchors_and_offsets_preset(LayoutPreset::PRESET_TOP_LEFT);
	tooltip_panel->add_theme_color_override(SCENE_NAME(font_color), Color(0.8f, 0.8f, 0.8f, 1));
	tooltip_panel->add_theme_constant_override("paragraph_separation", 4);
}

void CanvasItemEditorViewport::_build_info_panel() {
	info_panel = heap_new(PanelContainer);
	// A 80 by 80 box that hugs the bottom right corner, 10 pixels in.
	info_panel->set_anchor_and_offset(SIDE_LEFT, ANCHOR_END, -90 * EDSCALE);
	info_panel->set_anchor_and_offset(SIDE_TOP, ANCHOR_END, -90 * EDSCALE);
	info_panel->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, -10 * EDSCALE);
	info_panel->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, -10 * EDSCALE);
	info_panel->set_h_grow_direction(GROW_DIRECTION_BEGIN);
	info_panel->set_v_grow_direction(GROW_DIRECTION_BEGIN);
	info_panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	canvas_item_editor->get_info_panel_container()->add_child(info_panel);
	info_panel->hide();

	info_label = heap_new(Label);
	info_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	info_panel->add_child(info_label);
}

void CanvasItemEditorViewport::_build_frame_time_panel() {
	frame_time_gradient = heap_new(Gradient);
	// The theme fills in the colors of the gradient.
	frame_time_gradient->add_point(0.5, Color());

	frame_time_panel = heap_new(PanelContainer);
	frame_time_panel->set_mouse_filter(MOUSE_FILTER_IGNORE);
	canvas_item_editor->get_frame_time_panel_container()->add_child(frame_time_panel);
	frame_time_panel->hide();

	frame_time_vbox = heap_new(VBoxContainer);
	frame_time_panel->add_child(frame_time_vbox);

	// One label per reading, so each can take its own color.
	for (Label **label : { &cpu_time_label, &gpu_time_label, &fps_label }) {
		*label = heap_new(Label);
		frame_time_vbox->add_child(*label);
	}
}

CanvasItemEditorViewport::CanvasItemEditorViewport(CanvasItemEditor *in_canvas_item_editor) {
	canvas_item_editor = in_canvas_item_editor;
	preview_node = heap_new(Control);

	accept = heap_new(AcceptDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(accept);

	_build_type_selector();
	_build_tooltip_panel();
	_build_info_panel();
	_build_frame_time_panel();

	RS::get_singleton()->canvas_set_disable_scale(true);
}

CanvasItemEditorViewport::~CanvasItemEditorViewport() {
	heap_delete(preview_node);
}
