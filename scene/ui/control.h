/**************************************************************************/
/*  control.h                                                             */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "scene/resources/theme.h"
#include "scene/stage/canvas_item.h"
#include "systems/display/accessibility_system_enums.h"

class Label;
class Panel;
class ScrollContainer;
class ThemeContext;
class ThemeOwner;
class Viewport;
struct Transform2D;

class Control : public CanvasItem {
	ORBLIT_CLASS(Control, CanvasItem);

#ifdef TOOLS_ENABLED
	bool saving = false;
#endif // TOOLS_ENABLED

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::CONTROL;

	enum Anchor {
		ANCHOR_BEGIN = 0,
		ANCHOR_END = 1
	};

	enum GrowDirection {
		GROW_DIRECTION_BEGIN,
		GROW_DIRECTION_END,
		GROW_DIRECTION_BOTH
	};

	enum FocusMode {
		FOCUS_NONE,
		FOCUS_CLICK,
		FOCUS_ALL,
		FOCUS_ACCESSIBILITY,
	};

	enum FocusBehaviorRecursive {
		FOCUS_BEHAVIOR_INHERITED,
		FOCUS_BEHAVIOR_DISABLED,
		FOCUS_BEHAVIOR_ENABLED,
	};

	enum SizeFlags {
		SIZE_SHRINK_BEGIN = 0,
		SIZE_FILL = 1,
		SIZE_EXPAND = 2,
		SIZE_SHRINK_CENTER = 4,
		SIZE_SHRINK_END = 8,
		SIZE_MAXIMIZE = 16,

		SIZE_EXPAND_FILL = SIZE_EXPAND | SIZE_FILL,
	};

	enum MouseFilter {
		MOUSE_FILTER_STOP,
		MOUSE_FILTER_PASS,
		MOUSE_FILTER_IGNORE
	};

	enum MouseBehaviorRecursive {
		MOUSE_BEHAVIOR_INHERITED,
		MOUSE_BEHAVIOR_DISABLED,
		MOUSE_BEHAVIOR_ENABLED,
	};

	// Keep synced with InputClassEnums and DisplaySystemEnums enums.
	enum CursorShape {
		CURSOR_ARROW,
		CURSOR_IBEAM,
		CURSOR_POINTING_HAND,
		CURSOR_CROSS,
		CURSOR_WAIT,
		CURSOR_BUSY,
		CURSOR_DRAG,
		CURSOR_CAN_DROP,
		CURSOR_FORBIDDEN,
		CURSOR_VSIZE,
		CURSOR_HSIZE,
		CURSOR_BDIAGSIZE,
		CURSOR_FDIAGSIZE,
		CURSOR_MOVE,
		CURSOR_VSPLIT,
		CURSOR_HSPLIT,
		CURSOR_HELP,
		CURSOR_MAX
	};

	enum LayoutPreset {
		PRESET_TOP_LEFT,
		PRESET_TOP_RIGHT,
		PRESET_BOTTOM_LEFT,
		PRESET_BOTTOM_RIGHT,
		PRESET_CENTER_LEFT,
		PRESET_CENTER_TOP,
		PRESET_CENTER_RIGHT,
		PRESET_CENTER_BOTTOM,
		PRESET_CENTER,
		PRESET_LEFT_WIDE,
		PRESET_TOP_WIDE,
		PRESET_RIGHT_WIDE,
		PRESET_BOTTOM_WIDE,
		PRESET_VCENTER_WIDE,
		PRESET_HCENTER_WIDE,
		PRESET_FULL_RECT
	};

	enum LayoutPresetMode {
		PRESET_MODE_MINSIZE,
		PRESET_MODE_KEEP_WIDTH,
		PRESET_MODE_KEEP_HEIGHT,
		PRESET_MODE_KEEP_SIZE
	};

	enum LayoutMode {
		LAYOUT_MODE_POSITION,
		LAYOUT_MODE_ANCHORS,
		LAYOUT_MODE_CONTAINER,
		LAYOUT_MODE_UNCONTROLLED,
	};

	enum LayoutDirection {
		LAYOUT_DIRECTION_INHERITED,
		LAYOUT_DIRECTION_APPLICATION_LOCALE,
		LAYOUT_DIRECTION_LTR,
		LAYOUT_DIRECTION_RTL,
		LAYOUT_DIRECTION_SYSTEM_LOCALE,
		LAYOUT_DIRECTION_MAX,
	};

	enum TextDirection {
		TEXT_DIRECTION_AUTO = TextSystem::DIRECTION_AUTO,
		TEXT_DIRECTION_LTR = TextSystem::DIRECTION_LTR,
		TEXT_DIRECTION_RTL = TextSystem::DIRECTION_RTL,
		TEXT_DIRECTION_INHERITED = TextSystem::DIRECTION_INHERITED,
	};

	enum AutoFocusStrategy {
		STRATEGY_LEGACY,
		STRATEGY_BALLOON,
	};

private:
	struct CComparator {
		bool operator()(const Control *in_a_arg, const Control *in_b_arg) const {
			if (in_a_arg->get_canvas_layer() == in_b_arg->get_canvas_layer()) {
				return in_b_arg->is_greater_than(in_a_arg);
			}

			return in_a_arg->get_canvas_layer() < in_b_arg->get_canvas_layer();
		}
	};

	// This Data struct is to avoid namespace pollution in derived classes.
	struct Data {
		struct OffsetTransform {
			static constexpr Vector2 DEFAULT_TRANSLATION_ABSOLUTE = Vector2();
			static constexpr Vector2 DEFAULT_TRANSLATION_RELATIVE = Vector2();
			static constexpr Vector2 DEFAULT_SCALE = Vector2(1, 1);
			static constexpr real_t DEFAULT_ROTATION = 0.0;
			static constexpr Vector2 DEFAULT_PIVOT_ABSOLUTE = Vector2();
			static constexpr Vector2 DEFAULT_PIVOT_RELATIVE = Vector2(0.5, 0.5);
			static constexpr bool DEFAULT_VISUAL_ONLY = true;

			bool enabled = false;
			Vector2 translation_absolute = DEFAULT_TRANSLATION_ABSOLUTE;
			Vector2 translation_relative = DEFAULT_TRANSLATION_RELATIVE;
			Vector2 scale = DEFAULT_SCALE;
			real_t rotation = DEFAULT_ROTATION;
			Vector2 pivot_absolute = DEFAULT_PIVOT_ABSOLUTE;
			Vector2 pivot_relative = DEFAULT_PIVOT_RELATIVE;
			bool visual_only = DEFAULT_VISUAL_ONLY;
		};

		bool initialized = false;

		// Global relations.

		List<Control *>::Element *RI = nullptr;

		Control *parent_control = nullptr;
		Window *parent_window = nullptr;
		CanvasItem *parent_canvas_item = nullptr;
		Callable forward_drag;
		Callable forward_can_drop;
		Callable forward_drop;

		// Positioning and sizing.

		LayoutMode stored_layout_mode = LayoutMode::LAYOUT_MODE_POSITION;
		bool stored_use_custom_anchors = false;

		real_t offset[4] = { 0.0, 0.0, 0.0, 0.0 };
		real_t anchor[4] = { ANCHOR_BEGIN, ANCHOR_BEGIN, ANCHOR_BEGIN, ANCHOR_BEGIN };
		FocusMode focus_mode = FOCUS_NONE;
		FocusBehaviorRecursive focus_behavior_recursive = FOCUS_BEHAVIOR_INHERITED;
		bool parent_focus_behavior_recursive_enabled = false;
		GrowDirection h_grow = GROW_DIRECTION_END;
		GrowDirection v_grow = GROW_DIRECTION_END;

		real_t rotation = 0.0;
		Vector2 scale = Vector2(1, 1);
		Vector2 pivot_offset;
		Vector2 pivot_offset_ratio;

		OffsetTransform *offset_transform = nullptr;

		Point2 pos_cache;
		Size2 size_cache;

		mutable Size2 maximum_size_cache;
		mutable bool maximum_size_valid = false;

		mutable Size2 parent_maximum_size_cache = Size2(-1, -1);

		Size2 last_maximum_size;
		bool updating_last_maximum_size = false;
		bool block_maximum_size_adjust = false;

		mutable Size2 minimum_size_cache;
		mutable bool minimum_size_valid = false;

		Size2 last_minimum_size;
		bool updating_last_minimum_size = false;
		bool block_minimum_size_adjust = false;

		mutable Size2 desired_size_cache;
		mutable bool desired_size_valid = false;

		Size2 last_desired_size;
		bool updating_last_desired_size = false;

		bool expanded_by_desired_size = false;

		bool layout_pending = false;

		bool size_warning = true;

		// Container sizing.

		BitField<SizeFlags> h_size_flags = SIZE_FILL;
		BitField<SizeFlags> v_size_flags = SIZE_FILL;
		real_t expand = 1.0;
		Size2 custom_maximum_size = Size2(-1, -1);
		Size2 custom_minimum_size;

		bool propagate_maximum_size = false;

		// Input events and rendering.

		MouseFilter mouse_filter = MOUSE_FILTER_STOP;
		MouseBehaviorRecursive mouse_behavior_recursive = MOUSE_BEHAVIOR_INHERITED;
		bool parent_mouse_behavior_recursive_enabled = true;
		bool force_pass_scroll_events = true;

		bool clip_contents = false;
		bool disable_visibility_clip = false;

		CursorShape default_cursor = CURSOR_ARROW;

		// Focus.

		EntityPath focus_neighbor[4];
		EntityPath focus_next;
		EntityPath focus_prev;

		ObjectID shortcut_context;

		// Accessibility.

		String accessibility_name;
		String accessibility_description;
		AccessibilitySystemEnums::AccessibilityLiveMode accessibility_live = AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_OFF;

		TypedArray<EntityPath> accessibility_controls_nodes;
		TypedArray<EntityPath> accessibility_described_by_nodes;
		TypedArray<EntityPath> accessibility_labeled_by_nodes;
		TypedArray<EntityPath> accessibility_flow_to_nodes;

		// Theming.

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

		// Internationalization.

		LayoutDirection layout_dir = LAYOUT_DIRECTION_INHERITED;
		mutable bool is_rtl_dirty = true;
		mutable bool is_rtl = false;

		bool localize_numeral_system = true;

		// Extra properties.

		String tooltip;
		StringName translation_context;
		AutoTranslateMode tooltip_auto_translate_mode = AUTO_TRANSLATE_MODE_INHERIT;

	} data;

	// Dynamic properties.

	Variant _get_theme_override(Theme::DataType type, const StringName &item) const;

	// Global relations.

	friend class Viewport;

	// Positioning and sizing.

	void _update_canvas_item_transform();
	Transform2D _get_internal_transform() const;

	void _set_anchor(Side in_side, real_t in_anchor);
	void _set_position(const Point2 &in_point);
	void _set_global_position(const Point2 &in_point);
	void _set_size(const Size2 &in_size_arg);

	void _compute_layout_rect(Rect2 in_rect_arg, bool in_keep_offsets = false);

	void _set_layout_mode(LayoutMode in_mode);
	void _update_layout_mode();
	LayoutMode _get_layout_mode() const;
	LayoutMode _get_default_layout_mode() const;
	void _set_anchors_layout_preset(int in_preset);
	int _get_anchors_layout_preset() const;

	void _update_maximum_size_cache() const;
	void _update_maximum_size();
	void _update_minimum_size_cache() const;
	void _update_minimum_size();
	void _update_desired_size_cache() const;
	void _update_desired_size();
	void _grow_to_desired_size();
	void _size_changed();
	Rect2 _get_anchored_rect(const Rect2 &parent_rect) const;
	void _apply_layout(const Rect2 &rect);
	void _pass_maximum_size_to_children();
	void _invalidate_upwards(bool Data::*valid);

	// Canvas.

	bool _has_control_ancestor_on_canvas() const;
	void _enter_canvas();
	void _exit_canvas();

	// Layout direction.

	bool _compute_layout_rtl() const;
	bool _inherited_layout_rtl() const;
	bool _rtl_for_root_setting(int setting) const;

	// Accessibility.

	void _update_accessibility();
	void _offer_accessibility_actions(const RID &element);
	void _describe_drop_target(const RID &element);
	void _link_accessibility_relations(const RID &element);

	void _top_level_changed() override;
	void _top_level_changed_on_parent() override;

	void _clear_size_warning();

	// Input events.

	void _call_gui_input(const Ref<InputEvent> &in_event);

	// Mouse Filter.

	bool _is_mouse_filter_enabled() const;
	void _update_mouse_behavior_recursive();
	void _propagate_mouse_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited);

	// Focus.

	struct NeighborSearch;
	using FocusStep = Control *(Control::*)(Control *, int &) const;

	Control *_get_focus_neighbor(Side in_side, int in_count = 0);
	Control *_search_focus_neighbor(Side side);
	void _search_scroller(NeighborSearch &search, ScrollContainer &scroller);
	void _search_subtree(NeighborSearch &search, Entity *node, const Rect2 &clamp);
	bool _is_left_out_of_search(const Entity *node) const;
	void _consider_neighbor(NeighborSearch &search, Control &candidate, const Rect2 &clamp);
	Control *_get_focus_target(const EntityPath &path, const char *label) const;
	Control *_walk_to_focus_stop(FocusStep step) const;
	Control *_step_focus_forward(Control *from, int &window_index) const;
	Control *_step_focus_backward(Control *from, int &window_index) const;
	bool _is_screen_reader_active() const;
	bool _is_focus_mode_enabled() const;
	void _update_focus_behavior_recursive();
	void _propagate_focus_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited);

	// Focus Strategies.
	real_t _score_neighbor(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp);
	real_t _focus_strategy_legacy(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp);
	real_t _focus_strategy_balloon_candidate_score(const Vector2 &in_start, const Vector2 &in_dir_arg, const Pair<Vector2, Vector2> &in_edge);
	real_t _focus_strategy_balloon(const Vector2 &in_dir_arg, const Control &in_candidate, const Rect2 &in_clamp);

	// Theming.

	void _theme_changed();
	void _notify_theme_override_changed();
	void _invalidate_theme_cache();
	template <typename Map, typename Resource>
	void _put_watched_override(Map &overrides, const StringName &name, const Resource &resource);
	template <typename Map>
	void _erase_watched_override(Map &overrides, const StringName &name);

	void _ensure_allocated_offset_transform();

	// Extra properties.

	static int root_layout_direction;

protected:
	// Dynamic properties.

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

	// Localization

	virtual StringName _get_translation_context_with_override(const StringName &in_context_arg) const override;

	// Theming.

	virtual void _update_theme_item_cache();

	// Internationalization.

	virtual TypedArray<Vector3i> structured_text_parser(TextSystem::StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const;

	// Base object overrides.

	void _notification(int in_notification);
	static void register_members();

	void _accessibility_action_foucs(const Variant &in_data_arg);
	void _accessibility_action_blur(const Variant &in_data_arg);
	void _accessibility_action_show_tooltip(const Variant &in_data_arg);
	void _accessibility_action_hide_tooltip(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg);

	// Focus.
	bool _is_focusable() const;

	// Entity overrides.

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	// Exposed virtual methods.

	ORBLIT_VIRTUAL1RC(bool, _has_point, Vector2)
	ORBLIT_VIRTUAL2RC(TypedArray<Vector3i>, _structured_text_parser, Array, String)
	ORBLIT_VIRTUAL0RC(Vector2, _get_maximum_size)
	ORBLIT_VIRTUAL0RC(Vector2, _get_minimum_size)
	ORBLIT_VIRTUAL1RC(String, _get_tooltip, Vector2)
	ORBLIT_VIRTUAL1RC(AutoTranslateMode, _get_tooltip_auto_translate_mode_at, Vector2)

	ORBLIT_VIRTUAL1R(Variant, _get_drag_data, Vector2)
	ORBLIT_VIRTUAL2RC(bool, _can_drop_data, Vector2, Variant)
	ORBLIT_VIRTUAL2(_drop_data, Vector2, Variant)
	ORBLIT_VIRTUAL1RC(Object *, _make_custom_tooltip, String)

	ORBLIT_VIRTUAL1RC(int, _get_cursor_shape, Vector2)

	ORBLIT_VIRTUAL0RC(String, _accessibility_get_contextual_info);
	ORBLIT_VIRTUAL1RC(String, _get_accessibility_container_name, RequiredParam<const Entity>)

	ORBLIT_VIRTUAL1(_gui_input, RequiredParam<InputEvent>)

public:
	enum {
		NOTIFICATION_RESIZED = 40,
		NOTIFICATION_MOUSE_ENTER = 41,
		NOTIFICATION_MOUSE_EXIT = 42,
		NOTIFICATION_FOCUS_ENTER = 43,
		NOTIFICATION_FOCUS_EXIT = 44,
		NOTIFICATION_THEME_CHANGED = 45,
		NOTIFICATION_SCROLL_BEGIN = 47,
		NOTIFICATION_SCROLL_END = 48,
		NOTIFICATION_LAYOUT_DIRECTION_CHANGED = 49,
		NOTIFICATION_MOUSE_ENTER_SELF = 60,
		NOTIFICATION_MOUSE_EXIT_SELF = 61,
	};

	// Editor plugin interoperability.

#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_position(const Point2 &in_position) override;
	virtual Point2 _edit_get_position() const override;

	virtual void _edit_set_scale(const Size2 &in_scale) override;
	virtual Size2 _edit_get_scale() const override;

	virtual void _edit_set_rect(const Rect2 &in_edit_rect) override;

	virtual void _edit_set_rotation(real_t in_rotation) override;
	virtual real_t _edit_get_rotation() const override;
	virtual bool _edit_use_rotation() const override;

	virtual void _edit_set_pivot(const Point2 &in_pivot) override;
	virtual Point2 _edit_get_pivot() const override;
	virtual bool _edit_use_pivot() const override;

	virtual Size2 _edit_get_minimum_size() const override;

	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

	virtual void reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform = true) override;

	// Editor integration.

	static void set_root_layout_direction(int in_root_dir);

	PackedStringArray get_configuration_warnings() const override;
	PackedStringArray get_accessibility_configuration_warnings() const override;
#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif //TOOLS_ENABLED

	virtual bool is_text_field() const;

	// Global relations.

	Control *get_parent_control() const;
	Window *get_parent_window() const;
	Control *get_root_parent_control() const;

	Size2 get_parent_area_size() const;
	Rect2 get_parent_anchorable_rect() const;

	// Positioning and sizing.

	virtual Transform2D get_transform() const override;

	void set_anchor(Side in_side, real_t in_anchor, bool in_keep_offset = true, bool in_push_opposite_anchor = true);
	real_t get_anchor(Side in_side) const;
	void set_offset(Side in_side, real_t in_value);
	real_t get_offset(Side in_side) const;
	void set_anchor_and_offset(Side in_side, real_t in_anchor, real_t in_pos_arg, bool in_push_opposite_anchor = true);

	// TODO: Rename to set_begin/end_offsets ?
	void set_begin(const Point2 &in_point);
	Point2 get_begin() const;
	void set_end(const Point2 &in_point);
	Point2 get_end() const;

	void set_h_grow_direction(GrowDirection in_direction);
	GrowDirection get_h_grow_direction() const;
	void set_v_grow_direction(GrowDirection in_direction);
	GrowDirection get_v_grow_direction() const;

	void set_anchors_preset(LayoutPreset in_preset, bool in_keep_offsets = true);
	void set_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode = PRESET_MODE_MINSIZE, int in_margin = 0);
	void set_anchors_and_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode = PRESET_MODE_MINSIZE, int in_margin = 0);
	void set_grow_direction_preset(LayoutPreset in_preset);

	void set_position(const Point2 &in_point, bool in_keep_offsets = false);
	void set_global_position(const Point2 &in_point, bool in_keep_offsets = false);
	Point2 get_position() const;
	Point2 get_global_position() const;
	Point2 get_screen_position() const;

	void set_size(const Size2 &in_size_arg, bool in_keep_offsets = false);
	Size2 get_size() const;
	void reset_size();

	void set_rect(const Rect2 &in_rect_arg); // Reset anchors to begin and set rect, for faster container children sorting.
	Rect2 get_rect() const;
	Rect2 get_global_rect() const;
	Rect2 get_screen_rect() const;
	Rect2 get_anchorable_rect() const override;

	void set_scale(const Vector2 &in_scale);
	Vector2 get_scale() const;
	void set_rotation(real_t in_radians);
	void set_rotation_degrees(real_t in_degrees);
	real_t get_rotation() const;
	real_t get_rotation_degrees() const;
	void set_pivot_offset_ratio(const Vector2 &in_ratio);
	Vector2 get_pivot_offset_ratio() const;
	void set_pivot_offset(const Vector2 &in_pivot);
	Vector2 get_pivot_offset() const;
	Vector2 get_combined_pivot_offset() const;

	void set_propagate_maximum_size(bool in_propagate);
	bool is_propagating_maximum_size();

	void update_maximum_size();
	void update_minimum_size();
	void update_desired_size();

	void grow_to_desired_size();
	bool is_expanded_by_desired_size() const;

	void set_block_maximum_size_adjust(bool in_block_arg);
	void set_block_minimum_size_adjust(bool in_block_arg);

	virtual Size2 get_maximum_size() const;
	virtual Size2 get_combined_maximum_size() const;
	virtual Size2 get_inner_combined_maximum_size() const;

	void set_custom_maximum_size(const Size2 &in_custom);
	Size2 get_custom_maximum_size() const;

	void set_parent_maximum_size_cache(const Size2 &in_size_arg);

	virtual Size2 get_minimum_size() const;
	virtual Size2 get_combined_minimum_size() const;

	void set_custom_minimum_size(const Size2 &in_custom);
	Size2 get_custom_minimum_size() const;

	virtual Size2 get_bound_minimum_size() const;

	Size2 get_bound_desired_size() const;
	virtual Size2 get_desired_size() const;

	bool is_layout_pending() const;
	bool is_layout_pending_in_tree() const;
	void layout_pending_start();
	void layout_pending_finish();
	Control *get_layout_pending_control_in_tree() const;
	void call_on_all_layout_pending_finished(const Callable &in_callable);

	// Container sizing.

	void set_h_size_flags(BitField<SizeFlags> in_flags_arg);
	BitField<SizeFlags> get_h_size_flags() const;
	void set_v_size_flags(BitField<SizeFlags> in_flags_arg);
	BitField<SizeFlags> get_v_size_flags() const;
	void set_stretch_ratio(real_t in_ratio);
	real_t get_stretch_ratio() const;

	// Offset transform.

	void set_offset_transform_enabled(bool in_enabled);
	bool is_offset_transform_enabled() const;
	void set_offset_transform_position(const Vector2 &in_offset_arg);
	Vector2 get_offset_transform_position() const;
	void set_offset_transform_position_ratio(const Vector2 &in_offset_arg);
	Vector2 get_offset_transform_position_ratio() const;
	void set_offset_transform_scale(const Vector2 &in_scale);
	Vector2 get_offset_transform_scale() const;
	void set_offset_transform_rotation(real_t in_rotation);
	real_t get_offset_transform_rotation() const;
	void set_offset_transform_pivot(const Vector2 &in_pivot);
	Vector2 get_offset_transform_pivot() const;
	void set_offset_transform_pivot_ratio(const Vector2 &in_pivot);
	Vector2 get_offset_transform_pivot_ratio() const;
	void set_offset_transform_visual_only(bool in_enabled);
	bool is_offset_transform_visual_only() const;
	Transform2D get_offset_transform() const;

	// Input events.

	virtual void gui_input(const Ref<InputEvent> &in_event);
	void accept_event();

	virtual bool has_point(const Point2 &in_point) const;

	void set_mouse_filter(MouseFilter in_filter);
	MouseFilter get_mouse_filter() const;
	MouseFilter get_mouse_filter_with_override() const;

	void set_mouse_behavior_recursive(MouseBehaviorRecursive in_mouse_behavior_recursive);
	MouseBehaviorRecursive get_mouse_behavior_recursive() const;

	void set_force_pass_scroll_events(bool in_force_pass_scroll_events);
	bool is_force_pass_scroll_events() const;

	void warp_mouse(const Point2 &in_position);

	bool is_focus_owner_in_shortcut_context() const;
	void set_shortcut_context(const Entity *in_node_arg);
	Entity *get_shortcut_context() const;

	// Drag and drop handling.

	virtual void set_drag_forwarding(const Callable &in_drag, const Callable &in_can_drop, const Callable &in_drop);
	virtual Variant get_drag_data(const Point2 &in_point);
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg);
	void set_drag_preview(Control *in_control);
	void force_drag(const Variant &in_data_arg, Control *in_control);
	void accessibility_drag();
	void accessibility_drop();
	bool is_drag_successful() const;

	// Focus.

	void set_focus_mode(FocusMode in_focus_mode);
	FocusMode get_focus_mode() const;
	FocusMode get_focus_mode_with_override() const;
	void set_focus_behavior_recursive(FocusBehaviorRecursive in_focus_behavior_recursive);
	FocusBehaviorRecursive get_focus_behavior_recursive() const;
	bool has_focus(bool in_ignore_hidden_focus = false) const;
	void grab_focus(bool in_hide_focus = false);
	void grab_click_focus();
	void release_focus();

	Control *find_next_valid_focus() const;
	Control *find_prev_valid_focus() const;
	Control *find_valid_focus_neighbor(Side in_size_arg) const;

	void set_focus_neighbor(Side in_side, const EntityPath &in_neighbor);
	EntityPath get_focus_neighbor(Side in_side) const;

	void set_focus_next(const EntityPath &in_next);
	EntityPath get_focus_next() const;
	void set_focus_previous(const EntityPath &in_prev);
	EntityPath get_focus_previous() const;

	// Theme sound playback.

	void play_theme_sound(const Ref<AudioStream> &in_stream);

	// Accessibility.

	virtual String get_accessibility_container_name(const Entity *in_node_arg) const;

	void set_accessibility_name(const String &in_name_arg);
	String get_accessibility_name() const;

	virtual String _get_accessibility_name() const;

	void set_accessibility_description(const String &in_description);
	String get_accessibility_description() const;

	void set_accessibility_live(AccessibilitySystemEnums::AccessibilityLiveMode in_mode);
	AccessibilitySystemEnums::AccessibilityLiveMode get_accessibility_live() const;

	void set_accessibility_controls_nodes(const TypedArray<EntityPath> &in_node_path);
	TypedArray<EntityPath> get_accessibility_controls_nodes() const;

	void set_accessibility_described_by_nodes(const TypedArray<EntityPath> &in_node_path);
	TypedArray<EntityPath> get_accessibility_described_by_nodes() const;

	void set_accessibility_labeled_by_nodes(const TypedArray<EntityPath> &in_node_path);
	TypedArray<EntityPath> get_accessibility_labeled_by_nodes() const;

	void set_accessibility_flow_to_nodes(const TypedArray<EntityPath> &in_node_path);
	TypedArray<EntityPath> get_accessibility_flow_to_nodes() const;

	virtual Transform2D get_accessibility_transform() const override { return get_global_transform(); }

	// Rendering.

	void set_default_cursor_shape(CursorShape in_shape);
	CursorShape get_default_cursor_shape() const;
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2()) const;

	void set_clip_contents(bool in_clip);
	bool is_clipping_contents();

	void set_disable_visibility_clip(bool in_ignore);
	bool is_visibility_clip_disabled() const;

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

	void add_theme_icon_override(const StringName &in_name_arg, RequiredParam<Texture2D> in_icon);
	void add_theme_style_override(const StringName &in_name_arg, RequiredParam<StyleBox> in_style);
	void add_theme_font_override(const StringName &in_name_arg, RequiredParam<Font> in_font);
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
	Variant get_used_theme_item(const String &in_full_name, const StringName &in_theme_type = StringName()) const;
#ifdef TOOLS_ENABLED
	Ref<Texture2D> get_editor_theme_icon(const StringName &in_name_arg) const;
#endif //TOOLS_ENABLED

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

	// Internationalization.

	void set_layout_direction(LayoutDirection in_direction);
	LayoutDirection get_layout_direction() const;
	virtual bool is_layout_rtl() const;

	void set_localize_numeral_system(bool in_enable);
	bool is_localizing_numeral_system() const;

	void set_tooltip_auto_translate_mode(AutoTranslateMode in_mode);
	AutoTranslateMode get_tooltip_auto_translate_mode() const;
	virtual AutoTranslateMode get_tooltip_auto_translate_mode_at(const Vector2 &in_at) const;

	// Extra properties.

	String get_tooltip_text() const;
	void set_tooltip_text(const String &text);
	StringName get_translation_context() const;
	void set_translation_context(const StringName &in_context_arg);
	virtual String get_tooltip(const Point2 &in_pos_arg) const;
	virtual Control *make_custom_tooltip(const String &in_text) const;

	virtual String accessibility_get_contextual_info() const;

	Control();
	~Control();
};

DECLARE_VARIANT_ENUM(Control::FocusMode);
DECLARE_VARIANT_ENUM(Control::FocusBehaviorRecursive);
DECLARE_VARIANT_ENUM(Control::MouseBehaviorRecursive);
DECLARE_VARIANT_BITFIELD(Control::SizeFlags);
DECLARE_VARIANT_ENUM(Control::CursorShape);
DECLARE_VARIANT_ENUM(Control::LayoutPreset);
DECLARE_VARIANT_ENUM(Control::LayoutPresetMode);
DECLARE_VARIANT_ENUM(Control::MouseFilter);
DECLARE_VARIANT_ENUM(Control::GrowDirection);
DECLARE_VARIANT_ENUM(Control::Anchor);
DECLARE_VARIANT_ENUM(Control::LayoutMode);
DECLARE_VARIANT_ENUM(Control::LayoutDirection);
DECLARE_VARIANT_ENUM(Control::TextDirection);

// G = get_drag_data_fw, C = can_drop_data_fw, D = drop_data_fw, U = underscore
#define SET_DRAG_FORWARDING_CD(from, to) from->set_drag_forwarding(Callable(), member_callable(this, &to::can_drop_data_fw).bind(from), member_callable(this, &to::drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_CDU(from, to) from->set_drag_forwarding(Callable(), member_callable(this, &to::_can_drop_data_fw).bind(from), member_callable(this, &to::_drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_GCD(from, to) from->set_drag_forwarding(member_callable(this, &to::get_drag_data_fw).bind(from), member_callable(this, &to::can_drop_data_fw).bind(from), member_callable(this, &to::drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_GCDU(from, to) from->set_drag_forwarding(member_callable(this, &to::_get_drag_data_fw).bind(from), member_callable(this, &to::_can_drop_data_fw).bind(from), member_callable(this, &to::_drop_data_fw).bind(from));
