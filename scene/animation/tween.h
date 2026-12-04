/**************************************************************************/
/*  tween.h                                                               */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/type_info.h"

class Tween;
class Entity;
class Stage;

class Tweener : public RefCounted {
	ORBLIT_CLASS(Tweener, RefCounted);

	ObjectID tween_id;

public:
	virtual void set_tween(const Ref<Tween> &in_tween);
	virtual void start();
	virtual bool step(double &out_delta_arg) = 0;

protected:
	static void register_members();

	Ref<Tween> _get_tween();
	void _finish();

	double elapsed_time = 0;
	bool finished = false;
};

class PropertyTweener;
class IntervalTweener;
class CallbackTweener;
class MethodTweener;
class SubtweenTweener;
class AwaitTweener;

class Tween : public RefCounted {
	ORBLIT_CLASS(Tween, RefCounted);

	friend class PropertyTweener;

public:
	enum TweenProcessMode {
		TWEEN_PROCESS_PHYSICS,
		TWEEN_PROCESS_IDLE,
	};

	enum TweenPauseMode {
		TWEEN_PAUSE_BOUND,
		TWEEN_PAUSE_STOP,
		TWEEN_PAUSE_PROCESS,
	};

	enum TransitionType {
		TRANS_LINEAR,
		TRANS_SINE,
		TRANS_QUINT,
		TRANS_QUART,
		TRANS_QUAD,
		TRANS_EXPO,
		TRANS_ELASTIC,
		TRANS_CUBIC,
		TRANS_CIRC,
		TRANS_BOUNCE,
		TRANS_BACK,
		TRANS_SPRING,
		TRANS_MAX
	};

	enum EaseType {
		EASE_IN,
		EASE_OUT,
		EASE_IN_OUT,
		EASE_OUT_IN,
		EASE_MAX
	};

private:
	TweenProcessMode process_mode = TweenProcessMode::TWEEN_PROCESS_IDLE;
	TweenPauseMode pause_mode = TweenPauseMode::TWEEN_PAUSE_BOUND;
	TransitionType default_transition = TransitionType::TRANS_LINEAR;
	EaseType default_ease = EaseType::EASE_IN_OUT;
	ObjectID bound_node;

	Stage *parent_tree = nullptr;
	LocalVector<List<Ref<Tweener>>> tweeners;
	LocalVector<Ref<Tween>> subtweens;
	double total_time = 0;
	int current_step = -1;
	int loops = 1;
	int loops_done = 0;
	float speed_scale = 1;
	bool ignore_time_scale = false;

	bool is_bound = false;
	bool started = false;
	bool running = true;
	bool in_step = false;
	bool dead = false;
	bool valid = false;
	bool default_parallel = false;
	bool parallel_enabled = false;
#ifdef DEBUG_ENABLED
	bool is_infinite = false;
#endif

	typedef real_t (*interpolater)(real_t t, real_t b, real_t c, real_t d);
	static interpolater interpolaters[TRANS_MAX][EASE_MAX];

	void _start_tweeners();
	void _stop_internal(bool in_reset);

protected:
	static void register_members();
	virtual String _to_string() override;

public:
	RequiredResult<PropertyTweener> tween_property(RequiredParam<const Object> in_target, const EntityPath &in_property, Variant in_to, double in_duration);
	RequiredResult<IntervalTweener> tween_interval(double in_time);
	RequiredResult<CallbackTweener> tween_callback(const Callable &in_callback);
	RequiredResult<MethodTweener> tween_method(const Callable &in_callback, const Variant in_from, Variant in_to, double in_duration);
	RequiredResult<SubtweenTweener> tween_subtween(RequiredParam<Tween> in_subtween);
	RequiredResult<AwaitTweener> tween_await(const Signal &in_signal);
	void append(Ref<Tweener> in_tweener);

	bool custom_step(double in_delta_arg);
	void stop();
	void pause();
	void play();
	void kill();

	bool has_tweeners() const;
	bool is_running();
	bool is_valid();
	void clear();

	RequiredResult<Tween> bind_entity(RequiredParam<const Entity> in_node_arg);
	RequiredResult<Tween> set_process_mode(TweenProcessMode in_mode);
	TweenProcessMode get_process_mode() const;
	RequiredResult<Tween> set_pause_mode(TweenPauseMode in_mode);
	TweenPauseMode get_pause_mode() const;
	RequiredResult<Tween> set_ignore_time_scale(bool in_ignore = true);
	bool is_ignoring_time_scale() const;

	RequiredResult<Tween> set_parallel(bool in_parallel);
	RequiredResult<Tween> set_loops(int in_loops);
	int get_loops_left() const;
	RequiredResult<Tween> set_speed_scale(float in_speed);
	RequiredResult<Tween> set_trans(TransitionType in_trans);
	TransitionType get_trans() const;
	RequiredResult<Tween> set_ease(EaseType in_ease);
	EaseType get_ease() const;

	RequiredResult<Tween> parallel();
	RequiredResult<Tween> chain();

	static real_t run_equation(TransitionType in_trans_type, EaseType in_ease_type, real_t t, real_t b, real_t c, real_t d);
	static Variant interpolate_variant(const Variant &in_initial_val, const Variant &in_delta_val, double in_time, double in_duration, Tween::TransitionType in_trans, Tween::EaseType in_ease);

	bool step(double in_delta_arg);
	bool can_run(bool in_tree_paused) const;
	Entity *get_bound_node() const;
	double get_total_time() const;

	Tween();
	Tween(Stage *in_parent_tree);
};

DECLARE_VARIANT_ENUM(Tween::TweenPauseMode);
DECLARE_VARIANT_ENUM(Tween::TweenProcessMode);
DECLARE_VARIANT_ENUM(Tween::TransitionType);
DECLARE_VARIANT_ENUM(Tween::EaseType);

class PropertyTweener : public Tweener {
	ORBLIT_CLASS(PropertyTweener, Tweener);

	double _get_custom_interpolated_value(const Variant &in_value);

public:
	RequiredResult<PropertyTweener> from(const Variant &in_value);
	RequiredResult<PropertyTweener> from_current();
	RequiredResult<PropertyTweener> as_relative();
	RequiredResult<PropertyTweener> set_trans(Tween::TransitionType in_trans);
	RequiredResult<PropertyTweener> set_ease(Tween::EaseType in_ease);
	RequiredResult<PropertyTweener> set_custom_interpolator(const Callable &in_method);
	RequiredResult<PropertyTweener> set_delay(double in_delay);

	void set_tween(const Ref<Tween> &in_tween) override;
	void start() override;
	bool step(double &out_delta_arg) override;

	PropertyTweener(const Object *in_target, const Vector<StringName> &in_property, const Variant &in_to, double in_duration);
	PropertyTweener();

protected:
	static void register_members();

private:
	ObjectID target;
	Vector<StringName> property;
	Variant initial_val;
	Variant base_final_val;
	Variant final_val;
	Variant delta_val;

	Ref<RefCounted> ref_copy; // Makes sure that RefCounted objects are not freed too early.

	double duration = 0;
	Tween::TransitionType trans_type = Tween::TRANS_MAX; // This is set inside set_tween();
	Tween::EaseType ease_type = Tween::EASE_MAX;
	Callable custom_method;

	double delay = 0;
	bool do_continue = true;
	bool do_continue_delayed = false;
	bool relative = false;
};

class IntervalTweener : public Tweener {
	ORBLIT_CLASS(IntervalTweener, Tweener);

public:
	bool step(double &out_delta_arg) override;

	IntervalTweener(double in_time);
	IntervalTweener();

private:
	double duration = 0;
};

class CallbackTweener : public Tweener {
	ORBLIT_CLASS(CallbackTweener, Tweener);

public:
	RequiredResult<CallbackTweener> set_delay(double in_delay);

	bool step(double &out_delta_arg) override;

	CallbackTweener(const Callable &in_callback);
	CallbackTweener();

protected:
	static void register_members();

private:
	Callable callback;
	double delay = 0;

	Ref<RefCounted> ref_copy;
};

class MethodTweener : public Tweener {
	ORBLIT_CLASS(MethodTweener, Tweener);

public:
	RequiredResult<MethodTweener> set_trans(Tween::TransitionType in_trans);
	RequiredResult<MethodTweener> set_ease(Tween::EaseType in_ease);
	RequiredResult<MethodTweener> set_delay(double in_delay);

	void set_tween(const Ref<Tween> &in_tween) override;
	bool step(double &out_delta_arg) override;

	MethodTweener(const Callable &in_callback, const Variant &in_from, const Variant &in_to, double in_duration);
	MethodTweener();

protected:
	static void register_members();

private:
	double duration = 0;
	double delay = 0;
	Tween::TransitionType trans_type = Tween::TRANS_MAX;
	Tween::EaseType ease_type = Tween::EASE_MAX;

	Variant initial_val;
	Variant delta_val;
	Variant final_val;
	Callable callback;

	Ref<RefCounted> ref_copy;
};

class SubtweenTweener : public Tweener {
	ORBLIT_CLASS(SubtweenTweener, Tweener);

public:
	Ref<Tween> subtween;
	void start() override;
	bool step(double &out_delta_arg) override;

	RequiredResult<SubtweenTweener> set_delay(double in_delay);

	SubtweenTweener(const Ref<Tween> &in_subtween);
	SubtweenTweener();

protected:
	static void register_members();

private:
	double delay = 0;
};

class AwaitTweener : public Tweener {
	ORBLIT_CLASS(AwaitTweener, Tweener);

public:
	Ref<AwaitTweener> set_timeout(double in_timeout);

	void start() override;
	bool step(double &out_delta_arg) override;

	AwaitTweener(const Signal &in_signal);
	AwaitTweener();

protected:
	static void register_members();

private:
	Signal signal;
	Callable target_callable;
	bool received = false;

	double timeout = -1;

	void _signal_received(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	Ref<RefCounted> ref_copy;
};
