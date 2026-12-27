/**************************************************************************/
/*  editor_theme_manager.h                                                */

#pragma once

#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_theme.h"

class StyleBoxFlat;
class StyleBoxLine;
class StyleBoxTexture;

// The interface settings a theme is generated from, after presets are applied.
struct EditorThemeSettings {
	// Contrast colors never get less contrast than this.
	static constexpr float default_contrast = 0.3;

	String style, preset, spacing_preset;
	// Set when the preset is one of our palettes. It then fixes the surface, button and text tones.
	const EditorPalette *palette = nullptr;
	Color base_color, accent_color;
	float contrast = 1.0;
	float icon_saturation = 1.0;

	bool draw_extra_borders = false;
	int draw_relationship_lines = 0;
	float relationship_line_opacity = 1.0;
	int corner_radius = 3;
	int thumb_size = 16;
	bool enable_touch_optimizations = false;
	float gizmo_handle_scale = 1.0;
	float subresource_hue_tint = 0.0;
	float dragging_hover_wait_msec = 0;
	int max_sticky_tree_items = 5;

	bool dark_theme = false;
	bool dark_icon_and_font = false;
};

// Sizes in the theme. Most follow the spacing preset and the editor scale.
struct EditorThemeMetrics {
	int base_spacing = 4;
	int extra_spacing = 0;
	int base_margin = 4, increased_margin = 4, separation_margin = 4;
	int popup_margin = 12, window_border_margin = 8, forced_even_separation = 0;
	int border_width = 0;
	int class_icon_size = 16;
	int inspector_property_height = 28;
	Size2 dialogs_buttons_min_size = Size2(105, 34);
	Vector2 widget_margin;
};

// Colors the style's shared pass works out from the settings.
struct EditorThemeColors {
	Color mono_color, mono_color_font, mono_color_inv;
	Color dark_color_1, dark_color_2, dark_color_3;
	Color contrast_color_1, contrast_color_2;
	Color highlight_color, highlight_disabled_color;
	Color info_color, success_color, warning_color, error_color;
	Color extra_border_color_1, extra_border_color_2;

	Color font_color, font_secondary_color, font_focus_color, font_hover_color;
	Color font_pressed_color, font_hover_pressed_color, font_disabled_color;
	Color font_readonly_color, font_placeholder_color, font_outline_color;
	Color font_dark_background_color, font_dark_background_focus_color, font_dark_background_hover_color;
	Color font_dark_background_pressed_color, font_dark_background_hover_pressed_color;

	Color icon_normal_color, icon_secondary_color, icon_focus_color;
	Color icon_hover_color, icon_pressed_color, icon_disabled_color;

	Color surface_popup_color, surface_lowest_color, surface_lower_color, surface_low_color;
	Color surface_base_color, surface_high_color, surface_higher_color, surface_highest_color;

	Color button_normal_color, button_hover_color, button_pressed_color, button_disabled_color;
	Color button_border_normal_color, button_border_hover_color, button_border_pressed_color;
	Color flat_button_pressed_color, flat_button_hover_pressed_color, flat_button_hover_color;

	Color shadow_color, selection_color, separator_color;
	Color disabled_border_color, disabled_bg_color;
};

// Style boxes the style's shared pass builds for the later passes to reuse.
struct EditorThemeStyles {
	Ref<StyleBoxFlat> base_style, focus_style;
	Ref<StyleBoxEmpty> base_empty_style, base_empty_wide_style;
	Ref<StyleBoxFlat> button_style, button_style_disabled, button_style_focus, button_style_pressed, button_style_hover;
	Ref<StyleBoxFlat> flat_button, flat_button_pressed, flat_button_hover_pressed, flat_button_hover;
	Ref<StyleBoxFlat> popup_style, popup_border_style, popup_panel_style;
	Ref<StyleBoxFlat> window_style, window_complex_style, dialog_style;
	Ref<StyleBoxFlat> panel_container_style, content_panel_style, tree_panel_style, tab_container_style, foreground_panel;
};

class EditorThemeManager {
public:
	enum RelationshipLinesMode {
		RELATIONSHIP_NONE,
		RELATIONSHIP_SELECTED_ONLY,
		RELATIONSHIP_ALL,
	};

	struct ThemeConfiguration : EditorThemeSettings, EditorThemeMetrics, EditorThemeColors, EditorThemeStyles {
		// Reads the interface settings, applies the chosen presets and writes the results back.
		void load();
		[[nodiscard]] uint32_t hash() const;
		// Icons are only regenerated when this changes.
		[[nodiscard]] uint32_t hash_icons() const;

	private:
		void _read_settings();
		void _apply_style_defaults();
		void _apply_color_preset();
		void _apply_spacing_preset();
		void _derive_metrics();
	};

private:
	enum ColorMode {
		AUTO_COLOR,
		DARK_COLOR,
		LIGHT_COLOR,
	};

	static inline int benchmark_run = 0;
	static inline bool outdated_cache = false;
	static inline bool outdated_cache_dirty = true;

	static String get_benchmark_key();

	static Ref<EditorTheme> _create_base_theme(const Ref<EditorTheme> &in_old_theme);
	static void _populate_text_editor_styles(const Ref<EditorTheme> &in_theme, const ThemeConfiguration &in_config);
	static void _populate_visual_shader_styles(const Ref<EditorTheme> &in_theme);
	static void _populate_dock_styles(const Ref<EditorTheme> &in_theme, const ThemeConfiguration &in_config);

	static void _reset_dirty_flag();

public:
	// The Inspector's class cards and header chip with no fill, for the themes to shape.
	static void set_inspector_styles(const Ref<EditorTheme> &in_theme, const Color &in_class_color, const Color &in_changed_color);
	static Ref<StyleBoxFlat> make_flat_stylebox(Color in_color, float in_margin_left = -1, float in_margin_top = -1, float in_margin_right = -1, float in_margin_bottom = -1, int in_corner_width = 0);
	static Ref<StyleBoxEmpty> make_empty_stylebox(float in_margin_left = -1, float in_margin_top = -1, float in_margin_right = -1, float in_margin_bottom = -1);
	static Ref<StyleBoxTexture> make_stylebox(Ref<Texture2D> in_texture, float in_left_arg, float in_top, float in_right_arg, float in_bottom, float in_margin_left = -1, float in_margin_top = -1, float in_margin_right = -1, float in_margin_bottom = -1, bool in_draw_center = true);
	static Ref<StyleBoxLine> make_line_stylebox(Color in_color, int in_thickness = 1, float in_grow_begin = 1, float in_grow_end = 1, bool in_vertical = false);

	static Ref<EditorTheme> generate_theme(const Ref<EditorTheme> &in_old_theme = nullptr);
	static bool is_generated_theme_outdated();
	static void set_theme_outdated();

	static bool is_dark_theme();
	static bool is_dark_icon_and_font();

	static void initialize();
	static void finalize();
};
