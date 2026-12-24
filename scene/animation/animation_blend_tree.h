/**************************************************************************/
/*  animation_blend_tree.h                                                */

#pragma once

#include "scene/animation/animation_tree.h"
#include "scene/resources/curve.h"

class AnimationNodeAnimation : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeAnimation, AnimationRootNode);

	StringName backward = "backward"; // Parameter: which way a pingpong is going.

	StringName animation;
	// Bumped on each clip change, so an instance knows its cached clip is stale. Never 0, which means no cache.
	mutable uint32_t animation_version = 1;

	bool advance_on_start = false;

	// Replaces the clip's own length, start and looping while enabled.
	struct CustomTimeline {
		bool enabled = false;
		double length = 1.0;
		Animation::LoopMode loop_mode = Animation::LOOP_NONE;
		bool stretch = true;
		double start_offset = 0.0;
	} timeline;

public:
	enum PlayMode {
		PLAY_MODE_FORWARD,
		PLAY_MODE_BACKWARD
	};

	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	static LocalVector<StringName> (*get_editable_animation_list)();

	virtual String get_caption() const override { return "Animation"; }
	_FORCE_INLINE_ virtual double get_process_delta(AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) const override final {
		return (in_instance.get_parameter_backward() ? -in_playback_info.delta : in_playback_info.delta);
	}
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	void set_animation(const StringName &in_name_arg);
	StringName get_animation() const { return animation; }

	void set_play_mode(PlayMode in_play_mode) { play_mode = in_play_mode; }
	PlayMode get_play_mode() const { return play_mode; }

	void set_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state, bool in_backward);
	bool is_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state) const;

	void set_advance_on_start(bool in_advance_on_start) { advance_on_start = in_advance_on_start; }
	bool is_advance_on_start() const { return advance_on_start; }

	void set_use_custom_timeline(bool in_use_custom_timeline);
	bool is_using_custom_timeline() const { return timeline.enabled; }

	void set_timeline_length(double in_length_arg) { timeline.length = in_length_arg; }
	double get_timeline_length() const { return timeline.length; }

	void set_stretch_time_scale(bool in_stretch_time_scale);
	bool is_stretching_time_scale() const { return timeline.stretch; }

	void set_start_offset(double in_offset_arg) { timeline.start_offset = in_offset_arg; }
	double get_start_offset() const { return timeline.start_offset; }

	void set_loop_mode(Animation::LoopMode in_loop_mode) { timeline.loop_mode = in_loop_mode; }
	Animation::LoopMode get_loop_mode() const { return timeline.loop_mode; }

protected:
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

private:
	struct Frame; // One processed frame, from the node's clock to the clip's.

	PlayMode play_mode = PLAY_MODE_FORWARD;

	void _update_animation_cache(AnimationTree *in_tree_arg, AnimationNodeInstance &in_instance) const;
	void _read_section(const Animation &in_clip, Frame &io_frame) const;
	void _read_playhead(const AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, Frame &io_frame) const;
	void _advance_playhead(Frame &io_frame) const;
	void _stop_playhead_at_ends(Frame &io_frame) const;
	void _map_to_clip(Frame &io_frame) const;
	void _loop_clip_time(Frame &io_frame) const;
	void _end_clip_time(const ProcessState &in_process_state, bool in_test_only, Frame &io_frame) const;
	void _blend_clip(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, const Frame &in_frame);
};

DECLARE_VARIANT_ENUM(AnimationNodeAnimation::PlayMode)

class AnimationNodeSync : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeSync, AnimationNode);

protected:
	// One frame of blending, for the nodes that only weigh their inputs.
	struct Pass {
		ProcessState &process_state;
		AnimationNodeInstance &instance;
		AnimationMixer::PlaybackInfo playback_info;
		bool test_only = false;
	};

	bool sync = false;

	NodeTimeInfo _blend_weighted(Pass &io_pass, int in_input, double in_weight, FilterAction in_filter);

	static void register_members();

public:
	void set_use_sync(bool in_sync) { sync = in_sync; }
	bool is_using_sync() const { return sync; }
};

class AnimationNodeObserverOneShot : public AnimationNodeObserver {
	ORBLIT_CLASS(AnimationNodeObserverOneShot, AnimationNodeObserver);

protected:
	static void register_members() {
		ADD_SIGNAL(MethodInfo("started"));
		ADD_SIGNAL(MethodInfo("fade_in_finished"));
		ADD_SIGNAL(MethodInfo("fade_out_started"));
		ADD_SIGNAL(MethodInfo(SCENE_NAME(finished)));
	}
};

class AnimationNodeOneShot : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeOneShot, AnimationNodeSync);

public:
	enum OneShotRequest {
		ONE_SHOT_REQUEST_NONE,
		ONE_SHOT_REQUEST_FIRE,
		ONE_SHOT_REQUEST_ABORT,
		ONE_SHOT_REQUEST_FADE_OUT,
	};

	enum MixMode {
		MIX_MODE_BLEND,
		MIX_MODE_ADD
	};

private:
	struct Fade {
		double time = 0.0;
		Ref<Curve> curve;
	};
	struct AutoRestart {
		bool enabled = false;
		double delay = 1.0;
		double random_delay = 0.0; // Upper bound of a random extra wait.
	};
	struct Shot; // One processed frame of the shot.

	Fade fade_in;
	Fade fade_out;
	AutoRestart auto_restart;
	MixMode mix = MIX_MODE_BLEND;
	bool break_loop_at_end = false;
	bool abort_on_reset = false;

	// Parameter names.
	StringName request = PNAME("request");
	StringName active = PNAME("active"), internal_active = PNAME("internal_active");
	StringName fade_in_remaining = "fade_in_remaining", fade_out_remaining = "fade_out_remaining";
	StringName time_to_restart = "time_to_restart";

	void _read_shot(const AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, Shot &out_shot) const;
	void _apply_reset(const AnimationMixer::PlaybackInfo &in_playback_info, Shot &io_shot) const;
	void _abort_shot(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const;
	void _request_fade_out(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const;
	void _count_down_to_restart(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const;
	void _start_shot(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const;
	[[nodiscard]] real_t _shot_weight(const Shot &in_shot) const;
	void _predict_fade_out(AnimationNodeInstance &in_instance, bool in_testing, NodeTimeInfo in_shot_time, Shot &io_shot) const;
	void _advance_shot(AnimationNodeInstance &in_instance, bool in_testing, NodeTimeInfo in_shot_time, Shot &io_shot) const;
	void _check_and_notify_state_changes(const AnimationNodeInstance &in_instance, const Shot &in_shot) const;

protected:
	static void register_members();

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;
	virtual bool is_parameter_read_only(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "OneShot"; }

	void set_fade_in_time(double in_time) { fade_in.time = in_time; }
	double get_fade_in_time() const { return fade_in.time; }

	void set_fade_in_curve(const Ref<Curve> &in_curve) { fade_in.curve = in_curve; }
	Ref<Curve> get_fade_in_curve() const { return fade_in.curve; }

	void set_fade_out_time(double in_time) { fade_out.time = in_time; }
	double get_fade_out_time() const { return fade_out.time; }

	void set_fade_out_curve(const Ref<Curve> &in_curve) { fade_out.curve = in_curve; }
	Ref<Curve> get_fade_out_curve() const { return fade_out.curve; }

	void set_auto_restart_enabled(bool in_enabled) { auto_restart.enabled = in_enabled; }
	void set_auto_restart_delay(double in_time) { auto_restart.delay = in_time; }
	void set_auto_restart_random_delay(double in_time) { auto_restart.random_delay = in_time; }

	bool is_auto_restart_enabled() const { return auto_restart.enabled; }
	double get_auto_restart_delay() const { return auto_restart.delay; }
	double get_auto_restart_random_delay() const { return auto_restart.random_delay; }

	void set_mix_mode(MixMode in_mix) { mix = in_mix; }
	MixMode get_mix_mode() const { return mix; }

	void set_break_loop_at_end(bool in_enable) { break_loop_at_end = in_enable; }
	bool is_loop_broken_at_end() const { return break_loop_at_end; }

	void set_abort_on_reset(bool in_enable) { abort_on_reset = in_enable; }
	bool is_aborted_on_reset() const { return abort_on_reset; }

	virtual bool has_filter() const override { return true; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeOneShot();
};

DECLARE_VARIANT_ENUM(AnimationNodeOneShot::OneShotRequest)
DECLARE_VARIANT_ENUM(AnimationNodeOneShot::MixMode)

class AnimationNodeAdd2 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeAdd2, AnimationNodeSync);

	StringName add_amount = PNAME("add_amount");

public:
	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Add2"; }

	virtual bool has_filter() const override { return true; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeAdd2();
};

class AnimationNodeAdd3 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeAdd3, AnimationNodeSync);

	StringName add_amount = PNAME("add_amount");

public:
	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Add3"; }

	virtual bool has_filter() const override { return true; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeAdd3();
};

class AnimationNodeBlend2 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeBlend2, AnimationNodeSync);

	StringName blend_amount = PNAME("blend_amount");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Blend2"; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	virtual bool has_filter() const override { return true; }
	AnimationNodeBlend2();
};

class AnimationNodeBlend3 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeBlend3, AnimationNodeSync);

	StringName blend_amount = PNAME("blend_amount");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Blend3"; }

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	AnimationNodeBlend3();
};

class AnimationNodeSub2 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeSub2, AnimationNodeSync);

	StringName sub_amount = PNAME("sub_amount");

public:
	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Sub2"; }

	virtual bool has_filter() const override { return true; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeSub2();
};

class AnimationNodeTimeScale : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeTimeScale, AnimationNode);

	StringName scale = PNAME("scale");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "TimeScale"; }

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeTimeScale();
};

class AnimationNodeTimeSeek : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeTimeSeek, AnimationNode);

	StringName seek_request = PNAME("seek_request");
	bool explicit_elapse = true;

protected:
	static void register_members();

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "TimeSeek"; }

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	void set_explicit_elapse(bool in_enable) { explicit_elapse = in_enable; }
	bool is_explicit_elapse() const { return explicit_elapse; }

	AnimationNodeTimeSeek();
};

class AnimationNodeObserverTransition : public AnimationNodeObserver {
	ORBLIT_CLASS(AnimationNodeObserverTransition, AnimationNodeObserver);

protected:
	static void register_members() {
		ADD_SIGNAL(MethodInfo(SCENE_NAME(state_started), PropertyInfo(Variant::STRING, "state")));
		ADD_SIGNAL(MethodInfo(SCENE_NAME(state_finished), PropertyInfo(Variant::STRING, "state")));
	}
};

class AnimationNodeTransition : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeTransition, AnimationNodeSync);

	struct InputData {
		bool auto_advance = false;
		bool break_loop_at_end = false;
		bool reset = true;
	};
	struct CrossFade {
		double time = 0.0;
		Ref<Curve> curve;
	};
	struct Step; // One processed frame of the transition.

	LocalVector<InputData> input_data;

	// Parameter names.
	StringName prev_xfading = "prev_xfading", prev_index = "prev_index";
	StringName current_index = PNAME("current_index"), current_state = PNAME("current_state");
	StringName transition_request = PNAME("transition_request");

	CrossFade cross_fade;
	bool allow_transition_to_self = false;

	bool pending_update = false; // The inputs changed, so instances must re-read their current state.

	void _signal_state_change(const AnimationNodeInstance &in_instance, bool in_starting, int in_state_arg, bool in_test_only);
	void _adopt_input_changes(const Step &in_step) const;
	void _apply_request(const String &in_request, Step &io_step);
	void _switch_input(int in_next, const String &in_request, Step &io_step);
	void _drop_cross_fade(Step &io_step);
	void _advance_idle_inputs(Step &io_step);
	NodeTimeInfo _restart_current(Step &io_step);
	NodeTimeInfo _play_current(Step &io_step);
	NodeTimeInfo _play_cross_fade(Step &io_step);

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	static void register_members();
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;
	virtual bool is_parameter_read_only(const StringName &in_parameter) const override;

	virtual String get_caption() const override { return "Transition"; }

	void set_input_count(int in_inputs);

	virtual bool add_input(const String &in_name_arg) override;
	virtual void remove_input(int in_index) override;
	virtual bool set_input_name(int in_input, const String &in_name_arg) override;

	void set_input_as_auto_advance(int in_input, bool in_enable);
	bool is_input_set_as_auto_advance(int in_input) const;

	void set_input_break_loop_at_end(int in_input, bool in_enable);
	bool is_input_loop_broken_at_end(int in_input) const;

	void set_input_reset(int in_input, bool in_enable);
	bool is_input_reset(int in_input) const;

	void set_xfade_time(double in_fade) { cross_fade.time = in_fade; }
	double get_xfade_time() const { return cross_fade.time; }

	void set_xfade_curve(const Ref<Curve> &in_curve) { cross_fade.curve = in_curve; }
	Ref<Curve> get_xfade_curve() const { return cross_fade.curve; }

	void set_allow_transition_to_self(bool in_enable) { allow_transition_to_self = in_enable; }
	bool is_allow_transition_to_self() const { return allow_transition_to_self; }

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
};

class AnimationNodeOutput : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeOutput, AnimationNode);

public:
	virtual String get_caption() const override { return "Output"; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	AnimationNodeOutput();
};

/////

class AnimationNodeBlendTree : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeBlendTree, AnimationRootNode);

	struct Node {
		Ref<AnimationNode> node;
		Vector2 position;
		LocalVector<StringName> connections;
	};

	AHashMap<StringName, Node> nodes;

	Vector2 graph_offset;

	void _child_node_changed(const StringName &in_node_arg);

	void _initialize_node_tree();

	void _watch_child(const Ref<AnimationNode> &in_child, const StringName &in_name_arg);
	void _retarget_connections(const StringName &in_from, const StringName &in_to);
	[[nodiscard]] bool _is_output_taken(const StringName &in_output_node) const;
	bool _set_node_field(const String &in_name_arg, const String &in_field, const Variant &in_value);
	bool _get_node_field(const String &in_name_arg, const String &in_field, Variant &out_ret) const;
	void _connect_triples(const Array &in_triples);
	Array _get_connection_triples() const;

protected:
	static void register_members();
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void reset_state() override;

public:
	// A tree cannot form a cycle, so no error is needed for one.
	enum ConnectionError {
		CONNECTION_OK,
		CONNECTION_ERROR_NO_INPUT,
		CONNECTION_ERROR_NO_INPUT_INDEX,
		CONNECTION_ERROR_NO_OUTPUT,
		CONNECTION_ERROR_SAME_NODE,
		CONNECTION_ERROR_CONNECTION_EXISTS,
	};

	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	void add_node(const StringName &in_name_arg, const Ref<AnimationNode> &in_node_arg, const Vector2 &in_position = Vector2());
	Ref<AnimationNode> get_node(const StringName &in_name_arg) const;
	void remove_node(const StringName &in_name_arg);
	void rename_node(const StringName &in_name_arg, const StringName &in_new_name);
	bool has_node(const StringName &in_name_arg) const { return nodes.has(in_name_arg); }
	const LocalVector<StringName> *get_node_connection_array(const StringName &in_name_arg) const;

	void set_node_position(const StringName &in_node_arg, const Vector2 &in_position);
	Vector2 get_node_position(const StringName &in_node_arg) const;

	virtual void get_child_nodes(LocalVector<ChildNode> *out_child_nodes) override;

	void connect_node(const StringName &in_input_node, int in_input_index, const StringName &in_output_node);
	void disconnect_node(const StringName &in_node_arg, int in_input_index);

	struct NodeConnection {
		StringName input_node;
		int input_index = 0;
		StringName output_node;
	};

	ConnectionError can_connect_node(const StringName &in_input_node, int in_input_index, const StringName &in_output_node) const;
	void get_node_connections(LocalVector<NodeConnection> *out_connections) const;

	virtual String get_caption() const override { return "BlendTree"; }
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	LocalVector<StringName> get_node_list() const;
	TypedArray<StringName> get_node_list_as_typed_array() const;

	void set_graph_offset(const Vector2 &in_graph_offset) { graph_offset = in_graph_offset; }
	Vector2 get_graph_offset() const { return graph_offset; }

	virtual Ref<AnimationNode> get_child_by_name(const StringName &in_name_arg) const override { return get_node(in_name_arg); }

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	AnimationNodeBlendTree();
};

DECLARE_VARIANT_ENUM(AnimationNodeBlendTree::ConnectionError)
