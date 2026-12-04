/**************************************************************************/
/*  container.cpp                                                         */

#include "container.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/display/accessibility_system.h"

namespace container_parts {

// The length of a child along one axis inside a slot. The child aims for its
// desired length but never passes the slot, and stays between its minimum and
// its maximum. A negative maximum means there is none. The minimum wins over
// the slot, so a child larger than its slot overflows it.
float fitted_length(real_t in_min, real_t in_desired, real_t in_slot, real_t in_max) {
	float length = in_min;
	length = MAX(MIN(in_desired, in_slot), length);
	if (in_max >= 0) {
		length = MIN(length, in_max);
	}
	return length;
}

// Where a child that does not fill its slot starts, counted from the start of
// the slot. A mirrored axis flips begin and end, which right to left layouts
// do on the horizontal axis.
real_t aligned_offset(BitField<Control::SizeFlags> in_flags, real_t in_slot, float in_length, bool in_mirrored) {
	if (in_flags.has_flag(Control::SIZE_SHRINK_END)) {
		return in_mirrored ? 0 : (in_slot - in_length);
	}
	if (in_flags.has_flag(Control::SIZE_SHRINK_CENTER)) {
		return Math::floor((in_slot - in_length) / 2);
	}
	return in_mirrored ? (in_slot - in_length) : 0;
}

Vector<int> all_size_flags() {
	Vector<int> flags;
	flags.append(Control::SIZE_FILL);
	flags.append(Control::SIZE_EXPAND);
	flags.append(Control::SIZE_SHRINK_BEGIN);
	flags.append(Control::SIZE_SHRINK_CENTER);
	flags.append(Control::SIZE_SHRINK_END);
	flags.append(Control::SIZE_MAXIMIZE);
	return flags;
}

} //namespace container_parts

void Container::on_child_layout_changed() {
	update_minimum_size();
	queue_sort();
}

void Container::on_child_desired_size_changed() {
	update_desired_size();
	queue_sort();
}

// The signals of a child that change how it is laid out. The desired size
// signal is separate because it leaves the minimum size alone.
void Container::connect_child_signals(Control &in_child) {
	const StringName layout_signals[] = {
		SCENE_NAME(size_flags_changed),
		SCENE_NAME(minimum_size_changed),
		SCENE_NAME(maximum_size_changed),
		SCENE_NAME(visibility_changed),
	};
	for (const StringName &signal : layout_signals) {
		in_child.connect(signal, member_callable(this, &Container::on_child_layout_changed));
	}
	in_child.connect("_desired_size_changed", member_callable(this, &Container::on_child_desired_size_changed));
}

void Container::disconnect_child_signals(Control &in_child) {
	const StringName layout_signals[] = {
		SCENE_NAME(size_flags_changed),
		SCENE_NAME(minimum_size_changed),
		SCENE_NAME(maximum_size_changed),
		SCENE_NAME(visibility_changed),
	};
	for (const StringName &signal : layout_signals) {
		in_child.disconnect(signal, member_callable(this, &Container::on_child_layout_changed));
	}
	in_child.disconnect("_desired_size_changed", member_callable(this, &Container::on_child_desired_size_changed));
}

void Container::add_child_notify(Entity *in_child) {
	Control::add_child_notify(in_child);

	Control *control = Object::cast_to<Control>(in_child);
	if (!control) {
		return;
	}

	connect_child_signals(*control);
	update_minimum_size();
	queue_sort();
}

void Container::move_child_notify(Entity *in_child) {
	Control::move_child_notify(in_child);

	// Only controls take part in the layout, so moving anything else changes nothing.
	if (Object::cast_to<Control>(in_child)) {
		update_minimum_size();
		queue_sort();
	}
}

void Container::remove_child_notify(Entity *in_child) {
	Control::remove_child_notify(in_child);

	Control *control = Object::cast_to<Control>(in_child);
	if (!control) {
		return;
	}

	disconnect_child_signals(*control);
	update_minimum_size();
	queue_sort();
}

LocalVector<Control *> Container::get_sortable_children(SortableVisibilityMode in_visibility_mode) const {
	LocalVector<Control *> children;
	children.reserve(get_child_count());
	for (Entity *child : iterate_children()) {
		Control *control = as_sortable_control(child, in_visibility_mode);
		if (control) {
			children.push_back(control);
		}
	}
	return children;
}

real_t Container::get_claimed_extent(const Control &in_child, const Size2 &in_measured, int in_axis) {
	const BitField<SizeFlags> flags = in_axis == Vector2::AXIS_X ? in_child.get_h_size_flags() : in_child.get_v_size_flags();
	const real_t custom_maximum = in_child.get_custom_maximum_size()[in_axis];
	return flags.has_flag(SIZE_MAXIMIZE) && custom_maximum >= 0 ? custom_maximum : in_measured[in_axis];
}

Size2 Container::_get_minimum_size() const {
	Size2 min_size;
	for (Control *child : get_sortable_children(SortableVisibilityMode::VISIBLE)) {
		const Size2 measured = child->get_bound_minimum_size();
		min_size.x = MAX(min_size.x, get_claimed_extent(*child, measured, Vector2::AXIS_X));
		min_size.y = MAX(min_size.y, get_claimed_extent(*child, measured, Vector2::AXIS_Y));
	}
	return min_size;
}

void Container::sort_children_now() {
	// A container that left the stage has nothing to place. It queues a new
	// sort when it comes back.
	if (!is_inside_stage()) {
		pending_sort = false;
		return;
	}

	update_minimum_size();

	notification(NOTIFICATION_PRE_SORT_CHILDREN);
	emit_signal(SCENE_NAME(pre_sort_children));

	notification(NOTIFICATION_SORT_CHILDREN);
	emit_signal(SCENE_NAME(sort_children));
	pending_sort = false;
	layout_pending_finish();
}

void Container::fit_child_in_rect(RequiredParam<Control> in_child, const Rect2 &in_rect_arg) {
	using namespace container_parts;

	EXTRACT_PARAM_OR_FAIL(child, in_child);
	RETURN_IF(child->get_parent() != this);

	const Size2 min_size = child->get_combined_minimum_size();
	const Size2 desired_size = child->get_bound_desired_size();
	const Size2 max_size = child->get_combined_maximum_size();
	const BitField<SizeFlags> h_flags = child->get_h_size_flags();
	const BitField<SizeFlags> v_flags = child->get_v_size_flags();
	Rect2 rect = in_rect_arg;

	// A child that fills takes the whole slot on that axis. The others pick
	// their own length and an edge of the slot.
	if (!h_flags.has_flag(SIZE_FILL)) {
		const float width = fitted_length(min_size.width, desired_size.width, rect.size.width, max_size.width);
		rect.size.x = width;
		rect.position.x += aligned_offset(h_flags, in_rect_arg.size.width, width, is_layout_rtl());
	}
	if (!v_flags.has_flag(SIZE_FILL)) {
		const float height = fitted_length(min_size.height, desired_size.height, rect.size.height, max_size.height);
		rect.size.y = height;
		rect.position.y += aligned_offset(v_flags, in_rect_arg.size.height, height, false);
	}

	// The layout owns the transform of its children.
	child->set_rect(rect);
	child->set_rotation(0);
	child->set_scale(Vector2(1, 1));
}

void Container::queue_sort() {
	if (!is_inside_stage() || pending_sort) {
		return;
	}

	layout_pending_start();
	member_callable(this, &Container::sort_children_now).call_deferred();
	pending_sort = true;
}

Control *Container::as_sortable_control(Entity *in_node_arg, SortableVisibilityMode in_visibility_mode) const {
	Control *control = Object::cast_to<Control>(in_node_arg);
	if (!control || control->is_set_as_top_level()) {
		return nullptr;
	}

	switch (in_visibility_mode) {
		case SortableVisibilityMode::VISIBLE:
			return control->is_visible() ? control : nullptr;
		case SortableVisibilityMode::VISIBLE_IN_TREE:
			return control->is_visible_in_stage() ? control : nullptr;
		case SortableVisibilityMode::IGNORE:
			return control;
	}
	return control;
}

Vector<int> Container::get_allowed_size_flags_horizontal() const {
	Vector<int> flags;
	if (ORBLIT_VIRTUAL_CALL(_get_allowed_size_flags_horizontal, flags)) {
		return flags;
	}
	return container_parts::all_size_flags();
}

Vector<int> Container::get_allowed_size_flags_vertical() const {
	Vector<int> flags;
	if (ORBLIT_VIRTUAL_CALL(_get_allowed_size_flags_vertical, flags)) {
		return flags;
	}
	return container_parts::all_size_flags();
}

void Container::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			const AccessibilitySystemEnums::AccessibilityRole role = accessibility_region ? AccessibilitySystemEnums::AccessibilityRole::ROLE_REGION : AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER;
			AccessibilitySystem::get_singleton()->update_set_role(element, role);
		} break;

		case NOTIFICATION_RESIZED:
		case NOTIFICATION_THEME_CHANGED: {
			queue_sort();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible_in_stage()) {
				queue_sort();
			}
		} break;
	}
}

void Container::set_accessibility_region(bool in_region_arg) {
	ERR_MAIN_THREAD_GUARD;
	if (accessibility_region == in_region_arg) {
		return;
	}

	accessibility_region = in_region_arg;
	queue_accessibility_update();
}

bool Container::is_accessibility_region() const {
	return accessibility_region;
}

PackedStringArray Container::get_configuration_warnings() const {
	PackedStringArray warnings = Control::get_configuration_warnings();

	if (get_class() == "Container" && get_script().is_null()) {
		warnings.push_back(RTR("A plain Container does nothing on its own, because it has no rule for placing its children.\nAttach a script that places them, or use a Control node if you do not need one."));
	}

	return warnings;
}

void Container::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("queue_sort"), &Container::queue_sort);
	ClassRegistry::bind_method(D_METHOD("fit_child_in_rect", "child", "rect"), &Container::fit_child_in_rect);
	ClassRegistry::bind_method(D_METHOD("set_accessibility_region", "region"), &Container::set_accessibility_region);
	ClassRegistry::bind_method(D_METHOD("is_accessibility_region"), &Container::is_accessibility_region);

	ORBLIT_VIRTUAL_BIND(_get_allowed_size_flags_horizontal);
	ORBLIT_VIRTUAL_BIND(_get_allowed_size_flags_vertical);

	BIND_CONSTANT(NOTIFICATION_PRE_SORT_CHILDREN);
	BIND_CONSTANT(NOTIFICATION_SORT_CHILDREN);

	ADD_SIGNAL(MethodInfo("pre_sort_children"));
	ADD_SIGNAL(MethodInfo("sort_children"));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "accessibility_region"), "set_accessibility_region", "is_accessibility_region");
}

Container::Container() {
	// Containers pass mouse events on, because the controls inside them are the ones to act on a click.
	set_mouse_filter(MOUSE_FILTER_PASS);
	// Containers keep their children inside their own maximum size.
	set_propagate_maximum_size(true);
}
