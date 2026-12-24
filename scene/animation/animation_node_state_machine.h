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
	// Whether the machine may follow this transition by itself, and what it checks first.
	struct Advance {
		AdvanceMode mode = ADVANCE_MODE_ENABLED;
		StringName condition;
		// The tree parameter holding the condition's value, empty without a condition.
		StringName condition_parameter;
		String expression_text;
		// Parsed from the text, null until a text that is not blank is set.
		Ref<Expression> expression;
	};

	// How the two states hand over once it is followed.
	struct Crossfade {
		SwitchMode switch_mode = SWITCH_MODE_IMMEDIATE;
		float time = 0.0;
		Ref<Curve> curve;
		bool break_loop_at_end = false;
		bool reset = true;
	};

	friend class AnimationNodeStateMachinePlayback;

	Advance advance;
	Crossfade crossfade;
	int priority = 1;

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
	// A node placed on the graph. The key in `states` is its name.
	struct State {
		Ref<AnimationRootNode> node;
		Vector2 position;
	};

	// A directed edge between two state names.
	struct Transition {
		StringName from;
		StringName to;
		Ref<AnimationNodeStateMachineTransition> transition;
	};

	friend class AnimationNodeStateMachinePlayback;

	HashMap<StringName, State> states;
	Vector<Transition> transitions;
	// Set while the list is being edited, so signals raised by the edit do not edit it again.
	bool updating_transitions = false;

	StateMachineType state_machine_type = STATE_MACHINE_TYPE_ROOT;
	bool allow_transition_to_self = false;
	bool reset_ends = false;
	Vector2 graph_offset;

	// The name of the parameter that holds this machine's playback object.
	StringName playback = "playback";

	void _add_ends();
	void _announce_change();
	void _rename_transitions(const StringName &in_name_arg, const StringName &in_new_name);
	bool _can_connect(const StringName &in_name_arg) const;

	bool _set_state_property(const StringName &in_state, const String &in_what, const Variant &in_value);
	bool _get_state_property(const StringName &in_state, const String &in_what, Variant &out_ret) const;
	bool _set_transition_list(const Array &trans);
	Array _get_transition_list() const;

protected:
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	virtual void _tree_changed() override;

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

// The running position in a state machine. Each tree holds its own, so one machine resource can be shared.
class AnimationNodeStateMachinePlayback : public Resource {
	ORBLIT_CLASS(AnimationNodeStateMachinePlayback, Resource);

	friend class AnimationNodeStateMachine;

	// What one processing step works against. A sub machine gets its own, with the same process state.
	struct Frame {
		AnimationNode::ProcessState &process_state;
		AnimationNodeStateMachine *machine;
		bool test_only;
	};

	// The state that is playing now.
	struct Active {
		StringName name = SCENE_NAME(Start);
		AnimationNode::NodeTimeInfo timing;
		Ref<Curve> blend_curve;
		// The first transitions into and out of a sub machine. A grouped one borrows them.
		Ref<AnimationNodeStateMachineTransition> entry;
		Ref<AnimationNodeStateMachineTransition> exit;
	};

	// The state being faded out. `from` is empty when nothing is fading.
	struct Fade {
		StringName from;
		AnimationNode::NodeTimeInfo from_timing;
		float duration = 0.0;
		float elapsed = 0.0;
		// The outgoing state still owes the rewind that was asked of it.
		bool rewind_from = false;
	};

	// Calls waiting for the next processing step.
	struct Requests {
		StringName start;
		StringName travel;
		bool rewind = false;
		bool rewind_on_teleport = false;
		bool next = false;
		bool stop = false;
		bool teleport = false;
	};

	struct NextInfo {
		StringName node;
		double xfade = 0.0;
		Ref<Curve> curve;
		AnimationNodeStateMachineTransition::SwitchMode switch_mode = AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE;
		bool is_reset = false;
		bool break_loop_at_end = false;
	};

	// One sub machine along a travel path: what it is asked to do, then what it answered.
	struct ChildTravel {
		String group_path;
		String target;
		bool leave_first = false; // The level above changes state.
		bool allow_self = false;
		bool is_deepest = false; // Only the deepest level can rewind.
		bool rewind = false;

		Ref<AnimationNodeStateMachinePlayback> playback;
		Vector<StringName> path;
		bool was_at_target = false;
		bool found_route = true;
	};

	// The search behind travel(), defined beside it.
	struct Route;

	String base_path;
	bool is_grouped = false;
	bool playing = false;
	Active active;
	Fade fade;
	Requests requests;
	// The states travel() still has to pass through.
	Vector<StringName> path;

	static bool _is_group(const Ref<AnimationNodeStateMachine> &in_machine);

	// The public calls without their guard, for a parent driving its sub machines.
	void _travel_main(const StringName &in_state_arg, bool in_reset_on_teleport = true);
	void _start_main(const StringName &in_state_arg, bool in_reset = true);
	void _next_main();
	void _stop_main();

	void _set_grouped(bool in_is_grouped);
	void _set_base_path(const String &in_base_path);
	void _start(const Frame &in_frame);
	void _set_current(const Frame &in_frame, const StringName &in_state_arg);
	void _report_group_wiring(const Ref<AnimationNodeStateMachine> &in_group, int in_entry_count, int in_exit_count) const;
	void _clear_fading(const Frame &in_frame, const StringName &in_state_arg);
	void _signal_state_change(AnimationTree *in_animation_tree, const StringName &in_state_arg, bool in_started);

	Ref<AnimationNodeStateMachinePlayback> _child_playback(const Frame &in_frame, const String &in_child, const String &in_base_child) const;
	static String _validate_path(AnimationNodeStateMachine *in_state_machine, const String &in_path);
	bool _travel(const Frame &in_frame, bool in_is_allow_transition_to_self);
	bool _make_travel_path(const Frame &in_frame, bool in_is_allow_transition_to_self, Vector<StringName> &out_path_arg);
	bool _enter_groups(const Frame &in_frame, const Vector<StringName> &in_route) const;
	void _start_children(const Frame &in_frame, const String &in_path);
	bool _travel_children(const Frame &in_frame, const String &in_path, bool in_is_allow_transition_to_self, bool in_is_parent_same_state);
	bool _travel_child(const Frame &in_frame, ChildTravel &r_child) const;
	bool _leave_groups(const Frame &in_frame, const String &in_group_path, const StringName &in_state, bool &r_found_route) const;
	static void _hand_over_routes(const Vector<ChildTravel> &in_children, bool in_found_route);
	void _clear_path_children(const Frame &in_frame);

	AnimationNode::NodeTimeInfo process(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info);
	AnimationNode::NodeTimeInfo _process(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info);
	void _rewind_on_seek(const Frame &in_frame, const AnimationMixer::PlaybackInfo &in_playback_info);
	bool _serve_requests(const Frame &in_frame, StringName &out_missing);
	bool _follow_start_request(const Frame &in_frame);
	bool _follow_travel_request(const Frame &in_frame, StringName &out_target);
	bool _jump_to(const Frame &in_frame, const StringName &in_target);
	void _teleport(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info);
	AnimationNode::NodeTimeInfo _blend_state(const Frame &in_frame, AnimationNodeInstance &in_instance, const StringName &in_state, const AnimationMixer::PlaybackInfo &in_playback_info);
	float _advance_fade(const Frame &in_frame, const AnimationMixer::PlaybackInfo &in_playback_info);
	void _blend_states(const Frame &in_frame, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info);
	AnimationNode::NodeTimeInfo _predict_remaining(const Frame &in_frame, bool in_will_end);

	bool _transition_to_next_recursive(const Frame &in_frame, AnimationNodeInstance &in_instance, double in_delta_arg);
	void _leave_current(const Frame &in_frame, AnimationNodeInstance &in_instance, const NextInfo &in_next, AnimationMixer::PlaybackInfo &r_info);
	void _enter_current(const Frame &in_frame, AnimationNodeInstance &in_instance, const NextInfo &in_next, AnimationMixer::PlaybackInfo &r_info);
	bool _can_transition_to_next(const Frame &in_frame, const NextInfo &in_next);
	NextInfo _find_next(const Frame &in_frame, AnimationNodeInstance &in_instance) const;
	NextInfo _follow_path(const Frame &in_frame) const;
	NextInfo _pick_auto(const Frame &in_frame, AnimationNodeInstance &in_instance) const;
	static NextInfo _describe_next(const StringName &in_node, const Ref<AnimationNodeStateMachineTransition> &in_transition);
	bool _check_advance_condition(const Frame &in_frame, AnimationNodeInstance &in_instance, const Ref<AnimationNodeStateMachine> &state_machine, const Ref<AnimationNodeStateMachineTransition> &transition) const;
	static bool _expression_holds(AnimationTree *tree_base, const Ref<Expression> &in_expression);
	Ref<AnimationNodeStateMachineTransition> _check_group_transition(AnimationTree *in_tree_arg, const AnimationNodeStateMachine::Transition &in_transition, Ref<AnimationNodeStateMachine> &out_state_machine, bool &out_bypass) const;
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
