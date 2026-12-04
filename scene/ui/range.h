/**************************************************************************/
/*  range.h                                                               */

#pragma once

#include "scene/ui/control.h"

class Range : public Control {
	ORBLIT_CLASS(Range, Control);

	struct Shared {
		double val = 0.0;
		double min = 0.0;
		double max = 100.0;
		double step = 1.0;
		double page = 0.0;
		bool exp_ratio = false;
		bool allow_greater = false;
		bool allow_lesser = false;
		HashSet<Range *> owners;
		void emit_value_changed();
		void emit_changed();
		void redraw_owners();
	};

	Shared *shared = nullptr;

	void _ref_shared(Shared *in_shared);
	void _unref_shared();

	void _share(Entity *in_range_arg);

	void _value_changed_notify();
	void _changed_notify();
	void _set_value(double in_val, double in_step_arg);
	void _set_value_no_signal(double in_val);
	double _get_exp_ratio_shift() const;

protected:
	static double _snapped_r128(double in_value, double in_step_arg);
	double _calc_value(double in_val, double in_step_arg) const;
	double _get_as_ratio_unclamped() const;
	virtual void _value_changed(double in_value);
	void _notify_shared_value_changed() { shared->emit_value_changed(); }
	void _notification(int in_what);

	static void register_members();

	void _accessibility_action_inc(const Variant &in_data_arg);
	void _accessibility_action_dec(const Variant &in_data_arg);
	void _accessibility_action_set_value(const Variant &in_data_arg);

	bool _rounded_values = false;

	ORBLIT_VIRTUAL1(_value_changed, double)

public:
	void set_value(double in_val);
	void set_value_no_signal(double in_val);
	void set_min(double in_min);
	void set_max(double in_max);
	void set_step(double in_step_arg);
	void set_page(double in_page);
	void set_as_ratio(double in_value);

	double get_value() const;
	double get_min() const;
	double get_max() const;
	double get_step() const;
	double get_page() const;
	double get_as_ratio() const;

	void set_use_rounded_values(bool in_enable);
	bool is_using_rounded_values() const;

	void set_exp_ratio(bool in_enable);
	bool is_ratio_exp() const;

	void set_allow_greater(bool in_allow);
	bool is_greater_allowed() const;

	void set_allow_lesser(bool in_allow);
	bool is_lesser_allowed() const;

	void share(Range *in_range_arg);
	void unshare();

	PackedStringArray get_configuration_warnings() const override;

	Range();
	~Range();
};
