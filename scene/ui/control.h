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

// The base of the user interface. A control owns a rectangle inside its parent, takes pointer and
// keyboard input, and draws itself with items looked up in themes.
class Control : public CanvasItem {
	ORBLIT_CLASS(Control, CanvasItem);

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::CONTROL;

	// Where the rectangle goes and how big it is.

	enum Anchor {
		ANCHOR_BEGIN = 0,
		ANCHOR_END = 1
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

	enum GrowDirection {
		GROW_DIRECTION_BEGIN,
		GROW_DIRECTION_END,
		GROW_DIRECTION_BOTH
	};

	enum LayoutMode {
		LAYOUT_MODE_POSITION,
		LAYOUT_MODE_ANCHORS,
		LAYOUT_MODE_CONTAINER,
		LAYOUT_MODE_UNCONTROLLED,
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

	// How the pointer and the keyboard reach it.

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

	// How a neighbor is picked for directional focus, set in the project settings.
	enum AutoFocusStrategy {
		STRATEGY_LEGACY,
		STRATEGY_BALLOON,
	};

	// Which way text and layout run.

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

private:
	// Draw order of root controls, used by the viewport to pick the top one first.
	struct CComparator {
		bool operator()(const Control *in_a_arg, const Control *in_b_arg) const {
			const int a_layer = in_a_arg->get_canvas_layer();
			const int b_layer = in_b_arg->get_canvas_layer();
			return a_layer == b_layer ? in_b_arg->is_greater_than(in_a_arg) : a_layer < b_layer;
		}
	};

	// Extra movement, turning and scaling on top of the layout. Most controls never set one, so it
	// is only allocated on first use.
	struct OffsetTransform {
		bool enabled = false;
		bool visual_only = true; // Drawn there, while input still sees the laid out rectangle.
		Vector2 translation_absolute;
		Vector2 translation_relative; // In units of the control's size.
		Vector2 scale = Vector2(1, 1);
		real_t rotation = 0.0;
		Vector2 pivot_absolute;
		Vector2 pivot_relative = Vector2(0.5, 0.5);
	};

	// One of the three sizes a control works out for itself, and the news of it not yet sent.
	struct CachedSize {
		mutable Size2 value;
		mutable bool valid = false;
		Size2 announced; // What listeners were last told.
		bool announce_queued = false;
		bool blocked = false; // Containers set this while they resize their children.
	};

	// One kind of theme item: what this control overrides, and what lookups have found before.
	template <typename Map>
	struct ThemeItems {
		Map overrides;
		mutable HashMap<StringName, Map> cache;
	};

	// Grouped in a struct so derived classes do not see these names.
	struct Data {
		bool initialized = false;
#ifdef TOOLS_ENABLED
		bool saving = false;
#endif // TOOLS_ENABLED

		// Set while parented, and while on a canvas for the last two.
		Control *parent_control = nullptr;
		Window *parent_window = nullptr;
		CanvasItem *parent_canvas_item = nullptr;
		List<Control *>::Element *RI = nullptr;

		// The layout that was asked for.
		real_t anchor[4] = { ANCHOR_BEGIN, ANCHOR_BEGIN, ANCHOR_BEGIN, ANCHOR_BEGIN };
		real_t offset[4] = { 0.0, 0.0, 0.0, 0.0 };
		GrowDirection h_grow = GROW_DIRECTION_END;
		GrowDirection v_grow = GROW_DIRECTION_END;
		LayoutMode stored_layout_mode = LayoutMode::LAYOUT_MODE_POSITION;
		bool stored_use_custom_anchors = false;
		Size2 custom_minimum_size;
		Size2 custom_maximum_size = Size2(-1, -1);
		bool propagate_maximum_size = false;
		BitField<SizeFlags> h_size_flags = SIZE_FILL;
		BitField<SizeFlags> v_size_flags = SIZE_FILL;
		real_t expand = 1.0;

		// The layout that came out.
		Point2 pos_cache;
		Size2 size_cache;
		mutable Size2 parent_maximum_size_cache = Size2(-1, -1);
		CachedSize maximum;
		CachedSize minimum;
		CachedSize desired;
		bool expanded_by_desired_size = false;
		bool layout_pending = false;
		bool size_warning = true;

		// Turning and scaling on top of the layout.
		real_t rotation = 0.0;
		Vector2 scale = Vector2(1, 1);
		Vector2 pivot_offset;
		Vector2 pivot_offset_ratio;
		OffsetTransform *offset_transform = nullptr;

		// Pointer, drag and drop, and drawing.
		MouseFilter mouse_filter = MOUSE_FILTER_STOP;
		MouseBehaviorRecursive mouse_behavior_recursive = MOUSE_BEHAVIOR_INHERITED;
		bool parent_mouse_behavior_recursive_enabled = true;
		bool force_pass_scroll_events = true;
		CursorShape default_cursor = CURSOR_ARROW;
		bool clip_contents = false;
		bool disable_visibility_clip = false;
		Callable forward_drag;
		Callable forward_can_drop;
		Callable forward_drop;

		// Keyboard and gamepad.
		FocusMode focus_mode = FOCUS_NONE;
		FocusBehaviorRecursive focus_behavior_recursive = FOCUS_BEHAVIOR_INHERITED;
		bool parent_focus_behavior_recursive_enabled = false;
		EntityPath focus_neighbor[4];
		EntityPath focus_next;
		EntityPath focus_prev;
		ObjectID shortcut_context;

		// Screen readers.
		String accessibility_name;
		String accessibility_description;
		AccessibilitySystemEnums::AccessibilityLiveMode accessibility_live = AccessibilitySystemEnums::AccessibilityLiveMode::LIVE_OFF;
		TypedArray<EntityPath> accessibility_controls_nodes;
		TypedArray<EntityPath> accessibility_described_by_nodes;
		TypedArray<EntityPath> accessibility_labeled_by_nodes;
		TypedArray<EntityPath> accessibility_flow_to_nodes;

		// Theme items.
		ThemeOwner *theme_owner = nullptr;
		Ref<Theme> theme;
		StringName theme_type_variation;
		bool bulk_theme_override = false;
		ThemeItems<Theme::ThemeIconMap> icons;
		ThemeItems<Theme::ThemeStyleMap> styles;
		ThemeItems<Theme::ThemeFontMap> fonts;
		ThemeItems<Theme::ThemeFontSizeMap> font_sizes;
		ThemeItems<Theme::ThemeColorMap> colors;
		ThemeItems<Theme::ThemeConstantMap> constants;
		ThemeItems<Theme::ThemeSoundMap> sounds;

		// Language.
		LayoutDirection layout_dir = LAYOUT_DIRECTION_INHERITED;
		mutable bool is_rtl_dirty = true;
		mutable bool is_rtl = false;
		bool localize_numeral_system = true;
		StringName translation_context;

		// Tooltip.
		String tooltip;
		AutoTranslateMode tooltip_auto_translate_mode = AUTO_TRANSLATE_MODE_INHERIT;
	} data;

	friend class Viewport;

	static int root_layout_direction;

	// Layout.

	void _set_anchor(Side in_side, real_t in_anchor) { set_anchor(in_side, in_anchor); }
	void _set_position(const Point2 &in_point) { set_position(in_point); }
	void _set_global_position(const Point2 &in_point) { set_global_position(in_point); }
	void _set_size(const Size2 &in_size_arg);
	void _set_corner_offsets(Side in_side, const Point2 &in_point);
	void _change_grow_direction(GrowDirection &r_axis, GrowDirection in_direction);
	Point2 _layout_corner(const Rect2 &rect, real_t parent_width) const;
	void _compute_layout_rect(Rect2 in_rect_arg, bool in_keep_offsets = false);
	Rect2 _get_anchored_rect(const Rect2 &parent_rect) const;
	void _apply_layout(const Rect2 &rect);
	void _size_changed();
	// A scene saved outside the stage has no parent to solve a layout against.
	bool _is_saving_off_stage() const {
#ifdef TOOLS_ENABLED
		return data.saving && !is_inside_stage();
#else
		return false;
#endif // TOOLS_ENABLED
	}

	// How the inspector and the scene file see the layout.

	void _set_layout_mode(LayoutMode in_mode);
	void _update_layout_mode();
	LayoutMode _get_layout_mode() const;
	LayoutMode _get_default_layout_mode() const;
	void _set_anchors_layout_preset(int in_preset);
	int _get_anchors_layout_preset() const;

	// Cached sizes.

	void _update_maximum_size_cache() const;
	void _update_maximum_size();
	void _update_minimum_size_cache() const;
	void _update_minimum_size();
	void _update_desired_size_cache() const;
	void _update_desired_size();
	void _announce_size(CachedSize &size, const Size2 &now, const StringName &changed_signal);
	void _invalidate_upwards(CachedSize Data::*size);
	Size2 _child_size_limit() const;
	void _pass_maximum_size_to_children();
	void _recheck_after(Control *source, const StringName &signal, const Callable &callback);
	void _set_size_flags(BitField<SizeFlags> &r_flags, BitField<SizeFlags> in_flags_arg);
	void _clear_size_warning();

	// Canvas parents.

	bool _has_control_ancestor_on_canvas() const;
	void _enter_canvas();
	void _exit_canvas();
	void _top_level_changed() override;
	void _top_level_changed_on_parent() override;

	// Drawing and transforms.

	Transform2D _get_internal_transform() const;
	void _update_canvas_item_transform();
	void _redraw_transformed();
	template <typename T>
	void _set_transform_part(T &r_part, const T &value);
	const OffsetTransform &_offset_transform_values() const;
	void _ensure_allocated_offset_transform();
	template <typename T>
	void _set_offset_transform_field(T OffsetTransform::*field, const T &value);

	// Pointer and keyboard.

	void _call_gui_input(const Ref<InputEvent> &in_event);
	bool _is_mouse_filter_enabled() const;
	void _update_mouse_behavior_recursive();
	void _propagate_mouse_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited);
	bool _is_focus_mode_enabled() const;
	void _update_focus_behavior_recursive();
	void _propagate_focus_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited);

	// Moving focus to another control.

	struct NeighborSearch;
	using FocusStep = Control *(Control::*)(Control *, int &) const;

	Control *_get_focus_target(const EntityPath &path, const char *label) const;
	Control *_walk_to_focus_stop(FocusStep step) const;
	Control *_step_focus_forward(Control *from, int &window_index) const;
	Control *_step_focus_backward(Control *from, int &window_index) const;
	Control *_get_focus_neighbor(Side in_side, int in_count = 0);
	Control *_search_focus_neighbor(Side side);
	void _search_scroller(NeighborSearch &search, ScrollContainer &scroller);
	void _search_subtree(NeighborSearch &search, Entity *node, const Rect2 &clamp);
	bool _is_left_out_of_search(const Entity *node) const;
	void _consider_neighbor(NeighborSearch &search, Control &candidate, const Rect2 &clamp);
	real_t _score_neighbor(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp);
	real_t _focus_strategy_legacy(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp);
	real_t _focus_strategy_balloon(const Vector2 &in_dir_arg, const Control &in_candidate, const Rect2 &in_clamp);
	real_t _focus_strategy_balloon_candidate_score(const Vector2 &in_start, const Vector2 &in_dir_arg, const Pair<Vector2, Vector2> &in_edge);

	// Screen readers.

	bool _is_screen_reader_active() const;
	void _update_accessibility();
	void _offer_accessibility_actions(const RID &element);
	void _describe_drop_target(const RID &element);
	void _link_accessibility_relations(const RID &element);

	// Theme items.

	Variant _get_theme_override(Theme::DataType type, const StringName &item) const;
	void _theme_changed();
	void _notify_theme_override_changed();
	void _invalidate_theme_cache();
	// An override only answers for the control's own theme type.
	[[nodiscard]] bool _is_own_theme_type(const StringName &theme_type) const;
	template <Theme::DataType DATA_TYPE, typename Item>
	Item _find_theme_item(const ThemeItems<HashMap<StringName, Item>> &items, const StringName &name, const StringName &theme_type) const;
	template <Theme::DataType DATA_TYPE, typename Item>
	bool _theme_has_item(const ThemeItems<HashMap<StringName, Item>> &items, const StringName &name, const StringName &theme_type) const;
	template <typename Map, typename Resource>
	void _put_watched_override(Map &overrides, const StringName &name, const Resource &resource);
	template <typename Map>
	void _erase_watched_override(Map &overrides, const StringName &name);

	// Language.

	bool _compute_layout_rtl() const;
	bool _inherited_layout_rtl() const;
	bool _rtl_for_root_setting(int setting) const;

protected:
	static void register_members();
	void _notification(int in_notification);

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	// Properties made at run time.

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

	// Hooks for derived classes.

	virtual void _update_theme_item_cache();
	virtual StringName _get_translation_context_with_override(const StringName &in_context_arg) const override;
	virtual TypedArray<Vector3i> structured_text_parser(TextSystem::StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const;
	bool _is_focusable() const;

	// What a screen reader may ask the control to do.

	void _accessibility_action_foucs(const Variant &in_data_arg);
	void _accessibility_action_blur(const Variant &in_data_arg);
	void _accessibility_action_show_tooltip(const Variant &in_data_arg);
	void _accessibility_action_hide_tooltip(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg);

	// Hooks for scripts.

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

	Control();
	~Control();

	// The controls and windows around this one.

	Control *get_parent_control() const {
		ERR_READ_THREAD_GUARD_V(nullptr);
		return data.parent_control;
	}
	Window *get_parent_window() const {
		ERR_READ_THREAD_GUARD_V(nullptr);
		return data.parent_window;
	}
	Control *get_root_parent_control() const;
	Size2 get_parent_area_size() const;
	Rect2 get_parent_anchorable_rect() const;

	// Anchors, offsets and grow directions.

	void set_anchor(Side in_side, real_t in_anchor, bool in_keep_offset = true, bool in_push_opposite_anchor = true);
	[[nodiscard]] real_t get_anchor(Side in_side) const {
		ERR_READ_THREAD_GUARD_V(0);
		RETURN_VALUE_IF_BAD_INDEX(int(in_side), 4, 0.0);
		return data.anchor[in_side];
	}
	void set_offset(Side in_side, real_t in_value);
	[[nodiscard]] real_t get_offset(Side in_side) const {
		ERR_READ_THREAD_GUARD_V(0);
		RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);
		return data.offset[in_side];
	}
	void set_anchor_and_offset(Side in_side, real_t in_anchor, real_t in_pos_arg, bool in_push_opposite_anchor = true);

	// Begin is the left and top offsets, end the right and bottom ones.
	void set_begin(const Point2 &in_point);
	void set_end(const Point2 &in_point);
	[[nodiscard]] Point2 get_begin() const;
	[[nodiscard]] Point2 get_end() const;

	void set_h_grow_direction(GrowDirection in_direction);
	void set_v_grow_direction(GrowDirection in_direction);
	[[nodiscard]] GrowDirection get_h_grow_direction() const {
		ERR_READ_THREAD_GUARD_V(GROW_DIRECTION_BEGIN);
		return data.h_grow;
	}
	[[nodiscard]] GrowDirection get_v_grow_direction() const {
		ERR_READ_THREAD_GUARD_V(GROW_DIRECTION_BEGIN);
		return data.v_grow;
	}

	void set_anchors_preset(LayoutPreset in_preset, bool in_keep_offsets = true);
	void set_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode = PRESET_MODE_MINSIZE, int in_margin = 0);
	void set_anchors_and_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode = PRESET_MODE_MINSIZE, int in_margin = 0);
	void set_grow_direction_preset(LayoutPreset in_preset);

	// Position, size and rectangles.

	void set_position(const Point2 &in_point, bool in_keep_offsets = false);
	void set_global_position(const Point2 &in_point, bool in_keep_offsets = false);
	[[nodiscard]] Point2 get_position() const {
		ERR_READ_THREAD_GUARD_V(Size2());
		return data.pos_cache;
	}
	[[nodiscard]] Point2 get_global_position() const;
	[[nodiscard]] Point2 get_screen_position() const;

	void set_size(const Size2 &in_size_arg, bool in_keep_offsets = false);
	[[nodiscard]] Size2 get_size() const {
		ERR_READ_THREAD_GUARD_V(Size2());
		return data.size_cache;
	}
	void reset_size() {
		ERR_MAIN_THREAD_GUARD;
		set_size(Size2());
	}

	void set_rect(const Rect2 &in_rect_arg); // Reset anchors to begin and set rect, for faster container children sorting.
	[[nodiscard]] Rect2 get_rect() const;
	[[nodiscard]] Rect2 get_global_rect() const;
	[[nodiscard]] Rect2 get_screen_rect() const;
	Rect2 get_anchorable_rect() const override {
		ERR_READ_THREAD_GUARD_V(Rect2());
		return Rect2(Point2(), get_size());
	}

	virtual Transform2D get_transform() const override;
	virtual void reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform = true) override;

	// Scale, rotation and the point they turn about.

	void set_scale(const Vector2 &in_scale);
	void set_rotation(real_t in_radians);
	void set_rotation_degrees(real_t in_degrees) {
		ERR_MAIN_THREAD_GUARD;
		set_rotation(Math::deg_to_rad(in_degrees));
	}
	void set_pivot_offset_ratio(const Vector2 &in_ratio);
	void set_pivot_offset(const Vector2 &in_pivot);
	[[nodiscard]] Vector2 get_scale() const {
		ERR_READ_THREAD_GUARD_V(Vector2());
		return data.scale;
	}
	[[nodiscard]] real_t get_rotation() const {
		ERR_READ_THREAD_GUARD_V(0);
		return data.rotation;
	}
	[[nodiscard]] real_t get_rotation_degrees() const {
		ERR_READ_THREAD_GUARD_V(0);
		return Math::rad_to_deg(get_rotation());
	}
	[[nodiscard]] Vector2 get_pivot_offset_ratio() const {
		ERR_READ_THREAD_GUARD_V(Vector2());
		return data.pivot_offset_ratio;
	}
	[[nodiscard]] Vector2 get_pivot_offset() const {
		ERR_READ_THREAD_GUARD_V(Vector2());
		return data.pivot_offset;
	}
	[[nodiscard]] Vector2 get_combined_pivot_offset() const;

	// Maximum, minimum and desired sizes.

	virtual Size2 get_maximum_size() const;
	virtual Size2 get_combined_maximum_size() const;
	virtual Size2 get_inner_combined_maximum_size() const;
	virtual Size2 get_minimum_size() const;
	virtual Size2 get_combined_minimum_size() const;
	virtual Size2 get_bound_minimum_size() const;
	virtual Size2 get_desired_size() const;
	Size2 get_bound_desired_size() const;

	void set_custom_maximum_size(const Size2 &in_custom);
	void set_custom_minimum_size(const Size2 &in_custom);
	[[nodiscard]] Size2 get_custom_maximum_size() const {
		ERR_READ_THREAD_GUARD_V(Size2());
		return data.custom_maximum_size;
	}
	[[nodiscard]] Size2 get_custom_minimum_size() const {
		ERR_READ_THREAD_GUARD_V(Size2());
		return data.custom_minimum_size;
	}

	void set_propagate_maximum_size(bool in_propagate);
	[[nodiscard]] bool is_propagating_maximum_size() {
		ERR_READ_THREAD_GUARD_V(false);
		return data.propagate_maximum_size;
	}
	void set_parent_maximum_size_cache(const Size2 &in_size_arg);

	void update_maximum_size();
	void update_minimum_size();
	void update_desired_size();

	void set_block_maximum_size_adjust(bool in_block_arg) {
		ERR_MAIN_THREAD_GUARD;
		data.maximum.blocked = in_block_arg;
	}
	void set_block_minimum_size_adjust(bool in_block_arg) {
		ERR_MAIN_THREAD_GUARD;
		data.minimum.blocked = in_block_arg;
	}

	void grow_to_desired_size();
	[[nodiscard]] bool is_expanded_by_desired_size() const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.expanded_by_desired_size;
	}

	// Layout that is still being worked out.

	[[nodiscard]] bool is_layout_pending() const;
	[[nodiscard]] bool is_layout_pending_in_tree() const;
	void layout_pending_start();
	void layout_pending_finish();
	[[nodiscard]] Control *get_layout_pending_control_in_tree() const;
	void call_on_all_layout_pending_finished(const Callable &in_callable);

	// Share of space inside a container.

	void set_h_size_flags(BitField<SizeFlags> in_flags_arg);
	void set_v_size_flags(BitField<SizeFlags> in_flags_arg);
	[[nodiscard]] BitField<SizeFlags> get_h_size_flags() const {
		ERR_READ_THREAD_GUARD_V(SIZE_EXPAND_FILL);
		return data.h_size_flags;
	}
	[[nodiscard]] BitField<SizeFlags> get_v_size_flags() const {
		ERR_READ_THREAD_GUARD_V(SIZE_EXPAND_FILL);
		return data.v_size_flags;
	}
	void set_stretch_ratio(real_t in_ratio);
	[[nodiscard]] real_t get_stretch_ratio() const {
		ERR_READ_THREAD_GUARD_V(0);
		return data.expand;
	}

	// Offset transform.

	void set_offset_transform_enabled(bool in_enabled);
	void set_offset_transform_position(const Vector2 &in_offset_arg);
	void set_offset_transform_position_ratio(const Vector2 &in_offset_arg);
	void set_offset_transform_scale(const Vector2 &in_scale);
	void set_offset_transform_rotation(real_t in_rotation);
	void set_offset_transform_pivot(const Vector2 &in_pivot);
	void set_offset_transform_pivot_ratio(const Vector2 &in_pivot);
	void set_offset_transform_visual_only(bool in_enabled);
	[[nodiscard]] bool is_offset_transform_enabled() const;
	[[nodiscard]] Vector2 get_offset_transform_position() const;
	[[nodiscard]] Vector2 get_offset_transform_position_ratio() const;
	[[nodiscard]] Vector2 get_offset_transform_scale() const;
	[[nodiscard]] real_t get_offset_transform_rotation() const;
	[[nodiscard]] Vector2 get_offset_transform_pivot() const;
	[[nodiscard]] Vector2 get_offset_transform_pivot_ratio() const;
	[[nodiscard]] bool is_offset_transform_visual_only() const;
	[[nodiscard]] Transform2D get_offset_transform() const;

	// Input.

	virtual void gui_input(const Ref<InputEvent> &in_event);
	virtual bool has_point(const Point2 &in_point) const;
	void accept_event();
	void warp_mouse(const Point2 &in_position);

	void set_mouse_filter(MouseFilter in_filter);
	[[nodiscard]] MouseFilter get_mouse_filter() const {
		ERR_READ_THREAD_GUARD_V(MOUSE_FILTER_IGNORE);
		return data.mouse_filter;
	}
	[[nodiscard]] MouseFilter get_mouse_filter_with_override() const;

	void set_mouse_behavior_recursive(MouseBehaviorRecursive in_mouse_behavior_recursive);
	[[nodiscard]] MouseBehaviorRecursive get_mouse_behavior_recursive() const {
		ERR_READ_THREAD_GUARD_V(MOUSE_BEHAVIOR_INHERITED);
		return data.mouse_behavior_recursive;
	}

	void set_force_pass_scroll_events(bool in_force_pass_scroll_events);
	[[nodiscard]] bool is_force_pass_scroll_events() const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.force_pass_scroll_events;
	}

	void set_shortcut_context(const Entity *in_node_arg);
	[[nodiscard]] Entity *get_shortcut_context() const;
	[[nodiscard]] bool is_focus_owner_in_shortcut_context() const;

	// Drag and drop.

	virtual void set_drag_forwarding(const Callable &in_drag, const Callable &in_can_drop, const Callable &in_drop);
	virtual Variant get_drag_data(const Point2 &in_point);
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg);
	void set_drag_preview(Control *in_control);
	void force_drag(const Variant &in_data_arg, Control *in_control);
	void accessibility_drag();
	void accessibility_drop();
	[[nodiscard]] bool is_drag_successful() const;

	// Focus.

	void set_focus_mode(FocusMode in_focus_mode);
	[[nodiscard]] FocusMode get_focus_mode() const {
		ERR_READ_THREAD_GUARD_V(FOCUS_NONE);
		return data.focus_mode;
	}
	[[nodiscard]] FocusMode get_focus_mode_with_override() const;
	void set_focus_behavior_recursive(FocusBehaviorRecursive in_focus_behavior_recursive);
	[[nodiscard]] FocusBehaviorRecursive get_focus_behavior_recursive() const {
		ERR_READ_THREAD_GUARD_V(FOCUS_BEHAVIOR_INHERITED);
		return data.focus_behavior_recursive;
	}

	[[nodiscard]] bool has_focus(bool in_ignore_hidden_focus = false) const;
	void grab_focus(bool in_hide_focus = false);
	void grab_click_focus();
	void release_focus();

	[[nodiscard]] Control *find_next_valid_focus() const;
	[[nodiscard]] Control *find_prev_valid_focus() const;
	[[nodiscard]] Control *find_valid_focus_neighbor(Side in_size_arg) const;

	void set_focus_neighbor(Side in_side, const EntityPath &in_neighbor);
	void set_focus_next(const EntityPath &in_next);
	void set_focus_previous(const EntityPath &in_prev);
	[[nodiscard]] EntityPath get_focus_neighbor(Side in_side) const;
	[[nodiscard]] EntityPath get_focus_next() const;
	[[nodiscard]] EntityPath get_focus_previous() const;

	// Screen readers.

	virtual String get_accessibility_container_name(const Entity *in_node_arg) const;
	virtual String _get_accessibility_name() const;
	virtual String accessibility_get_contextual_info() const;
	virtual Transform2D get_accessibility_transform() const override { return get_global_transform(); }

	void set_accessibility_name(const String &in_name_arg);
	void set_accessibility_description(const String &in_description);
	void set_accessibility_live(AccessibilitySystemEnums::AccessibilityLiveMode in_mode);
	[[nodiscard]] String get_accessibility_name() const { return tr(data.accessibility_name); }
	[[nodiscard]] String get_accessibility_description() const { return tr(data.accessibility_description); }
	[[nodiscard]] AccessibilitySystemEnums::AccessibilityLiveMode get_accessibility_live() const { return data.accessibility_live; }

	void set_accessibility_controls_nodes(const TypedArray<EntityPath> &in_node_path);
	void set_accessibility_described_by_nodes(const TypedArray<EntityPath> &in_node_path);
	void set_accessibility_labeled_by_nodes(const TypedArray<EntityPath> &in_node_path);
	void set_accessibility_flow_to_nodes(const TypedArray<EntityPath> &in_node_path);
	[[nodiscard]] TypedArray<EntityPath> get_accessibility_controls_nodes() const { return data.accessibility_controls_nodes; }
	[[nodiscard]] TypedArray<EntityPath> get_accessibility_described_by_nodes() const { return data.accessibility_described_by_nodes; }
	[[nodiscard]] TypedArray<EntityPath> get_accessibility_labeled_by_nodes() const { return data.accessibility_labeled_by_nodes; }
	[[nodiscard]] TypedArray<EntityPath> get_accessibility_flow_to_nodes() const { return data.accessibility_flow_to_nodes; }

	// Cursor, clipping and sound.

	void set_default_cursor_shape(CursorShape in_shape);
	[[nodiscard]] CursorShape get_default_cursor_shape() const {
		ERR_READ_THREAD_GUARD_V(CURSOR_ARROW);
		return data.default_cursor;
	}
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2()) const;

	void set_clip_contents(bool in_clip);
	[[nodiscard]] bool is_clipping_contents() {
		ERR_READ_THREAD_GUARD_V(false);
		return data.clip_contents;
	}
	void set_disable_visibility_clip(bool in_ignore);
	[[nodiscard]] bool is_visibility_clip_disabled() const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.disable_visibility_clip;
	}

	void play_theme_sound(const Ref<AudioStream> &in_stream);

	// Where theme items come from.

	void set_theme(const Ref<Theme> &in_theme);
	[[nodiscard]] Ref<Theme> get_theme() const {
		ERR_READ_THREAD_GUARD_V(Ref<Theme>());
		return data.theme;
	}
	void set_theme_type_variation(const StringName &in_theme_type);
	[[nodiscard]] StringName get_theme_type_variation() const {
		ERR_READ_THREAD_GUARD_V(StringName());
		return data.theme_type_variation;
	}
	void set_theme_owner_node(Entity *in_node_arg);
	[[nodiscard]] Entity *get_theme_owner_node() const;
	[[nodiscard]] bool has_theme_owner_node() const;
	void set_theme_context(ThemeContext *in_context_arg, bool in_propagate = true);

	// Looking theme items up. Overrides on this control win over themes.

	[[nodiscard]] Ref<Texture2D> get_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Ref<StyleBox> get_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Ref<Font> get_theme_font(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] int get_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Color get_theme_color(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] int get_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Ref<AudioStream> get_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Variant get_theme_item(Theme::DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] Variant get_used_theme_item(const String &in_full_name, const StringName &in_theme_type = StringName()) const;
#ifdef TOOLS_ENABLED
	[[nodiscard]] Ref<Texture2D> get_editor_theme_icon(const StringName &in_name_arg) const;
#endif //TOOLS_ENABLED

	[[nodiscard]] bool has_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_font(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_color(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;
	[[nodiscard]] bool has_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type = StringName()) const;

	[[nodiscard]] float get_theme_default_base_scale() const;
	[[nodiscard]] Ref<Font> get_theme_default_font() const;
	[[nodiscard]] int get_theme_default_font_size() const;

	// Overriding theme items on this control.

	void begin_bulk_theme_override();
	void end_bulk_theme_override();

	void add_theme_icon_override(const StringName &in_name_arg, RequiredParam<Texture2D> in_icon);
	void remove_theme_icon_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_icon_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.icons.overrides.has(in_name_arg);
	}

	void add_theme_style_override(const StringName &in_name_arg, RequiredParam<StyleBox> in_style);
	void remove_theme_style_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_stylebox_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.styles.overrides.has(in_name_arg);
	}

	void add_theme_font_override(const StringName &in_name_arg, RequiredParam<Font> in_font);
	void remove_theme_font_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_font_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.fonts.overrides.has(in_name_arg);
	}

	void add_theme_font_size_override(const StringName &in_name_arg, int in_font_size);
	void remove_theme_font_size_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_font_size_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.font_sizes.overrides.has(in_name_arg);
	}

	void add_theme_color_override(const StringName &in_name_arg, const Color &in_color);
	void remove_theme_color_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_color_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.colors.overrides.has(in_name_arg);
	}

	void add_theme_constant_override(const StringName &in_name_arg, int in_constant);
	void remove_theme_constant_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_constant_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.constants.overrides.has(in_name_arg);
	}

	void add_theme_sound_override(const StringName &in_name_arg, const Ref<AudioStream> &in_sound);
	void remove_theme_sound_override(const StringName &in_name_arg);
	[[nodiscard]] bool has_theme_sound_override(const StringName &in_name_arg) const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.sounds.overrides.has(in_name_arg);
	}

	// Language.

	void set_layout_direction(LayoutDirection in_direction);
	[[nodiscard]] LayoutDirection get_layout_direction() const {
		ERR_READ_THREAD_GUARD_V(LAYOUT_DIRECTION_INHERITED);
		return data.layout_dir;
	}
	virtual bool is_layout_rtl() const;
	static void set_root_layout_direction(int in_root_dir);
	virtual bool is_text_field() const;

	void set_localize_numeral_system(bool in_enable);
	[[nodiscard]] bool is_localizing_numeral_system() const {
		ERR_READ_THREAD_GUARD_V(false);
		return data.localize_numeral_system;
	}
	void set_translation_context(const StringName &in_context_arg);
	[[nodiscard]] StringName get_translation_context() const {
		ERR_READ_THREAD_GUARD_V(StringName());
		return data.translation_context;
	}

	// Tooltip.

	void set_tooltip_text(const String &text);
	[[nodiscard]] String get_tooltip_text() const {
		ERR_READ_THREAD_GUARD_V(String());
		return data.tooltip;
	}
	virtual String get_tooltip(const Point2 &in_pos_arg) const;
	virtual Control *make_custom_tooltip(const String &in_text) const;
	void set_tooltip_auto_translate_mode(AutoTranslateMode in_mode);
	[[nodiscard]] AutoTranslateMode get_tooltip_auto_translate_mode() const {
		ERR_READ_THREAD_GUARD_V(AUTO_TRANSLATE_MODE_INHERIT);
		return data.tooltip_auto_translate_mode;
	}
	virtual AutoTranslateMode get_tooltip_auto_translate_mode_at(const Vector2 &in_at) const;

	// What the editor reads and drags.

	PackedStringArray get_configuration_warnings() const override;
	PackedStringArray get_accessibility_configuration_warnings() const override;
#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif //TOOLS_ENABLED

#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_position(const Point2 &in_position) override;
	virtual Point2 _edit_get_position() const override { return get_position(); }

	virtual void _edit_set_scale(const Size2 &in_scale) override { set_scale(in_scale); }
	virtual Size2 _edit_get_scale() const override { return data.scale; }

	virtual void _edit_set_rect(const Rect2 &in_edit_rect) override;
	virtual Rect2 _edit_get_rect() const override { return Rect2(Point2(), get_size()); }
	virtual bool _edit_use_rect() const override { return true; }

	virtual void _edit_set_rotation(real_t in_rotation) override { set_rotation(in_rotation); }
	virtual real_t _edit_get_rotation() const override { return get_rotation(); }
	virtual bool _edit_use_rotation() const override { return true; }

	virtual void _edit_set_pivot(const Point2 &in_pivot) override;
	virtual Point2 _edit_get_pivot() const override { return get_combined_pivot_offset(); }
	virtual bool _edit_use_pivot() const override { return true; }

	virtual Size2 _edit_get_minimum_size() const override { return get_combined_minimum_size(); }
#endif // DEBUG_ENABLED
};

DECLARE_VARIANT_ENUM(Control::Anchor);
DECLARE_VARIANT_ENUM(Control::LayoutPreset);
DECLARE_VARIANT_ENUM(Control::LayoutPresetMode);
DECLARE_VARIANT_ENUM(Control::GrowDirection);
DECLARE_VARIANT_ENUM(Control::LayoutMode);
DECLARE_VARIANT_BITFIELD(Control::SizeFlags);
DECLARE_VARIANT_ENUM(Control::MouseFilter);
DECLARE_VARIANT_ENUM(Control::MouseBehaviorRecursive);
DECLARE_VARIANT_ENUM(Control::CursorShape);
DECLARE_VARIANT_ENUM(Control::FocusMode);
DECLARE_VARIANT_ENUM(Control::FocusBehaviorRecursive);
DECLARE_VARIANT_ENUM(Control::LayoutDirection);
DECLARE_VARIANT_ENUM(Control::TextDirection);

// Containers forward drag and drop from a child to their own methods, with the child bound last.
// G = get_drag_data_fw, C = can_drop_data_fw, D = drop_data_fw, U = underscore
#define SET_DRAG_FORWARDING_CD(from, to) from->set_drag_forwarding(Callable(), member_callable(this, &to::can_drop_data_fw).bind(from), member_callable(this, &to::drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_GCD(from, to) from->set_drag_forwarding(member_callable(this, &to::get_drag_data_fw).bind(from), member_callable(this, &to::can_drop_data_fw).bind(from), member_callable(this, &to::drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_CDU(from, to) from->set_drag_forwarding(Callable(), member_callable(this, &to::_can_drop_data_fw).bind(from), member_callable(this, &to::_drop_data_fw).bind(from));
#define SET_DRAG_FORWARDING_GCDU(from, to) from->set_drag_forwarding(member_callable(this, &to::_get_drag_data_fw).bind(from), member_callable(this, &to::_can_drop_data_fw).bind(from), member_callable(this, &to::_drop_data_fw).bind(from));
