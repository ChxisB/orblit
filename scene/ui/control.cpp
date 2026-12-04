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

class LayoutRecheckCallable : public CallableCustom {
private:
	ObjectID owner_id;
	Callable callback;
	uint32_t h;

	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) { return in_a_arg == in_b_arg; }
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) { return in_a_arg < in_b_arg; }

public:
	virtual bool is_valid() const override { return callback.is_valid(); }
	virtual uint32_t hash() const override { return h; }
	virtual String get_as_text() const override { return "LayoutRecheckCallable"; }
	virtual CompareEqualFunc get_compare_equal_func() const override { return compare_equal; }
	virtual CompareLessFunc get_compare_less_func() const override { return compare_less; }
	virtual ObjectID get_object() const override { return ObjectID(); }
	virtual StringName get_method() const override { return StringName(); }
	virtual void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override {
		Control *owner = Object::cast_to<Control>(ObjectRegistry::get_instance(owner_id));
		if (owner && !owner->is_queued_for_deletion()) {
			owner->call_on_all_layout_pending_finished(callback);
		}
	}

	LayoutRecheckCallable(ObjectID in_owner_id, const Callable &in_callback) :
			owner_id(in_owner_id), callback(in_callback) {
		h = (uint32_t)hash_murmur3_one_64((uint64_t)this);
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

Dictionary Control::_edit_get_state() const {
	Array anchors;
	Array offsets;
	for (int side = 0; side < 4; side++) {
		anchors.push_back(get_anchor(Side(side)));
		offsets.push_back(get_offset(Side(side)));
	}

	Dictionary state;
	state["rotation"] = get_rotation();
	state["scale"] = get_scale();
	state["pivot"] = get_pivot_offset();
	state["pivot_ratio"] = get_pivot_offset_ratio();
	state["anchors"] = anchors;
	state["offsets"] = offsets;
	state["layout_mode"] = _get_layout_mode();
	state["anchors_layout_preset"] = _get_anchors_layout_preset();
	return state;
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
	for (int side = 0; side < 4 && mode == LayoutMode::LAYOUT_MODE_POSITION; side++) {
		if ((real_t)anchors[side] != 0.0) {
			mode = LayoutMode::LAYOUT_MODE_ANCHORS;
		}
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

Point2 Control::_edit_get_position() const {
	return get_position();
}

void Control::_edit_set_scale(const Size2 &in_scale) {
	set_scale(in_scale);
}

Size2 Control::_edit_get_scale() const {
	return data.scale;
}

void Control::_edit_set_rect(const Rect2 &in_edit_rect) {
	// `position` is in the parent's space and `size` is local. A pivot ratio moves the transform with the
	// size, so the new corner is found first and applied after the size.
	const Vector2 corner = get_transform().xform(in_edit_rect.position);
	const bool keep_anchors = editor_keeps_anchors();
	set_size(in_edit_rect.size, keep_anchors);
	set_position(corner - _get_internal_transform().get_origin(), keep_anchors);
}

void Control::_edit_set_rotation(real_t in_rotation) {
	set_rotation(in_rotation);
}

real_t Control::_edit_get_rotation() const {
	return get_rotation();
}

bool Control::_edit_use_rotation() const {
	return true;
}

void Control::_edit_set_pivot(const Point2 &in_pivot) {
	Vector2 delta_pivot = in_pivot - get_pivot_offset();
	Vector2 move = Vector2((std::cos(data.rotation) - 1.0) * delta_pivot.x - std::sin(data.rotation) * delta_pivot.y, std::sin(data.rotation) * delta_pivot.x + (std::cos(data.rotation) - 1.0) * delta_pivot.y);
	set_position(get_position() + move);
	set_pivot_offset(in_pivot);
	set_pivot_offset_ratio(Vector2());
}

Point2 Control::_edit_get_pivot() const {
	return get_combined_pivot_offset();
}

bool Control::_edit_use_pivot() const {
	return true;
}

Size2 Control::_edit_get_minimum_size() const {
	return get_combined_minimum_size();
}

Rect2 Control::_edit_get_rect() const {
	return Rect2(Point2(), get_size());
}

bool Control::_edit_use_rect() const {
	return true;
}
#endif // DEBUG_ENABLED

void Control::reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform) {
	ERR_MAIN_THREAD_GUARD;
	if (in_keep_global_transform) {
		Transform2D temp = get_global_transform();
		Entity::reparent(in_parent);
		set_global_position(temp.get_origin());
	} else {
		Entity::reparent(in_parent);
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

void Control::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	ERR_READ_THREAD_GUARD;
	const Theme::DataType type = in_idx_arg == 0 ? theme_type_of_method(in_function) : Theme::DATA_TYPE_MAX;
	if (type != Theme::DATA_TYPE_MAX) {
		List<ThemeDB::ThemeItemBind> items;
		ThemeDB::get_singleton()->get_class_items(get_class_name(), &items, true, type);

		List<StringName> names;
		for (const ThemeDB::ThemeItemBind &item : items) {
			names.push_back(item.item_name);
		}
		names.sort_custom<StringName::AlphCompare>();
		for (const StringName &name : names) {
			out_options->push_back(String(name).quote());
		}
	}
	CanvasItem::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif // TOOLS_ENABLED

PackedStringArray Control::get_configuration_warnings() const {
	ERR_READ_THREAD_GUARD_V(PackedStringArray());
	PackedStringArray warnings = CanvasItem::get_configuration_warnings();

	if (data.mouse_filter == MOUSE_FILTER_IGNORE && !data.tooltip.is_empty()) {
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

bool Control::is_text_field() const {
	ERR_READ_THREAD_GUARD_V(false);
	return false;
}

// Dynamic properties.

// Nil when this control does not override the item.
Variant Control::_get_theme_override(Theme::DataType type, const StringName &item) const {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			return theme_override_or_nil(data.theme_icon_override, item);
		case Theme::DATA_TYPE_STYLEBOX:
			return theme_override_or_nil(data.theme_style_override, item);
		case Theme::DATA_TYPE_FONT:
			return theme_override_or_nil(data.theme_font_override, item);
		case Theme::DATA_TYPE_FONT_SIZE:
			return theme_override_or_nil(data.theme_font_size_override, item);
		case Theme::DATA_TYPE_COLOR:
			return theme_override_or_nil(data.theme_color_override, item);
		case Theme::DATA_TYPE_CONSTANT:
			return theme_override_or_nil(data.theme_constant_override, item);
		case Theme::DATA_TYPE_SOUND:
			return theme_override_or_nil(data.theme_sound_override, item);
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

// The properties a container sets on its children, which the inspector locks.
static bool is_managed_by_container(const String &name) {
	static const char *const managed[] = {
		"offset_left",
		"offset_top",
		"offset_right",
		"offset_bottom",
		"anchor_left",
		"anchor_top",
		"anchor_right",
		"anchor_bottom",
		"position",
		"rotation",
		"scale",
		"size"
	};
	for (const char *property : managed) {
		if (name == property) {
			return true;
		}
	}
	return false;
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

	if (editing && container && is_managed_by_container(in_property.name)) {
		in_property.usage |= PROPERTY_USAGE_READ_ONLY;
	}
}

bool Control::_property_can_revert(const StringName &in_name_arg) const {
	return in_name_arg == "layout_mode" || in_name_arg == "anchors_preset";
}

bool Control::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	if (in_name_arg == "layout_mode") {
		out_property = _get_default_layout_mode();
		return true;
	} else if (in_name_arg == "anchors_preset") {
		out_property = LayoutPreset::PRESET_TOP_LEFT;
		return true;
	}

	return false;
}

// Global relations.

Control *Control::get_parent_control() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return data.parent_control;
}

Window *Control::get_parent_window() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return data.parent_window;
}

Control *Control::get_root_parent_control() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	const CanvasItem *ci = this;
	const Control *root = this;

	while (ci) {
		const Control *c = Object::cast_to<Control>(ci);
		if (c) {
			root = c;
		}

		ci = ci->get_parent_item();
	}

	return const_cast<Control *>(root);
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

Size2 Control::get_parent_area_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return get_parent_anchorable_rect().size;
}

// Positioning and sizing.

Transform2D Control::_get_internal_transform() const {
	// T(pivot_offset) * R(rotation) * S(scale) * T(-pivot_offset)
	Transform2D xform(data.rotation, data.scale, 0.0f, get_combined_pivot_offset());
	xform.translate_local(-get_combined_pivot_offset());

	if (is_offset_transform_enabled() && !data.offset_transform->visual_only) {
		xform *= get_offset_transform();
	}

	return xform;
}

void Control::_update_canvas_item_transform() {
	Transform2D xform = _get_internal_transform();
	xform[2] += get_position();

	// We use a little workaround to avoid flickering when moving the pivot with _edit_set_pivot()
	if (is_inside_stage() && Math::abs(Math::sin(data.rotation * 4.0f)) < 0.00001f && get_viewport()->is_snap_controls_to_pixels_enabled()) {
		xform[2] = (xform[2] + Vector2(0.5, 0.5)).floor();
	}

	if (is_offset_transform_enabled() && data.offset_transform->visual_only) {
		xform *= get_offset_transform();
	}

	RenderingSystem::get_singleton()->canvas_item_set_transform(get_canvas_item(), xform);
}

Transform2D Control::get_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	Transform2D xform = _get_internal_transform();
	xform[2] += get_position();
	return xform;
}

void Control::_top_level_changed() {
	// A container sorts only the children that are not top level, so it sorts again to close or open the gap.
	Container *parent_container = Object::cast_to<Container>(get_parent());
	if (parent_container) {
		parent_container->queue_sort();
	}
}

void Control::_top_level_changed_on_parent() {
	// Update root control status.
	_notification(NOTIFICATION_EXIT_CANVAS);
	_notification(NOTIFICATION_ENTER_CANVAS);
}

/// Anchors and offsets.

void Control::_set_anchor(Side in_side, real_t in_anchor) {
	set_anchor(in_side, in_anchor);
}

void Control::set_anchor(Side in_side, real_t in_anchor, bool in_keep_offset, bool in_push_opposite_anchor) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_side, 4);

	Rect2 parent_rect = get_parent_anchorable_rect();
	real_t parent_range = (in_side == SIDE_LEFT || in_side == SIDE_RIGHT) ? parent_rect.size.x : parent_rect.size.y;
	real_t previous_pos = data.offset[in_side] + data.anchor[in_side] * parent_range;
	real_t previous_opposite_pos = data.offset[(in_side + 2) % 4] + data.anchor[(in_side + 2) % 4] * parent_range;

	data.anchor[in_side] = in_anchor;

	if (((in_side == SIDE_LEFT || in_side == SIDE_TOP) && data.anchor[in_side] > data.anchor[(in_side + 2) % 4]) ||
			((in_side == SIDE_RIGHT || in_side == SIDE_BOTTOM) && data.anchor[in_side] < data.anchor[(in_side + 2) % 4])) {
		if (in_push_opposite_anchor) {
			data.anchor[(in_side + 2) % 4] = data.anchor[in_side];
		} else {
			data.anchor[in_side] = data.anchor[(in_side + 2) % 4];
		}
	}

	if (!in_keep_offset) {
		data.offset[in_side] = previous_pos - data.anchor[in_side] * parent_range;
		if (in_push_opposite_anchor) {
			data.offset[(in_side + 2) % 4] = previous_opposite_pos - data.anchor[(in_side + 2) % 4] * parent_range;
		}
	}
	if (is_inside_stage()) {
		_size_changed();
	}

	queue_redraw();
}

real_t Control::get_anchor(Side in_side) const {
	ERR_READ_THREAD_GUARD_V(0);
	RETURN_VALUE_IF_BAD_INDEX(int(in_side), 4, 0.0);

	return data.anchor[in_side];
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

real_t Control::get_offset(Side in_side) const {
	ERR_READ_THREAD_GUARD_V(0);
	RETURN_VALUE_IF_BAD_INDEX((int)in_side, 4, 0);

	return data.offset[in_side];
}

void Control::set_anchor_and_offset(Side in_side, real_t in_anchor, real_t in_pos_arg, bool in_push_opposite_anchor) {
	ERR_MAIN_THREAD_GUARD;
	set_anchor(in_side, in_anchor, false, in_push_opposite_anchor);
	set_offset(in_side, in_pos_arg);
}

void Control::set_begin(const Point2 &in_point) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!std::isfinite(in_point.x) || !std::isfinite(in_point.y));
	if (data.offset[0] == in_point.x && data.offset[1] == in_point.y) {
		return;
	}

	data.offset[0] = in_point.x;
	data.offset[1] = in_point.y;
	_size_changed();
}

Point2 Control::get_begin() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return Point2(data.offset[0], data.offset[1]);
}

void Control::set_end(const Point2 &in_point) {
	ERR_MAIN_THREAD_GUARD;
	if (data.offset[2] == in_point.x && data.offset[3] == in_point.y) {
		return;
	}

	data.offset[2] = in_point.x;
	data.offset[3] = in_point.y;
	_size_changed();
}

Point2 Control::get_end() const {
	ERR_READ_THREAD_GUARD_V(Point2());
	return Point2(data.offset[2], data.offset[3]);
}

void Control::set_h_grow_direction(GrowDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	if (data.h_grow == in_direction) {
		return;
	}

	RETURN_IF_BAD_INDEX((int)in_direction, 3);

	data.h_grow = in_direction;
	_size_changed();
}

Control::GrowDirection Control::get_h_grow_direction() const {
	ERR_READ_THREAD_GUARD_V(GROW_DIRECTION_BEGIN);
	return data.h_grow;
}

void Control::set_v_grow_direction(GrowDirection in_direction) {
	ERR_MAIN_THREAD_GUARD;
	if (data.v_grow == in_direction) {
		return;
	}

	RETURN_IF_BAD_INDEX((int)in_direction, 3);

	data.v_grow = in_direction;
	_size_changed();
}

Control::GrowDirection Control::get_v_grow_direction() const {
	ERR_READ_THREAD_GUARD_V(GROW_DIRECTION_BEGIN);
	return data.v_grow;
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

// Solves for the offsets that put the control at `in_rect_arg`, or for the anchors when the offsets stay.
void Control::_compute_layout_rect(Rect2 in_rect_arg, bool in_keep_offsets) {
	const Size2 parent_size = get_parent_anchorable_rect().size;
	if (in_keep_offsets) {
		// Anchors are fractions of the parent, so it needs a size.
		RETURN_IF(parent_size.x == 0.0);
		RETURN_IF(parent_size.y == 0.0);
	}

	real_t x = in_rect_arg.position.x;
	real_t y = in_rect_arg.position.y;
	if (_get_layout_mode() != LayoutMode::LAYOUT_MODE_CONTAINER) {
		const Size2 grown = in_rect_arg.size - data.size_cache;
		const float left = grow_factor(data.h_grow);
		x -= grown.x * (is_layout_rtl() ? (1.0f - left) : left);
		y -= grown.y * grow_factor(data.v_grow);
	}
	if (is_layout_rtl()) {
		x = parent_size.x - x - in_rect_arg.size.x;
	}

	const real_t edges[4] = { x, y, x + in_rect_arg.size.x, y + in_rect_arg.size.y };
	for (int side = 0; side < 4; side++) {
		if (in_keep_offsets) {
			data.anchor[side] = (edges[side] - data.offset[side]) / parent_size[side & 1];
		} else {
			data.offset[side] = edges[side] - (data.anchor[side] * parent_size[side & 1]);
		}
	}
}

/// Presets and layout modes.

void Control::_update_layout_mode() {
	LayoutMode computed_layout = _get_layout_mode();
	if (data.stored_layout_mode != computed_layout) {
		data.stored_layout_mode = computed_layout;
		notify_property_list_changed();
	}
}

/// Manual positioning.

void Control::_set_position(const Point2 &in_point) {
	set_position(in_point);
}

void Control::set_position(const Point2 &in_point, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;

#ifdef TOOLS_ENABLED
	// Can't compute anchors, set position directly and return immediately.
	if (saving && !is_inside_stage()) {
		data.pos_cache = in_point;
		return;
	}
#endif // TOOLS_ENABLED

	_compute_layout_rect(Rect2(in_point, data.size_cache), in_keep_offsets);
	_size_changed();
}

Size2 Control::get_position() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return data.pos_cache;
}

void Control::_set_global_position(const Point2 &in_point) {
	set_global_position(in_point);
}

void Control::set_global_position(const Point2 &in_point, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;
	// (parent_global_transform * T(new_position) * internal_transform).origin == new_global_position
	// (T(new_position) * internal_transform).origin == new_position_in_parent_space
	// new_position == new_position_in_parent_space - internal_transform.origin
	Point2 position_in_parent_space = data.parent_canvas_item ? data.parent_canvas_item->get_global_transform().affine_inverse().xform(in_point) : in_point;
	set_position(position_in_parent_space - _get_internal_transform().get_origin(), in_keep_offsets);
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
	const Size2 at_least = in_size_arg.max(get_combined_minimum_size());
	const Size2 size = capped(at_least, get_combined_maximum_size());

#ifdef TOOLS_ENABLED
	// While saving outside the stage there is no parent to solve against.
	if (saving && !is_inside_stage()) {
		data.size_cache = size;
		return;
	}
#endif // TOOLS_ENABLED

	data.expanded_by_desired_size = false;
	_compute_layout_rect(Rect2(data.pos_cache, size), in_keep_offsets);
	_size_changed();
}

Size2 Control::get_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return data.size_cache;
}

void Control::reset_size() {
	ERR_MAIN_THREAD_GUARD;
	set_size(Size2());
}

void Control::set_rect(const Rect2 &in_rect_arg) {
	ERR_MAIN_THREAD_GUARD;
	for (int i = 0; i < 4; i++) {
		data.anchor[i] = ANCHOR_BEGIN;
	}

	_compute_layout_rect(in_rect_arg);
	if (is_inside_stage()) {
		_size_changed();
	}
}

Rect2 Control::get_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	Transform2D xform = get_transform();
	return Rect2(xform.get_origin(), xform.get_scale() * get_size());
}

Rect2 Control::get_global_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	Transform2D xform = get_global_transform();
	return Rect2(xform.get_origin(), xform.get_scale() * get_size());
}

Rect2 Control::get_screen_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2());

	Transform2D xform = get_screen_transform();
	return Rect2(xform.get_origin(), xform.get_scale() * get_size());
}

Rect2 Control::get_anchorable_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	return Rect2(Point2(), get_size());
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
	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_scale() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return data.scale;
}

void Control::set_rotation(real_t in_radians) {
	ERR_MAIN_THREAD_GUARD;
	if (data.rotation == in_radians) {
		return;
	}

	data.rotation = in_radians;
	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

void Control::set_rotation_degrees(real_t in_degrees) {
	ERR_MAIN_THREAD_GUARD;
	set_rotation(Math::deg_to_rad(in_degrees));
}

real_t Control::get_rotation() const {
	ERR_READ_THREAD_GUARD_V(0);
	return data.rotation;
}

real_t Control::get_rotation_degrees() const {
	ERR_READ_THREAD_GUARD_V(0);
	return Math::rad_to_deg(get_rotation());
}

void Control::set_pivot_offset_ratio(const Vector2 &in_ratio) {
	ERR_MAIN_THREAD_GUARD;
	if (data.pivot_offset_ratio == in_ratio) {
		return;
	}

	data.pivot_offset_ratio = in_ratio;
	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_pivot_offset_ratio() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return data.pivot_offset_ratio;
}

void Control::set_pivot_offset(const Vector2 &in_pivot) {
	ERR_MAIN_THREAD_GUARD;
	if (data.pivot_offset == in_pivot) {
		return;
	}

	data.pivot_offset = in_pivot;
	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_pivot_offset() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return data.pivot_offset;
}

Vector2 Control::get_combined_pivot_offset() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	return data.pivot_offset + data.pivot_offset_ratio * get_size();
}

/// Sizes.

void Control::set_propagate_maximum_size(bool in_propagate) {
	ERR_MAIN_THREAD_GUARD;
	if (data.propagate_maximum_size == in_propagate) {
		return;
	}
	data.propagate_maximum_size = in_propagate;
	update_maximum_size();
}

bool Control::is_propagating_maximum_size() {
	ERR_READ_THREAD_GUARD_V(false);
	return data.propagate_maximum_size;
}

void Control::_update_maximum_size() {
	if (!is_inside_stage()) {
		data.updating_last_maximum_size = false;
		return;
	}

	Size2 maxsize = get_combined_maximum_size();
	data.updating_last_maximum_size = false;

	if (maxsize != data.last_maximum_size) {
		data.last_maximum_size = maxsize;
		_size_changed();
		emit_signal(SCENE_NAME(maximum_size_changed));
	}
}

// Hands each child that follows this control the limit it now sits under.
void Control::_pass_maximum_size_to_children() {
	Size2 limit = data.propagate_maximum_size ? get_inner_combined_maximum_size().min(get_combined_maximum_size()) : Size2(-1, -1);
	limit = limit.maxf(-1.0f);
	for (Entity *child : iterate_children()) {
		Control *control = Object::cast_to<Control>(child);
		if (control && !control->is_set_as_top_level() && control->data.parent_maximum_size_cache != limit) {
			control->data.parent_maximum_size_cache = limit;
			control->update_maximum_size();
		}
	}
}

void Control::update_maximum_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage() || data.block_maximum_size_adjust) {
		return;
	}

	data.maximum_size_valid = false;
	_pass_maximum_size_to_children();

	if (!is_visible_in_stage()) {
		// A hidden control reports again once it is shown.
		data.last_maximum_size = Size2(-1, -1);
		return;
	}
	if (data.updating_last_maximum_size) {
		return;
	}
	data.updating_last_maximum_size = true;

	// Parents lay out from the minimum and desired sizes too, so those report again as well.
	if (!data.updating_last_minimum_size) {
		data.updating_last_minimum_size = true;
		member_callable(this, &Control::_update_minimum_size).call_deferred();
	}
	if (!data.updating_last_desired_size) {
		update_desired_size();
	}
	member_callable(this, &Control::_update_maximum_size).call_deferred();
}

void Control::set_block_maximum_size_adjust(bool in_block_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.block_maximum_size_adjust = in_block_arg;
}

void Control::set_custom_maximum_size(const Size2 &in_custom) {
	ERR_MAIN_THREAD_GUARD;
	if (in_custom == data.custom_maximum_size) {
		return;
	}

	if (!in_custom.is_finite()) {
		// Prevent infinite loop.
		return;
	}

	Size2 normalized = in_custom;
	if (normalized.x < 0) {
		normalized.x = -1;
	}
	if (normalized.y < 0) {
		normalized.y = -1;
	}

	data.custom_maximum_size = normalized;
	update_maximum_size();
	update_configuration_warnings();
}

Size2 Control::get_custom_maximum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return data.custom_maximum_size;
}

Size2 Control::get_maximum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	Vector2 ms = Vector2(-1, -1);
	ORBLIT_VIRTUAL_CALL(_get_maximum_size, ms);
	return ms;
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

	data.maximum_size_cache = limit;
	data.maximum_size_valid = true;
}

Size2 Control::get_combined_maximum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.maximum_size_valid) {
		_update_maximum_size_cache();
	}
	return data.maximum_size_cache;
}

Size2 Control::get_inner_combined_maximum_size() const {
	return get_combined_maximum_size();
}

void Control::set_parent_maximum_size_cache(const Size2 &in_parent_max) {
	const Size2 normalized = in_parent_max.maxf(-1.0f);
	if (data.parent_maximum_size_cache == normalized) {
		return;
	}
	data.parent_maximum_size_cache = normalized;
	update_maximum_size();
}

void Control::_update_minimum_size() {
	if (!is_inside_stage()) {
		data.updating_last_minimum_size = false;
		return;
	}

	Size2 minsize = get_combined_minimum_size();
	data.updating_last_minimum_size = false;

	if (minsize != data.last_minimum_size) {
		data.last_minimum_size = minsize;
		_size_changed();
		emit_signal(SCENE_NAME(minimum_size_changed));
	}
}

// Marks a cached size stale here and in every ancestor it can change. Both size caches share the walk,
// because they follow the same chain of containment.
void Control::_invalidate_upwards(bool Data::*valid) {
	for (Control *node = this; node && node->data.*valid; node = node->get_parent_control()) {
		node->data.*valid = false;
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
	if (!is_inside_stage() || data.block_minimum_size_adjust) {
		return;
	}
	_invalidate_upwards(&Data::minimum_size_valid);

	if (!is_visible_in_stage()) {
		// A hidden control reports again once it is shown.
		data.last_minimum_size = Size2(-1, -1);
	} else if (!data.updating_last_minimum_size) {
		data.updating_last_minimum_size = true;
		member_callable(this, &Control::_update_minimum_size).call_deferred();
	}
}

void Control::set_block_minimum_size_adjust(bool in_block_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.block_minimum_size_adjust = in_block_arg;
}

Size2 Control::get_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	Vector2 ms;
	ORBLIT_VIRTUAL_CALL(_get_minimum_size, ms);
	return ms;
}

void Control::set_custom_minimum_size(const Size2 &in_custom) {
	ERR_MAIN_THREAD_GUARD;
	if (in_custom == data.custom_minimum_size) {
		return;
	}

	if (!in_custom.is_finite()) {
		// Prevent infinite loop.
		return;
	}

	data.custom_minimum_size = in_custom;
	update_minimum_size();
	update_configuration_warnings();
}

Size2 Control::get_custom_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	return data.custom_minimum_size;
}

void Control::_update_desired_size_cache() const {
	Size2 desired_size = get_desired_size();

	data.desired_size_cache = desired_size;
	data.desired_size_valid = true;
}

void Control::_update_desired_size() {
	if (!is_inside_stage()) {
		data.updating_last_desired_size = false;
		return;
	}

	Size2 desired_size = get_desired_size();
	data.updating_last_desired_size = false;

	if (desired_size != data.last_desired_size) {
		data.last_desired_size = desired_size;
		grow_to_desired_size();
		emit_signal("_desired_size_changed");
	}
}

void Control::update_desired_size() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage()) {
		return;
	}
	_invalidate_upwards(&Data::desired_size_valid);

	if (!is_visible_in_stage()) {
		data.last_desired_size = Size2(-1, -1);
	} else if (!data.updating_last_desired_size) {
		data.updating_last_desired_size = true;
		member_callable(this, &Control::_update_desired_size).call_deferred();
	}
}

Size2 Control::get_bound_desired_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.desired_size_valid) {
		_update_desired_size_cache();
	}
	const Size2 at_least = data.desired_size_cache.max(get_combined_minimum_size());
	return capped(at_least, get_combined_maximum_size());
}

Size2 Control::get_desired_size() const {
	return Size2();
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
	if (data.expanded_by_desired_size || desired.x > get_size().x || desired.y > get_size().y) {
		set_size(desired);
		data.expanded_by_desired_size = true;
	}
}

bool Control::is_expanded_by_desired_size() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.expanded_by_desired_size;
}

void Control::add_child_notify(Entity *in_child) {
	CanvasItem::add_child_notify(in_child);

	Control *child_control = Object::cast_to<Control>(in_child);
	if (child_control && data.propagate_maximum_size) {
		child_control->set_parent_maximum_size_cache(get_inner_combined_maximum_size().min(get_combined_maximum_size()));
	}
}

void Control::remove_child_notify(Entity *in_child) {
	CanvasItem::remove_child_notify(in_child);

	Control *child_control = Object::cast_to<Control>(in_child);
	if (child_control) {
		child_control->set_parent_maximum_size_cache(Size2(-1, -1));
	}
}

bool Control::is_layout_pending() const {
	ERR_MAIN_THREAD_GUARD_V(false);
	return data.layout_pending || !is_inside_stage() || !is_visible_in_stage();
}

bool Control::is_layout_pending_in_tree() const {
	ERR_MAIN_THREAD_GUARD_V(false);
	const Control *current_node = this;
	while (current_node != nullptr) {
		if (current_node->is_layout_pending()) {
			return true;
		}
		current_node = current_node->get_parent_control();
	}
	return false;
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

Control *Control::get_layout_pending_control_in_tree() const {
	Control *current_node = const_cast<Control *>(this);
	while (current_node != nullptr) {
		if (current_node->is_layout_pending()) {
			return current_node;
		}
		current_node = current_node->get_parent_control();
	}
	return nullptr;
}

void Control::call_on_all_layout_pending_finished(const Callable &in_callable) {
	if (!is_inside_stage()) {
		Callable recheck(heap_new(LayoutRecheckCallable(get_instance_id(), in_callable)));
		connect(SCENE_NAME(stage_entered), recheck, CONNECT_ONE_SHOT);
		return;
	}

	if (!is_visible_in_stage()) {
		Callable recheck(heap_new(LayoutRecheckCallable(get_instance_id(), in_callable)));
		connect(SCENE_NAME(visibility_changed), recheck, CONNECT_ONE_SHOT);
		return;
	}

	Control *pending_control = get_layout_pending_control_in_tree();
	if (pending_control != nullptr) {
		Callable recheck(heap_new(LayoutRecheckCallable(get_instance_id(), in_callable)));
		pending_control->connect(CACHED_NAME("_layout_pending_finished"), recheck, CONNECT_ONE_SHOT);
	} else if (in_callable.is_valid()) {
		in_callable.call();
	}
#ifdef DEBUG_ENABLED
	else {
		PRINT_ERROR(vformat("Callable \"%s\" is invalid.", in_callable));
	}
#endif // DEBUG_ENABLED
}

void Control::_update_minimum_size_cache() const {
	Size2 minsize = get_minimum_size();
	minsize = minsize.max(data.custom_minimum_size);

	data.minimum_size_cache = minsize;
	data.minimum_size_valid = true;

	// Keep the desired size cache in sync so it will update if needed when the minimum size changes. This is needed for get_bound_desired_size to work correctly.
	data.desired_size_valid = false;
}

Size2 Control::get_combined_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	if (!data.minimum_size_valid) {
		_update_minimum_size_cache();
	}
	return data.minimum_size_cache;
}

Size2 Control::get_bound_minimum_size() const {
	ERR_READ_THREAD_GUARD_V(Size2());
	const Size2 minimum = get_combined_minimum_size();
	return capped(minimum, get_combined_maximum_size());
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

void Control::set_h_size_flags(BitField<SizeFlags> in_flags_arg) {
	ERR_MAIN_THREAD_GUARD;
	if ((int)data.h_size_flags == (int)in_flags_arg) {
		return;
	}
	data.h_size_flags = in_flags_arg;
	emit_signal(SCENE_NAME(size_flags_changed));
}

BitField<Control::SizeFlags> Control::get_h_size_flags() const {
	ERR_READ_THREAD_GUARD_V(SIZE_EXPAND_FILL);
	return data.h_size_flags;
}

void Control::set_v_size_flags(BitField<SizeFlags> in_flags_arg) {
	ERR_MAIN_THREAD_GUARD;
	if ((int)data.v_size_flags == (int)in_flags_arg) {
		return;
	}
	data.v_size_flags = in_flags_arg;
	emit_signal(SCENE_NAME(size_flags_changed));
}

BitField<Control::SizeFlags> Control::get_v_size_flags() const {
	ERR_READ_THREAD_GUARD_V(SIZE_EXPAND_FILL);
	return data.v_size_flags;
}

void Control::set_stretch_ratio(real_t in_ratio) {
	ERR_MAIN_THREAD_GUARD;
	if (data.expand == in_ratio) {
		return;
	}

	data.expand = in_ratio;
	emit_signal(SCENE_NAME(size_flags_changed));
}

real_t Control::get_stretch_ratio() const {
	ERR_READ_THREAD_GUARD_V(0);
	return data.expand;
}

// Offset transform.

void Control::set_offset_transform_enabled(bool in_enabled) {
	if (is_offset_transform_enabled() == in_enabled) {
		return;
	}

	if (in_enabled) {
		_ensure_allocated_offset_transform();
		data.offset_transform->enabled = true;
	} else {
		// Never deallocate to not lose previously set values
		data.offset_transform->enabled = false;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

bool Control::is_offset_transform_enabled() const {
	return data.offset_transform != nullptr && data.offset_transform->enabled;
}

void Control::set_offset_transform_position(const Vector2 &in_offset_arg) {
	if (get_offset_transform_position() == in_offset_arg) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->translation_absolute = in_offset_arg;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_offset_transform_position() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_TRANSLATION_ABSOLUTE;
	}

	return data.offset_transform->translation_absolute;
}

void Control::set_offset_transform_position_ratio(const Vector2 &in_offset_arg) {
	if (get_offset_transform_position_ratio() == in_offset_arg) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->translation_relative = in_offset_arg;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_offset_transform_position_ratio() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_TRANSLATION_RELATIVE;
	}

	return data.offset_transform->translation_relative;
}

void Control::set_offset_transform_scale(const Vector2 &in_scale) {
	if (get_offset_transform_scale() == in_scale) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->scale = in_scale;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_offset_transform_scale() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_SCALE;
	}

	return data.offset_transform->scale;
}

void Control::set_offset_transform_rotation(real_t in_rotation) {
	if (get_offset_transform_rotation() == in_rotation) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->rotation = in_rotation;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

real_t Control::get_offset_transform_rotation() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_ROTATION;
	}

	return data.offset_transform->rotation;
}

void Control::set_offset_transform_pivot(const Vector2 &in_pivot) {
	if (get_offset_transform_pivot() == in_pivot) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->pivot_absolute = in_pivot;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_offset_transform_pivot() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_PIVOT_ABSOLUTE;
	}

	return data.offset_transform->pivot_absolute;
}

void Control::set_offset_transform_pivot_ratio(const Vector2 &in_pivot) {
	if (get_offset_transform_pivot_ratio() == in_pivot) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->pivot_relative = in_pivot;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

Vector2 Control::get_offset_transform_pivot_ratio() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_PIVOT_RELATIVE;
	}

	return data.offset_transform->pivot_relative;
}

void Control::set_offset_transform_visual_only(bool in_enabled) {
	if (is_offset_transform_visual_only() == in_enabled) {
		return;
	}

	_ensure_allocated_offset_transform();
	data.offset_transform->visual_only = in_enabled;

	if (!data.offset_transform->enabled) {
		return;
	}

	queue_redraw();
	_notify_transform();
	queue_accessibility_update();
}

bool Control::is_offset_transform_visual_only() const {
	if (data.offset_transform == nullptr) {
		return Data::OffsetTransform::DEFAULT_VISUAL_ONLY;
	}

	return data.offset_transform->visual_only;
}

Transform2D Control::get_offset_transform() const {
	if (!is_offset_transform_enabled()) {
		return Transform2D();
	}
	const auto &offset = *data.offset_transform;
	const Vector2 move = offset.translation_absolute + offset.translation_relative * get_size();
	const Vector2 pivot = offset.pivot_absolute + offset.pivot_relative * get_size();

	Transform2D transform(offset.rotation, offset.scale, 0.0f, pivot + move);
	transform.translate_local(-pivot);
	return transform;
}

// Input events.

void Control::_call_gui_input(const Ref<InputEvent> &in_event) {
	if (in_event->get_device() != InputEvent::DEVICE_ID_INTERNAL) {
		emit_signal(SCENE_NAME(gui_input), in_event); // Signal should be first, so it's possible to override an event (and then accept it).
	}
	if (!is_inside_stage() || get_viewport()->is_input_handled()) {
		return; // Input was handled, abort.
	}

	if (in_event->get_device() != InputEvent::DEVICE_ID_INTERNAL) {
		ORBLIT_VIRTUAL_CALL(_gui_input, in_event);
	}
	if (!is_inside_stage() || get_viewport()->is_input_handled()) {
		return; // Input was handled, abort.
	}
	gui_input(in_event);
}

void Control::gui_input(const Ref<InputEvent> &in_event) {
}

void Control::accept_event() {
	ERR_MAIN_THREAD_GUARD;
	if (is_inside_stage()) {
		get_viewport()->_gui_accept_event();
	}
}

bool Control::has_point(const Point2 &in_point) const {
	ERR_READ_THREAD_GUARD_V(false);
	bool ret;
	if (ORBLIT_VIRTUAL_CALL(_has_point, in_point, ret)) {
		return ret;
	}
	return Rect2(Point2(), get_size()).has_point(in_point);
}

void Control::set_mouse_filter(MouseFilter in_filter) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX(in_filter, 3);

	if (data.mouse_filter == in_filter) {
		return;
	}

	data.mouse_filter = in_filter;
	notify_property_list_changed();
	update_configuration_warnings();

	if (get_viewport()) {
		get_viewport()->_gui_update_mouse_over();
	}
}

Control::MouseFilter Control::get_mouse_filter() const {
	ERR_READ_THREAD_GUARD_V(MOUSE_FILTER_IGNORE);
	return data.mouse_filter;
}

Control::MouseFilter Control::get_mouse_filter_with_override() const {
	ERR_READ_THREAD_GUARD_V(MOUSE_FILTER_IGNORE);
	if (!_is_mouse_filter_enabled()) {
		return MOUSE_FILTER_IGNORE;
	}
	return data.mouse_filter;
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

Control::MouseBehaviorRecursive Control::get_mouse_behavior_recursive() const {
	ERR_READ_THREAD_GUARD_V(MOUSE_BEHAVIOR_INHERITED);
	return data.mouse_behavior_recursive;
}

bool Control::_is_mouse_filter_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (data.mouse_behavior_recursive == MOUSE_BEHAVIOR_INHERITED) {
		if (data.parent_control) {
			return data.parent_mouse_behavior_recursive_enabled;
		}
		return true;
	}
	return data.mouse_behavior_recursive == MOUSE_BEHAVIOR_ENABLED;
}

void Control::_update_mouse_behavior_recursive() {
	if (data.mouse_behavior_recursive == MOUSE_BEHAVIOR_INHERITED) {
		if (data.parent_control) {
			_propagate_mouse_behavior_recursive_recursively(data.parent_control->_is_mouse_filter_enabled(), false);
		} else {
			_propagate_mouse_behavior_recursive_recursively(true, false);
		}
	} else {
		_propagate_mouse_behavior_recursive_recursively(data.mouse_behavior_recursive == MOUSE_BEHAVIOR_ENABLED, false);
	}
	if (get_viewport()) {
		get_viewport()->_gui_update_mouse_over();
	}
}

void Control::_propagate_mouse_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited) {
	if (in_skip_non_inherited && data.mouse_behavior_recursive != MOUSE_BEHAVIOR_INHERITED) {
		return;
	}

	data.parent_mouse_behavior_recursive_enabled = in_enabled;
	for (int i = 0; i < get_child_count(); i++) {
		Control *control = Object::cast_to<Control>(get_child(i));
		if (control) {
			control->_propagate_mouse_behavior_recursive_recursively(in_enabled, true);
		}
	}
}

void Control::set_force_pass_scroll_events(bool in_force_pass_scroll_events) {
	ERR_MAIN_THREAD_GUARD;
	data.force_pass_scroll_events = in_force_pass_scroll_events;
}

bool Control::is_force_pass_scroll_events() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.force_pass_scroll_events;
}

void Control::warp_mouse(const Point2 &in_position) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	get_viewport()->warp_mouse(get_global_transform_with_canvas().xform(in_position));
}

void Control::set_shortcut_context(const Entity *in_node_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (in_node_arg != nullptr) {
		data.shortcut_context = in_node_arg->get_instance_id();
	} else {
		data.shortcut_context = ObjectID();
	}
}

Entity *Control::get_shortcut_context() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	Object *ctx_obj = ObjectRegistry::get_instance(data.shortcut_context);
	Entity *ctx_node = Object::cast_to<Entity>(ctx_obj);

	return ctx_node;
}

bool Control::is_focus_owner_in_shortcut_context() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (data.shortcut_context == ObjectID()) {
		// No context, therefore global - always "in" context.
		return true;
	}

	const Entity *ctx_node = get_shortcut_context();
	const Control *vp_focus = (get_viewport() && get_viewport()->gui_shortcut_use_focus_owner()) ? get_viewport()->gui_get_focus_owner() : nullptr;

	// If the context is valid and the viewport focus is valid, check if the context is the focus or is a parent of it.
	return ctx_node && vp_focus && (ctx_node == vp_focus || ctx_node->is_ancestor_of(vp_focus));
}

// Drag and drop handling.

void Control::set_drag_forwarding(const Callable &in_drag, const Callable &in_can_drop, const Callable &in_drop) {
	ERR_MAIN_THREAD_GUARD;
	data.forward_drag = in_drag;
	data.forward_can_drop = in_can_drop;
	data.forward_drop = in_drop;
}

Variant Control::get_drag_data(const Point2 &in_point) {
	ERR_READ_THREAD_GUARD_V(Variant());
	Variant ret;
	if (data.forward_drag.is_valid()) {
		Variant p = in_point;
		const Variant *vp[1] = { &p };
		Callable::CallError ce;
		data.forward_drag.callp((const Variant **)vp, 1, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Error calling forwarded method from 'get_drag_data': " + Variant::get_callable_error_text(data.forward_drag, (const Variant **)vp, 1, ce) + ".");
		}
		return ret;
	}

	ORBLIT_VIRTUAL_CALL(_get_drag_data, in_point, ret);
	return ret;
}

bool Control::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (data.forward_can_drop.is_valid()) {
		Variant ret;
		Variant p = in_point;
		const Variant *vp[2] = { &p, &in_data_arg };
		Callable::CallError ce;
		data.forward_can_drop.callp((const Variant **)vp, 2, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Error calling forwarded method from 'can_drop_data': " + Variant::get_callable_error_text(data.forward_can_drop, (const Variant **)vp, 2, ce) + ".");
		}
		return ret;
	}

	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_can_drop_data, in_point, in_data_arg, ret);
	return ret;
}

void Control::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	ERR_READ_THREAD_GUARD;
	if (data.forward_drop.is_valid()) {
		Variant ret;
		Variant p = in_point;
		const Variant *vp[2] = { &p, &in_data_arg };
		Callable::CallError ce;
		data.forward_drop.callp((const Variant **)vp, 2, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_AFTER_ERROR_MSG("Error calling forwarded method from 'drop_data': " + Variant::get_callable_error_text(data.forward_drop, (const Variant **)vp, 2, ce) + ".");
		}
		return;
	}

	ORBLIT_VIRTUAL_CALL(_drop_data, in_point, in_data_arg);
}

void Control::force_drag(const Variant &in_data_arg, Control *in_control) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!is_inside_stage());
	RETURN_IF(in_data_arg.get_type() == Variant::NIL);

	Viewport *vp = get_viewport();

	vp->_gui_force_drag_start();
	vp->_gui_force_drag(this, in_data_arg, in_control);
}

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

String Control::get_accessibility_container_name(const Entity *in_node_arg) const {
	String ret;
	if (ORBLIT_VIRTUAL_CALL(_get_accessibility_container_name, in_node_arg, ret)) {
	} else if (data.parent_control) {
		ret = data.parent_control->get_accessibility_container_name(this);
	}
	return ret;
}

void Control::set_accessibility_name(const String &in_name_arg) {
	RETURN_IF_WRONG_THREAD
	if (data.accessibility_name != in_name_arg) {
		data.accessibility_name = in_name_arg;
		queue_accessibility_update();
		update_configuration_warnings();
	}
}

String Control::get_accessibility_name() const {
	return tr(data.accessibility_name);
}

void Control::set_accessibility_description(const String &in_description) {
	RETURN_IF_WRONG_THREAD
	if (data.accessibility_description != in_description) {
		data.accessibility_description = in_description;
		queue_accessibility_update();
	}
}

String Control::get_accessibility_description() const {
	return tr(data.accessibility_description);
}

void Control::set_accessibility_live(AccessibilitySystemEnums::AccessibilityLiveMode in_mode) {
	RETURN_IF_WRONG_THREAD
	if (data.accessibility_live != in_mode) {
		data.accessibility_live = in_mode;
		queue_accessibility_update();
	}
}

AccessibilitySystemEnums::AccessibilityLiveMode Control::get_accessibility_live() const {
	return data.accessibility_live;
}

void Control::set_accessibility_controls_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	if (data.accessibility_controls_nodes != in_node_path) {
		data.accessibility_controls_nodes = in_node_path;
		queue_accessibility_update();
	}
}

TypedArray<EntityPath> Control::get_accessibility_controls_nodes() const {
	return data.accessibility_controls_nodes;
}

void Control::set_accessibility_described_by_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	if (data.accessibility_described_by_nodes != in_node_path) {
		data.accessibility_described_by_nodes = in_node_path;
		queue_accessibility_update();
	}
}

TypedArray<EntityPath> Control::get_accessibility_described_by_nodes() const {
	return data.accessibility_described_by_nodes;
}

void Control::set_accessibility_labeled_by_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	if (data.accessibility_labeled_by_nodes != in_node_path) {
		data.accessibility_labeled_by_nodes = in_node_path;
		queue_accessibility_update();
	}
}

TypedArray<EntityPath> Control::get_accessibility_labeled_by_nodes() const {
	return data.accessibility_labeled_by_nodes;
}

void Control::set_accessibility_flow_to_nodes(const TypedArray<EntityPath> &in_node_path) {
	ERR_MAIN_THREAD_GUARD;
	if (data.accessibility_flow_to_nodes != in_node_path) {
		data.accessibility_flow_to_nodes = in_node_path;
		queue_accessibility_update();
	}
}

TypedArray<EntityPath> Control::get_accessibility_flow_to_nodes() const {
	return data.accessibility_flow_to_nodes;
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

// Focus.

void Control::set_focus_mode(FocusMode in_focus_mode) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_focus_mode, 4);

	if (is_inside_stage() && in_focus_mode == FOCUS_NONE && data.focus_mode != FOCUS_NONE && has_focus()) {
		release_focus();
	}

	if (data.focus_mode == in_focus_mode) {
		return;
	}
	data.focus_mode = in_focus_mode;
	queue_accessibility_update();
}

Control::FocusMode Control::get_focus_mode() const {
	ERR_READ_THREAD_GUARD_V(FOCUS_NONE);
	return data.focus_mode;
}

Control::FocusMode Control::get_focus_mode_with_override() const {
	ERR_READ_THREAD_GUARD_V(FOCUS_NONE);
	if (!_is_focus_mode_enabled()) {
		return FOCUS_NONE;
	}
	return data.focus_mode;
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

Control::FocusBehaviorRecursive Control::get_focus_behavior_recursive() const {
	ERR_READ_THREAD_GUARD_V(FOCUS_BEHAVIOR_INHERITED);
	return data.focus_behavior_recursive;
}

bool Control::_is_focusable() const {
	bool ac_enabled = is_inside_stage() && get_stage()->is_accessibility_enabled();
	return (is_visible_in_stage() && ((get_focus_mode_with_override() == FOCUS_ALL) || (get_focus_mode_with_override() == FOCUS_CLICK) || (ac_enabled && get_focus_mode_with_override() == FOCUS_ACCESSIBILITY)));
}

bool Control::_is_focus_mode_enabled() const {
	if (data.focus_behavior_recursive == FOCUS_BEHAVIOR_INHERITED) {
		if (data.parent_control) {
			return data.parent_focus_behavior_recursive_enabled;
		}
		return true;
	}
	return data.focus_behavior_recursive == FOCUS_BEHAVIOR_ENABLED;
}

void Control::_update_focus_behavior_recursive() {
	if (data.focus_behavior_recursive == FOCUS_BEHAVIOR_INHERITED) {
		Control *parent = get_parent_control();
		if (parent) {
			_propagate_focus_behavior_recursive_recursively(parent->_is_focus_mode_enabled(), false);
		} else {
			_propagate_focus_behavior_recursive_recursively(true, false);
		}
	} else {
		_propagate_focus_behavior_recursive_recursively(data.focus_behavior_recursive == FOCUS_BEHAVIOR_ENABLED, false);
	}
}

void Control::_propagate_focus_behavior_recursive_recursively(bool in_enabled, bool in_skip_non_inherited) {
	if (is_inside_stage() && (data.focus_behavior_recursive == FOCUS_BEHAVIOR_DISABLED || (data.focus_behavior_recursive == FOCUS_BEHAVIOR_INHERITED && !in_enabled)) && has_focus()) {
		release_focus();
	}

	if (in_skip_non_inherited && data.focus_behavior_recursive != FOCUS_BEHAVIOR_INHERITED) {
		return;
	}

	data.parent_focus_behavior_recursive_enabled = in_enabled;

	for (int i = 0; i < get_child_count(); i++) {
		Control *control = Object::cast_to<Control>(get_child(i));
		if (control) {
			control->_propagate_focus_behavior_recursive_recursively(in_enabled, true);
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

	if (get_focus_mode_with_override() == FOCUS_ACCESSIBILITY) {
		if (!get_stage()->is_accessibility_enabled()) {
			PRINT_WARNING("This control can grab focus only when screen reader is active. Use set_focus_mode() and set_focus_behavior_recursive() to allow a control to get focus. Use get_stage().is_accessibility_enabled() to check screen-reader state.");
			return;
		}
	}

	if (get_focus_mode_with_override() == FOCUS_NONE) {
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

	if (!has_focus()) {
		return;
	}

	get_viewport()->gui_release_focus();
}

void Control::play_theme_sound(const Ref<AudioStream> &in_stream) {
	ERR_MAIN_THREAD_GUARD;
	if (in_stream.is_null() || !get_stage()) {
		return;
	}

	// Ignore playback attempt if the sound has no length, so that empty AudioStream resources
	// can be used to disable sounds on specific controls using theme overrides.
	// Without this check, no sound would be played, but a
	// "Failed to instantiate playback." error would also be printed.
	bool sound_no_length = false;
	if (!Object::cast_to<AudioStreamRandomizer>(in_stream.ptr())) {
		// AudioStreamRandomizer has no length defined.
		sound_no_length = in_stream->get_length() == 0;
	}

	if (!sound_no_length) {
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

Control::CursorShape Control::get_default_cursor_shape() const {
	ERR_READ_THREAD_GUARD_V(CURSOR_ARROW);
	return data.default_cursor;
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

bool Control::is_visibility_clip_disabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.disable_visibility_clip;
}

void Control::set_clip_contents(bool in_clip) {
	ERR_MAIN_THREAD_GUARD;
	if (data.clip_contents == in_clip) {
		return;
	}
	data.clip_contents = in_clip;
	queue_redraw();
}

bool Control::is_clipping_contents() {
	ERR_READ_THREAD_GUARD_V(false);
	return data.clip_contents;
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
	data.theme_icon_cache.clear();
	data.theme_style_cache.clear();
	data.theme_font_cache.clear();
	data.theme_font_size_cache.clear();
	data.theme_color_cache.clear();
	data.theme_constant_cache.clear();
	data.theme_audio_cache.clear();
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

Ref<Theme> Control::get_theme() const {
	ERR_READ_THREAD_GUARD_V(Ref<Theme>());
	return data.theme;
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

StringName Control::get_theme_type_variation() const {
	ERR_READ_THREAD_GUARD_V(StringName());
	return data.theme_type_variation;
}

/// Theme property lookup.

Ref<Texture2D> Control::get_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Texture2D>());
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const Ref<Texture2D> *tex = data.theme_icon_override.getptr(in_name_arg);
		if (tex) {
			return *tex;
		}
	}

	if (data.theme_icon_cache.has(in_theme_type) && data.theme_icon_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_icon_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<Texture2D> icon = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_ICON, in_name_arg, theme_types);
	data.theme_icon_cache[in_theme_type][in_name_arg] = icon;
	return icon;
}

Ref<StyleBox> Control::get_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<StyleBox>());
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const Ref<StyleBox> *style = data.theme_style_override.getptr(in_name_arg);
		if (style) {
			return *style;
		}
	}

	if (data.theme_style_cache.has(in_theme_type) && data.theme_style_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_style_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<StyleBox> style = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_STYLEBOX, in_name_arg, theme_types);
	data.theme_style_cache[in_theme_type][in_name_arg] = style;
	return style;
}

Ref<Font> Control::get_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<Font>());
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const Ref<Font> *font = data.theme_font_override.getptr(in_name_arg);
		if (font) {
			return *font;
		}
	}

	if (data.theme_font_cache.has(in_theme_type) && data.theme_font_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_font_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<Font> font = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_FONT, in_name_arg, theme_types);
	data.theme_font_cache[in_theme_type][in_name_arg] = font;
	return font;
}

int Control::get_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const int *font_size = data.theme_font_size_override.getptr(in_name_arg);
		if (font_size && (*font_size) > 0) {
			return *font_size;
		}
	}

	if (data.theme_font_size_cache.has(in_theme_type) && data.theme_font_size_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_font_size_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	int font_size = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_FONT_SIZE, in_name_arg, theme_types);
	data.theme_font_size_cache[in_theme_type][in_name_arg] = font_size;
	return font_size;
}

Color Control::get_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Color());
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const Color *color = data.theme_color_override.getptr(in_name_arg);
		if (color) {
			return *color;
		}
	}

	if (data.theme_color_cache.has(in_theme_type) && data.theme_color_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_color_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Color color = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_COLOR, in_name_arg, theme_types);
	data.theme_color_cache[in_theme_type][in_name_arg] = color;
	return color;
}

int Control::get_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(0);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const int *constant = data.theme_constant_override.getptr(in_name_arg);
		if (constant) {
			return *constant;
		}
	}

	if (data.theme_constant_cache.has(in_theme_type) && data.theme_constant_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_constant_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	int constant = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_CONSTANT, in_name_arg, theme_types);
	data.theme_constant_cache[in_theme_type][in_name_arg] = constant;
	return constant;
}

Ref<AudioStream> Control::get_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(Ref<AudioStream>());
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		const Ref<AudioStream> *audio = data.theme_sound_override.getptr(in_name_arg);
		if (audio) {
			return *audio;
		}
	}

	if (data.theme_audio_cache.has(in_theme_type) && data.theme_audio_cache[in_theme_type].has(in_name_arg)) {
		return data.theme_audio_cache[in_theme_type][in_name_arg];
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	Ref<AudioStream> audio = data.theme_owner->get_theme_item_in_types(Theme::DATA_TYPE_SOUND, in_name_arg, theme_types);
	data.theme_audio_cache[in_theme_type][in_name_arg] = audio;
	return audio;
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

Variant Control::get_used_theme_item(const String &in_full_name, const StringName &in_theme_type) const {
	if (in_full_name.begins_with("theme_override_icons/")) {
		String name = in_full_name.substr(strlen("theme_override_icons/"));
		if (has_theme_icon(name)) { // Exclude cached and default ones.
			return get_theme_icon(name);
		}
	} else if (in_full_name.begins_with("theme_override_styles/")) {
		String name = in_full_name.substr(strlen("theme_override_styles/"));
		if (has_theme_stylebox(name)) {
			return get_theme_stylebox(name);
		}
	} else if (in_full_name.begins_with("theme_override_fonts/")) {
		String name = in_full_name.substr(strlen("theme_override_fonts/"));
		if (has_theme_font(name)) {
			return get_theme_font(name);
		}
	} else if (in_full_name.begins_with("theme_override_font_sizes/")) {
		String name = in_full_name.substr(strlen("theme_override_font_sizes/"));
		if (has_theme_font_size(name)) {
			return get_theme_font_size(name);
		}
	} else if (in_full_name.begins_with("theme_override_colors/")) {
		String name = in_full_name.substr(strlen("theme_override_colors/"));
		if (has_theme_color(name)) {
			return get_theme_color(name);
		}
	} else if (in_full_name.begins_with("theme_override_constants/")) {
		String name = in_full_name.substr(strlen("theme_override_constants/"));
		if (has_theme_constant(name)) {
			return get_theme_constant(name);
		}
	} else if (in_full_name.begins_with("theme_override_sounds/")) {
		String name = in_full_name.substr(strlen("theme_override_sounds/"));
		if (has_theme_sound(name)) {
			return get_theme_sound(name);
		}
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("The property %s is not a theme item.", in_full_name));
	}

	return Variant();
}

#ifdef TOOLS_ENABLED
Ref<Texture2D> Control::get_editor_theme_icon(const StringName &in_name_arg) const {
	return get_theme_icon(in_name_arg, CACHED_NAME("EditorIcons"));
}
#endif // TOOLS_ENABLED

bool Control::has_theme_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_icon_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_ICON, in_name_arg, theme_types);
}

bool Control::has_theme_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_stylebox_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_STYLEBOX, in_name_arg, theme_types);
}

bool Control::has_theme_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_font_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_FONT, in_name_arg, theme_types);
}

bool Control::has_theme_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_font_size_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_FONT_SIZE, in_name_arg, theme_types);
}

bool Control::has_theme_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_color_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_COLOR, in_name_arg, theme_types);
}

bool Control::has_theme_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_constant_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_CONSTANT, in_name_arg, theme_types);
}

bool Control::has_theme_sound(const StringName &in_name_arg, const StringName &in_theme_type) const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.initialized) {
		PRINT_WARNING_ONCE(vformat("Attempting to access theme items too early in %s; prefer NOTIFICATION_POSTINITIALIZE and NOTIFICATION_THEME_CHANGED", get_description()));
	}

	if (in_theme_type == StringName() || in_theme_type == get_class_name() || in_theme_type == data.theme_type_variation) {
		if (has_theme_sound_override(in_name_arg)) {
			return true;
		}
	}

	Vector<StringName> theme_types;
	data.theme_owner->get_theme_type_dependencies(this, in_theme_type, theme_types);
	return data.theme_owner->has_theme_item_in_types(Theme::DATA_TYPE_SOUND, in_name_arg, theme_types);
}

/// Local property overrides.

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
	_put_watched_override(data.theme_icon_override, in_name_arg, icon);
}

void Control::add_theme_style_override(const StringName &in_name_arg, RequiredParam<StyleBox> in_style) {
	ERR_MAIN_THREAD_GUARD;
	EXTRACT_PARAM_OR_FAIL(style, in_style);
	_put_watched_override(data.theme_style_override, in_name_arg, style);
}

void Control::add_theme_font_override(const StringName &in_name_arg, RequiredParam<Font> in_font) {
	ERR_MAIN_THREAD_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);
	_put_watched_override(data.theme_font_override, in_name_arg, font);
}

void Control::add_theme_font_size_override(const StringName &in_name_arg, int in_font_size) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_font_size_override[in_name_arg] = in_font_size;
	_notify_theme_override_changed();
}

void Control::add_theme_color_override(const StringName &in_name_arg, const Color &in_color) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_color_override[in_name_arg] = in_color;
	_notify_theme_override_changed();
}

void Control::add_theme_constant_override(const StringName &in_name_arg, int in_constant) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_constant_override[in_name_arg] = in_constant;
	_notify_theme_override_changed();
}

void Control::add_theme_sound_override(const StringName &in_name_arg, const Ref<AudioStream> &in_sound) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF(!in_sound.is_valid());
	_put_watched_override(data.theme_sound_override, in_name_arg, in_sound);
}

void Control::remove_theme_icon_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.theme_icon_override, in_name_arg);
}

void Control::remove_theme_style_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.theme_style_override, in_name_arg);
}

void Control::remove_theme_font_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.theme_font_override, in_name_arg);
}

void Control::remove_theme_font_size_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_font_size_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_color_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_color_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_constant_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.theme_constant_override.erase(in_name_arg);
	_notify_theme_override_changed();
}

void Control::remove_theme_sound_override(const StringName &in_name_arg) {
	ERR_MAIN_THREAD_GUARD;
	_erase_watched_override(data.theme_sound_override, in_name_arg);
}

bool Control::has_theme_icon_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<Texture2D> *tex = data.theme_icon_override.getptr(in_name_arg);
	return tex != nullptr;
}

bool Control::has_theme_stylebox_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<StyleBox> *style = data.theme_style_override.getptr(in_name_arg);
	return style != nullptr;
}

bool Control::has_theme_font_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<Font> *font = data.theme_font_override.getptr(in_name_arg);
	return font != nullptr;
}

bool Control::has_theme_font_size_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const int *font_size = data.theme_font_size_override.getptr(in_name_arg);
	return font_size != nullptr;
}

bool Control::has_theme_color_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Color *color = data.theme_color_override.getptr(in_name_arg);
	return color != nullptr;
}

bool Control::has_theme_constant_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const int *constant = data.theme_constant_override.getptr(in_name_arg);
	return constant != nullptr;
}

bool Control::has_theme_sound_override(const StringName &in_name_arg) const {
	ERR_READ_THREAD_GUARD_V(false);
	const Ref<AudioStream> *audio = data.theme_sound_override.getptr(in_name_arg);
	return audio != nullptr;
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

Control::LayoutDirection Control::get_layout_direction() const {
	ERR_READ_THREAD_GUARD_V(LAYOUT_DIRECTION_INHERITED);
	return data.layout_dir;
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

bool Control::is_localizing_numeral_system() const {
	ERR_READ_THREAD_GUARD_V(false);
	return data.localize_numeral_system;
}

void Control::set_tooltip_auto_translate_mode(AutoTranslateMode in_mode) {
	ERR_MAIN_THREAD_GUARD;
	data.tooltip_auto_translate_mode = in_mode;
}

Entity::AutoTranslateMode Control::get_tooltip_auto_translate_mode() const {
	ERR_READ_THREAD_GUARD_V(AUTO_TRANSLATE_MODE_INHERIT);
	return data.tooltip_auto_translate_mode;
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

String Control::get_tooltip_text() const {
	ERR_READ_THREAD_GUARD_V(String());
	return data.tooltip;
}

void Control::set_translation_context(const StringName &in_context_arg) {
	ERR_MAIN_THREAD_GUARD;
	data.translation_context = in_context_arg;
}

StringName Control::get_translation_context() const {
	ERR_READ_THREAD_GUARD_V(StringName());
	return data.translation_context;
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
	if (data.offset_transform != nullptr) {
		return;
	}

	data.offset_transform = heap_new(Data::OffsetTransform);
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
			saving = in_notification == NOTIFICATION_EDITOR_PRE_SAVE;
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
	unwatch_all(data.theme_icon_override, on_changed);
	unwatch_all(data.theme_style_override, on_changed);
	unwatch_all(data.theme_font_override, on_changed);
	unwatch_all(data.theme_sound_override, on_changed);
}
