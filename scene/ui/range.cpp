/**************************************************************************/
/*  range.cpp                                                             */

#include "range.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/display/accessibility_system.h"

#include <plugins/misc/r128.h>

double Range::_snapped_r128(double in_value, double in_step_arg) {
	if (in_step_arg == 0.0) {
		return in_value;
	}
	if (in_value > (1e18 * in_step_arg) || in_value < -(1e18 * in_step_arg)) {
		// If the value goes outside of the range R128 supports, fallback to normal snapping.
		return Math::snapped(in_value, in_step_arg);
	}
	// Rescale values to better utilize R128's range before snapping.
	// R128 is fixed-precision with 64 bits after the decimal point, but double already uses 53 of those,
	// so a step size finer than 2^-11 will lose precision, and in practice even 1e-3 can be problematic.
	// By rescaling the value and step, we can shift precision into the higher bits (effectively turning R128 into a makeshift float).
	const int decimals = MIN(18, 14 - Math::floor(std::log10(MAX(Math::abs(in_value), in_step_arg))));
	const double scale = Math::pow(10.0, decimals);
	in_value *= scale;
	in_step_arg *= scale;
	// All these lines are the equivalent of: in_value = Math::floor(in_value / in_step_arg + 0.5) * in_step_arg;
	// Convert to String to force rounding to a decimal value (not a binary one).
	String step_str = String::num(in_step_arg);
	String value_str = String::num(in_value);
	R128 step_r128;
	R128 value_r128;
	const R128 half_r128 = R128(0.5);
	r128FromString(&step_r128, step_str.ascii().get_data(), nullptr);
	r128FromString(&value_r128, value_str.ascii().get_data(), nullptr);
	r128Div(&value_r128, &value_r128, &step_r128);
	r128Add(&value_r128, &value_r128, &half_r128);
	r128Floor(&value_r128, &value_r128);
	r128Mul(&value_r128, &value_r128, &step_r128);
	// Unscale in double. R128 is fixed point, so dividing there drops the low digits of a small value.
	in_value = (double)value_r128;
	return decimals >= 0 ? in_value / scale : in_value * Math::pow(10.0, -decimals);
}

PackedStringArray Range::get_configuration_warnings() const {
	PackedStringArray warnings = Control::get_configuration_warnings();

	if (shared->exp_ratio && shared->min < 0) {
		warnings.push_back(RTR("If \"Exp Edit\" is enabled, \"Min Value\" must be greater or equal to 0."));
	}

	return warnings;
}

void Range::_value_changed(double in_value) {
	ORBLIT_VIRTUAL_CALL(_value_changed, in_value);
}

void Range::_value_changed_notify() {
	_value_changed(shared->val);
	emit_signal(SCENE_NAME(value_changed), shared->val);
	queue_accessibility_update();
	queue_redraw();
}

void Range::_accessibility_action_inc(const Variant &in_data_arg) {
	double step = ((shared->step > 0) ? shared->step : 1);
	set_value(shared->val + step);
}

void Range::_accessibility_action_dec(const Variant &in_data_arg) {
	double step = ((shared->step > 0) ? shared->step : 1);
	set_value(shared->val - step);
}

void Range::_accessibility_action_set_value(const Variant &in_data_arg) {
	double new_val = in_data_arg;
	set_value(new_val);
}

void Range::_notification(int in_what) {
	ERR_MAIN_THREAD_GUARD;
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_SPIN_BUTTON);
			AccessibilitySystem::get_singleton()->update_set_num_value(ae, shared->val);
			AccessibilitySystem::get_singleton()->update_set_num_range(ae, shared->min, shared->max);
			if (shared->step > 0) {
				AccessibilitySystem::get_singleton()->update_set_num_step(ae, shared->step);
			} else {
				AccessibilitySystem::get_singleton()->update_set_num_step(ae, 1);
			}
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_DECREMENT, member_callable(this, &Range::_accessibility_action_dec));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_INCREMENT, member_callable(this, &Range::_accessibility_action_inc));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, member_callable(this, &Range::_accessibility_action_set_value));
		} break;
	}
}

void Range::Shared::emit_value_changed() {
	for (Range *E : owners) {
		Range *r = E;
		if (!r->is_inside_stage()) {
			continue;
		}
		r->_value_changed_notify();
	}
}

void Range::_changed_notify() {
	emit_signal(CoreStringName(changed));
	queue_redraw();
}

void Range::Shared::emit_changed() {
	for (Range *E : owners) {
		Range *r = E;
		if (!r->is_inside_stage()) {
			continue;
		}
		r->_changed_notify();
	}
}

void Range::Shared::redraw_owners() {
	for (Range *E : owners) {
		Range *r = E;
		if (!r->is_inside_stage()) {
			continue;
		}

		r->_value_changed(val);
		r->queue_accessibility_update();
		r->queue_redraw();
	}
}

void Range::set_value(double in_val) {
	_set_value(in_val, shared->step);
}

void Range::_set_value(double in_val, double in_step_arg) {
	double prev_val = shared->val;
	shared->val = _calc_value(in_val, in_step_arg);

	if (shared->val != prev_val && !(Math::is_nan(shared->val) && Math::is_nan(prev_val))) {
		shared->emit_value_changed();
	}
	queue_accessibility_update();
}

void Range::_set_value_no_signal(double in_val) {
	shared->val = _calc_value(in_val, shared->step);
}

double Range::_calc_value(double in_val, double in_step_arg) const {
	if (Math::is_nan(in_val)) {
		return in_val;
	}

	if (in_step_arg > 0) {
		if (Math::abs(shared->min) > in_step_arg * 1e14) {
			// Min is too big to use for snapping offset, so snap without it.
			in_val = _snapped_r128(in_val, in_step_arg);
		} else {
			// Subtract min to support cases like min = 0.1, step = 0.2, snaps to 0.1, 0.3, 0.5, etc.
			in_val = _snapped_r128(in_val - shared->min, in_step_arg) + shared->min;
		}
	}

	if (_rounded_values) {
		in_val = Math::round(in_val);
	}

	if (!shared->allow_greater && in_val > shared->max - shared->page) {
		in_val = shared->max - shared->page;
	}

	if (!shared->allow_lesser && in_val < shared->min) {
		in_val = shared->min;
	}
	return in_val;
}

void Range::set_value_no_signal(double in_val) {
	double prev_val = shared->val;
	_set_value_no_signal(in_val);

	if (shared->val != prev_val) {
		shared->redraw_owners();
	}
}

void Range::set_min(double in_min) {
	if (shared->min == in_min) {
		return;
	}

	shared->min = in_min;
	shared->max = MAX(shared->max, shared->min);
	shared->page = CLAMP(shared->page, 0, shared->max - shared->min);
	// A step of 0 clamps without snapping. A scene sets the bounds before the
	// step, and snapping to the default step would move the saved value.
	_set_value(shared->val, 0);

	shared->emit_changed();

	update_configuration_warnings();

	queue_accessibility_update();
}

void Range::set_max(double in_max) {
	double max_validated = MAX(in_max, shared->min);
	if (shared->max == max_validated) {
		return;
	}

	shared->max = max_validated;
	shared->page = CLAMP(shared->page, 0, shared->max - shared->min);
	// A step of 0 clamps without snapping. A scene sets the bounds before the
	// step, and snapping to the default step would move the saved value.
	_set_value(shared->val, 0);

	shared->emit_changed();

	queue_accessibility_update();
}

void Range::set_step(double in_step_arg) {
	if (shared->step == in_step_arg) {
		return;
	}

	shared->step = in_step_arg;
	shared->emit_changed();

	queue_accessibility_update();
}

void Range::set_page(double in_page) {
	double page_validated = CLAMP(in_page, 0, shared->max - shared->min);
	if (shared->page == page_validated) {
		return;
	}

	shared->page = page_validated;
	// A step of 0 clamps without snapping. A scene sets the bounds before the
	// step, and snapping to the default step would move the saved value.
	_set_value(shared->val, 0);

	shared->emit_changed();

	queue_accessibility_update();
}

double Range::get_value() const {
	return shared->val;
}

double Range::get_min() const {
	return shared->min;
}

double Range::get_max() const {
	return shared->max;
}

double Range::get_step() const {
	return shared->step;
}

double Range::get_page() const {
	return shared->page;
}

void Range::set_as_ratio(double in_value) {
	double v;

	if (shared->exp_ratio && get_min() >= 0) {
		const double shift = _get_exp_ratio_shift();
		const double exp_min = Math::log2(get_min() + shift);
		const double exp_max = Math::log2(get_max() + shift);
		v = Math::pow(2.0, exp_min + (exp_max - exp_min) * in_value) - shift;
	} else {
		double percent = (get_max() - get_min()) * in_value;
		if (get_step() > 0) {
			double steps = std::round(percent / get_step());
			v = steps * get_step() + get_min();
		} else {
			v = percent + get_min();
		}
	}
	v = CLAMP(v, get_min(), get_max());
	set_value(v);
}

double Range::get_as_ratio() const {
	return CLAMP(_get_as_ratio_unclamped(), 0, 1);
}

double Range::_get_as_ratio_unclamped() const {
	if (Math::is_equal_approx(get_max(), get_min())) {
		// Avoid division by zero.
		return 1.0;
	}

	const double shift = _get_exp_ratio_shift();
	if (shared->exp_ratio && get_min() >= 0 && get_value() + shift > 0) {
		const double exp_min = Math::log2(get_min() + shift);
		const double exp_max = Math::log2(get_max() + shift);
		return (Math::log2(get_value() + shift) - exp_min) / (exp_max - exp_min);
	}
	return (get_value() - get_min()) / (get_max() - get_min());
}

double Range::_get_exp_ratio_shift() const {
	// A zero minimum has no logarithm, so the curve starts at one and the shift is taken back out.
	return get_min() == 0 ? 1.0 : 0.0;
}

void Range::_share(Entity *in_range_arg) {
	Range *r = Object::cast_to<Range>(in_range_arg);
	RETURN_IF_NULL(r);
	share(r);
}

void Range::share(Range *in_range_arg) {
	RETURN_IF_NULL(in_range_arg);

	in_range_arg->_ref_shared(shared);
	in_range_arg->_changed_notify();
	in_range_arg->_value_changed_notify();
}

void Range::unshare() {
	Shared *nshared = heap_new(Shared);
	nshared->min = shared->min;
	nshared->max = shared->max;
	nshared->val = shared->val;
	nshared->step = shared->step;
	nshared->page = shared->page;
	nshared->exp_ratio = shared->exp_ratio;
	nshared->allow_greater = shared->allow_greater;
	nshared->allow_lesser = shared->allow_lesser;
	_unref_shared();
	_ref_shared(nshared);
	queue_accessibility_update();
}

void Range::_ref_shared(Shared *in_shared) {
	if (shared && in_shared == shared) {
		return;
	}

	_unref_shared();
	shared = in_shared;
	shared->owners.insert(this);
}

void Range::_unref_shared() {
	if (shared) {
		shared->owners.erase(this);
		if (shared->owners.is_empty()) {
			heap_delete(shared);
			shared = nullptr;
		}
	}
}

void Range::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_value"), &Range::get_value);
	ClassRegistry::bind_method(D_METHOD("get_min"), &Range::get_min);
	ClassRegistry::bind_method(D_METHOD("get_max"), &Range::get_max);
	ClassRegistry::bind_method(D_METHOD("get_step"), &Range::get_step);
	ClassRegistry::bind_method(D_METHOD("get_page"), &Range::get_page);
	ClassRegistry::bind_method(D_METHOD("get_as_ratio"), &Range::get_as_ratio);
	ClassRegistry::bind_method(D_METHOD("set_value", "value"), &Range::set_value);
	ClassRegistry::bind_method(D_METHOD("set_value_no_signal", "value"), &Range::set_value_no_signal);
	ClassRegistry::bind_method(D_METHOD("set_min", "minimum"), &Range::set_min);
	ClassRegistry::bind_method(D_METHOD("set_max", "maximum"), &Range::set_max);
	ClassRegistry::bind_method(D_METHOD("set_step", "step"), &Range::set_step);
	ClassRegistry::bind_method(D_METHOD("set_page", "pagesize"), &Range::set_page);
	ClassRegistry::bind_method(D_METHOD("set_as_ratio", "value"), &Range::set_as_ratio);
	ClassRegistry::bind_method(D_METHOD("set_use_rounded_values", "enabled"), &Range::set_use_rounded_values);
	ClassRegistry::bind_method(D_METHOD("is_using_rounded_values"), &Range::is_using_rounded_values);
	ClassRegistry::bind_method(D_METHOD("set_exp_ratio", "enabled"), &Range::set_exp_ratio);
	ClassRegistry::bind_method(D_METHOD("is_ratio_exp"), &Range::is_ratio_exp);
	ClassRegistry::bind_method(D_METHOD("set_allow_greater", "allow"), &Range::set_allow_greater);
	ClassRegistry::bind_method(D_METHOD("is_greater_allowed"), &Range::is_greater_allowed);
	ClassRegistry::bind_method(D_METHOD("set_allow_lesser", "allow"), &Range::set_allow_lesser);
	ClassRegistry::bind_method(D_METHOD("is_lesser_allowed"), &Range::is_lesser_allowed);

	ClassRegistry::bind_method(D_METHOD("share", "with"), &Range::_share);
	ClassRegistry::bind_method(D_METHOD("unshare"), &Range::unshare);

	ADD_SIGNAL(MethodInfo("value_changed", PropertyInfo(Variant::FLOAT, "value")));
	ADD_SIGNAL(MethodInfo("changed"));

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value"), "set_min", "get_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value"), "set_max", "get_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "step"), "set_step", "get_step");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "page"), "set_page", "get_page");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "value"), "set_value", "get_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ratio", PROPERTY_HINT_RANGE, "0,1,0.01", PROPERTY_USAGE_NONE), "set_as_ratio", "get_as_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "exp_edit"), "set_exp_ratio", "is_ratio_exp");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rounded"), "set_use_rounded_values", "is_using_rounded_values");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_greater"), "set_allow_greater", "is_greater_allowed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_lesser"), "set_allow_lesser", "is_lesser_allowed");

	ORBLIT_VIRTUAL_BIND(_value_changed, "new_value");

	ADD_LINKED_PROPERTY("min_value", "value");
	ADD_LINKED_PROPERTY("min_value", "max_value");
	ADD_LINKED_PROPERTY("min_value", "page");
	ADD_LINKED_PROPERTY("max_value", "value");
	ADD_LINKED_PROPERTY("max_value", "page");
}

void Range::set_use_rounded_values(bool in_enable) {
	_rounded_values = in_enable;
}

bool Range::is_using_rounded_values() const {
	return _rounded_values;
}

void Range::set_exp_ratio(bool in_enable) {
	if (shared->exp_ratio == in_enable) {
		return;
	}

	shared->exp_ratio = in_enable;
	shared->redraw_owners();

	update_configuration_warnings();
}

bool Range::is_ratio_exp() const {
	return shared->exp_ratio;
}

void Range::set_allow_greater(bool in_allow) {
	shared->allow_greater = in_allow;
}

bool Range::is_greater_allowed() const {
	return shared->allow_greater;
}

void Range::set_allow_lesser(bool in_allow) {
	shared->allow_lesser = in_allow;
}

bool Range::is_lesser_allowed() const {
	return shared->allow_lesser;
}

Range::Range() {
	shared = heap_new(Shared);
	shared->owners.insert(this);
}

Range::~Range() {
	_unref_shared();
}
