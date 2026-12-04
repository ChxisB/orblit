/**************************************************************************/
/*  window.h                                                              */

#pragma once

#include "scene/resources/theme.h"
#include "scene/stage/viewport.h"
#include "systems/display/display_system_enums.h"

class Font;
class StyleBox;
class ThemeOwner;
class ThemeContext;

class Window : public Viewport {
	ORBLIT_CLASS(Window, Viewport);

public:
	// Keep synced with enum hint for `mode` property.
	enum Mode {
		MODE_WINDOWED = DisplaySystemEnums::WINDOW_MODE_WINDOWED,
		MODE_MINIMIZED = DisplaySystemEnums::WINDOW_MODE_MINIMIZED,
		MODE_MAXIMIZED = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED,
		MODE_FULLSCREEN = DisplaySystemEnums::WINDOW_MODE_FULLSCREEN,
		MODE_EXCLUSIVE_FULLSCREEN = DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN,
	};

	enum Flags {
		FLAG_RESIZE_DISABLED = DisplaySystemEnums::WINDOW_FLAG_RESIZE_DISABLED,
		FLAG_BORDERLESS = DisplaySystemEnums::WINDOW_FLAG_BORDERLESS,
		FLAG_ALWAYS_ON_TOP = DisplaySystemEnums::WINDOW_FLAG_ALWAYS_ON_TOP,
		FLAG_TRANSPARENT = DisplaySystemEnums::WINDOW_FLAG_TRANSPARENT,
		FLAG_NO_FOCUS = DisplaySystemEnums::WINDOW_FLAG_NO_FOCUS,
		FLAG_POPUP = DisplaySystemEnums::WINDOW_FLAG_POPUP,
		FLAG_EXTEND_TO_TITLE = DisplaySystemEnums::WINDOW_FLAG_EXTEND_TO_TITLE,
		FLAG_MOUSE_PASSTHROUGH = DisplaySystemEnums::WINDOW_FLAG_MOUSE_PASSTHROUGH,
		FLAG_SHARP_CORNERS = DisplaySystemEnums::WINDOW_FLAG_SHARP_CORNERS,
		FLAG_EXCLUDE_FROM_CAPTURE = DisplaySystemEnums::WINDOW_FLAG_EXCLUDE_FROM_CAPTURE,
		FLAG_POPUP_WM_HINT = DisplaySystemEnums::WINDOW_FLAG_POPUP_WM_HINT,
		FLAG_MINIMIZE_DISABLED = DisplaySystemEnums::WINDOW_FLAG_MINIMIZE_DISABLED,
		FLAG_MAXIMIZE_DISABLED = DisplaySystemEnums::WINDOW_FLAG_MAXIMIZE_DISABLED,
		FLAG_MAX = DisplaySystemEnums::WINDOW_FLAG_MAX,
	};

	enum ContentScaleMode {
		CONTENT_SCALE_MODE_DISABLED,
		CONTENT_SCALE_MODE_CANVAS_ITEMS,
		CONTENT_SCALE_MODE_VIEWPORT,
	};

	enum ContentScaleAspect {
		CONTENT_SCALE_ASPECT_IGNORE,
		CONTENT_SCALE_ASPECT_KEEP,
		CONTENT_SCALE_ASPECT_KEEP_WIDTH,
		CONTENT_SCALE_ASPECT_KEEP_HEIGHT,
		CONTENT_SCALE_ASPECT_EXPAND,
	};

	enum ContentScaleStretch {
		CONTENT_SCALE_STRETCH_FRACTIONAL,
		CONTENT_SCALE_STRETCH_INTEGER,
	};

	enum LayoutDirection {
		LAYOUT_DIRECTION_INHERITED,
		LAYOUT_DIRECTION_APPLICATION_LOCALE,
		LAYOUT_DIRECTION_LTR,
		LAYOUT_DIRECTION_RTL,
		LAYOUT_DIRECTION_SYSTEM_LOCALE,
		LAYOUT_DIRECTION_MAX,
	};

	enum {
		DEFAULT_WINDOW_SIZE = 100,
	};

	// Keep synced with enum hint for `initial_position` property and `display/window/size/initial_position_type` project setting.
	enum WindowInitialPosition {
		WINDOW_INITIAL_POSITION_ABSOLUTE,
		WINDOW_INITIAL_POSITION_CENTER_PRIMARY_SCREEN,
		WINDOW_INITIAL_POSITION_CENTER_MAIN_WINDOW_SCREEN,
		WINDOW_INITIAL_POSITION_CENTER_OTHER_SCREEN,
		WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_MOUSE_FOCUS,
		WINDOW_INITIAL_POSITION_CENTER_SCREEN_WITH_KEYBOARD_FOCUS,
	};

private:
	DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;
	bool initialized = false;

	String title;
	String displayed_title;
	String default_title;

	mutable int current_screen = 0;
	mutable Point2i position;
	mutable Size2i size = Size2i(DEFAULT_WINDOW_SIZE, DEFAULT_WINDOW_SIZE);
	mutable Size2i min_size;
	mutable Size2i max_size;
	mutable Vector<Vector2> mpath;
	mutable Mode mode = MODE_WINDOWED;
	mutable Mode toggle_fullscreen_windowed_mode = mode;
	mutable Mode toggle_fullscreen_mode = MODE_FULLSCREEN;
	mutable bool flags[FLAG_MAX] = {};
	bool visible = true;
	bool focused = false;
	WindowInitialPosition initial_position = WINDOW_INITIAL_POSITION_ABSOLUTE;
	bool force_native = false;

	mutable bool hdr_output_requested = false;

	void _update_viewport_for_hdr_output();

	bool fullscreen_shortcut_enabled = false;
	bool transient = false;
	bool transient_to_focused = false;
	bool exclusive = false;
	bool wrap_controls = false;
	bool updating_child_controls = false;
	bool updating_embedded_window = false;
	bool clamp_to_embedder = false;
	bool unparent_when_invisible = false;
	bool keep_title_visible = false;

	LayoutDirection layout_dir = LAYOUT_DIRECTION_INHERITED;

	void _update_child_controls();
	void _update_embedded_window();

	Size2i content_scale_size;
	ContentScaleMode content_scale_mode = CONTENT_SCALE_MODE_DISABLED;
	ContentScaleAspect content_scale_aspect = CONTENT_SCALE_ASPECT_IGNORE;
	ContentScaleStretch content_scale_stretch = CONTENT_SCALE_STRETCH_FRACTIONAL;
	real_t content_scale_factor = 1.0;

	RID accessibility_title_element;
	RID accessibility_announcement_element;
	String announcement;
	String accessibility_name;
	String accessibility_description;

	void _make_window();
	void _clear_window();
	void _update_from_window();
	void _accessibility_notify_enter(Entity *in_node_arg);
	void _accessibility_notify_exit(Entity *in_node_arg);

	void _accessibility_activate();
	void _accessibility_deactivate();

	bool _try_parent_dialog(Entity *in_from_node);

	Size2i max_size_used;

	Rect2i nonclient_area;

	Size2i _clamp_limit_size(const Size2i &in_limit_size);
	Size2i _clamp_window_size(const Size2i &in_size_arg);
	void _validate_limit_size();
	void _update_viewport_size();
	void _update_window_size();

	void _propagate_window_notification(Entity *in_node_arg, int in_notification);

	void _update_window_callbacks();

	Window *transient_parent = nullptr;
	Window *exclusive_child = nullptr;
	HashSet<Window *> transient_children;

	void _clear_transient();
	void _make_transient();
	void _set_transient_exclusive_child(bool in_clear_invalid = false);

	struct ContentLayout {
		Size2i render_size;
		Size2 override_size; // The size 2D content sees, or zero to use the render size.
		Rect2i screen_rect;
		Transform2D window_transform;
	};

	ContentLayout _get_content_layout() const;
	void _apply_embedder_oversampling(const Size2i &render_size);
	void _apply_native_window_size(const Size2i &min_size_limit, bool limits_crossed);

	uint32_t _get_flag_bits() const;
	Rect2i _get_initial_rect() const;
	void _send_state_to_native_window();
	void _unlink_native_transients();
	void _adopt_main_window();
	void _release_display_surface();

	static Viewport *_get_outer_viewport(const Viewport *viewport);
	Window *_find_ancestor_window() const;
	Size2 _get_embedder_area() const;
	void _join_embedder();
	void _leave_embedder();
	void _copy_embedder_hdr_output();

	bool _has_embedded_border() const;
	Vector2 _get_border_extent(Vector2 (StyleBox::*measure)() const) const;
	Transform2D _get_position_transform() const;
	template <typename Map>
	void _disconnect_overrides(const Map &overrides);
	void _follow_stage_settings();
	void _open_surface();
	void _announce_entered_visible();
	void _sync_native_window(bool is_shown);
	void _sync_embedding(Viewport *host);
	void _drop_focus();
	void _enter_stage();
	void _exit_stage();
	void _announce_visibility();
	void _refresh_theme_cache();

	void _handle_mouse_enter();
	void _handle_mouse_exit();
	void _handle_focus_in();
	void _handle_focus_out();
	void _announce_window_event(int notification_id, const StringName &signal);
	void _focus_deepest_exclusive_child();

	void _report_shown_to_screen_reader(bool is_native);
	void _report_hidden_to_screen_reader(bool is_native);
	void _queue_holder_accessibility_updates();
	void _update_accessibility_element();
	void _describe_embedded_accessibility(const RID &element);
	void _describe_native_accessibility(const RID &element);
	void _free_accessibility_elements();

	Rect2 _get_popup_area() const;
	void _popup_centered_in(const Rect2 &area, const Size2i &popup_size);
	void _place_popup(const Rect2i &rect, bool should_fit);
	void _remember_screen_of_position();
	void _keep_popup_in_view(bool should_fit);
	Rect2i _get_closest_screen_rect() const;

	bool _rtl_for_root_setting(int setting) const;
	bool _inherited_layout_rtl() const;
	void _send_displayed_title();
	Variant _get_theme_override(Theme::DataType type, const StringName &item) const;

	static Window *focused_window;

	ThemeOwner *theme_owner = nullptr;
	Ref<Theme> theme;
	StringName theme_type_variation;

	bool bulk_theme_override = false;
	Theme::ThemeIconMap theme_icon_override;
	Theme::ThemeStyleMap theme_style_override;
	Theme::ThemeFontMap theme_font_override;
	Theme::ThemeFontSizeMap theme_font_size_override;
	Theme::ThemeColorMap theme_color_override;
	Theme::ThemeConstantMap theme_constant_override;
	Theme::ThemeSoundMap theme_sound_override;

	mutable HashMap<StringName, Theme::ThemeIconMap> theme_icon_cache;
	mutable HashMap<StringName, Theme::ThemeStyleMap> theme_style_cache;
	mutable HashMap<StringName, Theme::ThemeFontMap> theme_font_cache;
	mutable HashMap<StringName, Theme::ThemeFontSizeMap> theme_font_size_cache;
	mutable HashMap<StringName, Theme::ThemeColorMap> theme_color_cache;
	mutable HashMap<StringName, Theme::ThemeConstantMap> theme_constant_cache;
	mutable HashMap<StringName, Theme::ThemeSoundMap> theme_audio_cache;

	void _theme_changed();
	void _notify_theme_override_changed();
	void _invalidate_theme_cache();

	struct ThemeCache {
		Ref<StyleBox> embedded_border;
		Ref<StyleBox> embedded_unfocused_border;

		Ref<Font> title_font;
		int title_font_size = 0;
		Color title_color;
		int title_height = 0;
		Color title_outline_modulate;
		int title_outline_size = 0;

		Ref<Texture2D> close;
		Ref<Texture2D> close_pressed;
		int close_h_offset = 0;
		int close_v_offset = 0;

		int resize_margin = 0;
	} theme_cache;

	void _settings_changed();

	Viewport *embedder = nullptr;

	Transform2D window_transform;

	friend class Viewport; //friend back, can call the methods below

	void _window_input(const Ref<InputEvent> &in_ev);
	void _window_input_text(const String &in_text, bool in_emit_signal = false);
	void _window_drop_files(const Vector<String> &in_files_arg);
	void _rect_changed_callback(const Rect2i &in_callback);
	void _event_callback(DisplaySystemEnums::WindowEvent in_event);
	virtual bool _can_consume_input_events() const override;

	bool mouse_in_window = false;
	void _update_mouse_over(Vector2 in_pos_arg) override;
	void _mouse_leave_viewport() override;

	void _update_displayed_title();

	static int root_layout_direction;

protected:
	virtual void _popup_base(const Rect2i &in_screen_rect = Rect2i());
	virtual void _pre_popup(const Size2i &in_size_arg) {} // Called after "about_to_popup", but before window is shown.
	virtual Rect2i _popup_adjust_rect() const { return Rect2i(); }
	virtual void _post_popup() {}

	virtual void _update_theme_item_cache();
	virtual void _input_from_window(const Ref<InputEvent> &in_event) {}

	void _notification(int in_what);
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	void _accessibility_action_grab_focus(const Variant &in_data_arg) {
		grab_focus();
	}

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	virtual String _get_accessibility_name() const;

	ORBLIT_VIRTUAL0RC(Vector2, _get_contents_minimum_size)

public:
	enum {
		NOTIFICATION_VISIBILITY_CHANGED = 30,
		NOTIFICATION_POST_POPUP = 31,
		NOTIFICATION_THEME_CHANGED = 32
	};

	PackedStringArray get_accessibility_configuration_warnings() const override;

	static void set_root_layout_direction(int in_root_dir);
	static Window *get_from_id(DisplaySystemEnums::WindowID in_window_id);

	RID get_accessibility_element() const override;
	virtual RID get_focused_accessibility_element() const override;

	void set_title(const String &in_title);
	void set_default_title(const String &in_title);
	String get_title() const;
	String get_displayed_title() const;

	void set_initial_position(WindowInitialPosition in_initial_position);
	WindowInitialPosition get_initial_position() const;

	void set_force_native(bool in_force_native);
	bool get_force_native() const;

	void set_current_screen(int in_screen);
	int get_current_screen() const;

	void set_position(const Point2i &in_position);
	Point2i get_position() const;
	void move_to_center();

	void set_size(const Size2i &in_size_arg);
	Size2i get_size() const;
	void reset_size();

	Point2i get_position_with_decorations() const;
	Size2i get_size_with_decorations() const;

	void set_max_size(const Size2i &in_max_size);
	Size2i get_max_size() const;

	void set_min_size(const Size2i &in_min_size);
	Size2i get_min_size() const;

	void set_mode(Mode in_mode);
	Mode get_mode() const;

	void set_fullscreen_shortcut_enabled(bool in_enabled);
	bool is_fullscreen_shortcut_enabled() const;

	void set_flag(Flags p_flag, bool in_enabled);
	bool get_flag(Flags p_flag) const;

	bool is_popup() const;

	void set_hdr_output_requested(bool in_enabled);
	bool is_hdr_output_requested() const;
	float get_output_max_linear_value() const;

	bool is_maximize_allowed() const;

	void request_attention();
	void set_taskbar_progress_value(float in_value);
	void set_taskbar_progress_state(DisplaySystemEnums::ProgressState in_state_arg);

	virtual void set_visible(bool in_visible);
	bool is_visible() const;

	void update_mouse_cursor_state() override;

	void show();
	void hide();

	void set_transient(bool in_transient);
	bool is_transient() const;

	void set_transient_to_focused(bool in_transient_to_focused);
	bool is_transient_to_focused() const;

	void set_exclusive(bool in_exclusive);
	bool is_exclusive() const;

	void set_clamp_to_embedder(bool in_enable);
	bool is_clamped_to_embedder() const;

	void set_unparent_when_invisible(bool in_unparent);

	bool is_in_edited_scene_root() const;

	bool can_draw() const;

	void set_ime_active(bool in_active);
	void set_ime_position(const Point2i &in_pos_arg);
	void set_ime_rect(const Rect2i &in_rect_arg);

	bool is_embedded() const;
	Viewport *get_embedder() const;

	void set_content_scale_size(const Size2i &in_size_arg);
	Size2i get_content_scale_size() const;

	void set_content_scale_mode(ContentScaleMode in_mode);
	ContentScaleMode get_content_scale_mode() const;

	void set_content_scale_aspect(ContentScaleAspect in_aspect);
	ContentScaleAspect get_content_scale_aspect() const;

	void set_content_scale_stretch(ContentScaleStretch in_stretch);
	ContentScaleStretch get_content_scale_stretch() const;

	void set_keep_title_visible(bool in_title_visible);
	bool get_keep_title_visible() const;

	void set_content_scale_factor(real_t in_factor);
	real_t get_content_scale_factor() const;

	void set_nonclient_area(const Rect2i &in_rect_arg);
	Rect2i get_nonclient_area() const;

	void set_mouse_passthrough_polygon(const Vector<Vector2> &in_region_arg);
	Vector<Vector2> get_mouse_passthrough_polygon() const;

	void set_wrap_controls(bool in_enable);
	bool is_wrapping_controls() const;
	void child_controls_changed();

	Window *get_exclusive_child() const { return exclusive_child; }
	const HashSet<Window *> &get_transient_children() const { return transient_children; }
	Window *get_parent_visible_window() const;
	Window *get_non_popup_window() const;
	Viewport *get_parent_viewport() const;

	void popup(const Rect2i &in_screen_rect = Rect2i());
	void popup_on_parent(const Rect2i &in_parent_rect);
	void popup_centered(const Size2i &in_minsize = Size2i());
	void popup_centered_ratio(float in_ratio = 0.8);
	void popup_centered_clamped(const Size2i &in_size_arg = Size2i(), float in_fallback_ratio = 0.75);

	void popup_exclusive(Entity *in_from_node, const Rect2i &in_screen_rect = Rect2i());
	void popup_exclusive_on_parent(Entity *in_from_node, const Rect2i &in_parent_rect);
	void popup_exclusive_centered(Entity *in_from_node, const Size2i &in_minsize = Size2i());
	void popup_exclusive_centered_ratio(Entity *in_from_node, float in_ratio = 0.8);
	void popup_exclusive_centered_clamped(Entity *in_from_node, const Size2i &in_size_arg = Size2i(), float in_fallback_ratio = 0.75);

	Rect2i fit_rect_in_parent(Rect2i in_rect_arg, const Rect2i &in_parent_rect) const;
	Size2 get_contents_minimum_size() const;
	Size2 get_clamped_minimum_size() const;

	void grab_focus();
	bool has_focus() const;
	bool has_focus_or_active_popup() const;

	void start_drag();
	void start_resize(DisplaySystemEnums::WindowResizeEdge in_edge);

	Rect2i get_usable_parent_rect() const;

	void set_accessibility_name(const String &in_name_arg);
	String get_accessibility_name() const;

	void set_accessibility_description(const String &in_description);
	String get_accessibility_description() const;

	void accessibility_announcement(const String &in_announcement);

	virtual Transform2D get_accessibility_transform() const override;

	// Internationalization.

	void set_layout_direction(LayoutDirection in_direction);
	LayoutDirection get_layout_direction() const;
	bool is_layout_rtl() const;

	// Theming.

	void set_theme_owner_node(Entity *in_node_arg);
	Entity *get_theme_owner_node() const;
	bool has_theme_owner_node() const;

	void set_theme_context(ThemeContext *in_context_arg, bool in_propagate = true);

	void set_theme(const Ref<Theme> &in_theme);
	Ref<Theme> get_theme() const;

	void set_theme_type_variation(const StringName &in_theme_type);
	StringName get_theme_type_variation() const;

	void begin_bulk_theme_override();
	void end_bulk_theme_override();

	void add_theme_icon_override(const StringName &in_name_arg, const Ref<Texture2D> &in_icon);
	void add_theme_style_override(const StringName &in_name_arg, const Ref<StyleBox> &in_style);
	void add_theme_font_override(const StringName &in_name_arg, const Ref<Font> &in_font);
	void add_theme_font_size_override(const StringName &in_name_arg, int in_font_size);
	void add_theme_color_override(const StringName &in_name_arg, const Color &in_color);
	void add_theme_constant_override(const StringName &in_name_arg, int in_constant);
	void add_theme_sound_override(const StringName &in_name_arg, const Ref<AudioStream> &in_sound);

	void remove_theme_icon_override(const StringName &in_name_arg);
	void remove_theme_style_override(const StringName &in_name_arg);
	void remove_theme_font_override(const StringName &in_name_arg);
	void remove_theme_font_size_override(const StringName &in_name_arg);
	void remove_theme_color_override(const StringName &in_name_arg);
	void remove_theme_constant_override(const StringName &in_name_arg);
	void remove_theme_sound_override(const StringName &in_name_arg);

	Ref<Texture2D> get_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	Ref<StyleBox> get_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	Ref<Font> get_theme_font(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	int get_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	Color get_theme_color(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	int get_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	Ref<AudioStream> get_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	Variant get_theme_item(Theme::DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
#ifdef TOOLS_ENABLED
	Ref<Texture2D> get_editor_theme_icon(const StringName &in_name_arg) const;
#endif

	bool has_theme_icon_override(const StringName &in_name_arg) const;
	bool has_theme_stylebox_override(const StringName &in_name_arg) const;
	bool has_theme_font_override(const StringName &in_name_arg) const;
	bool has_theme_font_size_override(const StringName &in_name_arg) const;
	bool has_theme_color_override(const StringName &in_name_arg) const;
	bool has_theme_constant_override(const StringName &in_name_arg) const;
	bool has_theme_sound_override(const StringName &in_name_arg) const;

	bool has_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_font(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_color(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	bool has_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;

	float get_theme_default_base_scale() const;
	Ref<Font> get_theme_default_font() const;
	int get_theme_default_font_size() const;

	virtual Transform2D get_final_transform() const override;
	virtual Transform2D get_screen_transform_internal(bool in_absolute_position = false) const override;
	virtual Transform2D get_popup_base_transform() const override;
	virtual Transform2D get_popup_base_transform_native() const override;
	virtual Viewport *get_section_root_viewport() const override;
	virtual bool is_attached_in_viewport() const override;

	Rect2i get_parent_rect() const;
	virtual DisplaySystemEnums::WindowID get_window_id() const override;
	static Window *get_focused_window() { return focused_window; }

	virtual Size2 _get_contents_minimum_size() const;

	Window();
	~Window();
};

DECLARE_VARIANT_ENUM(Window::Mode);
DECLARE_VARIANT_ENUM(Window::Flags);
DECLARE_VARIANT_ENUM(Window::ContentScaleMode);
DECLARE_VARIANT_ENUM(Window::ContentScaleAspect);
DECLARE_VARIANT_ENUM(Window::ContentScaleStretch);
DECLARE_VARIANT_ENUM(Window::LayoutDirection);
DECLARE_VARIANT_ENUM(Window::WindowInitialPosition);
