/**************************************************************************/
/*  animation_node_state_machine.h                                        */

#pragma once

#include "core/math/expression.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/curve.h"

class AnimationNodeStateMachineTransition : public Resource {
	ORBLIT_CLASS(AnimationNodeStateMachineTransition, Resource);

public:
	enum SwitchMode {
		SWITCH_MODE_IMMEDIATE,
		SWITCH_MODE_SYNC,
		SWITCH_MODE_AT_END,
	};

	enum AdvanceMode {
		ADVANCE_MODE_DISABLED,
		ADVANCE_MODE_ENABLED,
		ADVANCE_MODE_AUTO,
	};

private:
	SwitchMode switch_mode = SWITCH_MODE_IMMEDIATE;
	AdvanceMode advance_mode = ADVANCE_MODE_ENABLED;
	StringName advance_condition;
	StringName advance_condition_name;
	float xfade_time = 0.0;
	Ref<Curve> xfade_curve;
	bool break_loop_at_end = false;
	bool reset = true;
	int priority = 1;
	String advance_expression;

	friend class AnimationNodeStateMachinePlayback;
	Ref<Expression> expression;

protected:
	static void register_members();

public:
	void set_switch_mode(SwitchMode in_mode);
	SwitchMode get_switch_mode() const;

	void set_advance_mode(AdvanceMode in_mode);
	AdvanceMode get_advance_mode() const;

	void set_advance_condition(const StringName &in_condition);
	StringName get_advance_condition() const;

	StringName get_advance_condition_name() const;

	void set_advance_expression(const String &in_expression);
	String get_advance_expression() const;

	void set_xfade_time(float in_xfade);
	float get_xfade_time() const;

	void set_break_loop_at_end(bool in_enable);
	bool is_loop_broken_at_end() const;

	void set_reset(bool in_reset);
	bool is_reset() const;

	void set_xfade_curve(const Ref<Curve> &in_curve);
	Ref<Curve> get_xfade_curve() const;

	void set_priority(int in_priority);
	int get_priority() const;

	AnimationNodeStateMachineTransition();
};

DECLARE_VARIANT_ENUM(AnimationNodeStateMachineTransition::SwitchMode)
DECLARE_VARIANT_ENUM(AnimationNodeStateMachineTransition::AdvanceMode)

class AnimationNodeStateMachinePlayback;

class AnimationNodeStateMachine : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeStateMachine, AnimationRootNode);

public:
	enum StateMachineType {
		STATE_MACHINE_TYPE_ROOT,
		STATE_MACHINE_TYPE_NESTED,
		STATE_MACHINE_TYPE_GROUPED,
	};

private:
	friend class AnimationNodeStateMachinePlayback;

	StateMachineType state_machine_type = STATE_MACHINE_TYPE_ROOT;

	struct State {
		Ref<AnimationRootNode> node;
		Vector2 position;
	};

	HashMap<StringName, State> states;
	bool allow_transition_to_self = false;
	bool reset_ends = false;

	struct Transition {
		StringName from;
		StringName to;
		Ref<AnimationNodeStateMachineTransition> transition;
	};

	Vector<Transition> transitions;

	StringName playback = "playback";
	bool updating_transitions = false;

	Vector2 graph_offset;

	void _remove_transition(const Ref<AnimationNodeStateMachineTransition> in_transition);
	void _rename_transitions(const StringName &in_name_arg, const StringName &in_new_name);
	bool _can_connect(const StringName &in_name_arg);

protected:
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	bool _check_advance_condition(const Ref<AnimationNodeStateMachine> in_state_machine, const Ref<AnimationNodeStateMachineTransition> in_transition) const;

	virtual void _tree_changed() override;
	virtual void _animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) override;
	virtual void _animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) override;

	virtual void reset_state() override;

public:
	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;
	virtual bool is_parameter_read_only(const StringName &in_parameter) const override;

	void add_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg, const Vector2 &in_position = Vector2());
	void replace_node(const StringName &in_name_arg, Ref<AnimationNode> in_node_arg);
	Ref<AnimationNode> get_node(const StringName &in_name_arg) const;
	void remove_node(const StringName &in_name_arg);
	void rename_node(const StringName &in_name_arg, const StringName &in_new_name);
	bool has_node(const StringName &in_name_arg) const;
	StringName get_node_name(const Ref<AnimationNode> &in_node_arg) const;
	LocalVector<StringName> get_node_list() const;
	TypedArray<StringName> get_node_list_as_typed_array() const;

	void set_node_position(const StringName &in_name_arg, const Vector2 &in_position);
	Vector2 get_node_position(const StringName &in_name_arg) const;

	virtual void get_child_nodes(LocalVector<ChildNode> *out_child_nodes) override;

	bool has_transition(const StringName &in_from, const StringName &in_to) const;
	bool has_transition_from(const StringName &in_from) const;
	bool has_transition_to(const StringName &in_to) const;
	int find_transition(const StringName &in_from, const StringName &in_to) const;
	Vector<int> find_transition_from(const StringName &in_from) const;
	Vector<int> find_transition_to(const StringName &in_to) const;
	void add_transition(const StringName &in_from, const StringName &in_to, const Ref<AnimationNodeStateMachineTransition> &in_transition);
	Ref<AnimationNodeStateMachineTransition> get_transition(int in_transition) const;
	StringName get_transition_from(int in_transition) const;
	StringName get_transition_to(int in_transition) const;
	int get_transition_count() const;
	bool is_transition_across_group(int in_transition) const;
	void remove_transition_by_index(const int in_transition);
	void remove_transition(const StringName &in_from, const StringName &in_to);

	void set_state_machine_type(StateMachineType in_state_machine_type);
	StateMachineType get_state_machine_type() const;

	void set_allow_transition_to_self(bool in_enable);
	bool is_allow_transition_to_self() const;

	void set_reset_ends(bool in_enable);
	bool are_ends_reset() const;

	bool can_edit_node(const StringName &in_name_arg) const;

	void set_graph_offset(const Vector2 &in_offset_arg);
	Vector2 get_graph_offset() const;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	virtual String get_caption() const override;

	virtual Ref<AnimationNode> get_child_by_name(const StringName &in_name_arg) const override;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	Vector<StringName> get_nodes_with_transitions_from(const StringName &in_node_arg) const;
	Vector<StringName> get_nodes_with_transitions_to(const StringName &in_node_arg) const;

	AnimationNodeStateMachine();
};

DECLARE_VARIANT_ENUM(AnimationNodeStateMachine::StateMachineType);

class AnimationNodeStateMachinePlayback : public Resource {
	ORBLIT_CLASS(AnimationNodeStateMachinePlayback, Resource);

	friend class AnimationNodeStateMachine;

	struct AStarCost {
		float distance = 0.0;
		StringName prev;
	};

	struct TransitionInfo {
		StringName from;
		StringName to;
		StringName next;
	};

	struct NextInfo {
		StringName node;
		double xfade;
		Ref<Curve> curve;
		AnimationNodeStateMachineTransition::SwitchMode switch_mode;
		bool is_reset;
		bool break_loop_at_end;
	};

	struct ChildStateMachineInfo {
		Ref<AnimationNodeStateMachinePlayback> playback;
		Vector<StringName> path;
		bool is_reset = false;
	};

	Ref<AnimationNodeStateMachineTransition> default_transition;
	String base_path;

	AnimationNode::NodeTimeInfo current_nti;
	StringName current = SCENE_NAME(Start);
	Ref<Curve> current_curve;

	Ref<AnimationNodeStateMachineTransition> group_start_transition;
	Ref<AnimationNodeStateMachineTransition> group_end_transition;

	AnimationNode::NodeTimeInfo fadeing_from_nti;
	StringName fading_from;
	float fading_time = 0.0;
	float fading_pos = 0.0;

	Vector<StringName> path;
	bool playing = false;

	StringName start_request;
	StringName travel_request;
	bool reset_request = false;
	bool reset_request_on_teleport = false;
	bool _reset_request_for_fading_from = false;
	bool next_request = false;
	bool stop_request = false;
	bool teleport_request = false;

	bool is_grouped = false;

	void _clear_fading(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine, const StringName &in_state_arg);
	void _signal_state_change(AnimationTree *in_animation_tree, const StringName &in_state_arg, bool in_started);
	void _travel_main(const StringName &in_state_arg, bool in_reset_on_teleport = true);
	void _start_main(const StringName &in_state_arg, bool in_reset = true);
	void _next_main();
	void _stop_main();

	bool _make_travel_path(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_is_allow_transition_to_self, Vector<StringName> &out_path_arg, bool in_test_only);
	String _validate_path(AnimationNodeStateMachine *in_state_machine, const String &in_path);
	bool _travel(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_is_allow_transition_to_self, bool in_test_only);
	void _start(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine);

	void _clear_path_children(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, bool in_test_only);
	bool _travel_children(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const String &in_path, bool in_is_allow_transition_to_self, bool in_is_parent_same_state, bool in_test_only);
	void _start_children(AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const String &in_path, bool in_test_only);

	AnimationNode::NodeTimeInfo process(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeStateMachine *in_state_machine, const AnimationMixer::PlaybackInfo in_playback_info, bool in_test_only);
	AnimationNode::NodeTimeInfo _process(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeStateMachine *in_state_machine, const AnimationMixer::PlaybackInfo in_playback_info, bool in_test_only);

	bool _check_advance_condition(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, const Ref<AnimationNodeStateMachine> in_state_machine, const Ref<AnimationNodeStateMachineTransition> in_transition) const;
	bool _transition_to_next_recursive(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, double in_delta_arg, bool in_test_only);
	NextInfo _find_next(AnimationNode::ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine) const;
	Ref<AnimationNodeStateMachineTransition> _check_group_transition(AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, const AnimationNodeStateMachine::Transition &in_transition, Ref<AnimationNodeStateMachine> &out_state_machine, bool &out_bypass) const;
	bool _can_transition_to_next(AnimationNode::ProcessState &in_process_state, AnimationTree *in_tree_arg, AnimationNodeStateMachine *in_state_machine, NextInfo in_next, bool in_test_only);

	void _set_current(AnimationNode::ProcessState &in_process_state, AnimationNodeStateMachine *in_state_machine, const StringName &in_state_arg);
	void _set_grouped(bool in_is_grouped);
	void _set_base_path(const String &in_base_path);
	Ref<AnimationNodeStateMachinePlayback> _get_parent_playback(AnimationTree *in_tree_arg) const;
	Ref<AnimationNodeStateMachine> _get_parent_state_machine(AnimationTree *in_tree_arg) const;
	Ref<AnimationNodeStateMachineTransition> _get_group_start_transition() const;
	Ref<AnimationNodeStateMachineTransition> _get_group_end_transition() const;

	TypedArray<StringName> _get_travel_path() const;

protected:
	static void register_members();

public:
	void travel(const StringName &in_state_arg, bool in_reset_on_teleport = true);
	void start(const StringName &in_state_arg, bool in_reset = true);
	void next();
	void stop();
	bool is_playing() const;
	bool is_end() const;
	StringName get_current_node() const;
	StringName get_fading_from_node() const;
	Vector<StringName> get_travel_path() const;
	float get_current_play_pos() const;
	float get_current_length() const;

	float get_fading_from_play_pos() const;
	float get_fading_from_length() const;

	float get_fading_time() const;
	float get_fading_pos() const;

	void clear_path();
	void push_path(const StringName &in_state_arg);

	AnimationNodeStateMachinePlayback();
};
