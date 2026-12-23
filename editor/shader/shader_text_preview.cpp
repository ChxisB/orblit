/**************************************************************************/
/*  shader_text_preview.cpp                                               */

#include "shader_text_preview.h"

#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/shader/shader_preview_source.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "scene/resources/style_box_flat.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/ui/button.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/label.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

namespace {

// As tall as it is wide, so the rendered preview stays square.
class SquareMarginContainer final : public MarginContainer {
public:
	Size2 get_minimum_size() const override {
		const Size2 content = MarginContainer::get_minimum_size();
		return Size2(content.x, MAX(get_size().x, content.y));
	}
};

// One sorted entry per uniform, so two shaders can be compared whatever their declaration order.
Vector<String> uniform_keys(const Ref<ShaderMaterial> &material) {
	Vector<String> keys;
	if (material->get_shader().is_null()) {
		return keys;
	}
	List<PropertyInfo> uniforms;
	material->get_shader()->get_shader_uniform_list(&uniforms);
	for (const PropertyInfo &uniform : uniforms) {
		keys.push_back(uniform.name + itos(uniform.type));
	}
	keys.sort();
	return keys;
}

void set_margins(Control *control, int margin) {
	for (const char *side : { "margin_left", "margin_right", "margin_top", "margin_bottom" }) {
		control->add_theme_constant_override(side, margin);
	}
}

} // namespace

TextShaderPreview::TextShaderPreview() {
	env.instantiate();
	Ref<Sky> sky = heap_new(Sky);
	env->set_sky(sky);
	env->set_background(Environment::BG_COLOR);
	env->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
	env->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);
	shader_material.instantiate();
	panel_style.instantiate();

	panel = heap_new(PanelContainer);
	panel->set_custom_minimum_size(Size2(120, BUTTON_SIZE * 3) * EDSCALE); // Three buttons tall.
	_watch_hover(panel);
	add_child(panel);

	// The order of these three is the draw order inside the panel.
	_build_buttons();
	_build_surface();
	_build_error_view();
}

void TextShaderPreview::_watch_hover(Control *control) {
	control->connect(SCENE_NAME(mouse_entered), member_callable(this, &TextShaderPreview::_set_hovered).bind(true));
	control->connect(SCENE_NAME(mouse_exited), member_callable(this, &TextShaderPreview::_set_hovered).bind(false));
}

void TextShaderPreview::_build_buttons() {
	// A container resizes its children. The plain control lets the hover area keep its own size.
	Control *holder = heap_new(Control);
	panel->add_child(holder);

	surface_hover = heap_new(Control);
	surface_hover->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	surface_hover->set_size(Size2(BUTTON_SIZE, 0) * EDSCALE);
	_watch_hover(surface_hover);
	holder->add_child(surface_hover);

	delete_button = _add_button(0.0, "remove_btn_pressed");
	goto_button = _add_button(0.5, "goto_btn_pressed");
}

// A square button on the right edge. An anchor of 0 puts it at the top and 0.5 in the middle.
Button *TextShaderPreview::_add_button(float anchor, const StringName &signal) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation("FlatMenuButton");
	button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	button->set_custom_minimum_size(Size2(BUTTON_SIZE, BUTTON_SIZE) * EDSCALE);
	button->set_anchor_and_offset(SIDE_LEFT, 1.0, -BUTTON_SIZE * EDSCALE);
	button->set_anchor_and_offset(SIDE_TOP, anchor, -anchor * BUTTON_SIZE * EDSCALE);
	button->set_anchor_and_offset(SIDE_RIGHT, 1.0, 0);
	button->set_anchor_and_offset(SIDE_BOTTOM, anchor, (1 - anchor) * BUTTON_SIZE * EDSCALE);
	button->connect(SCENE_NAME(pressed), member_callable(this, &TextShaderPreview::_relay).bind(signal));
	button->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	button->hide();
	surface_hover->add_child(button);
	return button;
}

void TextShaderPreview::_build_surface() {
	surface_container = heap_new(SquareMarginContainer);
	surface_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	panel->add_child(surface_container);

	surface = heap_new(MaterialEditor);
	surface->set_mouse_filter(Control::MOUSE_FILTER_PASS);
	surface->set_autohide_buttons(true);
	surface_container->add_child(surface);
}

void TextShaderPreview::_build_error_view() {
	error_container = heap_new(MarginContainer);
	error_container->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	panel->add_child(error_container);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	error_container->add_child(column);

	error_icon = heap_new(TextureRect);
	error_icon->set_stretch_mode(TextureRect::STRETCH_KEEP);
	column->add_child(error_icon);

	error_label = heap_new(Label);
	error_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	error_label->set_v_size_flags(SIZE_EXPAND_FILL);
	error_label->add_theme_constant_override("line_spacing", 0);
	column->add_child(error_label);
}

void TextShaderPreview::_notification(int what) {
	if (what == NOTIFICATION_THEME_CHANGED) {
		_update_theme();
	}
}

void TextShaderPreview::_update_theme() {
	panel->add_theme_style_override(SCENE_NAME(panel), panel_style);

	error_icon->set_texture(get_editor_theme_icon(CACHED_NAME("Error")));
	Ref<StyleBoxEmpty> no_margins;
	no_margins.instantiate();
	no_margins->set_content_margin_all(0);
	error_label->add_theme_style_override(CoreStringName(normal), no_margins);
	error_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));

	delete_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiClose")));
	goto_button->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	goto_button->add_theme_font_size_override(SCENE_NAME(font_size), Math::round(12 * EDSCALE));

	// The buttons sit flush in a corner, so their highlights have square corners.
	for (const char *state : { "hover", "pressed", "hover_pressed" }) {
		Ref<StyleBoxFlat> square = get_theme_stylebox(state, "FlatMenuButton")->duplicate();
		square->set_corner_radius_all(0);
		delete_button->add_theme_style_override(state, square);
		goto_button->add_theme_style_override(state, square);
	}

	set_margins(surface_container, 0);
	set_margins(error_container, 12 * EDSCALE);
}

void TextShaderPreview::register_members() {
	ADD_SIGNAL(MethodInfo("goto_btn_pressed"));
	ADD_SIGNAL(MethodInfo("remove_btn_pressed"));
}

void TextShaderPreview::_relay(const StringName &signal) {
	emit_signal(signal);
}

void TextShaderPreview::_set_hovered(bool value) {
	hovered = value;
	delete_button->set_visible(value);
	goto_button->set_visible(value);
	if (value) {
		DisplaySystem::get_singleton()->cursor_set_shape(DisplaySystemEnums::CURSOR_ARROW); // MaterialEditor sets no cursor.
	}
}

void TextShaderPreview::_show_error(const String &message) {
	surface->edit(Ref<Material>(), env);
	error_label->set_text(message);
	surface_container->hide();
	error_container->show();
}

void TextShaderPreview::show_shader_compile_error() {
	_show_error(TTRC("Shader must be compiled correctly."));
}

void TextShaderPreview::recompile(const String &code) {
	set_shader_code(code, line, in_comment);
}

void TextShaderPreview::set_shader_code(const String &code, int new_line, bool new_in_comment) {
	line = new_line;
	in_comment = new_in_comment;
	goto_button->set_text(itos(line + 1));

	const ShaderPreviewSource::Result preview = ShaderPreviewSource::build(code, line, in_comment);
	if (!preview.error.is_empty()) {
		_show_error(preview.error);
		return;
	}

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(preview.code);
	shader_material->set_shader(shader);
	_apply_source_parameters();

	error_container->hide();
	surface_container->show();
	surface->edit(shader_material.ptr(), env);
	surface->show(); // A failed compile may have hidden it.
}

// The material of the inspected node with the same uniforms, whose values the preview borrows.
Ref<ShaderMaterial> TextShaderPreview::_get_source_material() const {
	const Object *object = InspectorDock::get_inspector_singleton()->get_edited_object();
	Vector<Ref<Material>> candidates;
	if (const CanvasItem *item = Object::cast_to<CanvasItem>(object)) {
		candidates.push_back(item->get_material());
	} else if (const GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(object)) {
		candidates.push_back(geometry->get_material_overlay());
		candidates.push_back(geometry->get_material_override());
		const MeshInstance3D *mesh_instance = Object::cast_to<MeshInstance3D>(object);
		if (mesh_instance && mesh_instance->get_mesh().is_valid()) {
			for (int i = 0; i < mesh_instance->get_mesh()->get_surface_count(); i++) {
				candidates.push_back(mesh_instance->get_surface_override_material(i));
			}
		}
	}

	const Vector<String> wanted = uniform_keys(shader_material);
	for (const Ref<Material> &candidate : candidates) {
		const Ref<ShaderMaterial> material = candidate;
		if (material.is_valid() && uniform_keys(material) == wanted) {
			return material;
		}
	}
	return Ref<ShaderMaterial>();
}

// Copies the source values, or clears them all when there is no matching source.
void TextShaderPreview::_apply_source_parameters() {
	const Ref<ShaderMaterial> source = _get_source_material();
	List<PropertyInfo> uniforms;
	shader_material->get_shader()->get_shader_uniform_list(&uniforms);
	for (const PropertyInfo &uniform : uniforms) {
		shader_material->set_shader_parameter(uniform.name, source.is_valid() ? source->get_shader_parameter(uniform.name) : Variant());
	}
}

void TextShaderPreview::sync_shader_parameters() {
	if (shader_material->get_shader().is_valid()) {
		_apply_source_parameters();
	}
}

void TextShaderPreview::update_panel_color(const Color &color) {
	panel_style->set_bg_color(color);
}

TextShaderPreviewLineLayer::TextShaderPreviewLineLayer(const HashMap<int, TextShaderPreview *> &shown, CodeEdit *editor, ScrollContainer *scroll) {
	previews = &shown;
	code_editor = editor;
	scroll_container = scroll;
	set_as_top_level(true);
	code_editor->connect("caret_changed", member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
}

void TextShaderPreviewLineLayer::_notification(int what) {
	switch (what) {
		case NOTIFICATION_THEME_CHANGED: {
			line_color = Color(EditorNode::get_singleton()->get_editor_theme()->get_color(SCENE_NAME(font_color), EditorStringName(Editor)), 0.7);
		} break;
		case NOTIFICATION_DRAW: {
			_draw_links();
		} break;
	}
}

int TextShaderPreviewLineLayer::_get_gutter_width() const {
	int width = code_editor->get_line_start_margin();
	for (int i = 0; i < code_editor->get_gutter_count() - 1; i++) {
		if (code_editor->is_gutter_drawn(i)) {
			width += code_editor->get_gutter_width(i);
		}
	}
	return width;
}

void TextShaderPreviewLineLayer::_draw_links() {
	// A top level item needs its clip area set by hand to the part the bands can cover.
	const Rect2i area = scroll_container->get_global_rect();
	RS::get_singleton()->canvas_item_set_custom_rect(get_canvas_item(), true,
			Rect2(get_global_transform().affine_inverse().xform(Vector2(area.position)), area.size + Vector2(code_editor->get_total_gutter_width(), 0)));
	RS::get_singleton()->canvas_item_set_clip(get_canvas_item(), true);

	const int gutter_width = _get_gutter_width();
	const int caret_line = code_editor->get_caret_line();
	int index = 0;
	for (const KeyValue<int, TextShaderPreview *> &entry : *previews) {
		const float stripe = ++index % 2 == 0 ? 0.1 : 0.05;
		const float emphasis = entry.value->is_hovered() ? 0.15 : stripe;
		const Color color = Color(line_color, entry.key == caret_line ? 0.2f : emphasis);
		entry.value->update_panel_color(color);

		const Point2i line_position = code_editor->get_pos_at_line_column(entry.key, 0);
		if (line_position.x == -1) {
			continue;
		}
		_draw_link(entry.value->get_panel_container(), line_position.y, gutter_width, color);
	}
}

// From the right edge of the preview to the line, then on across the gutters.
void TextShaderPreviewLineLayer::_draw_link(const Control *panel, int line_bottom_y, int gutter_width, const Color &color) {
	const Point2 bottom_right = panel->get_global_position() + panel->get_size();
	const Point2 top_right = bottom_right - Point2(0, panel->get_size().y);
	const Point2 line_bottom = code_editor->get_global_position() + Point2(0, line_bottom_y);
	const Point2 line_top = line_bottom - Point2(0, code_editor->get_line_height());
	const Point2 across(gutter_width, 0);
	draw_colored_polygon({ top_right, line_top, line_top + across, line_bottom + across, line_bottom, bottom_right }, color);
}
