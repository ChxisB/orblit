/**************************************************************************/
/*  shader_text_preview.h                                                 */

#pragma once

#include "scene/ui/box_container.h"

class Button;
class CodeEdit;
class Environment;
class Label;
class MarginContainer;
class MaterialEditor;
class PanelContainer;
class ScrollContainer;
class ShaderMaterial;
class StyleBoxFlat;
class TextureRect;

// The live preview of the value assigned on one line of a shader.
class TextShaderPreview : public VBoxContainer {
	ORBLIT_CLASS(TextShaderPreview, VBoxContainer);

public:
	static constexpr int BUTTON_SIZE = 32;

private:
	PanelContainer *panel = nullptr;
	Ref<StyleBoxFlat> panel_style;
	Control *surface_hover = nullptr;
	Button *goto_button = nullptr;
	Button *delete_button = nullptr;
	MarginContainer *surface_container = nullptr;
	MaterialEditor *surface = nullptr;
	Ref<ShaderMaterial> shader_material;
	Ref<Environment> env;
	MarginContainer *error_container = nullptr;
	TextureRect *error_icon = nullptr;
	Label *error_label = nullptr;

	int line = -1;
	bool in_comment = false;
	bool hovered = false;

	void _build_buttons();
	Button *_add_button(float anchor, const StringName &signal);
	void _build_surface();
	void _build_error_view();
	void _watch_hover(Control *control);

	void _update_theme();
	void _set_hovered(bool value);
	void _relay(const StringName &signal);
	void _show_error(const String &message);
	void _apply_source_parameters();
	[[nodiscard]] Ref<ShaderMaterial> _get_source_material() const;

protected:
	static void register_members();
	void _notification(int what);

public:
	void set_shader_code(const String &code, int new_line, bool new_in_comment);
	void show_shader_compile_error();
	void recompile(const String &code);
	void sync_shader_parameters();
	void update_panel_color(const Color &color);
	[[nodiscard]] PanelContainer *get_panel_container() const { return panel; }
	[[nodiscard]] Control *get_hover_control() const { return surface_hover; }
	[[nodiscard]] bool is_hovered() const { return hovered; }

	TextShaderPreview();
};

// Draws the bands that join each previewed line to its preview.
class TextShaderPreviewLineLayer : public Control {
	ORBLIT_CLASS(TextShaderPreviewLineLayer, Control);

	Color line_color;
	const HashMap<int, TextShaderPreview *> *previews = nullptr;
	ScrollContainer *scroll_container = nullptr;
	CodeEdit *code_editor = nullptr;

	void _draw_links();
	void _draw_link(const Control *panel, int line_bottom_y, int gutter_width, const Color &color);
	[[nodiscard]] int _get_gutter_width() const;

protected:
	void _notification(int what);

public:
	TextShaderPreviewLineLayer(const HashMap<int, TextShaderPreview *> &shown, CodeEdit *editor, ScrollContainer *scroll);
};
