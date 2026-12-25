/**************************************************************************/
/*  color_picker.h                                                        */

#pragma once

#include "scene/resources/shader.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/popup.h"

class AtlasTexture;
class ColorMode;
class ColorPickerShape;
class FileDialog;
class GridContainer;
class HSlider;
class Label;
class LineEdit;
class MarginContainer;
class MenuButton;
class PopupMenu;
class SpinBox;
class StyleBoxFlat;
class StyleBoxTexture;
class TextureRect;

// A clickable square showing one saved or recently used color.
class ColorPresetButton : public BaseButton {
	ORBLIT_CLASS(ColorPresetButton, BaseButton);

	Color preset_color;
	bool recent = false;

	struct ThemeCache {
		Ref<StyleBox> foreground_style;
		Ref<StyleBox> focus_style;

		Ref<Texture2D> background_icon;
		Ref<Texture2D> overbright_indicator;
	} theme_cache;

	void _draw_swatch();
	void _draw_flat_swatch(const Ref<StyleBoxFlat> &in_style, const Rect2 &in_rect);
	void _draw_textured_swatch(const Ref<StyleBoxTexture> &in_style, const Rect2 &in_rect);

protected:
	void _notification(int);
	static void register_members();

public:
	Color get_preset_color() const { return preset_color; }
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	ColorPresetButton(const Color &in_color, int in_size, bool in_recent);
};

// Picks a color with a shape to click, sliders, a text field and saved
// swatches. It can also read a color from the screen.
//
// `color` is what the user picked. `color_normalized` is the same color with
// its intensity taken out, so that every channel fits from 0 to 1. The sliders
// and shapes edit the normalized color.
class ColorPicker : public VBoxContainer {
	ORBLIT_CLASS(ColorPicker, VBoxContainer);

	// Shapes and modes read theme items and edit the picker's color directly.
	friend class ColorPickerShape;
	friend class ColorPickerShapeRectangle;
	friend class ColorPickerShapeWheel;
	friend class ColorPickerShapeCircle;
	friend class ColorPickerShapeVHSCircle;
	friend class ColorPickerShapeOKHSLCircle;
	friend class ColorPickerShapeOKRectangle;
	friend class ColorPickerShapeOKHSRectangle;
	friend class ColorPickerShapeOKHLRectangle;

	friend class ColorMode;
	friend class ColorModeChannels;
	friend class ColorModeRGB;
	friend class ColorModeLinear;
	friend class ColorModeHue;
	friend class ColorModeHSV;
	friend class ColorModeOKHSL;

public:
	enum ColorModeType {
		MODE_RGB,
		MODE_HSV,
		MODE_LINEAR = 2,
		MODE_OKHSL,

		MODE_MAX
	};

	enum PickerShapeType {
		SHAPE_HSV_RECTANGLE,
		SHAPE_HSV_WHEEL,
		SHAPE_VHS_CIRCLE,
		SHAPE_OKHSL_CIRCLE,
		SHAPE_NONE,
		SHAPE_OK_HS_RECTANGLE,
		SHAPE_OK_HL_RECTANGLE,

		SHAPE_MAX
	};

	static const int MODE_SLIDER_COUNT = 3;

	// Rows of the slider grid after the three that belong to the color mode.
	enum SliderIndex {
		SLIDER_INTENSITY = MODE_SLIDER_COUNT,
		SLIDER_ALPHA,

		SLIDER_MAX
	};

private:
	enum class MenuOption {
		MENU_SAVE,
		MENU_SAVE_AS,
		MENU_LOAD,
		MENU_QUICKLOAD,
		MENU_CLEAR,
	};

	struct SliderRow {
		Label *label = nullptr;
		HSlider *slider = nullptr;
		SpinBox *spin_box = nullptr;
	};

	static constexpr int MODE_BUTTON_COUNT = 3;
	static constexpr int PRESET_COLUMN_COUNT = 9;
	// The rows whose tracks the picker paints.
	static constexpr int TINTED_ROWS[] = { 0, 1, 2, SLIDER_ALPHA };
	// Seconds a direction is held before it repeats, then between repeats.
	static constexpr float GAMEPAD_REPEAT_DELAY = 1.0 / 2;
	static constexpr float GAMEPAD_REPEAT_INTERVAL = 1.0 / 30;

	// Swatches shared by every picker.
	static inline List<Color> preset_cache;
	static inline List<Color> recent_preset_cache;

	struct ThemeCache {
		float base_scale = 1.0;

		int content_margin = 0;
		int label_width = 0;

		int sv_height = 0;
		int sv_width = 0;
		int h_width = 0;

		bool center_slider_grabbers = true;

		Ref<StyleBox> picker_focus_rectangle;
		Ref<StyleBox> picker_focus_circle;
		Color focused_not_editing_cursor_color;
		Ref<Texture2D> menu_option;
		Ref<Texture2D> screen_picker;
		Ref<Texture2D> expanded_arrow;
		Ref<Texture2D> folded_arrow;
		Ref<Texture2D> add_preset;

		Ref<Texture2D> shape_rect;
		Ref<Texture2D> shape_rect_wheel;
		Ref<Texture2D> shape_circle;

		Ref<Texture2D> bar_arrow;
		Ref<Texture2D> sample_bg;
		Ref<Texture2D> sample_revert;
		Ref<StyleBox> sample_focus;
		Ref<Texture2D> overbright_indicator;
		Ref<Texture2D> picker_cursor;
		Ref<Texture2D> picker_cursor_bg;
		Ref<Texture2D> color_hue;

		Ref<Texture2D> color_script;
		Ref<Texture2D> color_copy;

		Ref<StyleBox> mode_button_normal;
		Ref<StyleBox> mode_button_pressed;
		Ref<StyleBox> mode_button_hover;
		Ref<StyleBox> mode_button_hover_pressed;

		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
	} theme_cache;

#ifdef TOOLS_ENABLED
	// Where swatches and choices are kept between sessions. Only the editor
	// sets it.
	Object *editor_settings = nullptr;
	Callable quick_open_callback;
	Callable palette_saved_callback;
#endif // TOOLS_ENABLED

	Color color;
	Color color_normalized;
	Color old_color;
	float intensity = 0.0;

	float h = 0.0;
	float s = 0.0;
	float v = 0.0;
	float ok_hsl_h = 0.0;
	float ok_hsl_s = 0.0;
	float ok_hsl_l = 0.0;
	// Set by whoever edited a hue component, so that the next conversion from
	// RGB does not overwrite it.
	bool hsv_cached = false;
	bool okhsl_cached = false;

	PickerShapeType current_shape = SHAPE_HSV_RECTANGLE;
	ColorModeType current_mode = MODE_RGB;
	LocalVector<ColorMode *> modes;
	LocalVector<ColorPickerShape *> shapes;

	bool edit_alpha = true;
	bool edit_intensity = true;
	bool colorize_sliders = true;
	bool display_old_color = false;
	bool deferred_mode_enabled = false;
	bool can_add_swatches = true;
	bool presets_visible = true;
	bool color_modes_visible = true;
	bool sampler_visible = true;
	bool sliders_visible = true;
	bool hex_visible = true;
	bool text_is_constructor = false;

	// True while the picker itself is writing into its sliders.
	bool updating = true;
	bool currently_dragging = false;
	bool text_changed = false;
	bool line_edit_mouse_release = false;
	float gamepad_repeat_timer = GAMEPAD_REPEAT_DELAY;

	MarginContainer *internal_margin = nullptr;
	HBoxContainer *shape_container = nullptr;

	HBoxContainer *sample_hbc = nullptr;
	Button *btn_pick = nullptr;
	TextureRect *sample = nullptr;
	MenuButton *btn_shape = nullptr;
	PopupMenu *shape_popup = nullptr;

	HBoxContainer *mode_hbc = nullptr;
	Button *mode_btns[MODE_BUTTON_COUNT] = {};
	Ref<ButtonGroup> mode_group;
	MenuButton *btn_mode = nullptr;
	PopupMenu *mode_popup = nullptr;

	GridContainer *slider_gc = nullptr;
	SliderRow slider_rows[SLIDER_MAX];

	HBoxContainer *hex_hbc = nullptr;
	Label *hex_label = nullptr;
	Button *text_type = nullptr;
	LineEdit *c_text = nullptr;
	Button *text_copy = nullptr;

	VBoxContainer *swatches_vbc = nullptr;
	Button *btn_preset = nullptr;
	MenuButton *menu_btn = nullptr;
	PopupMenu *options_menu = nullptr;
	Label *palette_name = nullptr;
	String palette_path;
	FileDialog *file_dialog = nullptr;
	GridContainer *preset_container = nullptr;
	Button *btn_add_preset = nullptr;
	Ref<ButtonGroup> preset_group;
	Button *btn_recent_preset = nullptr;
	HBoxContainer *recent_preset_hbc = nullptr;
	Ref<ButtonGroup> recent_preset_group;
	List<Color> presets;
	List<Color> recent_presets;
	bool presets_just_loaded = false;
	int prev_preset_size = 0;

	HBoxContainer *perm_hb = nullptr;

	// Picking from the screen or from a snapshot of the windows.
	Popup *picker_window = nullptr;
	TextureRect *picker_texture_rect = nullptr;
	TextureRect *picker_texture_zoom = nullptr;
	Panel *picker_preview = nullptr;
	Panel *picker_preview_color = nullptr;
	Ref<StyleBoxFlat> picker_preview_style_box;
	Ref<StyleBoxFlat> picker_preview_style_box_color;
	Color picker_color;
	Color pre_picking_color;
	bool is_picking_color = false;

	static inline int shape_to_index(PickerShapeType in_shape) {
		// SHAPE_NONE has no entry in `shapes`, and it sits in the middle of the
		// enum. The values cannot move without breaking saved projects.
		if (in_shape == SHAPE_NONE) {
			return -1;
		}
		return in_shape > SHAPE_NONE ? in_shape - 1 : in_shape;
	}

	static inline PickerShapeType index_to_shape(int in_index) {
		if (in_index == -1) {
			return SHAPE_NONE;
		}
		return PickerShapeType(in_index >= SHAPE_NONE ? in_index + 1 : in_index);
	}

	int _get_current_shape_index() const { return shape_to_index(current_shape); }
	float _get_track_height() const { return 16 * theme_cache.base_scale; }
	int _get_preset_size() const;
	Vector<float> _get_slider_values() const;

	MenuButton *_add_menu_button(Control *in_parent);
	void _block_input_while_open(PopupMenu *in_popup);
	void _build_sample_row(VBoxContainer *in_column);
	void _build_shapes();
	void _build_mode_row(VBoxContainer *in_column);
	void _build_slider_grid(VBoxContainer *in_column);
	void _add_slider_row(int in_index);
	void _connect_slider_row(int in_index);
	void _build_hex_row(VBoxContainer *in_column);
	void _set_up_text_type_button();
	void _build_swatches();
	void _build_recent_swatches();
	void _build_permission_hint(VBoxContainer *in_column);

	void _connect_screen_picker();
	bool _can_capture_screen() const;
	void _apply_theme();
	void _apply_button_theme();
	void _apply_text_row_theme();
	void _apply_shape_theme();
	void _apply_row_theme();
	void _apply_mode_button_theme();
	void _reset_sliders_theme();
	Ref<StyleBoxFlat> _make_plain_track() const;
	void _set_slider_tracks(const Ref<StyleBox> &in_track);

	void _split_color_intensity();
	void _update_color_from_normalized();
	Color _with_intensity(const Color &in_color) const;
	void _sync_hue_components();
	void _write_hue_components();
	void _apply_pick_color(const Color &in_color, bool in_update_sliders, bool in_split_intensity);

	void _update_controls();
	void _update_shape_controls();
	void _name_row(int in_index, const String &in_label, const String &in_spoken_name);
	void _set_row_visible(int in_index, bool in_visible);
	void _update_color(bool in_update_sliders = true);
	void _load_sliders();
	void _update_intensity_format();
	void _update_text_value();

	void _slider_drag_started();
	void _slider_moved();
	void _slider_drag_ended();
	void _slider_or_spin_input(const Ref<InputEvent> &in_event);
	void _line_edit_input(const Ref<InputEvent> &in_event);
	void _slider_draw(int in_which);
	void _alpha_slider_draw();
	void _mode_menu_pressed(ColorModeType in_mode);

	void _text_changed(const String &in_new_text);
	void _html_submitted(const String &in_html);
	Color _evaluate_color_expression(const String &in_text) const;
	void _html_focus_exit();
#ifdef TOOLS_ENABLED
	void _text_type_toggled();
#endif // TOOLS_ENABLED
	void _text_copy_pressed();

	Rect2 _get_old_sample_rect() const;
	void _restore_old_color();
	void _sample_input(const Ref<InputEvent> &in_event);
	void _sample_draw();
	void _draw_old_sample(const Rect2 &in_rect);
	void _draw_sample_rect(const Rect2 &in_rect, const Color &in_color);

	void _on_visibility_changed();
	void _update_permission_hint();
	void _req_permission();

	ColorPresetButton *_find_swatch(const Container *in_container, int in_first_child, const Color &in_color) const;
	void _add_preset_button(int in_size, const Color &in_color);
	void _add_recent_preset_button(int in_size, const Color &in_color);
	void _resize_swatches(int in_size);
	void _rebuild_swatches(int in_size);
	void _select_from_preset_container(const Color &in_color);
	bool _try_select_recent(const Color &in_color);
	void _apply_preset(const Color &in_color);
	void _preset_input(const Ref<InputEvent> &in_event, const Color &in_color);
	void _recent_preset_pressed(bool in_pressed, ColorPresetButton *in_preset);
	void _add_preset_pressed();
	void _mark_palette_edited(const String &in_base_name);
	void _fold_toggled(bool in_open, Button *in_header, Container *in_content);
	void _set_fold_icon(Button *in_header, bool in_open);

	void _store_setting(const char *in_key, const Variant &in_value);
	void _store_presets();
	void _store_swatch_order();
	void _store_recent_presets();
#ifdef TOOLS_ENABLED
	Variant _load_setting(const char *in_key, const Variant &in_fallback) const;
	void _load_colors(const char *in_key, List<Color> &r_cache, List<Color> &r_colors);
	void _show_stored_palette_name();
#endif // TOOLS_ENABLED

	Variant _get_drag_data_fw(const Point2 &in_point, Control *in_from_control);
	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) const;
	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control);

	void _fill_options_menu();
	void _add_menu_option(const StringName &in_icon, const String &in_label, MenuOption in_option, const String &in_tooltip);
	void _options_menu_pressed(int in_which);
	void _ensure_file_dialog();
	void _load_palette();
	void _save_palette();
	void _save_palette_as();
	void _clear_palette();
	void _palette_file_selected(const String &in_path);
	bool _try_read_palette(const String &in_path);
	bool _try_write_palette(const String &in_path);
	void _adopt_palette_path(const String &in_path);

	void _block_input_on_popup_show();
	void _enable_input_on_popup_hide();

	void _pick_button_pressed_native();
	void _native_cb(bool in_status, const Color &in_color);
	void _pick_from_screen();
	void _build_screen_picker();
	void _pick_from_window();
	void _build_window_picker();
	Rect2i _capture_embedder();
	Rect2i _capture_windows();
	void _build_pick_preview();
	void _add_zoom_view();
	void _show_zoom(const Ref<Texture2D> &in_source, const Vector2 &in_center);
	void _show_preview_color(const Color &in_color);
	void _follow_mouse_while_picking();
	void _repeat_gamepad_direction();
	void _screen_picker_input(const Ref<InputEvent> &in_event);
	void _forward_to_window_below(const Ref<InputEvent> &in_event);
	void _picker_texture_input(const Ref<InputEvent> &in_event);
	void _pick_finished();

protected:
	virtual void _update_theme_item_cache() override;

	void _notification(int);
	static void register_members();

public:
#ifdef TOOLS_ENABLED
	void set_editor_settings(Object *in_editor_settings);
	void set_quick_open_callback(const Callable &in_file_selected);
	void set_palette_saved_callback(const Callable &in_palette_saved);

	void _quick_open_palette_file_selected(const String &in_path);
#endif

	GridContainer *get_slider_container();

	void set_edit_alpha(bool in_show);
	bool is_editing_alpha() const;

	void set_edit_intensity(bool in_show);
	bool is_editing_intensity() const;

	void set_pick_color(const Color &in_color);
	Color get_pick_color() const;
	void set_old_color(const Color &in_color);
	Color get_old_color() const;

	void set_display_old_color(bool in_enabled);
	bool is_displaying_old_color() const;

	void set_picker_shape(PickerShapeType in_shape);
	PickerShapeType get_picker_shape() const;

	void add_preset(const Color &in_color);
	void add_recent_preset(const Color &in_color);
	void erase_preset(const Color &in_color);
	void erase_recent_preset(const Color &in_color);
	PackedColorArray get_presets() const;
	PackedColorArray get_recent_presets() const;
	void update_presets();
	void update_recent_presets();

	void set_color_mode(ColorModeType in_mode);
	ColorModeType get_color_mode() const;

	void set_colorize_sliders(bool in_colorize_sliders);
	bool is_colorizing_sliders() const;

	void set_deferred_mode(bool in_enabled);
	bool is_deferred_mode() const;

	void set_can_add_swatches(bool in_enabled);
	bool are_swatches_enabled() const;

	void set_presets_visible(bool in_visible);
	bool are_presets_visible() const;

	void set_modes_visible(bool in_visible);
	bool are_modes_visible() const;

	void set_sampler_visible(bool in_visible);
	bool is_sampler_visible() const;

	void set_sliders_visible(bool in_visible);
	bool are_sliders_visible() const;

	void set_hex_visible(bool in_visible);
	bool is_hex_visible() const;

	void set_focus_on_line_edit();
	void set_focus_on_picker_shape();

	ColorPicker();
	~ColorPicker();
};

class ColorPickerPopupPanel : public PopupPanel {
	virtual void _input_from_window(const Ref<InputEvent> &in_event) override;
};

// A button that shows a color and opens a ColorPicker under it.
class ColorPickerButton : public Button {
	ORBLIT_CLASS(ColorPickerButton, Button);

	// The picker is built on first use. It is costly, and most buttons in the
	// inspector are never opened.
	PopupPanel *popup = nullptr;
	ColorPicker *picker = nullptr;
	Color color;
	bool edit_alpha = true;
	bool edit_intensity = true;
	bool popup_was_open = false;

	struct ThemeCache {
		Ref<StyleBox> normal_style;
		Ref<Texture2D> background_icon;

		Ref<Texture2D> overbright_indicator;
	} theme_cache;

	void _about_to_popup();
	void _color_changed(const Color &in_color);
	void _modal_closed();

	virtual void pressed() override;

	void _update_picker();
	void _place_popup(const Size2 &in_minimum_size);
	void _focus_picker();

protected:
	// Draws the colour over the button. A subclass can show it another way.
	virtual void _draw_color();
	void _notification(int);
	static void register_members();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

public:
	void set_pick_color(const Color &in_color);
	Color get_pick_color() const;

	void set_edit_alpha(bool in_show);
	bool is_editing_alpha() const;

	void set_edit_intensity(bool in_show);
	bool is_editing_intensity() const;

	ColorPicker *get_picker();
	PopupPanel *get_popup();

	ColorPickerButton(const String &in_text = String());
};

DECLARE_VARIANT_ENUM(ColorPicker::PickerShapeType);
DECLARE_VARIANT_ENUM(ColorPicker::ColorModeType);
