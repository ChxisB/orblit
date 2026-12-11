/**************************************************************************/
/*  control.cpp                                                           */

#include "control.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input_map.h"
#include "core/math/geometry_planar.h"
#include "core/math/transform_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/string/string_builder.h"
#include "scene/resources/audio/audio_stream_randomizer.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/theme/theme_override_kinds.h"
#include "scene/theme/theme_owner.h"
#include "scene/ui/container.h"
#include "scene/ui/scroll_container.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

#ifdef TOOLS_ENABLED
#include "editor/scene/ui/control_editor_plugin.h"
#endif // TOOLS_ENABLED

// Runs call_on_all_layout_pending_finished again once whatever was blocking it has moved on. Every
// instance is distinct, so one signal can hold several for the same method.
class LayoutRecheckCallable final : public CallableCustom {
	ObjectID waiter;
	Callable callback;
	uint32_t unique_hash;

public:
	LayoutRecheckCallable(ObjectID in_waiter, const Callable &in_callback) :
			waiter(in_waiter), callback(in_callback), unique_hash((uint32_t)hash_murmur3_one_64((uint64_t)this)) {}

	void call(const Variant **, int, Variant &, Callable::CallError &) const override {
		Control *control = Object::cast_to<Control>(ObjectRegistry::get_instance(waiter));
		if (control && !control->is_queued_for_deletion()) {
			control->call_on_all_layout_pending_finished(callback);
		}
	}
	bool is_valid() const override { return callback.is_valid(); }
	ObjectID get_object() const override { return ObjectID(); }
	StringName get_method() const override { return StringName(); }
	String get_as_text() const override { return "LayoutRecheckCallable"; }
	uint32_t hash() const override { return unique_hash; }
	CompareEqualFunc get_compare_equal_func() const override {
		return [](const CallableCustom *left, const CallableCustom *right) { return left == right; };
	}
	CompareLessFunc get_compare_less_func() const override {
		return [](const CallableCustom *left, const CallableCustom *right) { return left < right; };
	}
};

// Editor plugin interoperability.

#ifdef DEBUG_ENABLED
// What an undo step stores. All of it must be there before any of it is applied.
static const char *const EDIT_STATE_KEYS[] = { "rotation", "scale", "pivot", "pivot_ratio", "anchors", "offsets", "layout_mode", "anchors_layout_preset" };

// True when the editor's anchor mode asks moves and resizes to change the anchors.
static bool editor_keeps_anchors() {
#ifdef TOOLS_ENABLED
	return Engine::get_singleton()->is_editor_hint() && ControlEditorToolbar::get_singleton()->is_anchors_mode_enabled();
#else
	return false;
#endif // TOOLS_ENABLED
}

static bool control_anchors_moved(const Array &anchors) {
	for (int side = 0; side < 4; side++) {
		if ((real_t)anchors[side] != 0.0) {
			return true;
		}
	}
	return false;
}

Dictionary Control::_edit_get_state() const {
	const Array anchors{ get_anchor(SIDE_LEFT), get_anchor(SIDE_TOP), get_anchor(SIDE_RIGHT), get_anchor(SIDE_BOTTOM) };
	const Array offsets{ get_offset(SIDE_LEFT), get_offset(SIDE_TOP), get_offset(SIDE_RIGHT), get_offset(SIDE_BOTTOM) };
	return Dictionary{
		{ "rotation", get_rotation() },
		{ "scale", get_scale() },
		{ "pivot", get_pivot_offset() },
		{ "pivot_ratio", get_pivot_offset_ratio() },
		{ "anchors", anchors },
		{ "offsets", offsets },
		{ "layout_mode", _get_layout_mode() },
		{ "anchors_layout_preset", _get_anchors_layout_preset() },
	};
}

void Control::_edit_set_state(const Dictionary &in_state_arg) {
	for (const char *key : EDIT_STATE_KEYS) {
		RETURN_IF(!in_state_arg.has(key));
	}

	set_rotation(in_state_arg["rotation"]);
	set_scale(in_state_arg["scale"]);
	set_pivot_offset(in_state_arg["pivot"]);
	set_pivot_offset_ratio(in_state_arg["pivot_ratio"]);

	const Array anchors = in_state_arg["anchors"];
	const Array offsets = in_state_arg["offsets"];
	LayoutMode mode = (LayoutMode)(int)in_state_arg["layout_mode"];
	// Position mode cannot hold moved anchors, so such a state is restored as anchors mode.
	if (mode == LayoutMode::LAYOUT_MODE_POSITION && control_anchors_moved(anchors)) {
		mode = LayoutMode::LAYOUT_MODE_ANCHORS;
	}

	_set_layout_mode(mode);
	if (mode == LayoutMode::LAYOUT_MODE_ANCHORS || mode == LayoutMode::LAYOUT_MODE_UNCONTROLLED) {
		_set_anchors_layout_preset((int)in_state_arg["anchors_layout_preset"]);
	}

	// Written last and directly, because the calls above move them.
	for (int side = 0; side < 4; side++) {
		data.anchor[side] = anchors[side];
		data.offset[side] = offsets[side];
	}
	_size_changed();
}

void Control::_edit_set_position(const Point2 &in_position) {
	set_position(in_position, editor_keeps_anchors() && get_parent_control());
}

void Control::_edit_set_rect(const Rect2 &in_edit_rect) {
	// `position` is in the parent's space and `size` is local. A pivot ratio moves the transform with the
	// size, so the new corner is found first and applied after the size.
	const Vector2 corner = get_transform().xform(in_edit_rect.position);
	const bool keep_anchors = editor_keeps_anchors();
	set_size(in_edit_rect.size, keep_anchors);
	set_position(corner - _get_internal_transform().get_origin(), keep_anchors);
}

void Control::_edit_set_pivot(const Point2 &in_pivot) {
	// Turning about a new point would shift the control, so move it back by the difference.
	const Vector2 delta = in_pivot - get_pivot_offset();
	set_position(get_position() + delta.rotated(data.rotation) - delta);
	set_pivot_offset(in_pivot);
	set_pivot_offset_ratio(Vector2());
}
#endif // DEBUG_ENABLED

void Control::reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform) {
	ERR_MAIN_THREAD_GUARD;
	// Only the origin is carried over.
	const Point2 old_origin = in_keep_global_transform ? get_global_transform().get_origin() : Point2();
	Entity::reparent(in_parent);
	if (in_keep_global_transform) {
		set_global_position(old_origin);
	}
}

// Editor integration.

int Control::root_layout_direction = 0;

void Control::set_root_layout_direction(int in_root_dir) {
	root_layout_direction = in_root_dir;
}

#ifdef TOOLS_ENABLED
// The theme item type a method such as `add_theme_color_override` takes a name of.
static Theme::DataType theme_type_of_method(const String &method) {
	for (const ThemeOverrideKind &kind : THEME_OVERRIDE_KINDS) {
		const String item = String("theme_") + kind.method_stem;
		const String override_name = item + "_override";
		if (method == "add_" + override_name || method == "has_" + item || method == "has_" + override_name || method == "get_" + item || method == "remove_" + override_name) {
			return kind.type;
		}
	}
	return Theme::DATA_TYPE_MAX;
}

// Quoted names of this class's theme items of one kind, in alphabetical order.
static void append_theme_item_names(const StringName &class_name, Theme::DataType type, List<String> *out_options) {
	List<ThemeDB::ThemeItemBind> items;
	ThemeDB::get_singleton()->get_class_items(class_name, &items, true, type);

	LocalVector<StringName> names;
	for (const ThemeDB::ThemeItemBind &item : items) {
		names.push_back(item.item_name);
	}
	names.sort_custom<StringName::AlphCompare>();
	for (const StringName &name : names) {
		out_options->push_back(String(name).quote());
	}
}

void Control::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	ERR_READ_THREAD_GUARD;
	const Theme::DataType type = in_idx_arg == 0 ? theme_type_of_method(in_function) : Theme::DATA_TYPE_MAX;
	if (type != Theme::DATA_TYPE_MAX) {
		append_theme_item_names(get_class_name(), type, out_options);
	}
	CanvasItem::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif // TOOLS_ENABLED

PackedStringArray Control::get_configuration_warnings() const {
	ERR_READ_THREAD_GUARD_V(PackedStringArray());
	PackedStringArray warnings = CanvasItem::get_configuration_warnings();

	// A control that ignores the mouse is never hovered, so its tooltip is never asked for.
	const bool tooltip_unreachable = data.mouse_filter == MOUSE_FILTER_IGNORE && !data.tooltip.is_empty();
	if (tooltip_unreachable) {
		warnings.push_back(RTR("The Hint Tooltip won't be displayed as the control's Mouse Filter is set to \"Ignore\". To solve this, set the Mouse Filter to \"Stop\" or \"Pass\"."));
	}
	return warnings;
}

String Control::_get_accessibility_name() const {
	const Control *parent = get_parent_control();
	const String container_info = parent ? parent->get_accessibility_container_name(this) : String();
	return container_info.is_empty() ? get_accessibility_name() : get_accessibility_name() + " " + container_info;
}

static bool has_control_character(const String &text) {
	for (int i = 0; i < text.length(); i++) {
		if (is_control(text[i])) {
			return true;
		}
	}
	return false;
}

PackedStringArray Control::get_accessibility_configuration_warnings() const {
	ERR_READ_THREAD_GUARD_V(PackedStringArray());
	PackedStringArray warnings = Entity::get_accessibility_configuration_warnings();
	if (get_focus_mode_with_override() == FOCUS_NONE) {
		return warnings;
	}

	// A screen reader announces a focusable control by this name.
	const String name = _get_accessibility_name().strip_edges();
	if (name.is_empty()) {
		warnings.push_back(RTR("Accessibility Name must not be empty, or contain only spaces."));
	}
	if (name.contains(get_class_name())) {
		warnings.push_back(RTR("Accessibility Name must not include Node class name."));
	}
	if (has_control_character(name)) {
		warnings.push_back(RTR("Accessibility Name must not include control character."));
	}
	return warnings;
}

// Dynamic properties.

// Nil when this control does not override the item.
Variant Control::_get_theme_override(Theme::DataType type, const StringName &item) const {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			return theme_override_or_nil(data.icons.overrides, item);
		case Theme::DATA_TYPE_STYLEBOX:
			return theme_override_or_nil(data.styles.overrides, item);
		case Theme::DATA_TYPE_FONT:
			return theme_override_or_nil(data.fonts.overrides, item);
		case Theme::DATA_TYPE_FONT_SIZE:
			return theme_override_or_nil(data.font_sizes.overrides, item);
		case Theme::DATA_TYPE_COLOR:
			return theme_override_or_nil(data.colors.overrides, item);
		case Theme::DATA_TYPE_CONSTANT:
			return theme_override_or_nil(data.constants.overrides, item);
		case Theme::DATA_TYPE_SOUND:
			return theme_override_or_nil(data.sounds.overrides, item);
		default:
			return Variant();
	}
}

bool Control::_set(const StringName &in_name_arg, const Variant &in_value) {
	ERR_MAIN_THREAD_GUARD_V(false);
	const String property = in_name_arg;
	const ThemeOverrideKind *kind = theme_override_kind_of_property(property);
	if (!kind) {
		return false;
	}

	const String item = property.get_slicec('/', 1);
	if (clears_theme_override(in_value)) {
		remove_theme_override_of_type(*this, kind->type, item);
	} else {
		add_theme_override_of_type(*this, kind->type, item, in_value);
	}
	return true;
}

bool Control::_get(const StringName &in_name_arg, Variant &out_ret) const {
	ERR_MAIN_THREAD_GUARD_V(false);
	const String property = in_name_arg;
	const ThemeOverrideKind *kind = theme_override_kind_of_property(property);
	if (!kind) {
		return false;
	}
	out_ret = _get_theme_override(kind->type, property.get_slicec('/', 1));
	return true;
}

void Control::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	ERR_MAIN_THREAD_GUARD;
	List<ThemeDB::ThemeItemBind> items;
	ThemeDB::get_singleton()->get_class_items(get_class_name(), &items, true);

	in_list_arg->push_back(PropertyInfo(Variant::NIL, GNAME("Theme Overrides", "theme_override_"), PROPERTY_HINT_NONE, "theme_override_", PROPERTY_USAGE_GROUP));

	for (const ThemeDB::ThemeItemBind &item : items) {
		const ThemeOverrideKind *kind = theme_override_kind_of_type(item.data_type);
		// External items belong to another class and are not offered here.
		if (item.external || !kind) {
			continue;
		}

		uint32_t usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_CHECKABLE;
		if (_get_theme_override(kind->type, item.item_name).get_type() != Variant::NIL) {
			usage |= PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_CHECKED;
		}
		in_list_arg->push_back(PropertyInfo(kind->value_type, String(kind->folder) + "/" + item.item_name, kind->hint, kind->hint_string, usage));
	}
}

// The anchors, offsets and grow directions that only custom anchoring uses.
static bool is_anchor_detail(const String &name) {
	return name.begins_with("anchor_") || name.begins_with("grow_") || (name.begins_with("offset_") && !name.begins_with("offset_transform_"));
}

// The four anchors and the four offsets, which a container sets on its children. It sets the
// transform and size too, and validate_contained_property locks those.
static bool is_side_of_layout(const String &name) {
	const String kind = name.get_slicec('_', 0);
	const String side = name.get_slicec('_', 1);
	return (kind == "anchor" || kind == "offset") && (side == "left" || side == "top" || side == "right" || side == "bottom");
}

// Offers the flags the container allows, in a fixed order whatever order it listed them in.
static void offer_size_flags(PropertyInfo &property, const Vector<int> &allowed) {
	static const struct {
		int flag;
		const char *label;
	} choices[] = {
		{ Control::SIZE_FILL, "Fill:1" },
		{ Control::SIZE_EXPAND, "Expand:2" },
		{ Control::SIZE_SHRINK_CENTER, "Shrink Center:4" },
		{ Control::SIZE_SHRINK_END, "Shrink End:8" },
		{ Control::SIZE_MAXIMIZE, "Maximize:16" },
	};

	Vector<String> labels;
	for (const auto &choice : choices) {
		if (allowed.has(choice.flag)) {
			labels.push_back(choice.label);
		}
	}
	property.hint_string = String(",").join(labels);
	if (labels.is_empty()) {
		property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
}

// Without a parent control, both the anchor and the container options are shown.
static void validate_loose_property(PropertyInfo &property, bool custom_anchors) {
	if (property.name == "layout_mode") {
		property.hint_string = "Position,Anchors,Container,Uncontrolled";
		property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
	if (!custom_anchors && is_anchor_detail(property.name)) {
		property.usage ^= PROPERTY_USAGE_EDITOR;
	}
}

// A container places its children, so only the container settings stay editable.
static void validate_contained_property(PropertyInfo &property, const Container &container, bool editing) {
	const String &name = property.name;
	if (is_anchor_detail(name) || name == "anchors_preset") {
		property.usage ^= PROPERTY_USAGE_DEFAULT;
	} else if (name == "position" || name == "rotation" || name == "scale" || name == "size" || name == "pivot_offset" || name == "pivot_offset_ratio") {
		property.usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;
	} else if (editing && name == "layout_mode") {
		property.hint_string = "Position,Anchors,Container,Uncontrolled";
		property.usage |= PROPERTY_USAGE_READ_ONLY;
	} else if (editing && name == "size_flags_horizontal") {
		offer_size_flags(property, container.get_allowed_size_flags_horizontal());
	} else if (editing && name == "size_flags_vertical") {
		offer_size_flags(property, container.get_allowed_size_flags_vertical());
	}
}

// Under a plain control only anchoring applies.
static void validate_anchored_property(PropertyInfo &property, bool uses_anchors, bool custom_anchors) {
	if (property.name.begins_with("size_flags_")) {
		property.usage ^= PROPERTY_USAGE_EDITOR;
	} else if (property.name == "layout_mode") {
		property.hint_string = "Position,Anchors";
	}
	if (!uses_anchors && property.name == "anchors_preset") {
		property.usage ^= PROPERTY_USAGE_EDITOR;
	}
	if (!(uses_anchors && custom_anchors) && is_anchor_detail(property.name)) {
		property.usage ^= PROPERTY_USAGE_EDITOR;
	}
}

void Control::_validate_property(PropertyInfo &in_property) const {
	const bool editing = Engine::get_singleton()->is_editor_hint();
	if (editing && in_property.name == "theme_type_variation") {
		in_property.hint_string = theme_type_variation_hint(*this, get_theme());
		return;
	}
	if (editing && in_property.name == "mouse_force_pass_scroll_events") {
		// Only a control that stops events has anything to force past.
		if (data.mouse_filter != MOUSE_FILTER_STOP) {
			in_property.usage |= PROPERTY_USAGE_READ_ONLY;
		}
		return;
	}
	if (editing && in_property.name == "scale") {
		in_property.hint = PROPERTY_HINT_LINK;
	}

	Control *parent_control = get_parent_control();
	Container *container = Object::cast_to<Container>(parent_control);
	// The preset -1 is "Custom", the only one edited by hand.
	if (editing && !parent_control) {
		validate_loose_property(in_property, _get_anchors_layout_preset() == -1);
	} else if (container) {
		validate_contained_property(in_property, *container, editing);
	} else if (editing) {
		const LayoutMode mode = _get_layout_mode();
		const bool uses_anchors = mode == LayoutMode::LAYOUT_MODE_ANCHORS || mode == LayoutMode::LAYOUT_MODE_UNCONTROLLED;
		validate_anchored_property(in_property, uses_anchors, _get_anchors_layout_preset() == -1);
	}

	if (editing && container && is_side_of_layout(in_property.name)) {
		in_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
}

bool Control::_property_can_revert(const StringName &in_name_arg) const {
	return in_name_arg == "layout_mode" || in_name_arg == "anchors_preset";
}

bool Control::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	if (!_property_can_revert(in_name_arg)) {
		return false;
	}
	out_property = in_name_arg == "layout_mode" ? Variant(_get_default_layout_mode()) : Variant(LayoutPreset::PRESET_TOP_LEFT);
	return true;
}

// Global relations.

Control *Control::get_root_parent_control() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	const Control *outermost = this;
	for (const CanvasItem *item = get_parent_item(); item; item = item->get_parent_item()) {
		if (const Control *control = Object::cast_to<Control>(item)) {
			outermost = control;
		}
	}
	return const_cast<Control *>(outermost);
}

Size2 Control::get_parent_area_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return get_parent_anchorable_rect().size;
}

Rect2 Control::get_parent_anchorable_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	if (!is_inside_stage()) {
		return Rect2();
	}
	if (data.parent_canvas_item) {
		return data.parent_canvas_item->get_anchorable_rect();
	}
#ifdef TOOLS_ENABLED
	// Controls at the top of the edited scene are laid out against the game's window size.
	Entity *edited_root = get_stage()->get_edited_scene_root();
	Entity *holder = edited_root ? edited_root->get_parent() : nullptr;
	if (holder && get_viewport() == holder->get_viewport()) {
		return Rect2(Point2(), Size2(GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_width"), GET_PROJECT_SETTING_CACHED(real_t, "display/window/size/viewport_height")));
	}
#endif // TOOLS_ENABLED
	return get_viewport()->get_visible_rect();
}

// Positioning and sizing.

// Scale and rotation about the pivot, then the offset transform when it also moves input.
Transform2D Control::_get_internal_transform() const {
	const Vector2 pivot = get_combined_pivot_offset();
	Transform2D xform(data.rotation, data.scale, 0.0f, pivot);
	xform.translate_local(-pivot);
	if (is_offset_transform_enabled() && !data.offset_transform->visual_only) {
		xform *= get_offset_transform();
	}
	return xform;
}

void Control::_update_canvas_item_transform() {
	Transform2D drawn = _get_internal_transform();
	drawn[2] += get_position();

	// Pixel snapping stops the shimmer while the editor drags the pivot. It only suits quarter turns.
	if (is_inside_stage() && Math::abs(Math::sin(data.rotation * 4.0f)) < 0.00001f && get_viewport()->is_snap_controls_to_pixels_enabled()) {
		drawn[2] = (drawn[2] + Vector2(0.5, 0.5)).floor();
	}
	if (is_offset_transform_enabled() && data.offset_transform->visual_only) {
		drawn *= get_offset_transform();
	}
	RenderingSystem::get_singleton()->canvas_item_set_transform(get_canvas_item(), drawn);
}

Transform2D Control::get_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	return _get_internal_transform().translated(get_position());
}

void Control::_top_level_changed() {
	// A container sorts only the children that are not top level, so it sorts again to close or open the gap.
	Container *parent_container = Object::cast_to<Container>(get_parent());
	if (parent_container) {
		parent_container->queue_sort();
	}
}

void Control::_top_level_changed_on_parent() {
	ERR_MAIN_THREAD_GUARD;
	// Whether this is a root control depends on the parent's top level flag, so join the canvas again.
	_exit_canvas();
	_enter_canvas();
}

// Anchors and offsets.

void Control::set_anchor(Side in_side, real_t in_anchor, bool in_keep_offset, bool in_push_opposite_anchor) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_side, 4);

	const int side = in_side;
	const int opposite = (side + 2) % 4;
	const real_t parent_range = get_parent_anchorable_rect().size[side & 1];
	const real_t edge = data.offset[side] + data.anchor[side] * parent_range;
	const real_t opposite_edge = data.offset[opposite] + data.anchor[opposite] * parent_range;

	data.anchor[side] = in_anchor;
	// A start anchor may not pass its end anchor. Either the other one moves along or this one stops.
	const bool is_start = side == SIDE_LEFT || side == SIDE_TOP;
	const bool crossed = is_start ? data.anchor[side] > data.anchor[opposite] : data.anchor[side] < data.anchor[opposite];
	if (crossed && in_push_opposite_anchor) {
		data.anchor[opposite] = data.anchor[side];
	} else if (crossed) {
		data.anchor[side] = data.anchor[opposite];
	}

	if (!in_keep_offset) {
		// Keep the edges where they were by absorbing the change into the offsets.
		data.offset[side] = edge - data.anchor[side] * parent_range;
		if (in_push_opposite_anchor) {
			data.offset[opposite] = opposite_edge - data.anchor[opposite] * parent_range;
		}
	}
	if (is_inside_stage()) {
		_size_changed();
	}
	queue_redraw();
}

void Control::set_offset(Side in_side, real_t in_value) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	if (data.offset[in_side] == in_value) {
		return;
	}
	data.offset[in_side] = in_value;
	_size_changed();
}

void Control::set_anchor_and_offset(Side in_side, real_t in_anchor, real_t in_pos_arg, bool in_push_opposite_anchor) {
	ERR_MAIN_THREAD_GUARD;
	set_anchor(in_side, in_anchor, false, in_push_opposite_anchor);
	set_offset(in_side, in_pos_arg);
}

// `in_side` names the corner by its left or right side, whose top or bottom offset follows it.
void Control::_set_corner_offsets(Side in_side, const Point2 &in_point) {
	real_t &x = data.offset[in_side];
	real_t &y = data.offset[in_side + 1];
	if (x == in_point.x && y == in_point.y) {
		return;
	}
	x = in_point.x;
	y = in_point.y;
	_size_changed();
}

void Control::set_begin(const Point2 &in_point) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!std::isfinite(in_point.x) || !std::isfinite(in_point.y));
	_set_corner_offsets(SIDE_LEFT, in_point);
}

void Control::set_end(const Point2 &in_point) {
	ERR_MAIN_THREAD_GUARD;
	_set_corner_offsets(SIDE_RIGHT, in_point);
}

Point2 Control::get_begin() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return Point2(data.offset[0], data.offset[1]);
}

Point2 Control::get_end() const {
	ERR_READ_THREAD_GUARD_V(Point2());
	return Point2(data.offset[2], data.offset[3]);
}

void Control::_change_grow_direction(GrowDirection &r_axis, GrowDirection in_direction) {
	if (r_axis == in_direction) {
		return;
	}
	RETURN_IF_BAD_INDEX((int)in_direction, 3);
	r_axis = in_direction;
	_size_changed();
}

void Control::set_h_grow_direction(GrowDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	_change_grow_direction(data.h_grow, in_direction);
}

void Control::set_v_grow_direction(GrowDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	_change_grow_direction(data.v_grow, in_direction);
}

// How much of a size change moves the start edge: all of it, none of it or half.
static float grow_factor(Control::GrowDirection grow) {
	switch (grow) {
		case Control::GROW_DIRECTION_BEGIN:
			return 1.0f;
		case Control::GROW_DIRECTION_END:
			return 0.0f;
		default:
			return 0.5f;
	}
}

// The corner that the anchors and offsets must reach for the control to sit at `rect`.
Point2 Control::_layout_corner(const Rect2 &rect, real_t parent_width) const {
	Point2 corner = rect.position;
	if (_get_layout_mode() != LayoutMode::LAYOUT_MODE_CONTAINER) {
		// A size change moves the start edge by the share the grow direction gives it.
		const Size2 grown = rect.size - data.size_cache;
		const float leading = grow_factor(data.h_grow);
		corner.x -= grown.x * (is_layout_rtl() ? (1.0f - leading) : leading);
		corner.y -= grown.y * grow_factor(data.v_grow);
	}
	if (is_layout_rtl()) {
		corner.x = parent_width - corner.x - rect.size.x;
	}
	return corner;
}

// Solves for the offsets that put the control at `in_rect_arg`, or for the anchors when the offsets stay.
void Control::_compute_layout_rect(Rect2 in_rect_arg, bool in_keep_offsets) {
	const Size2 parent_size = get_parent_anchorable_rect().size;
	if (in_keep_offsets) {
		// Anchors are fractions of the parent, so it needs a size.
		RETURN_IF(parent_size.x == 0.0);
		RETURN_IF(parent_size.y == 0.0);
	}

	const Point2 start = _layout_corner(in_rect_arg, parent_size.x);
	const Point2 end = start + in_rect_arg.size;
	for (int side = 0; side < 4; side++) {
		const int axis = side & 1;
		const real_t edge = side < 2 ? start[axis] : end[axis];
		if (in_keep_offsets) {
			data.anchor[side] = (edge - data.offset[side]) / parent_size[axis];
		} else {
			data.offset[side] = edge - (data.anchor[side] * parent_size[axis]);
		}
	}
}

// Presets and layout modes.

// The inspector shows different properties per mode, so a change of mode refreshes it.
void Control::_update_layout_mode() {
	const LayoutMode mode = _get_layout_mode();
	if (data.stored_layout_mode == mode) {
		return;
	}
	data.stored_layout_mode = mode;
	notify_property_list_changed();
}

// Manual positioning.

void Control::set_position(const Point2 &in_point, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;
	// While saving outside the stage there is no parent to solve against.
	if (_is_saving_off_stage()) {
		data.pos_cache = in_point;
		return;
	}
	_compute_layout_rect(Rect2(in_point, data.size_cache), in_keep_offsets);
	_size_changed();
}

void Control::set_global_position(const Point2 &in_point, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;
	const Point2 local = data.parent_canvas_item ? data.parent_canvas_item->get_global_transform().affine_inverse().xform(in_point) : in_point;
	// The global origin includes the internal transform's own origin, so take that off.
	set_position(local - _get_internal_transform().get_origin(), in_keep_offsets);
}

Point2 Control::get_global_position() const {
	ERR_READ_THREAD_GUARD_V(Point2());
	return get_global_transform().get_origin();
}

Point2 Control::get_screen_position() const {
	ERR_READ_THREAD_GUARD_V(Point2());
	RETURN_VALUE_IF(!is_inside_stage(), Point2());
	return get_screen_transform().get_origin();
}

void Control::_set_size(const Size2 &in_size_arg) {
#ifdef DEBUG_ENABLED
	if (data.size_warning && (data.anchor[SIDE_LEFT] != data.anchor[SIDE_RIGHT] || data.anchor[SIDE_TOP] != data.anchor[SIDE_BOTTOM])) {
		PRINT_WARNING("Nodes with non-equal opposite anchors will have their size overridden after _start(). \nIf you want to set size, change the anchors or consider using set_deferred().");
	}
#endif // DEBUG_ENABLED
	set_size(in_size_arg);
}

// Caps a size, where a negative maximum means no limit on that axis.
static Size2 capped(Size2 size, const Size2 &maximum) {
	if (maximum.x >= 0 && size.x > maximum.x) {
		size.x = maximum.x;
	}
	if (maximum.y >= 0 && size.y > maximum.y) {
		size.y = maximum.y;
	}
	return size;
}

void Control::set_size(const Size2 &in_size_arg, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!std::isfinite(in_size_arg.x) || !std::isfinite(in_size_arg.y));
	const Size2 size = capped(in_size_arg.max(get_combined_minimum_size()), get_combined_maximum_size());
	if (_is_saving_off_stage()) {
		data.size_cache = size;
		return;
	}
	data.expanded_by_desired_size = false;
	_compute_layout_rect(Rect2(data.pos_cache, size), in_keep_offsets);
	_size_changed();
}

void Control::set_rect(const Rect2 &in_rect_arg) {
	ERR_MAIN_THREAD_GUARD;
	for (real_t &anchor : data.anchor) {
		anchor = ANCHOR_BEGIN;
	}
	_compute_layout_rect(in_rect_arg);
	if (is_inside_stage()) {
		_size_changed();
	}
}

static Rect2 control_rect_under(const Transform2D &xform, const Size2 &size) {
	return Rect2(xform.get_origin(), xform.get_scale() * size);
}

Rect2 Control::get_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	return control_rect_under(get_transform(), get_size());
}

Rect2 Control::get_global_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	return control_rect_under(get_global_transform(), get_size());
}

Rect2 Control::get_screen_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2());
	return control_rect_under(get_screen_transform(), get_size());
}

void Control::_redraw_transformed() {
	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

template <typename T>
void Control::_set_transform_part(T &r_part, const T &value) {
	if (r_part == value) {
		return;
	}
	r_part = value;
	_redraw_transformed();
}

void Control::set_scale(const Vector2 &in_scale) {
	ERR_MAIN_THREAD_GUARD;
	if (data.scale == in_scale) {
		return;
	}
	// A zero scale breaks physics and rendering math.
	const real_t x = in_scale.x == 0 ? real_t(CMP_EPSILON) : in_scale.x;
	const real_t y = in_scale.y == 0 ? real_t(CMP_EPSILON) : in_scale.y;
	data.scale = Vector2(x, y);
	_redraw_transformed();
}

void Control::set_rotation(real_t in_radians) {
	ERR_MAIN_THREAD_GUARD;
	_set_transform_part(data.rotation, in_radians);
}

void Control::set_pivot_offset_ratio(const Vector2 &in_ratio) {
	ERR_MAIN_THREAD_GUARD;
	_set_transform_part(data.pivot_offset_ratio, in_ratio);
}

void Control::set_pivot_offset(const Vector2 &in_pivot) {
	ERR_MAIN_THREAD_GUARD;
	_set_transform_part(data.pivot_offset, in_pivot);
}

Vector2 Control::get_combined_pivot_offset() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return data.pivot_offset + data.pivot_offset_ratio * get_size();
}

// Sizes. Each of the three is cached, and listeners hear of a change once the frame's edits settle.

// Marks a cached size stale here and in every ancestor it can change. Both size caches share the walk,
// because they follow the same chain of containment.
void Control::_invalidate_upwards(CachedSize Data::*size) {
	for (Control *node = this; node && (node->data.*size).valid; node = node->get_parent_control()) {
		(node->data.*size).valid = false;
		if (node->is_set_as_top_level()) {
			break;
		}
		Window *host_window = node->get_parent_window();
		if (host_window && host_window->is_wrapping_controls()) {
			host_window->child_controls_changed();
			break;
		}
	}
}

void Control::update_minimum_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage() || data.minimum.blocked) {
		return;
	}
	_invalidate_upwards(&Data::minimum);

	if (!is_visible_in_stage()) {
		// A hidden control reports again once it is shown.
		data.minimum.announced = Size2(-1, -1);
	} else if (!data.minimum.announce_queued) {
		data.minimum.announce_queued = true;
		member_callable(this, &Control::_update_minimum_size).call_deferred();
	}
}

void Control::update_desired_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage()) {
		return;
	}
	_invalidate_upwards(&Data::desired);

	if (!is_visible_in_stage()) {
		data.desired.announced = Size2(-1, -1);
	} else if (!data.desired.announce_queued) {
		data.desired.announce_queued = true;
		member_callable(this, &Control::_update_desired_size).call_deferred();
	}
}

void Control::update_maximum_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage() || data.maximum.blocked) {
		return;
	}
	data.maximum.valid = false;
	_pass_maximum_size_to_children();

	if (!is_visible_in_stage()) {
		// Reported again once shown, like the minimum.
		data.maximum.announced = Size2(-1, -1);
		return;
	}
	if (data.maximum.announce_queued) {
		return;
	}
	data.maximum.announce_queued = true;

	// Parents lay out from the minimum and desired sizes too, so those report again as well.
	if (!data.minimum.announce_queued) {
		data.minimum.announce_queued = true;
		member_callable(this, &Control::_update_minimum_size).call_deferred();
	}
	if (!data.desired.announce_queued) {
		update_desired_size();
	}
	member_callable(this, &Control::_update_maximum_size).call_deferred();
}

// Reports a size that settled since listeners last heard of it.
void Control::_announce_size(CachedSize &size, const Size2 &now, const StringName &changed_signal) {
	size.announce_queued = false;
	if (now != size.announced) {
		size.announced = now;
		_size_changed();
		emit_signal(changed_signal);
	}
}

void Control::_update_maximum_size() {
	if (!is_inside_stage()) {
		data.maximum.announce_queued = false;
		return;
	}
	_announce_size(data.maximum, get_combined_maximum_size(), SCENE_NAME(maximum_size_changed));
}

void Control::_update_minimum_size() {
	if (!is_inside_stage()) {
		data.minimum.announce_queued = false;
		return;
	}
	_announce_size(data.minimum, get_combined_minimum_size(), SCENE_NAME(minimum_size_changed));
}

// A desired size grows the control itself instead of asking for a new layout.
void Control::_update_desired_size() {
	if (!is_inside_stage()) {
		data.desired.announce_queued = false;
		return;
	}
	const Size2 now = get_desired_size();
	data.desired.announce_queued = false;
	if (now != data.desired.announced) {
		data.desired.announced = now;
		grow_to_desired_size();
		emit_signal("_desired_size_changed");
	}
}

// What scripts and subclasses ask for.

Size2 Control::get_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	Size2 scripted;
	ORBLIT_VIRTUAL_CALL(_get_minimum_size, scripted);
	return scripted;
}

Size2 Control::get_maximum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	Size2 scripted(-1, -1);
	ORBLIT_VIRTUAL_CALL(_get_maximum_size, scripted);
	return scripted;
}

Size2 Control::get_desired_size() const {
	return Size2();
}

void Control::set_custom_minimum_size(const Size2 &in_custom) {
	ERR_MAIN_THREAD_GUARD;
	// A size that is not finite would loop forever.
	if (in_custom == data.custom_minimum_size || !in_custom.is_finite()) {
		return;
	}
	data.custom_minimum_size = in_custom;
	update_minimum_size();
	update_configuration_warnings();
}

void Control::set_custom_maximum_size(const Size2 &in_custom) {
	ERR_MAIN_THREAD_GUARD;
	if (in_custom == data.custom_maximum_size || !in_custom.is_finite()) {
		return;
	}
	// Any negative value means no limit on that axis.
	data.custom_maximum_size = Size2(in_custom.x < 0 ? -1 : in_custom.x, in_custom.y < 0 ? -1 : in_custom.y);
	update_maximum_size();
	update_configuration_warnings();
}

// The caches.

void Control::_update_minimum_size_cache() const {
	data.minimum.value = get_minimum_size().max(data.custom_minimum_size);
	data.minimum.valid = true;
	// The desired size is never below the minimum, so it has to be worked out again.
	data.desired.valid = false;
}

// Lowers a limit to `other`. Negative means no limit.
static void tighten_limit(real_t &limit, real_t other) {
	if (other >= 0) {
		limit = limit >= 0 ? MIN(limit, other) : other;
	}
}

void Control::_update_maximum_size_cache() const {
	Size2 limit = get_maximum_size();
	tighten_limit(limit.x, data.custom_maximum_size.x);
	tighten_limit(limit.y, data.custom_maximum_size.y);
	tighten_limit(limit.x, data.parent_maximum_size_cache.x);
	tighten_limit(limit.y, data.parent_maximum_size_cache.y);

	data.maximum.value = limit;
	data.maximum.valid = true;
}

void Control::_update_desired_size_cache() const {
	data.desired.value = get_desired_size();
	data.desired.valid = true;
}

Size2 Control::get_combined_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.minimum.valid) {
		_update_minimum_size_cache();
	}
	return data.minimum.value;
}

Size2 Control::get_combined_maximum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.maximum.valid) {
		_update_maximum_size_cache();
	}
	return data.maximum.value;
}

Size2 Control::get_inner_combined_maximum_size() const {
	return get_combined_maximum_size();
}

Size2 Control::get_bound_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	const Size2 minimum = get_combined_minimum_size();
	return capped(minimum, get_combined_maximum_size());
}

Size2 Control::get_bound_desired_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.desired.valid) {
		_update_desired_size_cache();
	}
	const Size2 at_least = data.desired.value.max(get_combined_minimum_size());
	return capped(at_least, get_combined_maximum_size());
}

void Control::grow_to_desired_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage()) {
		return;
	}
	const Size2 desired = get_bound_desired_size();
	if (desired <= get_combined_minimum_size()) {
		return;
	}
	// A control already stretched this way follows the desired size in both directions.
	const Size2 current = get_size();
	if (data.expanded_by_desired_size || desired.x > current.x || desired.y > current.y) {
		set_size(desired);
		data.expanded_by_desired_size = true;
	}
}

// Maximum size passed down the tree.

void Control::set_propagate_maximum_size(bool in_propagate) {
	ERR_MAIN_THREAD_GUARD;
	if (data.propagate_maximum_size == in_propagate) {
		return;
	}
	data.propagate_maximum_size = in_propagate;
	update_maximum_size();
}

void Control::set_parent_maximum_size_cache(const Size2 &in_parent_max) {
	const Size2 normalized = in_parent_max.maxf(-1.0f);
	if (data.parent_maximum_size_cache == normalized) {
		return;
	}
	data.parent_maximum_size_cache = normalized;
	update_maximum_size();
}

// The limit a child that follows this control sits under.
Size2 Control::_child_size_limit() const {
	return get_inner_combined_maximum_size().min(get_combined_maximum_size());
}

// Hands each child that follows this control the limit it now sits under.
void Control::_pass_maximum_size_to_children() {
	const Size2 limit = (data.propagate_maximum_size ? _child_size_limit() : Size2(-1, -1)).maxf(-1.0f);
	for (Entity *child : iterate_children()) {
		Control *control = Object::cast_to<Control>(child);
		if (control && !control->is_set_as_top_level() && control->data.parent_maximum_size_cache != limit) {
			control->data.parent_maximum_size_cache = limit;
			control->update_maximum_size();
		}
	}
}

void Control::add_child_notify(Entity *in_child) {
	CanvasItem::add_child_notify(in_child);
	Control *child = Object::cast_to<Control>(in_child);
	if (child && data.propagate_maximum_size) {
		child->set_parent_maximum_size_cache(_child_size_limit());
	}
}

void Control::remove_child_notify(Entity *in_child) {
	CanvasItem::remove_child_notify(in_child);
	if (Control *child = Object::cast_to<Control>(in_child)) {
		child->set_parent_maximum_size_cache(Size2(-1, -1));
	}
}

// Pending layout.

bool Control::is_layout_pending() const {
	ERR_MAIN_THREAD_GUARD_V(false);
	return data.layout_pending || !is_inside_stage() || !is_visible_in_stage();
}

Control *Control::get_layout_pending_control_in_tree() const {
	for (Control *node = const_cast<Control *>(this); node; node = node->get_parent_control()) {
		if (node->is_layout_pending()) {
			return node;
		}
	}
	return nullptr;
}

bool Control::is_layout_pending_in_tree() const {
	ERR_MAIN_THREAD_GUARD_V(false);
	return get_layout_pending_control_in_tree() != nullptr;
}

void Control::layout_pending_start() {
	ERR_MAIN_THREAD_GUARD;
	data.layout_pending = true;
}

void Control::layout_pending_finish() {
	ERR_MAIN_THREAD_GUARD;
	data.layout_pending = false;
	emit_signal(CACHED_NAME("_layout_pending_finished"));
}

void Control::_recheck_after(Control *source, const StringName &signal, const Callable &callback) {
	source->connect(signal, Callable(heap_new(LayoutRecheckCallable(get_instance_id(), callback))), CONNECT_ONE_SHOT);
}

void Control::call_on_all_layout_pending_finished(const Callable &in_callable) {
	if (!is_inside_stage()) {
		_recheck_after(this, SCENE_NAME(stage_entered), in_callable);
	} else if (!is_visible_in_stage()) {
		_recheck_after(this, SCENE_NAME(visibility_changed), in_callable);
	} else if (Control *pending = get_layout_pending_control_in_tree()) {
		_recheck_after(pending, CACHED_NAME("_layout_pending_finished"), in_callable);
	} else if (in_callable.is_valid()) {
		in_callable.call();
	}
#ifdef DEBUG_ENABLED
	else {
		PRINT_ERROR(vformat("Callable \"%s\" is invalid.", in_callable));
	}
#endif // DEBUG_ENABLED
}

// Where the anchors and offsets put the control, before any size limit.
Rect2 Control::_get_anchored_rect(const Rect2 &parent_rect) const {
	real_t edges[4];
	for (int side = 0; side < 4; side++) {
		edges[side] = data.offset[side] + (data.anchor[side] * parent_rect.size[side & 1]);
	}
	const Point2 start(edges[0], edges[1]);
	return Rect2(start, Point2(edges[2], edges[3]) - start);
}

// Sets one axis to `limit`, moving the start so the rect changes size the way it was asked to grow.
static void fit_axis(real_t &position, real_t &size, real_t limit, Control::GrowDirection grow) {
	if (grow == Control::GROW_DIRECTION_BEGIN) {
		position += size - limit;
	} else if (grow == Control::GROW_DIRECTION_BOTH) {
		position += 0.5 * (size - limit);
	}
	size = limit;
}

// The minimum applies first, so a smaller maximum wins.
static void fit_axis_between(real_t &position, real_t &size, const Vector2 &limits, Control::GrowDirection grow) {
	const real_t minimum = limits.x;
	const real_t maximum = limits.y;
	if (minimum > size) {
		fit_axis(position, size, minimum, grow);
	}
	if (maximum >= 0 && maximum < size) {
		fit_axis(position, size, maximum, grow);
	}
}

// Stores a new layout and tells whoever needs to know.
void Control::_apply_layout(const Rect2 &rect) {
	const bool moved = rect.position != data.pos_cache;
	// Signals ignore float noise. The caches keep every bit.
	const bool moved_visibly = !rect.position.is_equal_approx(data.pos_cache);
	const bool resized_visibly = !rect.size.is_equal_approx(data.size_cache);
	data.pos_cache = rect.position;
	data.size_cache = rect.size;

	if (!is_inside_stage()) {
		if (moved) {
			_notify_transform();
		}
		return;
	}
	if (moved_visibly || resized_visibly) {
		// Handlers of the signals below must already see the new global transform.
		_notify_transform();
		item_rect_changed(resized_visibly);
		if (resized_visibly) {
			notification(NOTIFICATION_RESIZED);
		}
	}
	if (moved && !resized_visibly) {
		_update_canvas_item_transform();
	}
	queue_accessibility_update();
}

void Control::_size_changed() {
	const Rect2 parent_rect = get_parent_anchorable_rect();
	Rect2 rect = _get_anchored_rect(parent_rect);
	const Size2 maximum = get_combined_maximum_size();
	const Size2 minimum = get_combined_minimum_size();

	fit_axis_between(rect.position.x, rect.size.x, Vector2(minimum.x, maximum.x), data.h_grow);
	if (is_layout_rtl()) {
		rect.position.x = parent_rect.size.x + 2 * parent_rect.position.x - rect.position.x - rect.size.x;
	}
	fit_axis_between(rect.position.y, rect.size.y, Vector2(minimum.y, maximum.y), data.v_grow);
	_apply_layout(rect);
}

void Control::_clear_size_warning() {
	data.size_warning = false;
}

// Container sizing.

void Control::_set_size_flags(BitField<SizeFlags> &r_flags, BitField<SizeFlags> in_flags_arg) {
	if ((int)r_flags == (int)in_flags_arg) {
		return;
	}
	r_flags = in_flags_arg;
	emit_signal(SCENE_NAME(size_flags_changed));
}

void Control::set_h_size_flags(BitField<SizeFlags> in_flags_arg) {
	ERR_MAIN_THREAD_GUARD;
	_set_size_flags(data.h_size_flags, in_flags_arg);
}

void Control::set_v_size_flags(BitField<SizeFlags> in_flags_arg) {
	ERR_MAIN_THREAD_GUARD;
	_set_size_flags(data.v_size_flags, in_flags_arg);
}

void Control::set_stretch_ratio(real_t in_ratio) {
	ERR_MAIN_THREAD_GUARD;
	if (data.expand == in_ratio) {
		return;
	}
	data.expand = in_ratio;
	emit_signal(SCENE_NAME(size_flags_changed));
}

// Offset transform. Nothing is stored until a value differs from its default.

const Control::OffsetTransform &Control::_offset_transform_values() const {
	static const OffsetTransform untouched{};
	return data.offset_transform ? *data.offset_transform : untouched;
}

template <typename T>
void Control::_set_offset_transform_field(T OffsetTransform::*field, const T &value) {
	if (_offset_transform_values().*field == value) {
		return;
	}
	_ensure_allocated_offset_transform();
	data.offset_transform->*field = value;
	if (data.offset_transform->enabled) {
		_redraw_transformed();
	}
}

void Control::set_offset_transform_enabled(bool in_enabled) {
	if (is_offset_transform_enabled() == in_enabled) {
		return;
	}
	// Disabling keeps the values set earlier.
	_ensure_allocated_offset_transform();
	data.offset_transform->enabled = in_enabled;
	_redraw_transformed();
}

bool Control::is_offset_transform_enabled() const {
	return data.offset_transform != nullptr && data.offset_transform->enabled;
}

void Control::set_offset_transform_position(const Vector2 &in_offset_arg) {
	_set_offset_transform_field(&OffsetTransform::translation_absolute, in_offset_arg);
}

void Control::set_offset_transform_position_ratio(const Vector2 &in_offset_arg) {
	_set_offset_transform_field(&OffsetTransform::translation_relative, in_offset_arg);
}

void Control::set_offset_transform_scale(const Vector2 &in_scale) {
	_set_offset_transform_field(&OffsetTransform::scale, in_scale);
}

void Control::set_offset_transform_rotation(real_t in_rotation) {
	_set_offset_transform_field(&OffsetTransform::rotation, in_rotation);
}

void Control::set_offset_transform_pivot(const Vector2 &in_pivot) {
	_set_offset_transform_field(&OffsetTransform::pivot_absolute, in_pivot);
}

void Control::set_offset_transform_pivot_ratio(const Vector2 &in_pivot) {
	_set_offset_transform_field(&OffsetTransform::pivot_relative, in_pivot);
}

void Control::set_offset_transform_visual_only(bool in_enabled) {
	_set_offset_transform_field(&OffsetTransform::visual_only, in_enabled);
}

Vector2 Control::get_offset_transform_position() const {
	return _offset_transform_values().translation_absolute;
}

Vector2 Control::get_offset_transform_position_ratio() const {
	return _offset_transform_values().translation_relative;
}

Vector2 Control::get_offset_transform_scale() const {
	return _offset_transform_values().scale;
}

real_t Control::get_offset_transform_rotation() const {
	return _offset_transform_values().rotation;
}

Vector2 Control::get_offset_transform_pivot() const {
	return _offset_transform_values().pivot_absolute;
}

Vector2 Control::get_offset_transform_pivot_ratio() const {
	return _offset_transform_values().pivot_relative;
}

bool Control::is_offset_transform_visual_only() const {
	return _offset_transform_values().visual_only;
}

Transform2D Control::get_offset_transform() const {
	if (!is_offset_transform_enabled()) {
		return Transform2D();
	}
	const OffsetTransform &offset = *data.offset_transform;
	const Size2 size = get_size();
	const Vector2 move = offset.translation_absolute + offset.translation_relative * size;
	const Vector2 pivot = offset.pivot_absolute + offset.pivot_relative * size;

	Transform2D xform(offset.rotation, offset.scale, 0.0f, pivot + move);
	xform.translate_local(-pivot);
	return xform;
}

// Input events.

// True once a handler has taken the event, or has taken the control out of the stage.
static bool control_input_ended(const Control &control) {
	return !control.is_inside_stage() || control.get_viewport()->is_input_handled();
}

void Control::_call_gui_input(const Ref<InputEvent> &in_event) {
	// Events the engine makes for itself reach gui_input() only, not signals or scripts.
	const bool internal = in_event->get_device() == InputEvent::DEVICE_ID_INTERNAL;
	// The signal goes first, so that a handler can accept the event before the script sees it.
	if (!internal) {
		emit_signal(SCENE_NAME(gui_input), in_event);
	}
	if (control_input_ended(*this)) {
		return;
	}
	if (!internal) {
		ORBLIT_VIRTUAL_CALL(_gui_input, in_event);
	}
	if (control_input_ended(*this)) {
		return;
	}
	gui_input(in_event);
}

void Control::gui_input(const Ref<InputEvent> &) {
}

void Control::accept_event() {
	ERR_MAIN_THREAD_GUARD;
	if (is_inside_stage()) {
		get_viewport()->_gui_accept_event();
	}
}

bool Control::has_point(const Point2 &in_point) const {
	ERR_READ_THREAD_GUARD_V(false);
	bool scripted = false;
	if (ORBLIT_VIRTUAL_CALL(_has_point, in_point, scripted)) {
		return scripted;
	}
	return Rect2(Point2(), get_size()).has_point(in_point);
}

void Control::warp_mouse(const Point2 &in_position) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	get_viewport()->warp_mouse(get_global_transform_with_canvas().xform(in_position));
}

// Mouse filtering. A control can switch the mouse off for everything under it.

void Control::set_mouse_filter(MouseFilter in_filter) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_filter, 3);
	if (data.mouse_filter == in_filter) {
		return;
	}
	data.mouse_filter = in_filter;
	notify_property_list_changed();
	update_configuration_warnings();
	if (Viewport *viewport = get_viewport()) {
		viewport->_gui_update_mouse_over();
	}
}

Control::MouseFilter Control::get_mouse_filter_with_override() const {
	ERR_READ_THREAD_GUARD_V(MOUSE_FILTER_IGNORE);
	return _is_mouse_filter_enabled() ? data.mouse_filter : MOUSE_FILTER_IGNORE;
}

bool Control::_is_mouse_filter_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (data.mouse_behavior_recursive != MOUSE_BEHAVIOR_INHERITED) {
		return data.mouse_behavior_recursive == MOUSE_BEHAVIOR_ENABLED;
	}
	return !data.parent_control || data.parent_mouse_behavior_recursive_enabled;
}

void Control::set_mouse_behavior_recursive(MouseBehaviorRecursive in_mouse_behavior_recursive) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_mouse_behavior_recursive, 3);
	if (data.mouse_behavior_recursive == in_mouse_behavior_recursive) {
		return;
	}
	data.mouse_behavior_recursive = in_mouse_behavior_recursive;
	_update_mouse_behavior_recursive();
}

// Works the setting out for this control and for everything under it that inherits.
void Control::_update_mouse_behavior_recursive() {
	bool enabled = data.mouse_behavior_recursive == MOUSE_BEHAVIOR_ENABLED;
	if (data.mouse_behavior_recursive == MOUSE_BEHAVIOR_INHERITED) {
		enabled = !data.parent_control || data.parent_control->_is_mouse_filter_enabled();
	}
	_propagate_mouse_behavior_recursive_recursively(enabled, false);
	if (Viewport *viewport = get_viewport()) {
		viewport->_gui_update_mouse_over();
	}
}

void Control::_propagate_mouse_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited) {
	if (in_skip_non_inherited && data.mouse_behavior_recursive != MOUSE_BEHAVIOR_INHERITED) {
		return;
	}
	data.parent_mouse_behavior_recursive_enabled = in_enabled;
	for (int i = 0; i < get_child_count(); i++) {
		if (Control *child = Object::cast_to<Control>(get_child(i))) {
			child->_propagate_mouse_behavior_recursive_recursively(in_enabled, true);
		}
	}
}

void Control::set_force_pass_scroll_events(bool in_force_pass_scroll_events) {
	ERR_MAIN_THREAD_GUARD;
	data.force_pass_scroll_events = in_force_pass_scroll_events;
}

// Shortcuts.

void Control::set_shortcut_context(const Entity *in_node_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.shortcut_context = in_node_arg ? in_node_arg->get_instance_id() : ObjectID();
}

Entity *Control::get_shortcut_context() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return Object::cast_to<Entity>(ObjectRegistry::get_instance(data.shortcut_context));
}

bool Control::is_focus_owner_in_shortcut_context() const {
	ERR_READ_THREAD_GUARD_V(false);
	// Without a context the shortcut is global.
	if (data.shortcut_context == ObjectID()) {
		return true;
	}
	const Entity *context = get_shortcut_context();
	Viewport *viewport = get_viewport();
	const Control *focused = viewport && viewport->gui_shortcut_use_focus_owner() ? viewport->gui_get_focus_owner() : nullptr;
	return context && focused && (context == focused || context->is_ancestor_of(focused));
}

// Drag and drop.

// Calls a method given to set_drag_forwarding. False when the call itself failed, with `error` saying why.
static bool control_call_forwarded(const Callable &method, const Variant **arguments, int count, Variant &result, String &error) {
	Callable::CallError call_error;
	method.callp(arguments, count, result, call_error);
	if (call_error.error == Callable::CallError::CALL_OK) {
		return true;
	}
	error = Variant::get_callable_error_text(method, arguments, count, call_error) + ".";
	return false;
}

void Control::set_drag_forwarding(const Callable &in_drag, const Callable &in_can_drop, const Callable &in_drop) {
	ERR_MAIN_THREAD_GUARD;
	data.forward_drag = in_drag;
	data.forward_can_drop = in_can_drop;
	data.forward_drop = in_drop;
}

Variant Control::get_drag_data(const Point2 &in_point) {
	ERR_READ_THREAD_GUARD_V(Variant());
	Variant dragged;
	if (!data.forward_drag.is_valid()) {
		ORBLIT_VIRTUAL_CALL(_get_drag_data, in_point, dragged);
		return dragged;
	}
	const Variant point = in_point;
	const Variant *arguments[1] = { &point };
	String error;
	if (!control_call_forwarded(data.forward_drag, arguments, 1, dragged, error)) {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Error calling forwarded method from 'get_drag_data': " + error);
	}
	return dragged;
}

bool Control::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.forward_can_drop.is_valid()) {
		bool allowed = false;
		ORBLIT_VIRTUAL_CALL(_can_drop_data, in_point, in_data_arg, allowed);
		return allowed;
	}
	const Variant point = in_point;
	const Variant *arguments[2] = { &point, &in_data_arg };
	Variant allowed;
	String error;
	if (!control_call_forwarded(data.forward_can_drop, arguments, 2, allowed, error)) {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Error calling forwarded method from 'can_drop_data': " + error);
	}
	return allowed;
}

void Control::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	ERR_READ_THREAD_GUARD;
	if (!data.forward_drop.is_valid()) {
		ORBLIT_VIRTUAL_CALL(_drop_data, in_point, in_data_arg);
		return;
	}
	const Variant point = in_point;
	const Variant *arguments[2] = { &point, &in_data_arg };
	Variant unused;
	String error;
	if (!control_call_forwarded(data.forward_drop, arguments, 2, unused, error)) {
		RETURN_AFTER_ERROR_MSG("Error calling forwarded method from 'drop_data': " + error);
	}
}

void Control::force_drag(const Variant &in_data_arg, Control *in_control) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF(in_data_arg.get_type() == Variant::NIL);
	Viewport *viewport = get_viewport();
	viewport->_gui_force_drag_start();
	viewport->_gui_force_drag(this, in_data_arg, in_control);
}

void Control::set_drag_preview(Control *in_control) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF(!get_viewport()->gui_is_dragging());
	get_viewport()->_gui_set_drag_preview(this, in_control);
}

bool Control::is_drag_successful() const {
	ERR_READ_THREAD_GUARD_V(false);
	return is_inside_stage() && get_viewport()->gui_is_drag_successful();
}

// Dragging with a screen reader, which has no pointer to drag with.

void Control::accessibility_drag() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());

	Viewport *viewport = get_viewport();
	viewport->_gui_force_drag_start();
	const Variant dragged = get_drag_data(Vector2(Math::INF, Math::INF));
	if (dragged.get_type() == Variant::NIL) {
		viewport->_gui_force_drag_cancel();
		return;
	}
	if (Window *host_window = Window::get_from_id(get_window()->get_window_id())) {
		const InputMap *input = InputMap::get_singleton();
		host_window->accessibility_announcement(vformat(RTR("%s grabbed. Select target and use %s to drop, use %s to cancel."), viewport->gui_get_drag_description(), input->get_action_description("ui_accessibility_drag_and_drop"), input->get_action_description("ui_cancel")));
	}
	viewport->_gui_force_drag(this, dragged, nullptr);
	queue_accessibility_update();
}

void Control::accessibility_drop() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF(!get_viewport()->gui_is_dragging());
	get_viewport()->gui_perform_drop_at(Vector2(Math::INF, Math::INF), this);
	queue_accessibility_update();
}

// What a screen reader is told.

template <typename T>
static void control_store_accessibility(Control &control, T &r_field, const T &value) {
	if (r_field != value) {
		r_field = value;
		control.queue_accessibility_update();
	}
}

String Control::get_accessibility_container_name(const Entity *in_node_arg) const {
	String name;
	const bool scripted = ORBLIT_VIRTUAL_CALL(_get_accessibility_container_name, in_node_arg, name);
	if (!scripted && data.parent_control) {
		name = data.parent_control->get_accessibility_container_name(this);
	}
	return name;
}

void Control::set_accessibility_name(const String &in_name_arg) {
	RETURN_IF_WRONG_THREAD
	if (data.accessibility_name == in_name_arg) {
		return;
	}
	control_store_accessibility(*this, data.accessibility_name, in_name_arg);
	update_configuration_warnings();
}

void Control::set_accessibility_description(const String &in_description) {
	RETURN_IF_WRONG_THREAD
	control_store_accessibility(*this, data.accessibility_description, in_description);
}

void Control::set_accessibility_live(AccessibilitySystemEnums::AccessibilityLiveMode in_mode) {
	RETURN_IF_WRONG_THREAD
	control_store_accessibility(*this, data.accessibility_live, in_mode);
}

void Control::set_accessibility_controls_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	control_store_accessibility(*this, data.accessibility_controls_nodes, in_node_path);
}

void Control::set_accessibility_described_by_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	control_store_accessibility(*this, data.accessibility_described_by_nodes, in_node_path);
}

void Control::set_accessibility_labeled_by_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	control_store_accessibility(*this, data.accessibility_labeled_by_nodes, in_node_path);
}

void Control::set_accessibility_flow_to_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	control_store_accessibility(*this, data.accessibility_flow_to_nodes, in_node_path);
}

// Focus.

void Control::set_focus_mode(FocusMode in_focus_mode) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_focus_mode, 4);
	// Focus is let go first, so nothing sees a focused control that cannot be focused.
	if (in_focus_mode == FOCUS_NONE && data.focus_mode != FOCUS_NONE && is_inside_stage() && has_focus()) {
		release_focus();
	}
	if (data.focus_mode == in_focus_mode) {
		return;
	}
	data.focus_mode = in_focus_mode;
	queue_accessibility_update();
}

Control::FocusMode Control::get_focus_mode_with_override() const {
	ERR_READ_THREAD_GUARD_V(FOCUS_NONE);
	return _is_focus_mode_enabled() ? data.focus_mode : FOCUS_NONE;
}

bool Control::_is_focusable() const {
	if (!is_visible_in_stage()) {
		return false;
	}
	const FocusMode mode = get_focus_mode_with_override();
	if (mode == FOCUS_ACCESSIBILITY) {
		return is_inside_stage() && get_stage()->is_accessibility_enabled();
	}
	return mode == FOCUS_ALL || mode == FOCUS_CLICK;
}

bool Control::_is_focus_mode_enabled() const {
	if (data.focus_behavior_recursive != FOCUS_BEHAVIOR_INHERITED) {
		return data.focus_behavior_recursive == FOCUS_BEHAVIOR_ENABLED;
	}
	return !data.parent_control || data.parent_focus_behavior_recursive_enabled;
}

void Control::set_focus_behavior_recursive(FocusBehaviorRecursive in_focus_behavior_recursive) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_focus_behavior_recursive, 3);
	if (data.focus_behavior_recursive == in_focus_behavior_recursive) {
		return;
	}
	data.focus_behavior_recursive = in_focus_behavior_recursive;
	_update_focus_behavior_recursive();
	queue_accessibility_update();
}

void Control::_update_focus_behavior_recursive() {
	bool enabled = data.focus_behavior_recursive == FOCUS_BEHAVIOR_ENABLED;
	if (data.focus_behavior_recursive == FOCUS_BEHAVIOR_INHERITED) {
		const Control *parent = get_parent_control();
		enabled = !parent || parent->_is_focus_mode_enabled();
	}
	_propagate_focus_behavior_recursive_recursively(enabled, false);
}

void Control::_propagate_focus_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited) {
	const bool refused = data.focus_behavior_recursive == FOCUS_BEHAVIOR_DISABLED || (data.focus_behavior_recursive == FOCUS_BEHAVIOR_INHERITED && !in_enabled);
	if (refused && is_inside_stage() && has_focus()) {
		release_focus();
	}
	// Read again, because a focus_exited handler may have changed it.
	if (in_skip_non_inherited && data.focus_behavior_recursive != FOCUS_BEHAVIOR_INHERITED) {
		return;
	}
	data.parent_focus_behavior_recursive_enabled = in_enabled;

	// By index, because a focus_exited handler may add or remove children.
	for (int i = 0; i < get_child_count(); i++) {
		if (Control *child = Object::cast_to<Control>(get_child(i))) {
			child->_propagate_focus_behavior_recursive_recursively(in_enabled, true);
		}
	}
}

bool Control::has_focus(bool in_ignore_hidden_focus) const {
	ERR_READ_THREAD_GUARD_V(false);
	return is_inside_stage() && get_viewport()->_gui_control_has_focus(this, in_ignore_hidden_focus);
}

void Control::grab_focus(bool in_hide_focus) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());

	const FocusMode mode = get_focus_mode_with_override();
	if (mode == FOCUS_ACCESSIBILITY && !get_stage()->is_accessibility_enabled()) {
		PRINT_WARNING("This control can grab focus only when screen reader is active. Use set_focus_mode() and set_focus_behavior_recursive() to allow a control to get focus. Use get_stage().is_accessibility_enabled() to check screen-reader state.");
		return;
	}
	if (mode == FOCUS_NONE) {
		PRINT_WARNING("This control can't grab focus. Use set_focus_mode() and set_focus_behavior_recursive() to allow a control to get focus.");
		return;
	}
	get_viewport()->_gui_control_grab_focus(this, in_hide_focus);
}

void Control::grab_click_focus() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	get_viewport()->_gui_grab_click_focus(this);
}

void Control::release_focus() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	if (has_focus()) {
		get_viewport()->gui_release_focus();
	}
}

// True for a stream with nothing to play. Themes use an empty one to silence a control, and playing
// it would report a failure.
static bool control_is_silent_stream(const Ref<AudioStream> &stream) {
	// A randomizer has no length of its own.
	return !Object::cast_to<AudioStreamRandomizer>(stream.ptr()) && stream->get_length() == 0;
}

void Control::play_theme_sound(const Ref<AudioStream> &in_stream) {
	ERR_MAIN_THREAD_GUARD;
	if (in_stream.is_null() || !get_stage()) {
		return;
	}
	if (!control_is_silent_stream(in_stream)) {
		get_stage()->play_theme_sound(in_stream);
	}
}

// A focus walk only steps into visible children that stay inside their parent's layout.
static Control *focus_walkable(Entity *node) {
	Control *control = Object::cast_to<Control>(node);
	return control && control->is_visible_in_stage() && !control->is_set_as_top_level() ? control : nullptr;
}

static Control *first_walkable_child(const Entity *parent, int from) {
	for (int i = from; i < parent->get_child_count(); i++) {
		if (Control *child = focus_walkable(parent->get_child(i))) {
			return child;
		}
	}
	return nullptr;
}

// The next control after this subtree, going up while there is none beside it.
static Control *_next_control(Control *in_from) {
	Control *parent = in_from->is_set_as_top_level() ? nullptr : in_from->get_parent_control();
	if (!parent) {
		return nullptr;
	}
	const int next = in_from->get_index();
	RETURN_VALUE_IF_BAD_INDEX(next, parent->get_child_count(), nullptr);
	Control *sibling = first_walkable_child(parent, next + 1);
	return sibling ? sibling : _next_control(parent);
}

// The deepest last control under `from`, or `from` itself.
static Control *_prev_control(Control *in_from) {
	for (int i = in_from->get_child_count() - 1; i >= 0; i--) {
		if (Control *child = focus_walkable(in_from->get_child(i))) {
			return _prev_control(child);
		}
	}
	return in_from;
}

// Moves `index` to the next walkable tree of the window in the direction of `step`, wrapping around.
static Control *step_to_window_tree(const Window &window, int &index, int step) {
	const int count = window.get_child_count();
	for (int i = 1; i < count + 1; i++) {
		const int candidate = Math::wrapi(index + step * i, 0, count);
		if (Control *control = focus_walkable(window.get_child(candidate))) {
			index = candidate;
			return control;
		}
	}
	return nullptr;
}

// Keyboard and gamepad focus stops here. Controls focusable only for accessibility count while a screen reader runs.
static bool is_focus_stop(const Control &control, bool screen_reader) {
	const Control::FocusMode mode = control.get_focus_mode_with_override();
	return mode == Control::FOCUS_ALL || (screen_reader && mode == Control::FOCUS_ACCESSIBILITY);
}

bool Control::_is_screen_reader_active() const {
	return get_stage() && get_stage()->is_accessibility_enabled();
}

// The control a focus path names. Returns null after reporting a broken path.
Control *Control::_get_focus_target(const EntityPath &path, const char *label) const {
	Entity *node = get_entity_or_null(path);
	RETURN_VALUE_IF_NULL_MSG(node, nullptr, String(label) + " focus node path is invalid: '" + String(path) + "'.");
	Control *control = Object::cast_to<Control>(node);
	RETURN_VALUE_IF_NULL_MSG(control, nullptr, String(label) + " focus node is not a control: '" + node->get_name() + "'.");
	return control;
}

// The control Tab visits after `from`. `window_index` remembers which of the window's trees the walk is in.
Control *Control::_step_focus_forward(Control *from, int &window_index) const {
	if (Control *child = first_walkable_child(from, 0)) {
		return child;
	}
	if (Control *after = _next_control(from)) {
		return after;
	}

	// This control tree is done. Go to the window's next one, or start this one over.
	Control *root = const_cast<Control *>(this);
	while (root && !root->is_set_as_top_level() && !root->data.RI) {
		root = root->data.parent_control;
	}
	Window *host_window = root ? root->data.parent_window : nullptr;
	if (!host_window) {
		return root;
	}
	if (window_index == -1) {
		window_index = root->get_index();
		RETURN_VALUE_IF_BAD_INDEX(window_index, host_window->get_child_count(), nullptr);
	}
	Control *next_tree = step_to_window_tree(*host_window, window_index, 1);
	return next_tree ? next_tree : root;
}

// The control Shift+Tab visits before `from`.
Control *Control::_step_focus_backward(Control *from, int &window_index) const {
	Control *parent = from->data.parent_control;
	if (!from->is_set_as_top_level() && parent) {
		for (int i = from->get_index() - 1; i >= 0; i--) {
			if (Control *sibling = focus_walkable(from->get_parent()->get_child(i))) {
				return _prev_control(sibling);
			}
		}
		return parent;
	}

	// At the start of a control tree. Go to the end of the window's previous one, or of this one.
	Window *host_window = from->data.parent_window;
	if (host_window) {
		if (window_index == -1) {
			window_index = from->get_index();
			RETURN_VALUE_IF_BAD_INDEX(window_index, host_window->get_child_count(), nullptr);
		}
		if (Control *previous_tree = step_to_window_tree(*host_window, window_index, -1)) {
			return _prev_control(previous_tree);
		}
	}
	return _prev_control(from);
}

// Steps through controls until one takes focus. Gives up when the walk repeats itself.
Control *Control::_walk_to_focus_stop(FocusStep step) const {
	const bool screen_reader = _is_screen_reader_active();
	Control *from = const_cast<Control *>(this);
	HashSet<Control *> visited;
	visited.insert(from);
	int window_index = -1;

	while (Control *candidate = (this->*step)(from, window_index)) {
		if (is_focus_stop(*candidate, screen_reader)) {
			return candidate;
		}
		if (visited.has(candidate)) {
			break;
		}
		visited.insert(candidate);
		from = candidate;
	}
	return nullptr;
}

Control *Control::find_next_valid_focus() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	// An assigned neighbor wins while it can take focus.
	if (!data.focus_next.is_empty()) {
		Control *target = _get_focus_target(data.focus_next, "Next");
		if (!target || target->_is_focusable()) {
			return target;
		}
	}
	return _walk_to_focus_stop(&Control::_step_focus_forward);
}

Control *Control::find_prev_valid_focus() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	if (!data.focus_prev.is_empty()) {
		Control *target = _get_focus_target(data.focus_prev, "Previous");
		if (!target || target->_is_focusable()) {
			return target;
		}
	}
	return _walk_to_focus_stop(&Control::_step_focus_backward);
}

void Control::set_focus_neighbor(Side in_side, const EntityPath &in_neighbor) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_side, 4);
	data.focus_neighbor[in_side] = in_neighbor;
}

EntityPath Control::get_focus_neighbor(Side in_side) const {
	ERR_READ_THREAD_GUARD_V(EntityPath());
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, EntityPath());
	return data.focus_neighbor[in_side];
}

void Control::set_focus_next(const EntityPath &in_next) {
	ERR_MAIN_THREAD_GUARD;
	data.focus_next = in_next;
}

EntityPath Control::get_focus_next() const {
	ERR_READ_THREAD_GUARD_V(EntityPath());
	return data.focus_next;
}

void Control::set_focus_previous(const EntityPath &in_prev) {
	ERR_MAIN_THREAD_GUARD;
	data.focus_prev = in_prev;
}

EntityPath Control::get_focus_previous() const {
	ERR_READ_THREAD_GUARD_V(EntityPath());
	return data.focus_prev;
}

constexpr int MAX_NEIGHBOR_SEARCH_COUNT = 512;
constexpr real_t NO_SCORE = 1e10;

// One hunt for a neighbor, kept while it climbs the tree.
struct Control::NeighborSearch {
	Vector2 direction;
	Rect2 origin; // The searching control, in global space.
	real_t reach = 0; // A candidate has to extend past this, measured along the direction.
	Rect2 clamp = Rect2(-1e7, -1e7, 2e7, 2e7);
	real_t score = NO_SCORE; // Lower is closer.
	Control *best = nullptr;
	Rect2 best_rect;
};

// The near and far edges of a rect, measured along a direction.
static Pair<real_t, real_t> span_along(const Rect2 &rect, const Vector2 &direction) {
	const real_t start = direction.dot(rect.get_position());
	const real_t end = direction.dot(rect.get_end());
	return start < end ? Pair<real_t, real_t>(start, end) : Pair<real_t, real_t>(end, start);
}

Control *Control::_get_focus_neighbor(Side in_side, int in_count) {
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, nullptr);
	// Assigned neighbors can point in a circle.
	if (in_count >= MAX_NEIGHBOR_SEARCH_COUNT) {
		return nullptr;
	}
	if (!data.focus_neighbor[in_side].is_empty()) {
		Control *target = _get_focus_target(data.focus_neighbor[in_side], "Neighbor");
		if (!target || target->_is_focusable()) {
			return target;
		}
		return target->_get_focus_neighbor(in_side, in_count + 1);
	}
	return _search_focus_neighbor(in_side);
}

Control *Control::find_valid_focus_neighbor(Side in_side) const {
	return const_cast<Control *>(this)->_get_focus_neighbor(in_side);
}

// Searches the scroll containers around this control from the inside out, then everything.
Control *Control::_search_focus_neighbor(Side side) {
	static const Vector2 directions[4] = { Vector2(-1, 0), Vector2(0, -1), Vector2(1, 0), Vector2(0, 1) };
	NeighborSearch search;
	search.direction = directions[side];
	search.origin = get_global_rect();
	search.reach = span_along(search.origin, search.direction).second;

	Entity *base = this;
	while (base) {
		if (ScrollContainer *scroller = Object::cast_to<ScrollContainer>(base)) {
			_search_scroller(search, *scroller);
		}
		const Control *control = Object::cast_to<Control>(base);
		if (control && control->data.RI) {
			break;
		}
		base = base->get_parent();
	}

	if (!search.best && base) {
		_search_subtree(search, base, search.clamp);
	}
	return search.best;
}

// Looks inside one scroll container, so rows scrolled out of view are reached before anything outside.
void Control::_search_scroller(NeighborSearch &search, ScrollContainer &scroller) {
	const Rect2 view = scroller.get_global_rect();
	const bool follows_focus = scroller.is_following_focus();
	if (search.best && !follows_focus && !view.intersects(search.best_rect)) {
		search.best = nullptr; // Scrolled out of sight.
	}
	if (search.best) {
		return;
	}

	const Pair<real_t, real_t> edges = span_along(view, search.direction);
	if (!follows_focus && search.reach < edges.first) {
		search.reach = edges.first;
	}
	if (follows_focus || edges.second > search.reach) {
		_search_subtree(search, &scroller, search.clamp);
	}
	if (!search.best) {
		search.reach = edges.second;
		return;
	}

	search.best_rect = search.best->get_global_rect();
	if (!follows_focus) {
		return;
	}
	// The container scrolls the winner into view, so compare against where it will end up.
	const Pair<real_t, real_t> found = span_along(search.best_rect, search.direction);
	if (found.second > edges.second) {
		search.best_rect.set_position(search.best_rect.get_position() + (edges.second - found.second) * search.direction);
	} else if (found.first < edges.first) {
		search.best_rect.set_position(search.best_rect.get_position() + (edges.first - found.first) * search.direction);
	}
}

// Subwindows, hidden controls and scroll containers around this control are left out.
bool Control::_is_left_out_of_search(const Entity *node) const {
	const Control *control = Object::cast_to<Control>(node);
	if (!control) {
		return false;
	}
	if (control->data.RI || !control->is_visible_in_stage()) {
		return true;
	}
	return Object::cast_to<ScrollContainer>(control) && control->is_ancestor_of(this);
}

// Scores every control under `node` that can take focus.
void Control::_search_subtree(NeighborSearch &search, Entity *node, const Rect2 &clamp) {
	if (Object::cast_to<Viewport>(node)) {
		return;
	}
	const bool screen_reader = _is_screen_reader_active();
	Control *control = Object::cast_to<Control>(node);
	const Container *container = Object::cast_to<Container>(node);
	const bool holds_us = container && container->is_ancestor_of(this);
	if (control && control != this && is_focus_stop(*control, screen_reader) && !holds_us && clamp.intersects(control->get_global_rect())) {
		_consider_neighbor(search, *control, clamp);
	}

	Rect2 inner = clamp;
	const ScrollContainer *scroller = Object::cast_to<ScrollContainer>(control);
	if (scroller && (!scroller->is_following_focus() || !holds_us)) {
		inner = clamp.intersection(scroller->get_global_rect());
		if (!inner.has_area()) {
			return;
		}
	}

	for (int i = 0; i < node->get_child_count(); i++) {
		Entity *child = node->get_child(i);
		if (!_is_left_out_of_search(child)) {
			_search_subtree(search, child, inner);
		}
	}
}

// Keeps the candidate if it beats the best so far.
void Control::_consider_neighbor(NeighborSearch &search, Control &candidate, const Rect2 &clamp) {
	const real_t score = _score_neighbor(search, candidate, clamp);
	if (score == NO_SCORE) {
		return;
	}
	if (score < search.score || !search.best) {
		search.score = score;
		search.best = &candidate;
	} else if (score == search.score) {
		// Controls that touch, as with zero separation, tie. The one more in line with the direction wins.
		const Point2 center = search.origin.get_center();
		const real_t off_line = Math::abs(search.direction.cross(candidate.get_global_rect().get_center() - center));
		if (off_line < Math::abs(search.direction.cross(search.best->get_global_rect().get_center() - center))) {
			search.best = &candidate;
		}
	}
}

real_t Control::_score_neighbor(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp) {
	const int strategy = GET_PROJECT_SETTING_CACHED(int, "gui/common/auto_focus_strategy");
	if (strategy == AutoFocusStrategy::STRATEGY_LEGACY) {
		return _focus_strategy_legacy(search, candidate, clamp);
	}
	if (strategy != AutoFocusStrategy::STRATEGY_BALLOON) {
		PRINT_ERROR_ONCE("Unknown auto focus strategy. Using default strategy.");
	}
	return _focus_strategy_balloon(search.direction, candidate, clamp);
}

// The squared gap between the two rects, for a candidate that reaches past this control.
real_t Control::_focus_strategy_legacy(const NeighborSearch &search, const Control &candidate, const Rect2 &clamp) {
	const Rect2 rect = candidate.get_global_rect().intersection(clamp);
	// The far edge counts, so overlapping controls stay reachable inside scroll containers.
	if (!(span_along(rect, search.direction).second > (search.reach + CMP_EPSILON))) {
		return NO_SCORE;
	}
	// On each axis: the distance between centers less both half sizes. Overlap counts as zero.
	const Vector2 centers = (rect.get_center() - search.origin.get_center()).abs();
	const Vector2 gap = (centers - 0.5 * rect.get_size() - 0.5 * search.origin.get_size()).maxf(0);
	return gap.length_squared();
}

real_t Control::_focus_strategy_balloon_candidate_score(const Vector2 &in_start, const Vector2 &in_dir_arg, const Pair<Vector2, Vector2> &in_edge) {
	// Slightly tweaked line intersection algorithm, which clamps out-of-bounds intersections.
	Vector2 edge_dir = in_edge.second - in_edge.first;
	Vector2 normal = Vector2(-edge_dir.y, edge_dir.x).normalized();
	Vector2 intersect_dir = in_dir_arg + normal;

	Vector2 touch(Math::INF, Math::INF);
	if (!Geometry2D::line_intersects_line(in_start, intersect_dir, in_edge.first, edge_dir, touch)) {
		return -1;
	}

	// Clamp resulting intersection to P1-P2 segment.
	if ((touch - in_edge.second).dot(-edge_dir) < 0) {
		touch = in_edge.second;
	}
	if ((touch - in_edge.first).dot(edge_dir) < 0) {
		touch = in_edge.first;
	}

	Vector2 hit = touch - in_start;

	// If the hit vector is zero, then the next control's border coincides with ours. In this case
	// return maximum score instead, to prevent NaN from division by zero
	if (hit.is_zero_approx()) {
		return 1.0;
	}

	return in_dir_arg.dot(hit) / hit.length_squared();
}

// Designed by Rune Skovbo Johansen and Adriaan de Jongh. A balloon grows from the side of this control
// that faces the direction, and the first control it touches wins.
real_t Control::_focus_strategy_balloon(const Vector2 &in_dir_arg, const Control &in_candidate, const Rect2 &in_clamp) {
	// Where a ray from the middle leaves a unit square, then scaled to this control.
	Vector2 start;
	const Rect2 unit(0, 0, 1, 1);
	if (!unit.intersects_ray(unit.get_center(), in_dir_arg, &start)) {
		// A ray from inside a rect always leaves it, even with a zero direction.
		ASSERT_IN_DEV_BUILD(false);
		PRINT_ERROR("Internal bug, please report: failed to find input direction intersection in Control's rect during neighbor focus search.");
		return NO_SCORE;
	}
	start = get_global_transform_const().xform(start * get_size());

	const Rect2 whole = in_candidate.get_global_rect();
	const Rect2 shown = whole.intersection(in_clamp);
	// A candidate cut off at the top or left starts where its visible part does.
	const Vector2 from = shown.position - whole.position;
	const Vector2 to = from + shown.size;
	const Transform2D to_global = in_candidate.get_global_transform_const();
	const Vector2 corners[4] = {
		to_global.xform(from),
		to_global.xform(Vector2(to.x, from.y)),
		to_global.xform(to),
		to_global.xform(Vector2(from.x, to.y)),
	};

	real_t best = -1;
	for (int i = 0; i < 4; i++) {
		const real_t edge_score = _focus_strategy_balloon_candidate_score(start, in_dir_arg, Pair(corners[i], corners[(i + 1) % 4]));
		best = MAX(best, edge_score);
	}
	// An edge scores higher the closer it is, up to 1. The search keeps the lowest.
	return best > 0 ? (1 - best) : NO_SCORE;
}

// Rendering.

void Control::set_default_cursor_shape(CursorShape in_shape) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(int(in_shape), DisplaySystemEnums::CURSOR_MAX);

	if (data.default_cursor == in_shape) {
		return;
	}
	data.default_cursor = in_shape;

	if (!is_inside_stage()) {
		return;
	}
	if (!get_global_rect().has_point(get_global_mouse_position())) {
		return;
	}

	// Display the new cursor shape instantly.
	get_viewport()->update_mouse_cursor_state();
}

Control::CursorShape Control::get_cursor_shape(const Point2 &in_pos_arg) const {
	ERR_READ_THREAD_GUARD_V(CURSOR_ARROW);
	int ret;
	if (ORBLIT_VIRTUAL_CALL(_get_cursor_shape, in_pos_arg, ret)) {
		return (CursorShape)ret;
	}
	return data.default_cursor;
}

void Control::set_disable_visibility_clip(bool in_ignore) {
	ERR_MAIN_THREAD_GUARD;
	if (data.disable_visibility_clip == in_ignore) {
		return;
	}
	data.disable_visibility_clip = in_ignore;
	queue_redraw();
}

void Control::set_clip_contents(bool in_clip) {
	ERR_MAIN_THREAD_GUARD;
	if (data.clip_contents == in_clip) {
		return;
	}
	data.clip_contents = in_clip;
	queue_redraw();
}

// Theming.

void Control::_theme_changed() {
	if (is_inside_stage()) {
		data.theme_owner->propagate_theme_changed(this, this, true, false);
	}
}

void Control::_notify_theme_override_changed() {
	if (!data.bulk_theme_override && is_inside_stage()) {
		notification(NOTIFICATION_THEME_CHANGED);
	}
}

void Control::_invalidate_theme_cache() {
	data.icons.cache.clear();
	data.styles.cache.clear();
	data.fonts.cache.clear();
	data.font_sizes.cache.clear();
	data.colors.cache.clear();
	data.constants.cache.clear();
	data.sounds.cache.clear();
}

void Control::_update_theme_item_cache() {
	ThemeDB::get_singleton()->update_class_instance_items(this);
}

void Control::set_theme_owner_node(Entity *in_node_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_owner->set_owner_node(in_node_arg);
}

Entity *Control::get_theme_owner_node() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return data.theme_owner->get_owner_node();
}

bool Control::has_theme_owner_node() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.theme_owner->has_owner_node();
}

void Control::set_theme_context(ThemeContext *in_context_arg, bool in_propagate) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_owner->set_owner_context(in_context_arg, in_propagate);
}

void Control::set_theme(const Ref<Theme> &in_theme) {
	ERR_MAIN_THREAD_GUARD;
	if (data.theme == in_theme) {
		return;
	}

	if (data.theme.is_valid()) {
		data.theme->disconnect_changed(member_callable(this, &Control::_theme_changed));
	}

	data.theme = in_theme;
	if (data.theme.is_valid()) {
		data.theme_owner->propagate_theme_changed(this, this, is_inside_stage(), true);
		data.theme->connect_changed(member_callable(this, &Control::_theme_changed), CONNECT_DEFERRED);
		return;
	}

	Control *parent_c = Object::cast_to<Control>(get_parent());
	if (parent_c && parent_c->has_theme_owner_node()) {
		data.theme_owner->propagate_theme_changed(this, parent_c->get_theme_owner_node(), is_inside_stage(), true);
		return;
	}

	Window *parent_w = cast_to<Window>(get_parent());
	if (parent_w && parent_w->has_theme_owner_node()) {
		data.theme_owner->propagate_theme_changed(this, parent_w->get_theme_owner_node(), is_inside_stage(), true);
		return;
	}

	data.theme_owner->propagate_theme_changed(this, nullptr, is_inside_stage(), true);
}

void Control::set_theme_type_variation(const StringName &in_theme_type) {
	ERR_MAIN_THREAD_GUARD;
	if (data.theme_type_variation == in_theme_type) {
		return;
	}
	data.theme_type_variation = in_theme_type;
	if (is_inside_stage()) {
		notification(NOTIFICATION_THEME_CHANGED);
	}
}

// Theme lookup. An override on the control wins over the themes around it, but only for the
// control's own theme type.

static const char *const CONTROL_EARLY_THEME_READ = "Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED";

bool Control::_is_own_theme_type(const StringName &theme_type) const {
	return theme_type == StringName() || theme_type == get_class_name() || theme_type == data.theme_type_variation;
}

// A font size of zero or less leaves the choice to the theme. Other overrides always count.
template <Theme::DataType DATA_TYPE, typename Item>
static bool control_override_counts(const Item &item) {
	if constexpr (DATA_TYPE == Theme::DATA_TYPE_FONT_SIZE) {
		return item > 0;
	} else {
		return true;
	}
}

// A template so that each kind of item warns once about being read too early.
template <Theme::DataType DATA_TYPE, typename Item>
Item Control::_find_theme_item(const ThemeItems<HashMap<StringName, Item>> &items, const StringName &name, const StringName &theme_type) const {
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat(CONTROL_EARLY_THEME_READ, get_description()));
	}
	const Item *own = _is_own_theme_type(theme_type) ? items.overrides.getptr(name) : nullptr;
	if (own && control_override_counts<DATA_TYPE>(*own)) {
		return *own;
	}
	if (const HashMap<StringName, Item> *known = items.cache.getptr(theme_type)) {
		if (const Item *item = known->getptr(name)) {
			return *item;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, theme_type, theme_types);
	const Item item = data.theme_owner->get_theme_item_in_types(DATA_TYPE, name, theme_types);
	items.cache[theme_type][name] = item;
	return item;
}

template <Theme::DataType DATA_TYPE, typename Item>
bool Control::_theme_has_item(const ThemeItems<HashMap<StringName, Item>> &items, const StringName &name, const StringName &theme_type) const {
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat(CONTROL_EARLY_THEME_READ, get_description()));
	}
	if (_is_own_theme_type(theme_type) && items.overrides.has(name)) {
		return true;
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(DATA_TYPE, name, theme_types);
}

Ref<Texture2D> Control::get_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Texture2D>());
	return _find_theme_item<Theme::DATA_TYPE_ICON>(data.icons, in_name_arg, in_theme_type);
}

Ref<StyleBox> Control::get_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<StyleBox>());
	return _find_theme_item<Theme::DATA_TYPE_STYLEBOX>(data.styles, in_name_arg, in_theme_type);
}

Ref<Font> Control::get_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Font>());
	return _find_theme_item<Theme::DATA_TYPE_FONT>(data.fonts, in_name_arg, in_theme_type);
}

int Control::get_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	return _find_theme_item<Theme::DATA_TYPE_FONT_SIZE>(data.font_sizes, in_name_arg, in_theme_type);
}

Color Control::get_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Color());
	return _find_theme_item<Theme::DATA_TYPE_COLOR>(data.colors, in_name_arg, in_theme_type);
}

int Control::get_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	return _find_theme_item<Theme::DATA_TYPE_CONSTANT>(data.constants, in_name_arg, in_theme_type);
}

Ref<AudioStream> Control::get_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<AudioStream>());
	return _find_theme_item<Theme::DATA_TYPE_SOUND>(data.sounds, in_name_arg, in_theme_type);
}

Variant Control::get_theme_item(Theme::DataType in_data_type, const StringName &in_name_arg, const StringName &in_theme_type) const {
	switch (in_data_type) {
		case Theme::DATA_TYPE_COLOR:
			return get_theme_color(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_CONSTANT:
			return get_theme_constant(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_FONT:
			return get_theme_font(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_FONT_SIZE:
			return get_theme_font_size(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_ICON:
			return get_theme_icon(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_STYLEBOX:
			return get_theme_stylebox(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_SOUND:
			return get_theme_sound(in_name_arg, in_theme_type);
		case Theme::DATA_TYPE_MAX:
			break; // Can't happen, but silences warning.
	}

	return Variant();
}

static bool control_has_theme_item(const Control &control, Theme::DataType type, const StringName &item) {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			return control.has_theme_icon(item);
		case Theme::DATA_TYPE_STYLEBOX:
			return control.has_theme_stylebox(item);
		case Theme::DATA_TYPE_FONT:
			return control.has_theme_font(item);
		case Theme::DATA_TYPE_FONT_SIZE:
			return control.has_theme_font_size(item);
		case Theme::DATA_TYPE_COLOR:
			return control.has_theme_color(item);
		case Theme::DATA_TYPE_CONSTANT:
			return control.has_theme_constant(item);
		case Theme::DATA_TYPE_SOUND:
			return control.has_theme_sound(item);
		case Theme::DATA_TYPE_MAX:
			break;
	}
	return false;
}

Variant Control::get_used_theme_item(const String &in_full_name, const StringName &in_theme_type) const {
	const ThemeOverrideKind *kind = theme_override_kind_of_property(in_full_name);
	if (!kind) {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("The property %s is not a theme item.", in_full_name));
	}
	const String item = in_full_name.substr(strlen(kind->folder) + 1);
	// Cached and default values are left out.
	return control_has_theme_item(*this, kind->type, item) ? get_theme_item(kind->type, item) : Variant();
}

#ifdef TOOLS_ENABLED
Ref<Texture2D> Control::get_editor_theme_icon(const StringName &in_name_arg) const {
	return get_theme_icon(in_name_arg, CACHED_NAME("EditorIcons"));
}
#endif // TOOLS_ENABLED

bool Control::has_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_ICON>(data.icons, in_name_arg, in_theme_type);
}

bool Control::has_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_STYLEBOX>(data.styles, in_name_arg, in_theme_type);
}

bool Control::has_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_FONT>(data.fonts, in_name_arg, in_theme_type);
}

bool Control::has_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_FONT_SIZE>(data.font_sizes, in_name_arg, in_theme_type);
}

bool Control::has_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_COLOR>(data.colors, in_name_arg, in_theme_type);
}

bool Control::has_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_CONSTANT>(data.constants, in_name_arg, in_theme_type);
}

bool Control::has_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	return _theme_has_item<Theme::DATA_TYPE_SOUND>(data.sounds, in_name_arg, in_theme_type);
}

// An override that holds a resource is watched, so editing the resource restyles the control.
template <typename Map, typename Resource>
void Control::_put_watched_override(Map &overrides, const StringName &name, const Resource &resource) {
	const Callable on_changed = member_callable(this, &Control::_notify_theme_override_changed);
	if (overrides.has(name)) {
		overrides[name]->disconnect_changed(on_changed);
	}
	overrides[name] = resource;
	overrides[name]->connect_changed(on_changed, CONNECT_REFERENCE_COUNTED);
	_notify_theme_override_changed();
}

template <typename Map>
void Control::_erase_watched_override(Map &overrides, const StringName &name) {
	if (overrides.has(name)) {
		overrides[name]->disconnect_changed(member_callable(this, &Control::_notify_theme_override_changed));
	}
	overrides.erase(name);
	_notify_theme_override_changed();
}

void Control::add_theme_icon_override(const StringName &in_name_arg, RequiredParam<Texture2D> in_icon) {
	ERR_MAIN_THREAD_GUARD;
	EXTRACT_PARAM_OR_FAIL(icon, in_icon);
	_put_watched_override(data.icons.overrides, in_name_arg, icon);
}

void Control::add_theme_style_override(const StringName &in_name_arg, RequiredParam<StyleBox> in_style) {
	ERR_MAIN_THREAD_GUARD;
	EXTRACT_PARAM_OR_FAIL(style, in_style);
	_put_watched_override(data.styles.overrides, in_name_arg, style);
}

void Control::add_theme_font_override(const StringName &in_name_arg, RequiredParam<Font> in_font) {
	ERR_MAIN_THREAD_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	_put_watched_override(data.fonts.overrides, in_name_arg, font);
}

void Control::add_theme_font_size_override(const StringName &in_name_arg, int in_font_size) {
	ERR_MAIN_THREAD_GUARD;
	data.font_sizes.overrides[in_name_arg] = in_font_size;
	_notify_theme_override_changed();
}

void Control::add_theme_color_override(const StringName &in_name_arg, const Color &in_color) {
	ERR_MAIN_THREAD_GUARD;
	data.colors.overrides[in_name_arg] = in_color;
	_notify_theme_override_changed();
}

void Control::add_theme_constant_override(const StringName &in_name_arg, int in_constant) {
	ERR_MAIN_THREAD_GUARD;
	data.constants.overrides[in_name_arg] = in_constant;
	_notify_theme_override_changed();
}

void Control::add_theme_sound_override(const StringName &in_name_arg, const Ref<AudioStream> &in_sound) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!in_sound.is_valid());
	_put_watched_override(data.sounds.overrides, in_name_arg, in_sound);
}

void Control::remove_theme_icon_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.icons.overrides, in_name_arg);
}

void Control::remove_theme_style_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.styles.overrides, in_name_arg);
}

void Control::remove_theme_font_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.fonts.overrides, in_name_arg);
}

void Control::remove_theme_font_size_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.font_sizes.overrides.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_color_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.colors.overrides.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_constant_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.constants.overrides.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_sound_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.sounds.overrides, in_name_arg);
}

/// Default theme properties.

float Control::get_theme_default_base_scale() const {
	ERR_READ_THREAD_GUARD_V(0);
	return data.theme_owner->get_theme_default_base_scale();
}

Ref<Font> Control::get_theme_default_font() const {
	ERR_READ_THREAD_GUARD_V(Ref<Font>());
	return data.theme_owner->get_theme_default_font();
}

int Control::get_theme_default_font_size() const {
	ERR_READ_THREAD_GUARD_V(0);
	return data.theme_owner->get_theme_default_font_size();
}

/// Bulk actions.

void Control::begin_bulk_theme_override() {
	ERR_MAIN_THREAD_GUARD;
	data.bulk_theme_override = true;
}

void Control::end_bulk_theme_override() {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!data.bulk_theme_override);

	data.bulk_theme_override = false;
	_notify_theme_override_changed();
}

// Internationalization.

TypedArray<Vector3i> Control::structured_text_parser(TextSystem::StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const {
	ERR_READ_THREAD_GUARD_V(TypedArray<Vector3i>());
	if (in_parser_type == TextSystem::STRUCTURED_TEXT_CUSTOM) {
		TypedArray<Vector3i> ret;
		ORBLIT_VIRTUAL_CALL(_structured_text_parser, in_args, in_text, ret);
		return ret;
	} else {
		return TS->parse_structured_text(in_parser_type, in_args, in_text);
	}
}

void Control::set_layout_direction(Control::LayoutDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	if (data.layout_dir == in_direction) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_direction, LAYOUT_DIRECTION_MAX);

	data.layout_dir = in_direction;

	propagate_notification(NOTIFICATION_LAYOUT_DIRECTION_CHANGED);
}

static bool project_forces_rtl() {
	return GET_PROJECT_SETTING_CACHED(bool, "internationalization/rendering/force_right_to_left_layout_direction");
}

// Reads a root layout direction setting: 1 is left to right, 2 right to left and 3 the system's locale.
// Anything else follows the control's own locale.
bool Control::_rtl_for_root_setting(int setting) const {
	switch (setting) {
		case 1:
			return false;
		case 2:
			return true;
		case 3:
			return TS->is_locale_right_to_left(OS::get_singleton()->get_locale());
		default:
			return TS->is_locale_right_to_left(_get_locale());
	}
}

bool Control::_inherited_layout_rtl() const {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene() && project_forces_rtl()) {
		return true;
	}
	// The edited scene's root previews the project's direction.
	if (is_inside_stage() && get_stage()->get_edited_scene_root() == this) {
		return _rtl_for_root_setting(GET_PROJECT_SETTING_CACHED(int, "internationalization/rendering/root_node_layout_direction"));
	}
#else
	if (project_forces_rtl()) {
		return true;
	}
#endif // TOOLS_ENABLED

	// The nearest parent with a direction decides, as long as it speaks the same language.
	const StringName domain = get_translation_domain();
	for (Entity *node = get_parent(); node && domain == node->get_translation_domain(); node = node->get_parent()) {
		if (const Control *control = Object::cast_to<Control>(node)) {
			return control->is_layout_rtl();
		}
		if (const Window *host_window = Object::cast_to<Window>(node)) {
			return host_window->is_layout_rtl();
		}
	}
	return _rtl_for_root_setting(root_layout_direction);
}

bool Control::_compute_layout_rtl() const {
	switch (data.layout_dir) {
		case LAYOUT_DIRECTION_INHERITED:
			return _inherited_layout_rtl();
		case LAYOUT_DIRECTION_APPLICATION_LOCALE:
			return project_forces_rtl() || TS->is_locale_right_to_left(_get_locale());
		case LAYOUT_DIRECTION_SYSTEM_LOCALE:
			return project_forces_rtl() || TS->is_locale_right_to_left(OS::get_singleton()->get_locale());
		default:
			return data.layout_dir == LAYOUT_DIRECTION_RTL;
	}
}

bool Control::is_text_field() const {
	ERR_READ_THREAD_GUARD_V(false);
	return false;
}

bool Control::is_layout_rtl() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (data.is_rtl_dirty) {
		// Cleared first, so asking again while working it out reads the old value instead of recursing.
		data.is_rtl_dirty = false;
		data.is_rtl = _compute_layout_rtl();
	}
	return data.is_rtl;
}

void Control::set_localize_numeral_system(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enable == data.localize_numeral_system) {
		return;
	}

	data.localize_numeral_system = in_enable;

	notification(MainLoop::NOTIFICATION_TRANSLATION_CHANGED);
}

void Control::set_tooltip_auto_translate_mode(AutoTranslateMode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	data.tooltip_auto_translate_mode = in_mode;
}

Entity::AutoTranslateMode Control::get_tooltip_auto_translate_mode_at(const Vector2 &in_at) const {
	ERR_READ_THREAD_GUARD_V(AUTO_TRANSLATE_MODE_INHERIT);
	AutoTranslateMode auto_translating;
	if (ORBLIT_VIRTUAL_CALL(_get_tooltip_auto_translate_mode_at, in_at, auto_translating)) {
		return auto_translating;
	}
	return get_tooltip_auto_translate_mode();
}

// Extra properties.

void Control::set_tooltip_text(const String &in_hint) {
	ERR_MAIN_THREAD_GUARD;
	data.tooltip = in_hint;
	update_configuration_warnings();
}

void Control::set_translation_context(const StringName &in_context_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.translation_context = in_context_arg;
}

StringName Control::_get_translation_context_with_override(const StringName &in_context_arg) const {
	if (in_context_arg.is_empty()) {
		return data.translation_context;
	}
	return in_context_arg;
}

String Control::get_tooltip(const Point2 &in_pos_arg) const {
	ERR_READ_THREAD_GUARD_V(String());
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_get_tooltip, in_pos_arg, ret)) {
		return ret;
	}
	return data.tooltip;
}

String Control::accessibility_get_contextual_info() const {
	ERR_READ_THREAD_GUARD_V(String());
	String ret;
	ORBLIT_VIRTUAL_CALL(_accessibility_get_contextual_info, ret);
	return ret;
}

Control *Control::make_custom_tooltip(const String &in_text) const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	Object *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_make_custom_tooltip, in_text, ret);
	return Object::cast_to<Control>(ret);
}

void Control::_ensure_allocated_offset_transform() {
	if (!data.offset_transform) {
		data.offset_transform = heap_new(OffsetTransform);
	}
}

// Base object overrides.

void Control::_accessibility_action_foucs(const Variant &in_data_arg) {
	grab_focus();
}

void Control::_accessibility_action_blur(const Variant &in_data_arg) {
	release_focus();
}

void Control::_accessibility_action_show_tooltip(const Variant &in_data_arg) {
	Viewport *vp = get_viewport();
	if (vp) {
		vp->show_tooltip(this);
	}
}

void Control::_accessibility_action_hide_tooltip(const Variant &in_data_arg) {
	Viewport *vp = get_viewport();
	if (vp) {
		vp->cancel_tooltip();
	}
}

void Control::_accessibility_action_scroll_into_view(const Variant &in_data_arg) {
	ScrollContainer *sc = Object::cast_to<ScrollContainer>(get_parent());
	if (sc) {
		sc->ensure_control_visible(this);
	}
}

// Links the controls named in each relation list, so a screen reader can move between them.
void Control::_link_accessibility_relations(const RID &element) {
	const struct {
		const TypedArray<EntityPath> &paths;
		void (AccessibilitySystem::*link)(const RID &, const RID &);
	} relations[] = {
		{ data.accessibility_controls_nodes, &AccessibilitySystem::update_add_related_controls },
		{ data.accessibility_described_by_nodes, &AccessibilitySystem::update_add_related_described_by },
		{ data.accessibility_labeled_by_nodes, &AccessibilitySystem::update_add_related_labeled_by },
		{ data.accessibility_flow_to_nodes, &AccessibilitySystem::update_add_related_flow_to },
	};
	for (const auto &relation : relations) {
		for (int i = 0; i < relation.paths.size(); i++) {
			const EntityPath path = relation.paths[i];
			Entity *related = path.is_empty() ? nullptr : get_entity(path);
			if (related && !related->is_part_of_edited_scene()) {
				(AccessibilitySystem::get_singleton()->*relation.link)(element, related->get_accessibility_element());
			}
		}
	}
}

void Control::_offer_accessibility_actions(const RID &element) {
	using Action = AccessibilitySystemEnums::AccessibilityAction;
	AccessibilitySystem *system = AccessibilitySystem::get_singleton();
	if (_is_focusable()) {
		system->update_add_action(element, Action::ACTION_FOCUS, member_callable(this, &Control::_accessibility_action_foucs));
		system->update_add_action(element, Action::ACTION_BLUR, member_callable(this, &Control::_accessibility_action_blur));
	}
	system->update_add_action(element, Action::ACTION_SHOW_TOOLTIP, member_callable(this, &Control::_accessibility_action_show_tooltip));
	system->update_add_action(element, Action::ACTION_HIDE_TOOLTIP, member_callable(this, &Control::_accessibility_action_hide_tooltip));
	system->update_add_action(element, Action::ACTION_SCROLL_INTO_VIEW, member_callable(this, &Control::_accessibility_action_scroll_into_view));
}

// While something is dragged, says whether it can be dropped here and how.
void Control::_describe_drop_target(const RID &element) {
	if (!is_inside_stage() || !get_viewport()->gui_is_dragging()) {
		return;
	}
	const bool accepts = can_drop_data(Vector2(Math::INF, Math::INF), get_viewport()->gui_get_drag_data());
	const InputMap *input = InputMap::get_singleton();
	const String dragged = get_viewport()->gui_get_drag_description();
	const String cancel = input->get_action_description("ui_cancel");
	const String hint = accepts
			? vformat(RTR("%s can be dropped here. Use %s to drop, use %s to cancel."), dragged, input->get_action_description("ui_accessibility_drag_and_drop"), cancel)
			: vformat(RTR("%s can not be dropped here. Use %s to cancel."), dragged, cancel);
	AccessibilitySystem::get_singleton()->update_set_extra_info(element, hint);
}

// Tells the screen reader what this control is, where it is and what it offers.
void Control::_update_accessibility() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	using Flag = AccessibilitySystemEnums::AccessibilityFlags;
	AccessibilitySystem *system = AccessibilitySystem::get_singleton();
	system->update_set_name(element, _get_accessibility_name());
	system->update_set_description(element, get_accessibility_description());
	system->update_set_live(element, get_accessibility_live());
	system->update_set_transform(element, get_transform());
	system->update_set_bounds(element, Rect2(Vector2(), data.size_cache));
	system->update_set_tooltip(element, data.tooltip);
	system->update_set_flag(element, Flag::FLAG_CLIPS_CHILDREN, data.clip_contents);
	system->update_set_flag(element, Flag::FLAG_TOUCH_PASSTHROUGH, data.mouse_filter == MOUSE_FILTER_PASS);

	_offer_accessibility_actions(element);
	_describe_drop_target(element);
	_link_accessibility_relations(element);
}

bool Control::_has_control_ancestor_on_canvas() const {
	for (const CanvasItem *node = this; !node->is_set_as_top_level();) {
		const CanvasItem *parent = Object::cast_to<CanvasItem>(node->get_parent());
		if (!parent) {
			break;
		}
		if (Object::cast_to<Control>(parent)) {
			return true;
		}
		node = parent;
	}
	return false;
}

void Control::_enter_canvas() {
	data.is_rtl_dirty = true;

	// The viewport orders the controls that have no control above them.
	if (!_has_control_ancestor_on_canvas()) {
		Viewport *viewport = get_viewport();
		RETURN_IF_NULL(viewport);
		data.RI = viewport->_gui_add_root_control(this);
		get_parent()->connect(CACHED_NAME("child_order_changed"), member_callable(get_viewport(), &Viewport::gui_set_root_order_dirty), CONNECT_REFERENCE_COUNTED);
	}

	// The size follows the parent item, or the viewport when there is none.
	data.parent_canvas_item = get_parent_item();
	if (data.parent_canvas_item) {
		data.parent_canvas_item->connect(SCENE_NAME(item_rect_changed), member_callable(this, &Control::_size_changed));
	} else {
		Viewport *viewport = get_viewport();
		RETURN_IF_NULL(viewport);
		viewport->connect("size_changed", member_callable(this, &Control::_size_changed));
	}
}

void Control::_exit_canvas() {
	if (data.parent_canvas_item) {
		data.parent_canvas_item->disconnect(SCENE_NAME(item_rect_changed), member_callable(this, &Control::_size_changed));
	} else {
		Viewport *viewport = get_viewport();
		RETURN_IF_NULL(viewport);
		viewport->disconnect("size_changed", member_callable(this, &Control::_size_changed));
	}

	if (data.RI) {
		get_viewport()->_gui_remove_root_control(data.RI);
		data.RI = nullptr;
		get_parent()->disconnect(CACHED_NAME("child_order_changed"), member_callable(get_viewport(), &Viewport::gui_set_root_order_dirty));
	}

	data.parent_canvas_item = nullptr;
	data.is_rtl_dirty = true;
}

void Control::_notification(int in_notification) {
	ERR_MAIN_THREAD_GUARD;
	switch (in_notification) {
#ifdef TOOLS_ENABLED
		case NOTIFICATION_EDITOR_PRE_SAVE:
		case NOTIFICATION_EDITOR_POST_SAVE: {
			data.saving = in_notification == NOTIFICATION_EDITOR_PRE_SAVE;
		} break;
#endif // TOOLS_ENABLED

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility();
		} break;

		case NOTIFICATION_POSTINITIALIZE: {
			data.initialized = true;
			_invalidate_theme_cache();
			_update_theme_item_cache();
		} break;

		case NOTIFICATION_PARENTED: {
			data.parent_control = Object::cast_to<Control>(get_parent());
			data.parent_window = Object::cast_to<Window>(get_parent());
			data.theme_owner->assign_theme_on_parented(this);
			_update_layout_mode();
			_update_focus_behavior_recursive();
			_update_mouse_behavior_recursive();
		} break;

		case NOTIFICATION_UNPARENTED: {
			data.parent_control = nullptr;
			data.parent_window = nullptr;
			data.theme_owner->clear_theme_on_unparented(this);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			// This sends NOTIFICATION_THEME_CHANGED.
			set_theme_context(ThemeDB::get_singleton()->get_nearest_theme_context(this));
		} break;

		case NOTIFICATION_POST_ENTER_STAGE: {
			data.is_rtl_dirty = true;
			update_maximum_size();
			_size_changed();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			set_theme_context(nullptr, false);
			release_focus();
			get_viewport()->_gui_remove_control(this);
		} break;

		case NOTIFICATION_START: {
#ifdef DEBUG_ENABLED
			connect(SCENE_NAME(started), member_callable(this, &Control::_clear_size_warning), CONNECT_DEFERRED | CONNECT_ONE_SHOT);
#endif // DEBUG_ENABLED
		} break;

		case NOTIFICATION_ENTER_CANVAS: {
			_enter_canvas();
		} break;

		case NOTIFICATION_EXIT_CANVAS: {
			_exit_canvas();
		} break;

		case NOTIFICATION_CHILD_ORDER_CHANGED: {
			// Some parents draw according to the order of their children, TabContainer for one.
			queue_redraw();
		} break;

		case NOTIFICATION_RESIZED: {
			emit_signal(SCENE_NAME(resized));
		} break;

		case NOTIFICATION_DRAW: {
			_update_canvas_item_transform();
			RenderingSystem *rendering = RenderingSystem::get_singleton();
			rendering->canvas_item_set_custom_rect(get_canvas_item(), !data.disable_visibility_clip, Rect2(Point2(), get_size()));
			rendering->canvas_item_set_clip(get_canvas_item(), data.clip_contents);
		} break;

		case NOTIFICATION_FOCUS_ENTER:
		case NOTIFICATION_FOCUS_EXIT: {
			emit_signal(in_notification == NOTIFICATION_FOCUS_ENTER ? SCENE_NAME(focus_entered) : SCENE_NAME(focus_exited));
			queue_redraw();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			emit_signal(SCENE_NAME(theme_changed));
			_invalidate_theme_cache();
			_update_theme_item_cache();
			queue_redraw();
			update_minimum_size();
			_size_changed();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage()) {
				update_maximum_size();
				_size_changed();
			} else if (get_viewport()) {
				get_viewport()->_gui_hide_control(this);
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			if (is_inside_stage()) {
				data.is_rtl_dirty = true;
				_invalidate_theme_cache();
				_update_theme_item_cache();
				queue_redraw();
				update_minimum_size();
				_size_changed();
			}
		} break;
	}
}

void Control::register_members() {
	ClassRegistry::bind_method(D_METHOD("accept_event"), &Control::accept_event);
	ClassRegistry::bind_method(D_METHOD("get_maximum_size"), &Control::get_maximum_size);
	ClassRegistry::bind_method(D_METHOD("get_combined_maximum_size"), &Control::get_combined_maximum_size);
	ClassRegistry::bind_method(D_METHOD("get_minimum_size"), &Control::get_minimum_size);
	ClassRegistry::bind_method(D_METHOD("get_combined_minimum_size"), &Control::get_combined_minimum_size);
	ClassRegistry::bind_method(D_METHOD("set_propagate_maximum_size", "enable"), &Control::set_propagate_maximum_size);
	ClassRegistry::bind_method(D_METHOD("is_propagating_maximum_size"), &Control::is_propagating_maximum_size);
	ClassRegistry::bind_method(D_METHOD("get_bound_minimum_size"), &Control::get_bound_minimum_size);

	ClassRegistry::bind_method(D_METHOD("_set_layout_mode", "mode"), &Control::_set_layout_mode);
	ClassRegistry::bind_method(D_METHOD("_get_layout_mode"), &Control::_get_layout_mode);
	ClassRegistry::bind_method(D_METHOD("_set_anchors_layout_preset", "preset"), &Control::_set_anchors_layout_preset);
	ClassRegistry::bind_method(D_METHOD("_get_anchors_layout_preset"), &Control::_get_anchors_layout_preset);
	ClassRegistry::bind_method(D_METHOD("set_anchors_preset", "preset", "keep_offsets"), &Control::set_anchors_preset, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("set_offsets_preset", "preset", "resize_mode", "margin"), &Control::set_offsets_preset, DEFVAL(PRESET_MODE_MINSIZE), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("set_anchors_and_offsets_preset", "preset", "resize_mode", "margin"), &Control::set_anchors_and_offsets_preset, DEFVAL(PRESET_MODE_MINSIZE), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("_set_anchor", "side", "anchor"), &Control::_set_anchor);
	ClassRegistry::bind_method(D_METHOD("set_anchor", "side", "anchor", "keep_offset", "push_opposite_anchor"), &Control::set_anchor, DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_anchor", "side"), &Control::get_anchor);
	ClassRegistry::bind_method(D_METHOD("set_offset", "side", "offset"), &Control::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset", "offset"), &Control::get_offset);
	ClassRegistry::bind_method(D_METHOD("set_anchor_and_offset", "side", "anchor", "offset", "push_opposite_anchor"), &Control::set_anchor_and_offset, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_begin", "position"), &Control::set_begin);
	ClassRegistry::bind_method(D_METHOD("set_end", "position"), &Control::set_end);
	ClassRegistry::bind_method(D_METHOD("set_position", "position", "keep_offsets"), &Control::set_position, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("_set_position", "position"), &Control::_set_position);
	ClassRegistry::bind_method(D_METHOD("set_size", "size", "keep_offsets"), &Control::set_size, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("reset_size"), &Control::reset_size);
	ClassRegistry::bind_method(D_METHOD("_set_size", "size"), &Control::_set_size);
	ClassRegistry::bind_method(D_METHOD("set_custom_maximum_size", "size"), &Control::set_custom_maximum_size);
	ClassRegistry::bind_method(D_METHOD("set_custom_minimum_size", "size"), &Control::set_custom_minimum_size);
	ClassRegistry::bind_method(D_METHOD("set_global_position", "position", "keep_offsets"), &Control::set_global_position, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("_set_global_position", "position"), &Control::_set_global_position);
	ClassRegistry::bind_method(D_METHOD("set_rotation", "radians"), &Control::set_rotation);
	ClassRegistry::bind_method(D_METHOD("set_rotation_degrees", "degrees"), &Control::set_rotation_degrees);
	ClassRegistry::bind_method(D_METHOD("set_scale", "scale"), &Control::set_scale);
	ClassRegistry::bind_method(D_METHOD("set_pivot_offset", "pivot_offset"), &Control::set_pivot_offset);
	ClassRegistry::bind_method(D_METHOD("set_pivot_offset_ratio", "ratio"), &Control::set_pivot_offset_ratio);
	ClassRegistry::bind_method(D_METHOD("get_begin"), &Control::get_begin);
	ClassRegistry::bind_method(D_METHOD("get_end"), &Control::get_end);
	ClassRegistry::bind_method(D_METHOD("get_position"), &Control::get_position);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Control::get_size);
	ClassRegistry::bind_method(D_METHOD("get_rotation"), &Control::get_rotation);
	ClassRegistry::bind_method(D_METHOD("get_rotation_degrees"), &Control::get_rotation_degrees);
	ClassRegistry::bind_method(D_METHOD("get_scale"), &Control::get_scale);
	ClassRegistry::bind_method(D_METHOD("get_pivot_offset"), &Control::get_pivot_offset);
	ClassRegistry::bind_method(D_METHOD("get_pivot_offset_ratio"), &Control::get_pivot_offset_ratio);
	ClassRegistry::bind_method(D_METHOD("get_combined_pivot_offset"), &Control::get_combined_pivot_offset);
	ClassRegistry::bind_method(D_METHOD("get_custom_maximum_size"), &Control::get_custom_maximum_size);
	ClassRegistry::bind_method(D_METHOD("get_custom_minimum_size"), &Control::get_custom_minimum_size);
	ClassRegistry::bind_method(D_METHOD("get_parent_area_size"), &Control::get_parent_area_size);
	ClassRegistry::bind_method(D_METHOD("get_global_position"), &Control::get_global_position);
	ClassRegistry::bind_method(D_METHOD("get_screen_position"), &Control::get_screen_position);
	ClassRegistry::bind_method(D_METHOD("get_rect"), &Control::get_rect);
	ClassRegistry::bind_method(D_METHOD("get_global_rect"), &Control::get_global_rect);

	ClassRegistry::bind_method(D_METHOD("set_focus_mode", "mode"), &Control::set_focus_mode);
	ClassRegistry::bind_method(D_METHOD("get_focus_mode"), &Control::get_focus_mode);
	ClassRegistry::bind_method(D_METHOD("get_focus_mode_with_override"), &Control::get_focus_mode_with_override);
	ClassRegistry::bind_method(D_METHOD("set_focus_behavior_recursive", "focus_behavior_recursive"), &Control::set_focus_behavior_recursive);
	ClassRegistry::bind_method(D_METHOD("get_focus_behavior_recursive"), &Control::get_focus_behavior_recursive);
	ClassRegistry::bind_method(D_METHOD("has_focus", "ignore_hidden_focus"), &Control::has_focus, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("grab_focus", "hide_focus"), &Control::grab_focus, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("release_focus"), &Control::release_focus);
	ClassRegistry::bind_method(D_METHOD("find_prev_valid_focus"), &Control::find_prev_valid_focus);
	ClassRegistry::bind_method(D_METHOD("find_next_valid_focus"), &Control::find_next_valid_focus);
	ClassRegistry::bind_method(D_METHOD("find_valid_focus_neighbor", "side"), &Control::find_valid_focus_neighbor);

	ClassRegistry::bind_method(D_METHOD("play_theme_sound", "stream"), &Control::play_theme_sound);

	ClassRegistry::bind_method(D_METHOD("set_h_size_flags", "flags"), &Control::set_h_size_flags);
	ClassRegistry::bind_method(D_METHOD("get_h_size_flags"), &Control::get_h_size_flags);

	ClassRegistry::bind_method(D_METHOD("set_stretch_ratio", "ratio"), &Control::set_stretch_ratio);
	ClassRegistry::bind_method(D_METHOD("get_stretch_ratio"), &Control::get_stretch_ratio);

	ClassRegistry::bind_method(D_METHOD("set_v_size_flags", "flags"), &Control::set_v_size_flags);
	ClassRegistry::bind_method(D_METHOD("get_v_size_flags"), &Control::get_v_size_flags);

	ClassRegistry::bind_method(D_METHOD("set_offset_transform_enabled", "enabled"), &Control::set_offset_transform_enabled);
	ClassRegistry::bind_method(D_METHOD("is_offset_transform_enabled"), &Control::is_offset_transform_enabled);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_position", "offset"), &Control::set_offset_transform_position);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_position"), &Control::get_offset_transform_position);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_position_ratio", "offset"), &Control::set_offset_transform_position_ratio);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_position_ratio"), &Control::get_offset_transform_position_ratio);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_scale", "scale"), &Control::set_offset_transform_scale);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_scale"), &Control::get_offset_transform_scale);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_rotation", "rotation"), &Control::set_offset_transform_rotation);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_rotation"), &Control::get_offset_transform_rotation);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_pivot", "pivot"), &Control::set_offset_transform_pivot);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_pivot"), &Control::get_offset_transform_pivot);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_pivot_ratio", "pivot"), &Control::set_offset_transform_pivot_ratio);
	ClassRegistry::bind_method(D_METHOD("get_offset_transform_pivot_ratio"), &Control::get_offset_transform_pivot_ratio);
	ClassRegistry::bind_method(D_METHOD("set_offset_transform_visual_only", "enabled"), &Control::set_offset_transform_visual_only);
	ClassRegistry::bind_method(D_METHOD("is_offset_transform_visual_only"), &Control::is_offset_transform_visual_only);

	ClassRegistry::bind_method(D_METHOD("set_theme", "theme"), &Control::set_theme);
	ClassRegistry::bind_method(D_METHOD("get_theme"), &Control::get_theme);

	ClassRegistry::bind_method(D_METHOD("set_theme_type_variation", "theme_type"), &Control::set_theme_type_variation);
	ClassRegistry::bind_method(D_METHOD("get_theme_type_variation"), &Control::get_theme_type_variation);

	ClassRegistry::bind_method(D_METHOD("begin_bulk_theme_override"), &Control::begin_bulk_theme_override);
	ClassRegistry::bind_method(D_METHOD("end_bulk_theme_override"), &Control::end_bulk_theme_override);

	ClassRegistry::bind_method(D_METHOD("add_theme_icon_override", "name", "texture"), &Control::add_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_stylebox_override", "name", "stylebox"), &Control::add_theme_style_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_font_override", "name", "font"), &Control::add_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_font_size_override", "name", "font_size"), &Control::add_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_color_override", "name", "color"), &Control::add_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_constant_override", "name", "constant"), &Control::add_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("add_theme_sound_override", "name", "audio"), &Control::add_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("remove_theme_icon_override", "name"), &Control::remove_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_stylebox_override", "name"), &Control::remove_theme_style_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_font_override", "name"), &Control::remove_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_font_size_override", "name"), &Control::remove_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_color_override", "name"), &Control::remove_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_constant_override", "name"), &Control::remove_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("remove_theme_sound_override", "name"), &Control::remove_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("get_theme_icon", "name", "theme_type"), &Control::get_theme_icon, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_stylebox", "name", "theme_type"), &Control::get_theme_stylebox, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_font", "name", "theme_type"), &Control::get_theme_font, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_font_size", "name", "theme_type"), &Control::get_theme_font_size, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_color", "name", "theme_type"), &Control::get_theme_color, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_constant", "name", "theme_type"), &Control::get_theme_constant, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_theme_sound", "name", "theme_type"), &Control::get_theme_sound, DEFVAL(StringName()));

	ClassRegistry::bind_method(D_METHOD("has_theme_icon_override", "name"), &Control::has_theme_icon_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_stylebox_override", "name"), &Control::has_theme_stylebox_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_font_override", "name"), &Control::has_theme_font_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_font_size_override", "name"), &Control::has_theme_font_size_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_color_override", "name"), &Control::has_theme_color_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_constant_override", "name"), &Control::has_theme_constant_override);
	ClassRegistry::bind_method(D_METHOD("has_theme_sound_override", "name"), &Control::has_theme_sound_override);

	ClassRegistry::bind_method(D_METHOD("has_theme_icon", "name", "theme_type"), &Control::has_theme_icon, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_stylebox", "name", "theme_type"), &Control::has_theme_stylebox, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_font", "name", "theme_type"), &Control::has_theme_font, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_font_size", "name", "theme_type"), &Control::has_theme_font_size, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_color", "name", "theme_type"), &Control::has_theme_color, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_constant", "name", "theme_type"), &Control::has_theme_constant, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("has_theme_sound", "name", "theme_type"), &Control::has_theme_sound, DEFVAL(StringName()));

	ClassRegistry::bind_method(D_METHOD("get_theme_default_base_scale"), &Control::get_theme_default_base_scale);
	ClassRegistry::bind_method(D_METHOD("get_theme_default_font"), &Control::get_theme_default_font);
	ClassRegistry::bind_method(D_METHOD("get_theme_default_font_size"), &Control::get_theme_default_font_size);

	ClassRegistry::bind_method(D_METHOD("get_parent_control"), &Control::get_parent_control);

	ClassRegistry::bind_method(D_METHOD("set_h_grow_direction", "direction"), &Control::set_h_grow_direction);
	ClassRegistry::bind_method(D_METHOD("get_h_grow_direction"), &Control::get_h_grow_direction);

	ClassRegistry::bind_method(D_METHOD("set_v_grow_direction", "direction"), &Control::set_v_grow_direction);
	ClassRegistry::bind_method(D_METHOD("get_v_grow_direction"), &Control::get_v_grow_direction);

	ClassRegistry::bind_method(D_METHOD("set_tooltip_auto_translate_mode", "mode"), &Control::set_tooltip_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_tooltip_auto_translate_mode"), &Control::get_tooltip_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("set_tooltip_text", "hint"), &Control::set_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("get_tooltip_text"), &Control::get_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("get_tooltip", "at_position"), &Control::get_tooltip, DEFVAL(Point2()));

	ClassRegistry::bind_method(D_METHOD("set_translation_context", "context"), &Control::set_translation_context);
	ClassRegistry::bind_method(D_METHOD("get_translation_context"), &Control::get_translation_context);

	ClassRegistry::bind_method(D_METHOD("set_default_cursor_shape", "shape"), &Control::set_default_cursor_shape);
	ClassRegistry::bind_method(D_METHOD("get_default_cursor_shape"), &Control::get_default_cursor_shape);
	ClassRegistry::bind_method(D_METHOD("get_cursor_shape", "at_position"), &Control::get_cursor_shape, DEFVAL(Point2()));

	ClassRegistry::bind_method(D_METHOD("set_focus_neighbor", "side", "neighbor"), &Control::set_focus_neighbor);
	ClassRegistry::bind_method(D_METHOD("get_focus_neighbor", "side"), &Control::get_focus_neighbor);

	ClassRegistry::bind_method(D_METHOD("set_focus_next", "next"), &Control::set_focus_next);
	ClassRegistry::bind_method(D_METHOD("get_focus_next"), &Control::get_focus_next);

	ClassRegistry::bind_method(D_METHOD("set_focus_previous", "previous"), &Control::set_focus_previous);
	ClassRegistry::bind_method(D_METHOD("get_focus_previous"), &Control::get_focus_previous);

	ClassRegistry::bind_method(D_METHOD("force_drag", "data", "preview"), &Control::force_drag);

	ClassRegistry::bind_method(D_METHOD("accessibility_drag"), &Control::accessibility_drag);
	ClassRegistry::bind_method(D_METHOD("accessibility_drop"), &Control::accessibility_drop);

	ClassRegistry::bind_method(D_METHOD("set_accessibility_name", "name"), &Control::set_accessibility_name);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_name"), &Control::get_accessibility_name);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_description", "description"), &Control::set_accessibility_description);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_description"), &Control::get_accessibility_description);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_live", "mode"), &Control::set_accessibility_live);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_live"), &Control::get_accessibility_live);

	ClassRegistry::bind_method(D_METHOD("set_accessibility_controls_nodes", "node_path"), &Control::set_accessibility_controls_nodes);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_controls_nodes"), &Control::get_accessibility_controls_nodes);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_described_by_nodes", "node_path"), &Control::set_accessibility_described_by_nodes);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_described_by_nodes"), &Control::get_accessibility_described_by_nodes);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_labeled_by_nodes", "node_path"), &Control::set_accessibility_labeled_by_nodes);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_labeled_by_nodes"), &Control::get_accessibility_labeled_by_nodes);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_flow_to_nodes", "node_path"), &Control::set_accessibility_flow_to_nodes);
	ClassRegistry::bind_method(D_METHOD("get_accessibility_flow_to_nodes"), &Control::get_accessibility_flow_to_nodes);

	ClassRegistry::bind_method(D_METHOD("set_mouse_filter", "filter"), &Control::set_mouse_filter);
	ClassRegistry::bind_method(D_METHOD("get_mouse_filter"), &Control::get_mouse_filter);
	ClassRegistry::bind_method(D_METHOD("get_mouse_filter_with_override"), &Control::get_mouse_filter_with_override);

	ClassRegistry::bind_method(D_METHOD("set_mouse_behavior_recursive", "mouse_behavior_recursive"), &Control::set_mouse_behavior_recursive);
	ClassRegistry::bind_method(D_METHOD("get_mouse_behavior_recursive"), &Control::get_mouse_behavior_recursive);

	ClassRegistry::bind_method(D_METHOD("set_force_pass_scroll_events", "force_pass_scroll_events"), &Control::set_force_pass_scroll_events);
	ClassRegistry::bind_method(D_METHOD("is_force_pass_scroll_events"), &Control::is_force_pass_scroll_events);

	ClassRegistry::bind_method(D_METHOD("set_clip_contents", "enable"), &Control::set_clip_contents);
	ClassRegistry::bind_method(D_METHOD("is_clipping_contents"), &Control::is_clipping_contents);

	ClassRegistry::bind_method(D_METHOD("grab_click_focus"), &Control::grab_click_focus);

	ClassRegistry::bind_method(D_METHOD("set_drag_forwarding", "drag_func", "can_drop_func", "drop_func"), &Control::set_drag_forwarding);
	ClassRegistry::bind_method(D_METHOD("set_drag_preview", "control"), &Control::set_drag_preview);
	ClassRegistry::bind_method(D_METHOD("is_drag_successful"), &Control::is_drag_successful);

	ClassRegistry::bind_method(D_METHOD("warp_mouse", "position"), &Control::warp_mouse);

	ClassRegistry::bind_method(D_METHOD("set_shortcut_context", "node"), &Control::set_shortcut_context);
	ClassRegistry::bind_method(D_METHOD("get_shortcut_context"), &Control::get_shortcut_context);

	ClassRegistry::bind_method(D_METHOD("update_maximum_size"), &Control::update_maximum_size);
	ClassRegistry::bind_method(D_METHOD("update_minimum_size"), &Control::update_minimum_size);

	ClassRegistry::bind_method(D_METHOD("set_layout_direction", "direction"), &Control::set_layout_direction);
	ClassRegistry::bind_method(D_METHOD("get_layout_direction"), &Control::get_layout_direction);
	ClassRegistry::bind_method(D_METHOD("is_layout_rtl"), &Control::is_layout_rtl);

	ClassRegistry::bind_method(D_METHOD("set_localize_numeral_system", "enable"), &Control::set_localize_numeral_system);
	ClassRegistry::bind_method(D_METHOD("is_localizing_numeral_system"), &Control::is_localizing_numeral_system);

	ADD_GROUP("Layout", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "custom_minimum_size", PROPERTY_HINT_NONE, "suffix:px"), "set_custom_minimum_size", "get_custom_minimum_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "custom_maximum_size", PROPERTY_HINT_NONE, "suffix:px"), "set_custom_maximum_size", "get_custom_maximum_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "propagate_maximum_size"), "set_propagate_maximum_size", "is_propagating_maximum_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clip_contents"), "set_clip_contents", "is_clipping_contents");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layout_mode", PROPERTY_HINT_ENUM, "Position,Anchors,Container,Uncontrolled", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_INTERNAL), "_set_layout_mode", "_get_layout_mode");
	ADD_PROPERTY_DEFAULT("layout_mode", LayoutMode::LAYOUT_MODE_POSITION);

	constexpr struct {
		const char *name;
		LayoutPreset value;
	} anchors_presets[] = {
		{ TTRC("Full Rect"), PRESET_FULL_RECT },
		{ TTRC("Top Left"), PRESET_TOP_LEFT },
		{ TTRC("Top Right"), PRESET_TOP_RIGHT },
		{ TTRC("Bottom Right"), PRESET_BOTTOM_RIGHT },
		{ TTRC("Bottom Left"), PRESET_BOTTOM_LEFT },
		{ TTRC("Center Left"), PRESET_CENTER_LEFT },
		{ TTRC("Center Top"), PRESET_CENTER_TOP },
		{ TTRC("Center Right"), PRESET_CENTER_RIGHT },
		{ TTRC("Center Bottom"), PRESET_CENTER_BOTTOM },
		{ TTRC("Center"), PRESET_CENTER },
		{ TTRC("Left Wide"), PRESET_LEFT_WIDE },
		{ TTRC("Top Wide"), PRESET_TOP_WIDE },
		{ TTRC("Right Wide"), PRESET_RIGHT_WIDE },
		{ TTRC("Bottom Wide"), PRESET_BOTTOM_WIDE },
		{ TTRC("VCenter Wide"), PRESET_VCENTER_WIDE },
		{ TTRC("HCenter Wide"), PRESET_HCENTER_WIDE },
	};
	StringBuilder builder;
	builder.append(TTRC("Custom"));
	builder.append(":-1");
	for (size_t i = 0; i < std_size(anchors_presets); i++) {
		builder.append(",");
		builder.append(anchors_presets[i].name);
		builder.append(":");
		builder.append(itos(anchors_presets[i].value));
	}
	const String anchors_presets_options = builder.as_string();

	ADD_PROPERTY(PropertyInfo(Variant::INT, "anchors_preset", PROPERTY_HINT_ENUM, anchors_presets_options, PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_INTERNAL), "_set_anchors_layout_preset", "_get_anchors_layout_preset");
	ADD_PROPERTY_DEFAULT("anchors_preset", -1);

	ADD_SUBGROUP_INDENT("Anchor Points", "anchor_", 1);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anchor_left", PROPERTY_HINT_RANGE, "0,1,0.001,or_less,or_greater"), "_set_anchor", "get_anchor", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anchor_top", PROPERTY_HINT_RANGE, "0,1,0.001,or_less,or_greater"), "_set_anchor", "get_anchor", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anchor_right", PROPERTY_HINT_RANGE, "0,1,0.001,or_less,or_greater"), "_set_anchor", "get_anchor", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anchor_bottom", PROPERTY_HINT_RANGE, "0,1,0.001,or_less,or_greater"), "_set_anchor", "get_anchor", SIDE_BOTTOM);

	ADD_SUBGROUP_INDENT("Anchor Offsets", "offset_", 1);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "offset_left", PROPERTY_HINT_RANGE, "-4096,4096,1,or_less,or_greater,suffix:px"), "set_offset", "get_offset", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "offset_top", PROPERTY_HINT_RANGE, "-4096,4096,1,or_less,or_greater,suffix:px"), "set_offset", "get_offset", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "offset_right", PROPERTY_HINT_RANGE, "-4096,4096,1,or_less,or_greater,suffix:px"), "set_offset", "get_offset", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "offset_bottom", PROPERTY_HINT_RANGE, "-4096,4096,1,or_less,or_greater,suffix:px"), "set_offset", "get_offset", SIDE_BOTTOM);

	ADD_SUBGROUP_INDENT("Grow Direction", "grow_", 1);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "grow_horizontal", PROPERTY_HINT_ENUM, "Left,Right,Both"), "set_h_grow_direction", "get_h_grow_direction");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "grow_vertical", PROPERTY_HINT_ENUM, "Top,Bottom,Both"), "set_v_grow_direction", "get_v_grow_direction");

	ADD_SUBGROUP("Transform", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_EDITOR), "_set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_EDITOR), "_set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "global_position", PROPERTY_HINT_NONE, "suffix:px", PROPERTY_USAGE_NONE), "_set_global_position", "get_global_position");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rotation", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees"), "set_rotation", "get_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rotation_degrees", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_rotation_degrees", "get_rotation_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "scale"), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "pivot_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_pivot_offset", "get_pivot_offset");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "pivot_offset_ratio"), "set_pivot_offset_ratio", "get_pivot_offset_ratio");

	ADD_SUBGROUP("Container Sizing", "size_flags_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "size_flags_horizontal", PROPERTY_HINT_FLAGS, "Fill:1,Expand:2,Shrink Center:4,Shrink End:8,Maximize:16"), "set_h_size_flags", "get_h_size_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "size_flags_vertical", PROPERTY_HINT_FLAGS, "Fill:1,Expand:2,Shrink Center:4,Shrink End:8,Maximize:16"), "set_v_size_flags", "get_v_size_flags");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size_flags_stretch_ratio", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater"), "set_stretch_ratio", "get_stretch_ratio");

	ADD_GROUP("Offset Transform", "offset_transform_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "offset_transform_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_offset_transform_enabled", "is_offset_transform_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset_transform_position", PROPERTY_HINT_NONE, "suffix:px"), "set_offset_transform_position", "get_offset_transform_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset_transform_position_ratio", PROPERTY_HINT_NONE), "set_offset_transform_position_ratio", "get_offset_transform_position_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset_transform_scale", PROPERTY_HINT_LINK), "set_offset_transform_scale", "get_offset_transform_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "offset_transform_rotation", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees"), "set_offset_transform_rotation", "get_offset_transform_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset_transform_pivot", PROPERTY_HINT_NONE, "suffix:px"), "set_offset_transform_pivot", "get_offset_transform_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "offset_transform_pivot_ratio", PROPERTY_HINT_NONE), "set_offset_transform_pivot_ratio", "get_offset_transform_pivot_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "offset_transform_visual_only", PROPERTY_HINT_NONE), "set_offset_transform_visual_only", "is_offset_transform_visual_only");

	ADD_GROUP("Localization", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "localize_numeral_system"), "set_localize_numeral_system", "is_localizing_numeral_system");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layout_direction", PROPERTY_HINT_ENUM, "Inherited,Based on Application Locale,Left-to-Right,Right-to-Left,Based on System Locale"), "set_layout_direction", "get_layout_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "translation_context"), "set_translation_context", "get_translation_context");

	ADD_GROUP("Tooltip", "tooltip_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "tooltip_text", PROPERTY_HINT_MULTILINE_TEXT), "set_tooltip_text", "get_tooltip_text");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tooltip_auto_translate_mode", PROPERTY_HINT_ENUM, "Inherit,Always,Disabled"), "set_tooltip_auto_translate_mode", "get_tooltip_auto_translate_mode");

	ADD_GROUP("Focus", "focus_");
	ADD_PROPERTYI(PropertyInfo(Variant::ENTITY_PATH, "focus_neighbor_left", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_neighbor", "get_focus_neighbor", SIDE_LEFT);
	ADD_PROPERTYI(PropertyInfo(Variant::ENTITY_PATH, "focus_neighbor_top", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_neighbor", "get_focus_neighbor", SIDE_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::ENTITY_PATH, "focus_neighbor_right", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_neighbor", "get_focus_neighbor", SIDE_RIGHT);
	ADD_PROPERTYI(PropertyInfo(Variant::ENTITY_PATH, "focus_neighbor_bottom", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_neighbor", "get_focus_neighbor", SIDE_BOTTOM);
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "focus_next", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_next", "get_focus_next");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "focus_previous", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Control"), "set_focus_previous", "get_focus_previous");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "focus_mode", PROPERTY_HINT_ENUM, "None,Click,All,Accessibility"), "set_focus_mode", "get_focus_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "focus_behavior_recursive", PROPERTY_HINT_ENUM, "Inherited,Disabled,Enabled"), "set_focus_behavior_recursive", "get_focus_behavior_recursive");

	ADD_GROUP("Mouse", "mouse_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mouse_filter", PROPERTY_HINT_ENUM, "Stop,Pass (Propagate Up),Ignore"), "set_mouse_filter", "get_mouse_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mouse_behavior_recursive", PROPERTY_HINT_ENUM, "Inherited,Disabled,Enabled"), "set_mouse_behavior_recursive", "get_mouse_behavior_recursive");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "mouse_force_pass_scroll_events"), "set_force_pass_scroll_events", "is_force_pass_scroll_events");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mouse_default_cursor_shape", PROPERTY_HINT_ENUM, "Arrow,I-Beam,Pointing Hand,Cross,Wait,Busy,Drag,Can Drop,Forbidden,Vertical Resize,Horizontal Resize,Secondary Diagonal Resize,Main Diagonal Resize,Move,Vertical Split,Horizontal Split,Help"), "set_default_cursor_shape", "get_default_cursor_shape");

	ADD_GROUP("Input", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shortcut_context", PROPERTY_HINT_ENTITY_TYPE, "Entity"), "set_shortcut_context", "get_shortcut_context");

	ADD_GROUP("Accessibility", "accessibility_");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "accessibility_name"), "set_accessibility_name", "get_accessibility_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "accessibility_description"), "set_accessibility_description", "get_accessibility_description");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "accessibility_live", PROPERTY_HINT_ENUM, "Off,Polite,Assertive"), "set_accessibility_live", "get_accessibility_live");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "accessibility_controls_nodes", PROPERTY_HINT_ARRAY_TYPE, "EntityPath"), "set_accessibility_controls_nodes", "get_accessibility_controls_nodes");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "accessibility_described_by_nodes", PROPERTY_HINT_ARRAY_TYPE, "EntityPath"), "set_accessibility_described_by_nodes", "get_accessibility_described_by_nodes");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "accessibility_labeled_by_nodes", PROPERTY_HINT_ARRAY_TYPE, "EntityPath"), "set_accessibility_labeled_by_nodes", "get_accessibility_labeled_by_nodes");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "accessibility_flow_to_nodes", PROPERTY_HINT_ARRAY_TYPE, "EntityPath"), "set_accessibility_flow_to_nodes", "get_accessibility_flow_to_nodes");

	ADD_GROUP("Theme", "theme_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "theme", PROPERTY_HINT_RESOURCE_TYPE, Theme::get_static_class_name()), "set_theme", "get_theme");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "theme_type_variation", PROPERTY_HINT_ENUM_SUGGESTION), "set_theme_type_variation", "get_theme_type_variation");

	BIND_ENUM_VALUE(FOCUS_NONE);
	BIND_ENUM_VALUE(FOCUS_CLICK);
	BIND_ENUM_VALUE(FOCUS_ALL);
	BIND_ENUM_VALUE(FOCUS_ACCESSIBILITY);

	BIND_ENUM_VALUE(FOCUS_BEHAVIOR_INHERITED);
	BIND_ENUM_VALUE(FOCUS_BEHAVIOR_DISABLED);
	BIND_ENUM_VALUE(FOCUS_BEHAVIOR_ENABLED);

	BIND_ENUM_VALUE(MOUSE_BEHAVIOR_INHERITED);
	BIND_ENUM_VALUE(MOUSE_BEHAVIOR_DISABLED);
	BIND_ENUM_VALUE(MOUSE_BEHAVIOR_ENABLED);

	BIND_CONSTANT(NOTIFICATION_RESIZED);
	BIND_CONSTANT(NOTIFICATION_MOUSE_ENTER);
	BIND_CONSTANT(NOTIFICATION_MOUSE_EXIT);
	BIND_CONSTANT(NOTIFICATION_MOUSE_ENTER_SELF);
	BIND_CONSTANT(NOTIFICATION_MOUSE_EXIT_SELF);
	BIND_CONSTANT(NOTIFICATION_FOCUS_ENTER);
	BIND_CONSTANT(NOTIFICATION_FOCUS_EXIT);
	BIND_CONSTANT(NOTIFICATION_THEME_CHANGED);
	BIND_CONSTANT(NOTIFICATION_SCROLL_BEGIN);
	BIND_CONSTANT(NOTIFICATION_SCROLL_END);
	BIND_CONSTANT(NOTIFICATION_LAYOUT_DIRECTION_CHANGED);

	BIND_ENUM_VALUE(CURSOR_ARROW);
	BIND_ENUM_VALUE(CURSOR_IBEAM);
	BIND_ENUM_VALUE(CURSOR_POINTING_HAND);
	BIND_ENUM_VALUE(CURSOR_CROSS);
	BIND_ENUM_VALUE(CURSOR_WAIT);
	BIND_ENUM_VALUE(CURSOR_BUSY);
	BIND_ENUM_VALUE(CURSOR_DRAG);
	BIND_ENUM_VALUE(CURSOR_CAN_DROP);
	BIND_ENUM_VALUE(CURSOR_FORBIDDEN);
	BIND_ENUM_VALUE(CURSOR_VSIZE);
	BIND_ENUM_VALUE(CURSOR_HSIZE);
	BIND_ENUM_VALUE(CURSOR_BDIAGSIZE);
	BIND_ENUM_VALUE(CURSOR_FDIAGSIZE);
	BIND_ENUM_VALUE(CURSOR_MOVE);
	BIND_ENUM_VALUE(CURSOR_VSPLIT);
	BIND_ENUM_VALUE(CURSOR_HSPLIT);
	BIND_ENUM_VALUE(CURSOR_HELP);

	BIND_ENUM_VALUE(PRESET_TOP_LEFT);
	BIND_ENUM_VALUE(PRESET_TOP_RIGHT);
	BIND_ENUM_VALUE(PRESET_BOTTOM_LEFT);
	BIND_ENUM_VALUE(PRESET_BOTTOM_RIGHT);
	BIND_ENUM_VALUE(PRESET_CENTER_LEFT);
	BIND_ENUM_VALUE(PRESET_CENTER_TOP);
	BIND_ENUM_VALUE(PRESET_CENTER_RIGHT);
	BIND_ENUM_VALUE(PRESET_CENTER_BOTTOM);
	BIND_ENUM_VALUE(PRESET_CENTER);
	BIND_ENUM_VALUE(PRESET_LEFT_WIDE);
	BIND_ENUM_VALUE(PRESET_TOP_WIDE);
	BIND_ENUM_VALUE(PRESET_RIGHT_WIDE);
	BIND_ENUM_VALUE(PRESET_BOTTOM_WIDE);
	BIND_ENUM_VALUE(PRESET_VCENTER_WIDE);
	BIND_ENUM_VALUE(PRESET_HCENTER_WIDE);
	BIND_ENUM_VALUE(PRESET_FULL_RECT);

	BIND_ENUM_VALUE(PRESET_MODE_MINSIZE);
	BIND_ENUM_VALUE(PRESET_MODE_KEEP_WIDTH);
	BIND_ENUM_VALUE(PRESET_MODE_KEEP_HEIGHT);
	BIND_ENUM_VALUE(PRESET_MODE_KEEP_SIZE);

	BIND_FLAG_VALUE(SIZE_SHRINK_BEGIN);
	BIND_FLAG_VALUE(SIZE_FILL);
	BIND_FLAG_VALUE(SIZE_EXPAND);
	BIND_FLAG_VALUE(SIZE_EXPAND_FILL);
	BIND_FLAG_VALUE(SIZE_SHRINK_CENTER);
	BIND_FLAG_VALUE(SIZE_SHRINK_END);
	BIND_FLAG_VALUE(SIZE_MAXIMIZE);

	BIND_ENUM_VALUE(MOUSE_FILTER_STOP);
	BIND_ENUM_VALUE(MOUSE_FILTER_PASS);
	BIND_ENUM_VALUE(MOUSE_FILTER_IGNORE);

	BIND_ENUM_VALUE(GROW_DIRECTION_BEGIN);
	BIND_ENUM_VALUE(GROW_DIRECTION_END);
	BIND_ENUM_VALUE(GROW_DIRECTION_BOTH);

	BIND_ENUM_VALUE(ANCHOR_BEGIN);
	BIND_ENUM_VALUE(ANCHOR_END);

	BIND_ENUM_VALUE(LAYOUT_DIRECTION_INHERITED);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_APPLICATION_LOCALE);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_LTR);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_RTL);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_SYSTEM_LOCALE);
	BIND_ENUM_VALUE(LAYOUT_DIRECTION_MAX);

	BIND_ENUM_VALUE(TEXT_DIRECTION_INHERITED);
	BIND_ENUM_VALUE(TEXT_DIRECTION_AUTO);
	BIND_ENUM_VALUE(TEXT_DIRECTION_LTR);
	BIND_ENUM_VALUE(TEXT_DIRECTION_RTL);

	ADD_SIGNAL(MethodInfo("resized"));
	ADD_SIGNAL(MethodInfo("_layout_pending_finished"));
	ADD_SIGNAL(MethodInfo("gui_input", PropertyInfo(Variant::OBJECT, "event", PROPERTY_HINT_RESOURCE_TYPE, InputEvent::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("mouse_entered"));
	ADD_SIGNAL(MethodInfo("mouse_exited"));
	ADD_SIGNAL(MethodInfo("focus_entered"));
	ADD_SIGNAL(MethodInfo("focus_exited"));
	ADD_SIGNAL(MethodInfo("size_flags_changed"));
	ADD_SIGNAL(MethodInfo("maximum_size_changed"));
	ADD_SIGNAL(MethodInfo("minimum_size_changed"));
	ADD_SIGNAL(MethodInfo("_desired_size_changed"));
	ADD_SIGNAL(MethodInfo("theme_changed"));

	ORBLIT_VIRTUAL_BIND(_has_point, "point");
	ORBLIT_VIRTUAL_BIND(_structured_text_parser, "args", "text");
	ORBLIT_VIRTUAL_BIND(_get_maximum_size);
	ORBLIT_VIRTUAL_BIND(_get_minimum_size);
	ORBLIT_VIRTUAL_BIND(_get_tooltip, "at_position");
	ORBLIT_VIRTUAL_BIND(_get_tooltip_auto_translate_mode_at, "at_position");

	ORBLIT_VIRTUAL_BIND(_get_drag_data, "at_position");
	ORBLIT_VIRTUAL_BIND(_can_drop_data, "at_position", "data");
	ORBLIT_VIRTUAL_BIND(_drop_data, "at_position", "data");
	ORBLIT_VIRTUAL_BIND(_make_custom_tooltip, "for_text");

	ORBLIT_VIRTUAL_BIND(_get_cursor_shape, "at_position");

	ORBLIT_VIRTUAL_BIND(_accessibility_get_contextual_info);
	ORBLIT_VIRTUAL_BIND(_get_accessibility_container_name, "node");

	ORBLIT_VIRTUAL_BIND(_gui_input, "event");
}

Control::Control() {
	_define_ancestry(AncestralClass::CONTROL);

	data.theme_owner = heap_new(ThemeOwner(this));

	set_physics_interpolation_mode(Entity::PHYSICS_INTERPOLATION_MODE_OFF);
}

// Stops watching every resource in a set of overrides.
template <typename Map>
static void unwatch_all(Map &overrides, const Callable &on_changed) {
	for (auto &entry : overrides) {
		entry.value->disconnect_changed(on_changed);
	}
}

Control::~Control() {
	heap_delete(data.theme_owner);
	heap_delete(data.offset_transform);

	const Callable on_changed = member_callable(this, &Control::_notify_theme_override_changed);
	unwatch_all(data.icons.overrides, on_changed);
	unwatch_all(data.styles.overrides, on_changed);
	unwatch_all(data.fonts.overrides, on_changed);
	unwatch_all(data.sounds.overrides, on_changed);
}
