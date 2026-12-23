/**************************************************************************/
/*  default_theme.cpp                                                     */

#include "default_theme.h"

#include "core/io/image.h"
#include "scene/resources/dpi_texture.h"
#include "scene/resources/font.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_line.h"
#include "scene/theme/default_theme_icons.gen.h"
#include "scene/theme/theme_db.h"

#include <cstring>
#include <initializer_list>

#ifdef BROTLI_ENABLED
#include "scene/theme/default_font.gen.h"
#endif

namespace DefaultThemeBuild {

// Sizes are written for a scale of 1 and multiplied by the theme scale.
constexpr int base_font_size = 16;
constexpr int base_margin = 4;
constexpr int base_corner_radius = 3;
constexpr int max_corner_segments = 6;

// The built-in fonts only have one weight, so bold and italics are synthesized.
constexpr float synthetic_bold_strength = 1.2;

struct Margins {
	float left;
	float top;
	float right;
	float bottom;
};

constexpr Margins all_sides(float in_size) {
	return { in_size, in_size, in_size, in_size };
}

constexpr Margins horizontal_vertical(float in_horizontal, float in_vertical) {
	return { in_horizontal, in_vertical, in_horizontal, in_vertical };
}

struct Palette {
	Color text = Color(0.875, 0.875, 0.875);
	Color text_low = Color(0.7, 0.7, 0.7);
	Color text_lower = Color(0.65, 0.65, 0.65);
	Color text_hover = Color(0.95, 0.95, 0.95);
	Color text_focus = Color(0.95, 0.95, 0.95);
	Color text_disabled = text * Color(1, 1, 1, 0.5);
	Color text_placeholder = Color(text.r, text.g, text.b, 0.6f);
	Color text_pressed = Color(1, 1, 1);
	Color selection = Color(0.5, 0.5, 0.5);

	Color box_normal = Color(0.1, 0.1, 0.1, 0.6);
	Color box_hover = Color(0.225, 0.225, 0.225, 0.6);
	Color box_hover_selected = Color(1, 1, 1, 0.4);
	Color box_pressed = Color(0, 0, 0, 0.6);
	Color box_disabled = Color(0.1, 0.1, 0.1, 0.3);
	Color box_focus = Color(1, 1, 1, 0.75);
	Color box_popup = Color(0.25, 0.25, 0.25, 1);
	Color box_popup_border = Color(0.175, 0.175, 0.175, 1);
	Color box_popup_hover = Color(0.4, 0.4, 0.4, 1);
	Color box_selected = Color(1, 1, 1, 0.3);
	// Kept dim so the percentage drawn on top stays readable.
	Color box_progress = Color(1, 1, 1, 0.4);
	Color separator = Color(0.5, 0.5, 0.5);

	Color current_line = Color(0.25, 0.25, 0.26, 0.8);
	Color search_result = Color(0.3, 0.3, 0.3);
	Color search_result_border = Color(0.3, 0.3, 0.3, 0.4);
	Color guide = Color(0.7, 0.7, 0.7, 0.25);

	Color black = Color(0, 0, 0);
	Color white = Color(1, 1, 1);
	Color clear = Color(0, 0, 0, 0);
};

template <typename T>
struct ThemeItem {
	const char *name;
	T value;
};

// Writes the items of one control type into a theme, in the order given.
// Item order is observable through the theme's item lists, so tables keep it.
class TypeWriter final {
	Ref<Theme> theme;
	StringName type_name;

public:
	TypeWriter(const Ref<Theme> &in_theme, const char *in_type) :
			theme(in_theme), type_name(in_type) {}

	void styleboxes(std::initializer_list<ThemeItem<Ref<StyleBox>>> in_items) {
		for (const ThemeItem<Ref<StyleBox>> &item : in_items) {
			theme->set_stylebox(item.name, type_name, item.value);
		}
	}

	void icons(std::initializer_list<ThemeItem<Ref<Texture2D>>> in_items) {
		for (const ThemeItem<Ref<Texture2D>> &item : in_items) {
			theme->set_icon(item.name, type_name, item.value);
		}
	}

	void colors(std::initializer_list<ThemeItem<Color>> in_items) {
		for (const ThemeItem<Color> &item : in_items) {
			theme->set_color(item.name, type_name, item.value);
		}
	}

	void constants(std::initializer_list<ThemeItem<int>> in_items) {
		for (const ThemeItem<int> &item : in_items) {
			theme->set_constant(item.name, type_name, item.value);
		}
	}

	void fonts(std::initializer_list<ThemeItem<Ref<Font>>> in_items) {
		for (const ThemeItem<Ref<Font>> &item : in_items) {
			theme->set_font(item.name, type_name, item.value);
		}
	}

	void font_sizes(std::initializer_list<ThemeItem<int>> in_items) {
		for (const ThemeItem<int> &item : in_items) {
			theme->set_font_size(item.name, type_name, item.value);
		}
	}

	// A null font and a size of -1 make the control use the theme's default font.
	void use_default_font() {
		fonts({ { "font", Ref<Font>() } });
		font_sizes({ { "font_size", -1 } });
	}

	// Negative margins let the scroll bars sit at the control's own edge.
	void unset_scrollbar_margins() {
		constants({ { "scrollbar_margin_left", -1 }, { "scrollbar_margin_top", -1 }, { "scrollbar_margin_right", -1 }, { "scrollbar_margin_bottom", -1 } });
	}
};

template <typename T>
Ref<T> copy_of(const Ref<T> &in_resource) {
	Ref<T> copy = in_resource->duplicate();
	return copy;
}

// A stylebox that has no content margin of its own.
Ref<StyleBoxEmpty> bare_empty_box() {
	Ref<StyleBoxEmpty> box;
	box.instantiate();
	return box;
}

Ref<Texture2D> make_blank_icon() {
	Ref<ImageTexture> icon;
	icon.instantiate();
	return icon;
}

Ref<Texture2D> make_white_square_icon() {
	Ref<Image> image = Image::create_empty(2, 2, false, Image::FORMAT_RGBA8);
	image->fill(Color(1, 1, 1, 1));
	return ImageTexture::create_from_image(image);
}

// A bar that runs through the colors of the rainbow, for the hue slider.
Ref<Texture2D> make_hue_icon() {
	constexpr int stop_count = 7;

	PackedFloat32Array offsets;
	offsets.resize(stop_count);
	PackedColorArray colors;
	colors.resize(stop_count);
	for (int i = 0; i < stop_count; i++) {
		const float hue = i / float(stop_count - 1);
		offsets.write[i] = hue;
		colors.write[i] = Color::from_hsv(hue, 1, 1);
	}

	Ref<Gradient> gradient;
	gradient.instantiate();
	gradient->set_offsets(offsets);
	gradient->set_colors(colors);

	Ref<GradientTexture2D> texture;
	texture.instantiate();
	texture->set_width(800);
	texture->set_height(6);
	texture->set_gradient(gradient);
	return texture;
}

struct TabStyles {
	Ref<StyleBoxFlat> selected;
	Ref<StyleBoxFlat> hovered;
	Ref<StyleBoxFlat> unselected;
	Ref<StyleBoxFlat> disabled;
	Ref<StyleBoxFlat> focus;
};

class ThemeBuilder final {
	Ref<Theme> theme;
	DefaultThemeFonts fonts;
	float scale;
	Palette palette;

	Ref<Texture2D> icons[default_theme_icons_count];
	Ref<Texture2D> blank_icon;

	// Instances that many control types point at.
	Ref<StyleBoxFlat> button_normal;
	Ref<StyleBoxFlat> button_hover;
	Ref<StyleBoxFlat> button_pressed;
	Ref<StyleBoxFlat> button_disabled;
	Ref<StyleBoxFlat> focus_box;
	Ref<StyleBoxFlat> line_edit_box;
	Ref<StyleBoxFlat> line_edit_read_only_box;
	Ref<StyleBoxLine> separator_horizontal;
	Ref<StyleBoxLine> separator_vertical;

	int rounded(float in_base) const {
		return static_cast<int>(Math::round(in_base * scale));
	}

	// Cut instead of rounded. A few offsets were always sized this way.
	int truncated(float in_base) const {
		return static_cast<int>(in_base * scale);
	}

	// Corners with a small radius need fewer segments to look smooth.
	int corner_detail(int in_radius) const {
		const double segments = Math::ceil(1.5 * in_radius);
		const double capped = segments < max_corner_segments ? segments : max_corner_segments;
		return static_cast<int>(capped * scale);
	}

	Ref<Texture2D> icon_named(const char *in_name) const {
		for (int i = 0; i < default_theme_icons_count; i++) {
			if (strcmp(default_theme_icons_names[i], in_name) == 0) {
				return icons[i];
			}
		}
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Texture2D>(), vformat("The default theme has no icon named '%s'.", in_name));
	}

	Ref<StyleBoxFlat> flat_box(const Color &in_color, const Margins &in_margins = all_sides(base_margin), int in_corner_radius = base_corner_radius) const {
		Ref<StyleBoxFlat> box;
		box.instantiate();
		box->set_bg_color(in_color);
		box->set_content_margin_individual(rounded(in_margins.left), rounded(in_margins.top), rounded(in_margins.right), rounded(in_margins.bottom));
		box->set_corner_radius_all(rounded(in_corner_radius));
		box->set_anti_aliased(true);
		box->set_corner_detail(corner_detail(in_corner_radius));
		return box;
	}

	// Only the border is drawn.
	Ref<StyleBoxFlat> outline_box(const Color &in_color, const Margins &in_margins, int in_corner_radius, int in_border_width) const {
		Ref<StyleBoxFlat> box = flat_box(in_color, in_margins, in_corner_radius);
		box->set_draw_center(false);
		box->set_border_width_all(rounded(in_border_width));
		return box;
	}

	// A negative margin means unset, so the box reports the margin of its own style.
	Ref<StyleBoxEmpty> empty_box(const Margins &in_margins = all_sides(-1)) const {
		Ref<StyleBoxEmpty> box = bare_empty_box();
		box->set_content_margin_individual(rounded(in_margins.left), rounded(in_margins.top), rounded(in_margins.right), rounded(in_margins.bottom));
		return box;
	}

	void set_expand(const Ref<StyleBoxFlat> &in_box, const Margins &in_margins) const {
		in_box->set_expand_margin_individual(rounded(in_margins.left), rounded(in_margins.top), rounded(in_margins.right), rounded(in_margins.bottom));
	}

	Ref<StyleBoxFlat> focus_outline() const {
		return outline_box(palette.box_focus, all_sides(base_margin), base_corner_radius, 2);
	}

	TypeWriter writer_for(const char *in_type) const {
		return TypeWriter(theme, in_type);
	}

	void make_icons() {
		for (int i = 0; i < default_theme_icons_count; i++) {
			icons[i] = DPITexture::create_from_string(default_theme_icons_sources[i], scale);
		}
	}

	void make_shared_boxes() {
		button_normal = flat_box(palette.box_normal);
		button_hover = flat_box(palette.box_hover);
		button_pressed = flat_box(palette.box_pressed);
		button_disabled = flat_box(palette.box_disabled);

		// The outline is expanded so it hugs the control and leaves its content uncovered.
		focus_box = focus_outline();
		focus_box->set_expand_margin_all(rounded(2));

		// The line under the text sets text fields apart from buttons. It is not scaled.
		line_edit_box = flat_box(palette.box_normal);
		line_edit_box->set_border_width(SIDE_BOTTOM, 2);
		line_edit_box->set_border_color(palette.box_pressed);
		line_edit_read_only_box = flat_box(palette.box_disabled);
		line_edit_read_only_box->set_border_width(SIDE_BOTTOM, 2);
		line_edit_read_only_box->set_border_color(palette.box_pressed * Color(1, 1, 1, 0.5));

		separator_horizontal.instantiate();
		separator_horizontal->set_thickness(static_cast<int>(Math::round(scale)));
		separator_horizontal->set_color(palette.separator);
		separator_horizontal->set_content_margin_individual(base_margin, 0, base_margin, 0);
		separator_vertical = copy_of(separator_horizontal);
		separator_vertical->set_vertical(true);
		separator_vertical->set_content_margin_individual(0, base_margin, 0, base_margin);
	}

	void set_button_text_colors(TypeWriter &out_writer) const {
		out_writer.colors({
				{ "font_color", palette.text },
				{ "font_pressed_color", palette.text_pressed },
				{ "font_hover_color", palette.text_hover },
				{ "font_focus_color", palette.text_focus },
				{ "font_hover_pressed_color", palette.text_pressed },
				{ "font_disabled_color", palette.text_disabled },
				{ "font_outline_color", palette.black },
		});
	}

	// Same colors as a button, listed in the order the toggle controls use.
	void set_toggle_text_colors(TypeWriter &out_writer) const {
		out_writer.colors({
				{ "font_color", palette.text },
				{ "font_pressed_color", palette.text_pressed },
				{ "font_hover_color", palette.text_hover },
				{ "font_hover_pressed_color", palette.text_pressed },
				{ "font_focus_color", palette.text_focus },
				{ "font_disabled_color", palette.text_disabled },
				{ "font_outline_color", palette.black },
		});
	}

	// Check boxes and check buttons draw no box of their own, only padding.
	void set_toggle_styles(TypeWriter &out_writer, const Margins &in_padding) const {
		const Ref<StyleBox> padding = empty_box(in_padding);
		out_writer.styleboxes({
				{ "normal", padding },
				{ "pressed", padding },
				{ "disabled", padding },
				{ "hover", padding },
				{ "hover_pressed", padding },
				{ "focus", focus_box },
		});
	}

	void add_defaults() {
		theme->set_default_font(fonts.regular);
		theme->set_default_font_size(rounded(base_font_size));
		theme->set_default_base_scale(scale);
	}

	void add_panel() {
		writer_for("Panel").styleboxes({ { "panel", flat_box(palette.box_normal, all_sides(0)) } });
	}

	void add_button() {
		TypeWriter button = writer_for("Button");
		button.styleboxes({
				{ "normal", button_normal },
				{ "hover", button_hover },
				{ "pressed", button_pressed },
				{ "disabled", button_disabled },
				{ "focus", focus_box },
		});
		button.use_default_font();
		button.constants({
				{ "outline_size", 0 },
				{ "h_separation", rounded(4) },
				{ "icon_max_width", 0 },
				{ "align_to_largest_stylebox", 0 },
		});
		set_button_text_colors(button);
		button.colors({
				{ "icon_normal_color", palette.white },
				{ "icon_pressed_color", palette.white },
				{ "icon_hover_color", palette.white },
				{ "icon_hover_pressed_color", palette.white },
				{ "icon_focus_color", palette.white },
				{ "icon_disabled_color", Color(1, 1, 1, 0.4) },
		});
	}

	void add_menu_bar() {
		TypeWriter menu_bar = writer_for("MenuBar");
		menu_bar.styleboxes({
				{ "normal", button_normal },
				{ "hover", button_hover },
				{ "pressed", button_pressed },
				{ "disabled", button_disabled },
		});
		menu_bar.use_default_font();
		menu_bar.constants({ { "outline_size", 0 }, { "h_separation", rounded(4) } });
		set_button_text_colors(menu_bar);
	}

	void add_link_button() {
		TypeWriter link = writer_for("LinkButton");
		link.styleboxes({ { "focus", focus_box } });
		link.use_default_font();
		link.colors({
				{ "font_color", palette.text },
				{ "font_pressed_color", palette.text_pressed },
				{ "font_hover_color", palette.text_hover },
				{ "font_focus_color", palette.text_focus },
				{ "font_outline_color", palette.black },
		});
		link.constants({ { "outline_size", 0 }, { "underline_spacing", rounded(2) } });
	}

	void add_option_button() {
		// The arrow sits on the right, so the box pads more on that side than a button does.
		const Margins wide = horizontal_vertical(2 * base_margin, base_margin);
		TypeWriter option = writer_for("OptionButton");
		option.styleboxes({
				{ "focus", focus_box },
				{ "normal", flat_box(palette.box_normal, wide) },
				{ "hover", flat_box(palette.box_hover, wide) },
				{ "pressed", flat_box(palette.box_pressed, wide) },
				{ "disabled", flat_box(palette.box_disabled, wide) },
				{ "normal_mirrored", flat_box(palette.box_normal, wide) },
				{ "hover_mirrored", flat_box(palette.box_hover, wide) },
				{ "pressed_mirrored", flat_box(palette.box_pressed, wide) },
				{ "disabled_mirrored", flat_box(palette.box_disabled, wide) },
		});
		option.icons({ { "arrow", icon_named("option_button_arrow") } });
		option.use_default_font();
		set_toggle_text_colors(option);
		option.constants({
				{ "h_separation", rounded(4) },
				{ "arrow_margin", rounded(4) },
				{ "outline_size", 0 },
				{ "modulate_arrow", 0 },
		});
	}

	void add_menu_button() {
		TypeWriter menu_button = writer_for("MenuButton");
		menu_button.styleboxes({
				{ "normal", button_normal },
				{ "pressed", button_pressed },
				{ "hover", button_hover },
				{ "disabled", button_disabled },
				{ "focus", focus_box },
		});
		menu_button.use_default_font();
		menu_button.colors({
				{ "font_color", palette.text },
				{ "font_pressed_color", palette.text_pressed },
				{ "font_hover_color", palette.text_hover },
				{ "font_focus_color", palette.text_focus },
				{ "font_disabled_color", Color(1, 1, 1, 0.3) },
				{ "font_outline_color", palette.black },
		});
		menu_button.constants({ { "h_separation", rounded(4) }, { "outline_size", 0 } });
	}

	void add_check_box() {
		TypeWriter check_box = writer_for("CheckBox");
		set_toggle_styles(check_box, all_sides(base_margin));
		check_box.icons({
				{ "checked", icon_named("checked") },
				{ "checked_disabled", icon_named("checked_disabled") },
				{ "unchecked", icon_named("unchecked") },
				{ "unchecked_disabled", icon_named("unchecked_disabled") },
				{ "radio_checked", icon_named("radio_checked") },
				{ "radio_checked_disabled", icon_named("radio_checked_disabled") },
				{ "radio_unchecked", icon_named("radio_unchecked") },
				{ "radio_unchecked_disabled", icon_named("radio_unchecked_disabled") },
		});
		check_box.use_default_font();
		set_toggle_text_colors(check_box);
		check_box.constants({ { "h_separation", rounded(4) }, { "check_v_offset", 0 }, { "outline_size", 0 } });
		check_box.colors({ { "checkbox_checked_color", palette.white }, { "checkbox_unchecked_color", palette.white } });
	}

	void add_check_button() {
		TypeWriter check_button = writer_for("CheckButton");
		set_toggle_styles(check_button, horizontal_vertical(6, base_margin));
		check_button.icons({
				{ "checked", icon_named("toggle_on") },
				{ "checked_disabled", icon_named("toggle_on_disabled") },
				{ "unchecked", icon_named("toggle_off") },
				{ "unchecked_disabled", icon_named("toggle_off_disabled") },
				{ "checked_mirrored", icon_named("toggle_on_mirrored") },
				{ "checked_disabled_mirrored", icon_named("toggle_on_disabled_mirrored") },
				{ "unchecked_mirrored", icon_named("toggle_off_mirrored") },
				{ "unchecked_disabled_mirrored", icon_named("toggle_off_disabled_mirrored") },
		});
		check_button.use_default_font();
		set_toggle_text_colors(check_button);
		check_button.constants({ { "h_separation", rounded(4) }, { "check_v_offset", 0 }, { "outline_size", 0 } });
		check_button.colors({ { "button_checked_color", palette.white }, { "button_unchecked_color", palette.white } });
	}

	// Flat buttons show no box until they are pressed. They keep the size of a
	// normal button, so the margin is the button's margin plus its border.
	void add_flat_button_variations() {
		theme->set_type_variation("FlatButton", "Button");
		theme->set_type_variation("FlatMenuButton", "MenuButton");

		Ref<StyleBoxEmpty> idle = bare_empty_box();
		for (int i = 0; i < 4; i++) {
			const Side side = static_cast<Side>(i);
			idle->set_content_margin(side, button_normal->get_margin(side) + button_normal->get_border_width(side));
		}
		Ref<StyleBoxFlat> pressed = copy_of(button_pressed);
		pressed->set_bg_color(palette.box_pressed * Color(1, 1, 1, 0.85));

		for (const char *type : { "FlatButton", "FlatMenuButton" }) {
			writer_for(type).styleboxes({
					{ "normal", idle },
					{ "hover", idle },
					{ "pressed", pressed },
					{ "disabled", idle },
			});
		}
	}

	void add_buttons() {
		add_button();
		add_menu_bar();
		add_link_button();
		add_option_button();
		add_menu_button();
		add_check_box();
		add_check_button();
		add_flat_button_variations();
	}

	void add_label() {
		TypeWriter label = writer_for("Label");
		label.styleboxes({ { "normal", bare_empty_box() }, { "focus", focus_box } });
		label.use_default_font();
		label.colors({
				{ "font_color", palette.white },
				{ "font_shadow_color", palette.clear },
				{ "font_outline_color", palette.black },
		});
		label.constants({
				{ "shadow_offset_x", rounded(1) },
				{ "shadow_offset_y", rounded(1) },
				{ "outline_size", 0 },
				{ "shadow_outline_size", rounded(1) },
				{ "line_spacing", rounded(3) },
		});

		// Header sizes are not scaled.
		const ThemeItem<int> headers[] = {
			{ "HeaderSmall", base_font_size + 4 },
			{ "HeaderMedium", base_font_size + 8 },
			{ "HeaderLarge", base_font_size + 12 },
		};
		for (const ThemeItem<int> &header : headers) {
			theme->set_type_variation(header.name, "Label");
			writer_for(header.name).font_sizes({ { "font_size", header.value } });
		}
	}

	void add_line_edit() {
		TypeWriter line_edit = writer_for("LineEdit");
		line_edit.styleboxes({ { "normal", line_edit_box }, { "focus", focus_box }, { "read_only", line_edit_read_only_box } });
		line_edit.use_default_font();
		line_edit.colors({
				{ "font_color", palette.text },
				{ "font_selected_color", palette.text_pressed },
				{ "font_uneditable_color", palette.text_disabled },
				{ "font_placeholder_color", palette.text_placeholder },
				{ "font_outline_color", palette.black },
				{ "caret_color", palette.text_hover },
				{ "selection_color", palette.selection },
				{ "clear_button_color", palette.text },
				{ "clear_button_color_pressed", palette.text_pressed },
		});
		line_edit.constants({ { "minimum_character_width", 4 }, { "outline_size", 0 }, { "caret_width", 1 } });
		line_edit.icons({ { "clear", icon_named("line_edit_clear") } });
	}

	void add_progress_bar() {
		const Margins thin = all_sides(2);
		TypeWriter bar = writer_for("ProgressBar");
		bar.styleboxes({
				{ "background", flat_box(palette.box_disabled, thin, 6) },
				{ "fill", flat_box(palette.box_progress, thin, 6) },
		});
		bar.use_default_font();
		bar.colors({ { "font_color", palette.text_hover }, { "font_outline_color", palette.black } });
		bar.constants({ { "outline_size", 0 } });
	}

	void add_text_edit() {
		TypeWriter text_edit = writer_for("TextEdit");
		text_edit.styleboxes({ { "normal", line_edit_box }, { "focus", focus_box }, { "read_only", line_edit_read_only_box } });
		text_edit.icons({ { "tab", icon_named("text_edit_tab") }, { "space", icon_named("text_edit_space") } });
		text_edit.use_default_font();
		text_edit.colors({
				{ "font_color", palette.text },
				{ "font_selected_color", palette.clear },
				{ "font_readonly_color", palette.text_disabled },
				{ "font_placeholder_color", palette.text_placeholder },
				{ "font_outline_color", palette.black },
				{ "selection_color", palette.selection },
				{ "current_line_color", palette.current_line },
				{ "caret_color", palette.text },
				{ "caret_background_color", palette.black },
				{ "word_highlighted_color", Color(0.5, 0.5, 0.5, 0.25) },
				{ "search_result_color", palette.search_result },
				{ "search_result_border_color", palette.search_result_border },
		});
		text_edit.constants({ { "line_spacing", rounded(4) }, { "outline_size", 0 }, { "caret_width", 1 }, { "wrap_offset", 10 } });
	}

	void add_code_edit() {
		TypeWriter code = writer_for("CodeEdit");
		code.styleboxes({
				{ "normal", line_edit_box },
				{ "focus", focus_box },
				{ "read_only", line_edit_read_only_box },
				{ "completion", flat_box(palette.box_normal, all_sides(0)) },
		});
		code.icons({
				{ "tab", icon_named("text_edit_tab") },
				{ "space", icon_named("text_edit_space") },
				{ "breakpoint", icon_named("breakpoint") },
				{ "bookmark", icon_named("bookmark") },
				{ "executing_line", icon_named("arrow_right") },
				{ "can_fold", icon_named("arrow_down") },
				{ "folded", icon_named("arrow_right") },
				{ "can_fold_code_region", icon_named("region_unfolded") },
				{ "folded_code_region", icon_named("region_folded") },
				{ "folded_eol_icon", icon_named("text_edit_ellipsis") },
				{ "completion_color_bg", icon_named("mini_checkerboard") },
		});
		code.use_default_font();
		code.colors({
				{ "completion_background_color", Color(0.17, 0.16, 0.2) },
				{ "completion_selected_color", Color(0.26, 0.26, 0.27) },
				{ "completion_existing_color", Color(0.87, 0.87, 0.87, 0.13) },
				{ "completion_scroll_color", palette.text_pressed * Color(1, 1, 1, 0.29) },
				{ "completion_scroll_hovered_color", palette.text_pressed * Color(1, 1, 1, 0.4) },
				{ "font_color", palette.text },
				{ "font_selected_color", palette.clear },
				{ "font_readonly_color", palette.text_disabled },
				{ "font_placeholder_color", palette.text_placeholder },
				{ "font_outline_color", palette.black },
				{ "selection_color", palette.selection },
				{ "bookmark_color", Color(0.5, 0.64, 1, 0.8) },
				{ "breakpoint_color", Color(0.9, 0.29, 0.3) },
				{ "executing_line_color", Color(0.98, 0.89, 0.27) },
				{ "current_line_color", palette.current_line },
				{ "code_folding_color", Color(0.8, 0.8, 0.8, 0.8) },
				{ "folded_code_region_color", Color(0.68, 0.46, 0.77, 0.2) },
				{ "caret_color", palette.text },
				{ "caret_background_color", palette.black },
				{ "brace_mismatch_color", Color(1, 0.2, 0.2) },
				{ "line_number_color", Color(0.67, 0.67, 0.67, 0.4) },
				{ "word_highlighted_color", Color(0.8, 0.9, 0.9, 0.15) },
				{ "line_length_guideline_color", Color(0.3, 0.5, 0.8, 0.1) },
				{ "search_result_color", palette.search_result },
				{ "search_result_border_color", palette.search_result_border },
		});
		code.constants({
				{ "completion_lines", 7 },
				{ "completion_max_width", 50 },
				{ "completion_scroll_width", 6 },
				{ "line_spacing", rounded(4) },
				{ "outline_size", 0 },
		});
	}

	void add_text_inputs() {
		add_line_edit();
		add_progress_bar();
		add_text_edit();
		add_code_edit();
	}

	// Both bars share the grabber boxes. Only the track differs.
	void add_scroll_bars() {
		const Margins grip = all_sides(4);
		const Ref<StyleBoxFlat> grabber = flat_box(palette.box_progress, grip, 10);
		const Ref<StyleBoxFlat> grabber_highlight = flat_box(palette.box_focus, grip, 10);
		const Ref<StyleBoxFlat> grabber_pressed = flat_box(palette.box_focus * Color(0.75, 0.75, 0.75), grip, 10);

		const auto write_bar = [&](const char *in_type, const Ref<StyleBoxFlat> &in_track) {
			TypeWriter bar = writer_for(in_type);
			bar.styleboxes({
					{ "scroll", in_track },
					{ "scroll_focus", focus_box },
					{ "grabber", grabber },
					{ "grabber_highlight", grabber_highlight },
					{ "grabber_pressed", grabber_pressed },
			});
			// The arrow buttons are hidden, so every arrow state shows the same blank image.
			bar.icons({
					{ "increment", blank_icon },
					{ "increment_highlight", blank_icon },
					{ "increment_pressed", blank_icon },
					{ "decrement", blank_icon },
					{ "decrement_highlight", blank_icon },
					{ "decrement_pressed", blank_icon },
			});
		};
		write_bar("HScrollBar", flat_box(palette.box_normal, horizontal_vertical(0, 4), 10));
		write_bar("VScrollBar", flat_box(palette.box_normal, horizontal_vertical(4, 0), 10));
	}

	void add_sliders() {
		const Margins grip = all_sides(4);
		const Ref<StyleBoxFlat> track = flat_box(palette.box_normal, grip, 4);
		const Ref<StyleBoxFlat> filled = flat_box(palette.box_progress, grip, 4);
		const Ref<StyleBoxFlat> filled_highlight = flat_box(palette.box_focus, grip, 4);

		const auto write_slider = [&](const char *in_type, const char *in_tick_icon) {
			TypeWriter slider = writer_for(in_type);
			slider.styleboxes({ { "slider", track }, { "grabber_area", filled }, { "grabber_area_highlight", filled_highlight } });
			slider.icons({
					{ "grabber", icon_named("slider_grabber") },
					{ "grabber_highlight", icon_named("slider_grabber_hl") },
					{ "grabber_disabled", icon_named("slider_grabber_disabled") },
					{ "tick", icon_named(in_tick_icon) },
			});
			slider.constants({ { "center_grabber", 0 }, { "grabber_offset", 0 }, { "tick_offset", 0 } });
		};
		write_slider("HSlider", "hslider_tick");
		write_slider("VSlider", "vslider_tick");
	}

	void add_spin_box() {
		TypeWriter spin = writer_for("SpinBox");
		spin.icons({
				{ "up", icon_named("value_up") },
				{ "up_hover", icon_named("value_up") },
				{ "up_pressed", icon_named("value_up") },
				{ "up_disabled", icon_named("value_up") },
				{ "down", icon_named("value_down") },
				{ "down_hover", icon_named("value_down") },
				{ "down_pressed", icon_named("value_down") },
				{ "down_disabled", icon_named("value_down") },
		});
		spin.styleboxes({
				{ "up_background", empty_box() },
				{ "up_background_hovered", button_hover },
				{ "up_background_pressed", button_pressed },
				{ "up_background_disabled", empty_box() },
				{ "down_background", empty_box() },
				{ "down_background_hovered", button_hover },
				{ "down_background_pressed", button_pressed },
				{ "down_background_disabled", empty_box() },
				{ "field_and_buttons_separator", empty_box() },
				{ "up_down_buttons_separator", empty_box() },
		});
		spin.colors({
				{ "up_icon_modulate", palette.text },
				{ "up_hover_icon_modulate", palette.text_hover },
				{ "up_pressed_icon_modulate", palette.text_hover },
				{ "up_disabled_icon_modulate", palette.text_disabled },
				{ "down_icon_modulate", palette.text },
				{ "down_hover_icon_modulate", palette.text_hover },
				{ "down_pressed_icon_modulate", palette.text_hover },
				{ "down_disabled_icon_modulate", palette.text_disabled },
		});
		spin.constants({ { "buttons_vertical_separation", 0 }, { "field_and_buttons_separation", 2 }, { "buttons_width", 16 } });
	}

	void add_scroll_container() {
		// The outline sits outside the container so it does not cover the content.
		const Ref<StyleBoxFlat> focus_outline_box = focus_outline();
		set_expand(focus_outline_box, all_sides(4));
		focus_outline_box->set_border_color(palette.box_focus);

		TypeWriter scroll = writer_for("ScrollContainer");
		scroll.styleboxes({ { "panel", bare_empty_box() }, { "focus", focus_outline_box } });
		scroll.icons({
				{ "scroll_hint_vertical", icon_named("scroll_hint_vertical") },
				{ "scroll_hint_horizontal", icon_named("scroll_hint_horizontal") },
		});
		scroll.colors({ { "scroll_hint_vertical_color", palette.black }, { "scroll_hint_horizontal_color", palette.black } });
		scroll.unset_scrollbar_margins();
	}

	void add_virtual_joystick() {
		// The border width is cut to a whole number here and scaled again by the box.
		const Ref<StyleBoxFlat> base = outline_box(palette.box_normal, all_sides(0), 10000, truncated(4));
		base->set_corner_detail(truncated(24));
		const Ref<StyleBoxFlat> tip = flat_box(palette.box_normal, all_sides(0), 10000);
		tip->set_corner_detail(truncated(24));

		writer_for("VirtualJoystick").styleboxes({
				{ "normal_joystick", base },
				{ "normal_tip", tip },
				{ "pressed_joystick", base },
				{ "pressed_tip", tip },
		});
	}

	void add_range_controls() {
		add_scroll_bars();
		add_sliders();
		add_spin_box();
		add_scroll_container();
		add_virtual_joystick();
	}

	// A window frame that is drawn around embedded windows. The frame grows past
	// the content so the title bar and the resize border sit inside it.
	Ref<StyleBoxFlat> window_frame(const Color &in_color) const {
		Ref<StyleBoxFlat> frame = flat_box(in_color, Margins{ 10, 28, 10, 8 });
		set_expand(frame, Margins{ 8, 32, 8, 6 });
		return frame;
	}

	void add_window() {
		TypeWriter window = writer_for("Window");
		window.styleboxes({
				{ "embedded_border", window_frame(palette.box_popup) },
				{ "embedded_unfocused_border", window_frame(palette.box_popup_hover) },
		});
		window.fonts({ { "title_font", Ref<Font>() } });
		window.font_sizes({ { "title_font_size", -1 } });
		window.colors({ { "title_color", palette.text }, { "title_outline_modulate", palette.black } });
		window.constants({
				{ "title_outline_size", 0 },
				{ "title_height", truncated(36) },
				{ "resize_margin", rounded(4) },
				{ "close_h_offset", truncated(18) },
				{ "close_v_offset", truncated(24) },
		});
		window.icons({ { "close", icon_named("close") }, { "close_pressed", icon_named("close_hl") } });
	}

	void add_accept_dialog() {
		// AcceptDialog is the base of every dialog, so these styles reach all of them.
		// The margin is rounded here and scaled again by the box.
		TypeWriter accept = writer_for("AcceptDialog");
		accept.styleboxes({ { "panel", flat_box(palette.box_popup, all_sides(rounded(8)), 0) } });
		accept.constants({ { "buttons_separation", rounded(10) } });
	}

	void add_file_dialog() {
		TypeWriter file_dialog = writer_for("FileDialog");
		file_dialog.constants({ { "thumbnail_size", 64 } });
		file_dialog.icons({
				{ "load", icon_named("load") },
				{ "save", icon_named("save") },
				{ "clear", icon_named("clear") },
				{ "parent_folder", icon_named("folder_up") },
				{ "back_folder", icon_named("arrow_left") },
				{ "forward_folder", icon_named("arrow_right") },
				{ "reload", icon_named("reload") },
				{ "favorite", icon_named("favorite") },
				{ "toggle_hidden", icon_named("visibility_visible") },
				{ "toggle_filename_filter", icon_named("toggle_filename_filter") },
				{ "folder", icon_named("folder") },
				{ "file", icon_named("file") },
				{ "thumbnail_mode", icon_named("file_mode_thumbnail") },
				{ "list_mode", icon_named("file_mode_list") },
				{ "create_folder", icon_named("folder_create") },
				{ "sort", icon_named("sort") },
				{ "favorite_up", icon_named("move_up") },
				{ "favorite_down", icon_named("move_down") },
				{ "file_thumbnail", icon_named("file_thumbnail") },
				{ "folder_thumbnail", icon_named("folder_thumbnail") },
				{ "menu_copy_path", blank_icon },
				{ "menu_delete", blank_icon },
				{ "menu_new_folder", blank_icon },
				{ "menu_refresh", blank_icon },
				{ "menu_show_in_file_manager", blank_icon },
				{ "menu_open_bundle", blank_icon },
		});
		file_dialog.colors({
				{ "folder_icon_color", palette.white },
				{ "file_icon_color", palette.white },
				{ "file_disabled_color", Color(1, 1, 1, 0.25) },
		});
	}

	void add_popup_menu() {
		// A border keeps menus apart from whatever is behind them.
		const Ref<StyleBoxFlat> panel = flat_box(palette.box_popup);
		panel->set_border_width_all(2);
		panel->set_border_color(palette.box_popup_border);

		TypeWriter menu = writer_for("PopupMenu");
		menu.styleboxes({
				{ "panel", panel },
				{ "hover", flat_box(palette.box_popup_hover) },
				{ "checked_row", bare_empty_box() },
				{ "separator", separator_horizontal },
				{ "labeled_separator_left", separator_horizontal },
				{ "labeled_separator_right", separator_horizontal },
		});
		menu.icons({
				{ "checked", icon_named("checked") },
				{ "checked_disabled", icon_named("checked_disabled") },
				{ "unchecked", icon_named("unchecked") },
				{ "unchecked_disabled", icon_named("unchecked_disabled") },
				{ "indeterminate", icon_named("indeterminate") },
				{ "indeterminate_disabled", icon_named("indeterminate_disabled") },
				{ "radio_checked", icon_named("radio_checked") },
				{ "radio_checked_disabled", icon_named("radio_checked_disabled") },
				{ "radio_unchecked", icon_named("radio_unchecked") },
				{ "radio_unchecked_disabled", icon_named("radio_unchecked_disabled") },
				{ "submenu", icon_named("popup_menu_arrow_right") },
				{ "submenu_mirrored", icon_named("popup_menu_arrow_left") },
				{ "search", icon_named("search") },
		});
		menu.fonts({ { "font", Ref<Font>() }, { "font_separator", Ref<Font>() } });
		menu.font_sizes({ { "font_size", -1 }, { "font_separator_size", -1 } });
		menu.colors({
				{ "font_color", palette.text },
				{ "font_accelerator_color", Color(0.7, 0.7, 0.7, 0.8) },
				{ "font_disabled_color", Color(0.4, 0.4, 0.4, 0.8) },
				{ "font_hover_color", palette.text },
				{ "font_separator_color", palette.text },
				{ "font_outline_color", palette.black },
				{ "font_separator_outline_color", palette.black },
		});
		menu.constants({
				{ "indent", rounded(10) },
				{ "h_separation", rounded(4) },
				{ "v_separation", rounded(4) },
				{ "search_bar_separation", rounded(4) },
				{ "outline_size", 0 },
				{ "separator_outline_size", 0 },
				{ "item_start_padding", rounded(2) },
				{ "item_end_padding", rounded(2) },
				{ "icon_max_width", 0 },
				{ "gutter_compact", 1 },
		});
	}

	void add_windows_and_popups() {
		add_window();
		add_accept_dialog();
		add_file_dialog();
		writer_for("PopupPanel").styleboxes({ { "panel", flat_box(palette.box_normal) } });
		writer_for("PopupDialog").styleboxes({ { "panel", flat_box(palette.box_normal) } });
		add_popup_menu();
	}

	void add_graph_node() {
		const Margins node_padding = horizontal_vertical(18, 12);
		const Ref<StyleBoxFlat> normal = flat_box(palette.box_normal, node_padding);
		normal->set_border_color(Color(0.325, 0.325, 0.325, 0.6));
		const Ref<StyleBoxFlat> selected = copy_of(normal);
		selected->set_border_color(Color(0.625, 0.625, 0.625, 0.6));

		const Ref<StyleBoxFlat> titlebar = flat_box(palette.box_normal.lightened(0.3), all_sides(4));
		// The selected title bar is a tinted copy of the node box, not of the title bar.
		const Ref<StyleBoxFlat> titlebar_selected = copy_of(normal);
		titlebar_selected->set_bg_color(Color(1.0, 0.625, 0.625, 0.6));

		TypeWriter node = writer_for("GraphNode");
		node.styleboxes({
				{ "panel", normal },
				{ "panel_selected", selected },
				{ "panel_focus", focus_box },
				{ "titlebar", titlebar },
				{ "titlebar_selected", titlebar_selected },
				{ "slot", empty_box(all_sides(0)) },
				{ "slot_selected", focus_box },
		});
		node.icons({ { "port", icon_named("graph_port") }, { "resizer", icon_named("resizer_se") } });
		node.colors({ { "resizer_color", palette.text } });
		node.constants({ { "separation", rounded(2) }, { "port_h_offset", 0 } });
	}

	void add_graph_node_title() {
		theme->set_type_variation("GraphNodeTitleLabel", "Label");

		TypeWriter title = writer_for("GraphNodeTitleLabel");
		title.styleboxes({ { "normal", empty_box(all_sides(0)) } });
		title.use_default_font();
		title.colors({
				{ "font_color", palette.text },
				{ "font_shadow_color", palette.clear },
				{ "font_outline_color", palette.black },
		});
		title.constants({
				{ "shadow_offset_x", rounded(1) },
				{ "shadow_offset_y", rounded(1) },
				{ "outline_size", 0 },
				{ "shadow_outline_size", rounded(1) },
				{ "line_spacing", rounded(3) },
		});
	}

	void add_graph_frame() {
		const Ref<StyleBoxFlat> frame = flat_box(palette.box_pressed, horizontal_vertical(18, 12));
		frame->set_border_width_all(rounded(2));
		// Room for the title bar above the frame. It is not rounded.
		frame->set_expand_margin(SIDE_TOP, 38 * scale);
		frame->set_border_color(palette.box_pressed);
		const Ref<StyleBoxFlat> selected = copy_of(frame);
		selected->set_border_color(palette.box_hover);

		TypeWriter graph_frame = writer_for("GraphFrame");
		graph_frame.styleboxes({
				{ "panel", frame },
				{ "panel_selected", selected },
				{ "titlebar", empty_box(all_sides(4)) },
				{ "titlebar_selected", empty_box(all_sides(4)) },
		});
		graph_frame.icons({ { "resizer", icon_named("resizer_se") } });
		graph_frame.colors({ { "resizer_color", palette.text } });
	}

	void add_graph_frame_title() {
		theme->set_type_variation("GraphFrameTitleLabel", "Label");

		TypeWriter title = writer_for("GraphFrameTitleLabel");
		title.styleboxes({ { "normal", bare_empty_box() } });
		title.font_sizes({ { "font_size", 22 } });
		title.colors({
				{ "font_color", palette.white },
				{ "font_shadow_color", palette.clear },
				{ "font_outline_color", palette.white },
		});
		title.constants({
				{ "shadow_offset_x", truncated(1) },
				{ "shadow_offset_y", truncated(1) },
				{ "outline_size", 0 },
				{ "shadow_outline_size", truncated(1) },
				{ "line_spacing", truncated(3) },
		});
	}

	void add_graph_nodes() {
		add_graph_node();
		add_graph_node_title();
		add_graph_frame();
		add_graph_frame_title();
	}

	void add_tree_styles_and_icons() {
		const Color row_hover = Color(1, 1, 1, 0.07);
		const Color row_hover_dimmed = Color(1, 1, 1, 0.03);

		TypeWriter tree = writer_for("Tree");
		tree.styleboxes({
				{ "panel", flat_box(palette.box_normal, Margins{ 4, 4, 4, 5 }) },
				{ "focus", focus_box },
				{ "hovered", flat_box(row_hover) },
				{ "hovered_dimmed", flat_box(row_hover_dimmed) },
				{ "hovered_selected", flat_box(palette.box_hover_selected) },
				{ "hovered_selected_focus", flat_box(palette.box_hover_selected) },
				{ "selected", flat_box(palette.box_selected) },
				{ "selected_focus", flat_box(palette.box_selected) },
				{ "cursor", focus_box },
				{ "cursor_unfocused", focus_box },
				{ "button_hover", button_hover },
				{ "button_pressed", button_pressed },
				{ "title_button_normal", flat_box(palette.box_pressed) },
				{ "title_button_pressed", flat_box(palette.box_hover) },
				{ "title_button_hover", flat_box(palette.box_normal) },
				{ "custom_button", button_normal },
				{ "custom_button_pressed", button_pressed },
				{ "custom_button_hover", button_hover },
				{ "icon_chip", bare_empty_box() },
				{ "icon_chip_selected", bare_empty_box() },
		});
		tree.icons({
				{ "checked", icon_named("checked") },
				{ "checked_disabled", icon_named("checked_disabled") },
				{ "unchecked", icon_named("unchecked") },
				{ "unchecked_disabled", icon_named("unchecked_disabled") },
				{ "indeterminate", icon_named("indeterminate") },
				{ "indeterminate_disabled", icon_named("indeterminate_disabled") },
				{ "updown", icon_named("updown") },
				{ "select_arrow", icon_named("option_button_arrow") },
				{ "arrow", icon_named("arrow_down") },
				{ "arrow_collapsed", icon_named("arrow_right") },
				{ "arrow_collapsed_mirrored", icon_named("arrow_left") },
				{ "scroll_hint", icon_named("scroll_hint_vertical") },
		});
		tree.fonts({ { "title_button_font", Ref<Font>() }, { "font", Ref<Font>() } });
		tree.font_sizes({ { "font_size", -1 }, { "title_button_font_size", -1 } });
	}

	void add_tree_colors_and_constants() {
		const Color line = Color(0.27, 0.27, 0.27);

		TypeWriter tree = writer_for("Tree");
		tree.colors({
				{ "title_button_color", palette.text },
				{ "font_color", palette.text_low },
				{ "font_hovered_color", palette.text_hover },
				{ "font_hovered_dimmed_color", palette.text },
				{ "font_hovered_selected_color", palette.text_pressed },
				{ "font_selected_color", palette.text_pressed },
				{ "font_disabled_color", palette.text_disabled },
				{ "font_outline_color", palette.black },
				{ "guide_color", palette.guide },
				{ "drop_on_item_color", palette.white },
				{ "drop_position_color", palette.white },
				{ "relationship_line_color", line },
				{ "parent_hl_line_color", line },
				{ "children_hl_line_color", line },
				{ "custom_button_font_highlight", palette.text_hover },
				{ "scroll_hint_color", palette.black },
				{ "icon_chip_selected_modulate", palette.white },
		});
		tree.constants({
				{ "h_separation", rounded(4) },
				{ "v_separation", rounded(4) },
				{ "item_margin", rounded(16) },
				{ "inner_item_margin_bottom", 0 },
				{ "inner_item_margin_left", 0 },
				{ "inner_item_margin_right", 0 },
				{ "inner_item_margin_top", 0 },
				{ "check_h_separation", rounded(4) },
				{ "icon_h_separation", rounded(4) },
				{ "button_margin", rounded(4) },
				{ "draw_relationship_lines", 0 },
				{ "relationship_line_width", 1 },
				{ "parent_hl_line_width", 1 },
				{ "children_hl_line_width", 1 },
				{ "parent_hl_line_margin", 0 },
				{ "draw_guides", 1 },
				{ "dragging_unfold_wait_msec", 500 },
				{ "scroll_border", rounded(4) },
				{ "scroll_speed", 12 },
				{ "outline_size", 0 },
				{ "icon_max_width", 0 },
		});
		tree.unset_scrollbar_margins();
		tree.constants({ { "scrollbar_h_separation", rounded(4) }, { "scrollbar_v_separation", rounded(4) } });
	}

	void add_item_list() {
		TypeWriter list = writer_for("ItemList");
		list.styleboxes({
				{ "panel", flat_box(palette.box_normal) },
				{ "focus", focus_box },
				{ "hovered", flat_box(palette.box_hover) },
				{ "hovered_selected", flat_box(palette.box_hover_selected) },
				{ "hovered_selected_focus", flat_box(palette.box_hover_selected) },
				{ "selected", flat_box(palette.box_selected) },
				{ "selected_focus", flat_box(palette.box_selected) },
				{ "disabled", flat_box(palette.box_disabled) },
				{ "disabled_hovered", flat_box(palette.box_hover) },
				{ "cursor", focus_box },
				{ "cursor_unfocused", focus_box },
		});
		list.constants({
				{ "h_separation", rounded(4) },
				{ "v_separation", rounded(4) },
				{ "icon_margin", rounded(4) },
				{ "line_separation", rounded(2) },
		});
		list.unset_scrollbar_margins();
		list.constants({ { "scrollbar_h_separation", rounded(4) }, { "outline_size", 0 } });
		list.use_default_font();
		list.colors({
				{ "font_color", palette.text_lower },
				{ "font_hovered_color", palette.text_hover },
				{ "font_hovered_selected_color", palette.text_pressed },
				{ "font_selected_color", palette.text_pressed },
				{ "font_disabled_color", palette.text_disabled },
				{ "font_disabled_hovered_color", palette.text_disabled },
				{ "font_outline_color", palette.black },
				{ "guide_color", palette.guide },
				{ "scroll_hint_color", palette.black },
		});
		list.icons({ { "scroll_hint", icon_named("scroll_hint_vertical") } });
	}

	TabStyles make_tab_styles() const {
		const Margins tab_padding = horizontal_vertical(10, base_margin);

		TabStyles styles;
		styles.selected = flat_box(palette.box_normal, tab_padding, 0);
		styles.selected->set_border_width(SIDE_TOP, rounded(2));
		styles.selected->set_border_color(palette.box_focus);

		// The side borders space unselected tabs apart so they are easy to tell from each other.
		styles.unselected = flat_box(palette.box_pressed, tab_padding, 0);
		styles.unselected->set_border_width(SIDE_LEFT, rounded(1));
		styles.unselected->set_border_width(SIDE_RIGHT, rounded(1));
		styles.unselected->set_border_color(palette.box_popup_border);

		styles.disabled = copy_of(styles.unselected);
		styles.disabled->set_bg_color(palette.box_disabled);
		styles.hovered = copy_of(styles.unselected);
		styles.hovered->set_bg_color(Color(0.1, 0.1, 0.1, 0.3));
		styles.focus = copy_of(focus_box);
		return styles;
	}

	void set_tab_styles(TypeWriter &out_writer, const TabStyles &in_styles) const {
		out_writer.styleboxes({
				{ "tab_selected", in_styles.selected },
				{ "tab_hovered", in_styles.hovered },
				{ "tab_unselected", in_styles.unselected },
				{ "tab_disabled", in_styles.disabled },
				{ "tab_focus", in_styles.focus },
				{ "tab_group", bare_empty_box() },
		});
	}

	void set_tab_colors(TypeWriter &out_writer) const {
		out_writer.colors({
				{ "font_selected_color", palette.text_hover },
				{ "font_hovered_color", palette.text_hover },
				{ "font_unselected_color", palette.text_low },
				{ "font_disabled_color", palette.text_disabled },
				{ "font_outline_color", palette.black },
				{ "drop_mark_color", palette.white },
				{ "icon_selected_color", palette.white },
				{ "icon_hovered_color", palette.white },
				{ "icon_unselected_color", palette.white },
				{ "icon_disabled_color", palette.white },
		});
	}

	void add_tab_container(const TabStyles &in_styles) {
		TypeWriter tabs = writer_for("TabContainer");
		set_tab_styles(tabs, in_styles);
		tabs.styleboxes({
				{ "panel", flat_box(palette.box_normal, all_sides(0)) },
				{ "tabbar_background", empty_box(all_sides(0)) },
		});
		tabs.icons({
				{ "increment", icon_named("scroll_button_right") },
				{ "increment_highlight", icon_named("scroll_button_right_hl") },
				{ "decrement", icon_named("scroll_button_left") },
				{ "decrement_highlight", icon_named("scroll_button_left_hl") },
				{ "drop_mark", icon_named("tabs_drop_mark") },
				{ "menu", icon_named("tabs_menu") },
				{ "menu_highlight", icon_named("tabs_menu_hl") },
		});
		tabs.use_default_font();
		set_tab_colors(tabs);
		tabs.constants({
				{ "side_margin", rounded(8) },
				{ "icon_separation", rounded(4) },
				{ "icon_max_width", 0 },
				{ "outline_size", 0 },
		});
	}

	void add_tab_bar(const TabStyles &in_styles) {
		TypeWriter bar = writer_for("TabBar");
		set_tab_styles(bar, in_styles);
		bar.styleboxes({ { "button_pressed", button_pressed }, { "button_highlight", button_normal } });
		bar.icons({
				{ "increment", icon_named("scroll_button_right") },
				{ "increment_highlight", icon_named("scroll_button_right_hl") },
				{ "decrement", icon_named("scroll_button_left") },
				{ "decrement_highlight", icon_named("scroll_button_left_hl") },
				{ "drop_mark", icon_named("tabs_drop_mark") },
				{ "close", icon_named("close") },
		});
		bar.use_default_font();
		set_tab_colors(bar);
		bar.constants({
				{ "h_separation", rounded(4) },
				{ "icon_max_width", 0 },
				{ "outline_size", 0 },
				{ "hover_switch_wait_msec", 500 },
		});
	}

	void add_separators() {
		writer_for("HSeparator").styleboxes({ { "separator", separator_horizontal } });
		writer_for("VSeparator").styleboxes({ { "separator", separator_vertical } });
		writer_for("Icons").icons({ { "close", icon_named("close") } });
		writer_for("HSeparator").constants({ { "separation", rounded(4) } });
		writer_for("VSeparator").constants({ { "separation", rounded(4) } });
	}

	void add_lists_and_tabs() {
		add_tree_styles_and_icons();
		add_tree_colors_and_constants();
		add_item_list();
		const TabStyles tab_styles = make_tab_styles();
		add_tab_container(tab_styles);
		add_tab_bar(tab_styles);
		add_separators();
	}

	void add_color_picker() {
		const Ref<StyleBoxFlat> focus_circle = focus_outline();
		focus_circle->set_corner_radius_all(rounded(256));
		focus_circle->set_corner_detail(rounded(32));

		TypeWriter picker = writer_for("ColorPicker");
		picker.constants({
				{ "margin", rounded(4) },
				{ "sv_width", rounded(256) },
				{ "sv_height", rounded(256) },
				{ "h_width", rounded(30) },
				{ "label_width", rounded(10) },
				{ "center_slider_grabbers", 1 },
		});
		picker.styleboxes({
				{ "sample_focus", focus_box },
				{ "picker_focus_rectangle", focus_box },
				{ "picker_focus_circle", focus_circle },
		});
		picker.colors({ { "focused_not_editing_cursor_color", Color(1, 1, 1, 0.275f) } });
		picker.icons({
				{ "menu_option", icon_named("tabs_menu_hl") },
				{ "folded_arrow", icon_named("arrow_right") },
				{ "expanded_arrow", icon_named("arrow_down") },
				{ "screen_picker", icon_named("color_picker_pipette") },
				{ "shape_circle", icon_named("picker_shape_circle") },
				{ "shape_rect", icon_named("picker_shape_rectangle") },
				{ "shape_rect_wheel", icon_named("picker_shape_rectangle_wheel") },
				{ "add_preset", icon_named("add") },
				{ "sample_bg", icon_named("mini_checkerboard") },
				{ "sample_revert", icon_named("reload") },
				{ "overbright_indicator", icon_named("color_picker_overbright") },
				{ "bar_arrow", icon_named("color_picker_bar_arrow") },
				{ "picker_cursor", icon_named("color_picker_cursor") },
				{ "picker_cursor_bg", icon_named("color_picker_cursor_bg") },
				{ "color_script", icon_named("script") },
				{ "color_copy", icon_named("action_copy") },
				{ "color_hue", make_hue_icon() },
		});
	}

	void add_color_picker_button() {
		TypeWriter button = writer_for("ColorPickerButton");
		button.icons({ { "bg", icon_named("mini_checkerboard") } });
		button.styleboxes({
				{ "normal", button_normal },
				{ "pressed", button_pressed },
				{ "hover", button_hover },
				{ "disabled", button_disabled },
				{ "focus", focus_box },
		});
		button.use_default_font();
		button.colors({
				{ "font_color", palette.white },
				{ "font_pressed_color", Color(0.8, 0.8, 0.8, 1) },
				{ "font_hover_color", palette.white },
				{ "font_focus_color", palette.white },
				{ "font_disabled_color", Color(0.9, 0.9, 0.9, 0.3) },
				{ "font_outline_color", palette.black },
		});
		button.constants({ { "h_separation", rounded(4) }, { "outline_size", 0 } });
	}

	void add_color_preset_button() {
		const Ref<StyleBoxFlat> swatch = flat_box(palette.white, all_sides(2));
		swatch->set_corner_radius_all(rounded(2));
		swatch->set_corner_detail(rounded(2));
		swatch->set_anti_aliased(false);

		TypeWriter preset = writer_for("ColorPresetButton");
		preset.styleboxes({ { "preset_fg", swatch }, { "preset_focus", focus_box } });
		preset.icons({
				{ "preset_bg", icon_named("mini_checkerboard") },
				{ "overbright_indicator", icon_named("color_picker_overbright") },
		});
	}

	void add_tooltips() {
		theme->set_type_variation("TooltipPanel", "PopupPanel");
		writer_for("TooltipPanel").styleboxes({ { "panel", flat_box(Color(0, 0, 0, 0.5), horizontal_vertical(2 * base_margin, base_margin / 2.0f)) } });

		theme->set_type_variation("TooltipLabel", "Label");
		TypeWriter label = writer_for("TooltipLabel");
		label.use_default_font();
		label.colors({
				{ "font_color", palette.text },
				{ "font_shadow_color", palette.clear },
				{ "font_outline_color", palette.black },
		});
		// The shadow offset is one pixel at any scale.
		label.constants({ { "shadow_offset_x", 1 }, { "shadow_offset_y", 1 }, { "outline_size", 0 } });
	}

	void add_rich_text_label() {
		TypeWriter rich = writer_for("RichTextLabel");
		rich.styleboxes({ { "focus", focus_box }, { "normal", empty_box(all_sides(0)) } });
		rich.icons({ { "horizontal_rule", make_white_square_icon() } });
		rich.fonts({
				{ "normal_font", Ref<Font>() },
				{ "bold_font", fonts.bold },
				{ "italics_font", fonts.italics },
				{ "bold_italics_font", fonts.bold_italics },
				{ "mono_font", Ref<Font>() },
		});
		rich.font_sizes({
				{ "normal_font_size", -1 },
				{ "bold_font_size", -1 },
				{ "italics_font_size", -1 },
				{ "bold_italics_font_size", -1 },
				{ "mono_font_size", -1 },
		});
		rich.colors({
				{ "default_color", palette.white },
				{ "font_selected_color", palette.clear },
				{ "selection_color", Color(0.1, 0.1, 1, 0.8) },
				{ "font_shadow_color", palette.clear },
				{ "font_outline_color", palette.black },
				{ "table_odd_row_bg", palette.clear },
				{ "table_even_row_bg", palette.clear },
				{ "table_border", palette.clear },
		});
		rich.constants({
				{ "shadow_offset_x", rounded(1) },
				{ "shadow_offset_y", rounded(1) },
				{ "shadow_outline_size", rounded(1) },
				{ "line_separation", 0 },
				{ "paragraph_separation", 0 },
				{ "table_h_separation", rounded(3) },
				{ "table_v_separation", rounded(3) },
				{ "outline_size", 0 },
				{ "text_highlight_h_padding", rounded(3) },
				{ "text_highlight_v_padding", rounded(3) },
				{ "underline_alpha", 50 },
				{ "strikethrough_alpha", 50 },
		});
	}

	void add_color_and_text_controls() {
		add_color_picker();
		add_color_picker_button();
		add_color_preset_button();
		add_tooltips();
		add_rich_text_label();
	}

	// Box, split and flow containers and their separators. Types are written in
	// groups of the same kind of item, so a type shows up once per group.
	void add_container_items() {
		writer_for("SplitContainer").colors({
				{ "touch_dragger_color", Color(1, 1, 1, 0.3) },
				{ "touch_dragger_pressed_color", palette.white },
				{ "touch_dragger_hover_color", Color(1, 1, 1, 0.6) },
		});
		writer_for("SplitContainer").icons({
				{ "h_touch_dragger", icon_named("h_dragger") },
				{ "v_touch_dragger", icon_named("v_dragger") },
				{ "h_grabber", icon_named("hsplitter") },
				{ "v_grabber", icon_named("vsplitter") },
		});
		writer_for("VSplitContainer").icons({ { "touch_dragger", icon_named("v_dragger") }, { "grabber", icon_named("vsplitter") } });
		writer_for("HSplitContainer").icons({ { "touch_dragger", icon_named("h_dragger") }, { "grabber", icon_named("hsplitter") } });
	}

	void add_container_constants() {
		for (const char *type : { "BoxContainer", "HBoxContainer", "VBoxContainer" }) {
			writer_for(type).constants({ { "separation", rounded(4) } });
		}
		writer_for("MarginContainer").constants({ { "margin_left", 0 }, { "margin_top", 0 }, { "margin_right", 0 }, { "margin_bottom", 0 } });
		writer_for("GridContainer").constants({ { "h_separation", rounded(4) }, { "v_separation", rounded(4) } });
		for (const char *type : { "SplitContainer", "HSplitContainer", "VSplitContainer" }) {
			writer_for(type).constants({ { "separation", rounded(12) }, { "minimum_grab_thickness", rounded(6) }, { "autohide", 1 } });
		}
		for (const char *type : { "FlowContainer", "HFlowContainer", "VFlowContainer" }) {
			writer_for(type).constants({ { "h_separation", rounded(4) }, { "v_separation", rounded(4) } });
		}
	}

	void add_container_styles() {
		writer_for("PanelContainer").styleboxes({ { "panel", flat_box(palette.box_normal, all_sides(0)) } });
		for (const char *type : { "SplitContainer", "VSplitContainer", "HSplitContainer" }) {
			writer_for(type).styleboxes({ { "split_bar_background", empty_box(all_sides(0)) } });
		}
	}

	void add_graph_edit() {
		TypeWriter graph = writer_for("GraphEdit");
		graph.icons({
				{ "zoom_out", icon_named("zoom_less") },
				{ "zoom_in", icon_named("zoom_more") },
				{ "zoom_reset", icon_named("zoom_reset") },
				{ "grid_toggle", icon_named("grid_toggle") },
				{ "minimap_toggle", icon_named("grid_minimap") },
				{ "snapping_toggle", icon_named("grid_snap") },
				{ "layout", icon_named("grid_layout") },
		});
		graph.styleboxes({
				{ "panel", flat_box(palette.box_normal, Margins{ 4, 4, 4, 5 }) },
				{ "panel_focus", focus_box },
				{ "menu_panel", flat_box(Color(0.24, 0.24, 0.24, 0.6), horizontal_vertical(4, 2)) },
		});
		graph.colors({
				{ "grid_minor", Color(1, 1, 1, 0.05) },
				{ "grid_major", Color(1, 1, 1, 0.2) },
				{ "selection_fill", Color(1, 1, 1, 0.3) },
				{ "selection_stroke", Color(1, 1, 1, 0.8) },
				{ "activity", palette.white },
				{ "connection_hover_tint_color", Color(0, 0, 0, 0.3) },
				{ "connection_valid_target_tint_color", Color(1, 1, 1, 0.4) },
				{ "connection_rim_color", palette.box_normal },
		});
		graph.constants({
				{ "connection_hover_thickness", 0 },
				{ "port_hotzone_inner_extent", truncated(22) },
				{ "port_hotzone_outer_extent", truncated(26) },
		});
	}

	// The title keeps square bottom corners so it joins the body below it.
	Ref<StyleBoxFlat> foldable_title_box(const Color &in_color) const {
		Ref<StyleBoxFlat> box = flat_box(in_color);
		box->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		box->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
		return box;
	}

	void add_foldable_container() {
		const Ref<StyleBoxFlat> body = flat_box(palette.box_normal);
		body->set_content_margin_all(base_margin);
		body->set_corner_radius(CORNER_TOP_LEFT, 0);
		body->set_corner_radius(CORNER_TOP_RIGHT, 0);

		TypeWriter foldable = writer_for("FoldableContainer");
		foldable.styleboxes({
				{ "title_panel", foldable_title_box(palette.box_pressed) },
				{ "title_hover_panel", foldable_title_box(palette.box_hover) },
				{ "title_collapsed_panel", flat_box(palette.box_pressed) },
				{ "title_collapsed_hover_panel", flat_box(palette.box_hover) },
				{ "panel", body },
				{ "focus", focus_outline() },
		});
		foldable.fonts({ { "font", Ref<Font>() } });
		foldable.font_sizes({ { "font_size", base_font_size } });
		foldable.colors({
				{ "font_color", palette.text },
				{ "hover_font_color", palette.text_hover },
				{ "collapsed_font_color", palette.text_pressed },
				{ "font_outline_color", palette.white },
		});
		foldable.icons({
				{ "expanded_arrow", icon_named("arrow_down") },
				{ "expanded_arrow_mirrored", icon_named("arrow_up") },
				{ "folded_arrow", icon_named("arrow_right") },
				{ "folded_arrow_mirrored", icon_named("arrow_left") },
		});
		foldable.constants({ { "outline_size", 0 }, { "h_separation", rounded(2) } });
	}

	void add_graph_edit_minimap() {
		const Ref<StyleBoxFlat> camera = flat_box(Color(0.65, 0.65, 0.65, 0.2), all_sides(0), 0);
		camera->set_border_color(Color(0.65, 0.65, 0.65, 0.45));
		camera->set_border_width_all(1);

		TypeWriter minimap = writer_for("GraphEditMinimap");
		minimap.styleboxes({
				{ "panel", flat_box(Color(0.24, 0.24, 0.24), all_sides(0)) },
				{ "camera", camera },
				{ "node", flat_box(palette.white, all_sides(0), 2) },
		});
		minimap.icons({ { "resizer", icon_named("resizer_nw") } });
		minimap.colors({ { "resizer_color", Color(1, 1, 1, 0.85) } });
	}

	// The in-editor overlay icons only exist in builds that have the editor.
	void add_debug_icons() {
#ifdef TOOLS_ENABLED
		writer_for("Debug").icons({
				{ "pivot", icon_named("debug_pivot") },
				{ "resize", icon_named("debug_resize") },
				{ "anchor", icon_named("debug_anchor") },
		});
#endif
	}

	void add_containers() {
		add_container_items();
		add_container_constants();
		add_container_styles();
		add_graph_edit();
		add_foldable_container();
		add_graph_edit_minimap();
		add_debug_icons();
	}

public:
	ThemeBuilder(const DefaultThemeFonts &in_fonts, float in_scale) :
			fonts(in_fonts), scale(in_scale) {
		theme.instantiate();
		make_icons();
		blank_icon = make_blank_icon();
		make_shared_boxes();
	}

	DefaultThemeContents build() {
		add_defaults();
		add_panel();
		add_buttons();
		add_label();
		add_text_inputs();
		add_range_controls();
		add_windows_and_popups();
		add_graph_nodes();
		add_lists_and_tabs();
		add_color_and_text_controls();
		add_containers();

		DefaultThemeContents contents;
		contents.theme = theme;
		contents.fallback_icon = icon_named("error_icon");
		// The red of the error icon.
		contents.fallback_style = outline_box(Color(1, 0.365, 0.365), all_sides(base_margin), 0, 2);
		return contents;
	}
};

Ref<Font> make_synthetic_variation(const Ref<Font> &in_base, float in_embolden, const Transform2D &in_transform) {
	Ref<FontVariation> variation;
	variation.instantiate();
	variation->set_base_font(in_base);
	variation->set_variation_embolden(in_embolden);
	variation->set_variation_transform(in_transform);
	return variation;
}

// The embedded font is picked for its small size, because it ships in the
// editor and in every export template.
Ref<Font> make_embedded_font(const DefaultThemeOptions &in_options) {
	Ref<FontFile> font;
	font.instantiate();
#ifdef BROTLI_ENABLED
	font->set_data_ptr(_font_OpenSans_SemiBold, _font_OpenSans_SemiBold_size);
	font->set_subpixel_positioning(in_options.subpixel_positioning);
	font->set_hinting(in_options.hinting);
	font->set_antialiasing(in_options.antialiasing);
	font->set_multichannel_signed_distance_field(in_options.msdf);
	font->set_generate_mipmaps(in_options.generate_mipmaps);
#endif
	return font;
}

} // namespace DefaultThemeBuild

DefaultThemeContents build_default_theme(const DefaultThemeFonts &in_fonts, float in_scale) {
	DefaultThemeBuild::ThemeBuilder builder(in_fonts, in_scale);
	return builder.build();
}

void install_default_theme(const DefaultThemeOptions &in_options) {
	const float scale = CLAMP(in_options.scale, 0.5, 8.0);

	DefaultThemeFonts fonts;
	fonts.regular = in_options.font.is_valid() ? in_options.font : DefaultThemeBuild::make_embedded_font(in_options);
	const Transform2D synthetic_italic(1.0, 0.2, 0.0, 1.0, 0.0, 0.0);
	fonts.bold = DefaultThemeBuild::make_synthetic_variation(fonts.regular, DefaultThemeBuild::synthetic_bold_strength, Transform2D());
	fonts.bold_italics = DefaultThemeBuild::make_synthetic_variation(fonts.regular, DefaultThemeBuild::synthetic_bold_strength, synthetic_italic);
	fonts.italics = DefaultThemeBuild::make_synthetic_variation(fonts.regular, 0.0, synthetic_italic);

	const DefaultThemeContents contents = build_default_theme(fonts, scale);

	ThemeDB *theme_db = ThemeDB::get_singleton();
	theme_db->set_default_theme(contents.theme);
	theme_db->set_fallback_base_scale(scale);
	theme_db->set_fallback_icon(contents.fallback_icon);
	theme_db->set_fallback_stylebox(contents.fallback_style);
	theme_db->set_fallback_font(fonts.regular);
	theme_db->set_fallback_font_size(static_cast<int>(DefaultThemeBuild::base_font_size * scale));
}
