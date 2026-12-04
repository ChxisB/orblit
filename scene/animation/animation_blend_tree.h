/**************************************************************************/
/*  animation_blend_tree.h                                                */

#pragma once

#include "scene/animation/animation_tree.h"
#include "scene/resources/curve.h"

class AnimationNodeAnimation : public AnimationRootNode {
	ORBLIT_CLASS(AnimationNodeAnimation, AnimationRootNode);

	StringName backward = "backward"; // Only used by pingpong animation.

	StringName animation;
	mutable uint32_t animation_version = 1;

	bool advance_on_start = false;

	bool use_custom_timeline = false;
	double timeline_length = 1.0;
	Animation::LoopMode loop_mode = Animation::LOOP_NONE;
	bool stretch_time_scale = true;
	double start_offset = 0.0;

public:
	enum PlayMode {
		PLAY_MODE_FORWARD,
		PLAY_MODE_BACKWARD
	};

	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	static LocalVector<StringName> (*get_editable_animation_list)();

	virtual String get_caption() const override;
	_FORCE_INLINE_ virtual double get_process_delta(AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info) const override final {
		return (in_instance.get_parameter_backward() ? -in_playback_info.delta : in_playback_info.delta);
	}
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	void set_animation(const StringName &in_name_arg);
	StringName get_animation() const;

	void set_play_mode(PlayMode in_play_mode);
	PlayMode get_play_mode() const;

	void set_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state, bool in_backward);
	bool is_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state) const;

	void set_advance_on_start(bool in_advance_on_start);
	bool is_advance_on_start() const;

	void set_use_custom_timeline(bool in_use_custom_timeline);
	bool is_using_custom_timeline() const;

	void set_timeline_length(double in_length_arg);
	double get_timeline_length() const;

	void set_stretch_time_scale(bool in_stretch_time_scale);
	bool is_stretching_time_scale() const;

	void set_start_offset(double in_offset_arg);
	double get_start_offset() const;

	void set_loop_mode(Animation::LoopMode in_loop_mode);
	Animation::LoopMode get_loop_mode() const;

	AnimationNodeAnimation();

protected:
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

private:
	PlayMode play_mode = PLAY_MODE_FORWARD;

	void _update_animation_cache(AnimationTree *in_tree_arg, AnimationNodeInstance &in_instance) const;
};

DECLARE_VARIANT_ENUM(AnimationNodeAnimation::PlayMode)

class AnimationNodeSync : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeSync, AnimationNode);

protected:
	bool sync = false;

	static void register_members();

public:
	void set_use_sync(bool in_sync);
	bool is_using_sync() const;

	AnimationNodeSync();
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
	double fade_in = 0.0;
	Ref<Curve> fade_in_curve;
	double fade_out = 0.0;
	Ref<Curve> fade_out_curve;

	bool auto_restart = false;
	double auto_restart_delay = 1.0;
	double auto_restart_random_delay = 0.0;
	MixMode mix = MIX_MODE_BLEND;
	bool break_loop_at_end = false;
	bool abort_on_reset = false;

	StringName request = PNAME("request");
	StringName active = PNAME("active");
	StringName internal_active = PNAME("internal_active");
	StringName fade_in_remaining = "fade_in_remaining";
	StringName fade_out_remaining = "fade_out_remaining";
	StringName time_to_restart = "time_to_restart";

	void _check_and_notify_state_changes(AnimationNodeInstance &in_instance, bool in_prev_active, bool in_prev_internal_active, double in_prev_fade_in_remaining);

protected:
	static void register_members();

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;
	virtual bool is_parameter_read_only(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

	void set_fade_in_time(double in_time);
	double get_fade_in_time() const;

	void set_fade_in_curve(const Ref<Curve> &in_curve);
	Ref<Curve> get_fade_in_curve() const;

	void set_fade_out_time(double in_time);
	double get_fade_out_time() const;

	void set_fade_out_curve(const Ref<Curve> &in_curve);
	Ref<Curve> get_fade_out_curve() const;

	void set_auto_restart_enabled(bool in_enabled);
	void set_auto_restart_delay(double in_time);
	void set_auto_restart_random_delay(double in_time);

	bool is_auto_restart_enabled() const;
	double get_auto_restart_delay() const;
	double get_auto_restart_random_delay() const;

	void set_mix_mode(MixMode in_mix);
	MixMode get_mix_mode() const;

	void set_break_loop_at_end(bool in_enable);
	bool is_loop_broken_at_end() const;

	void set_abort_on_reset(bool in_enable);
	bool is_aborted_on_reset() const;

	virtual bool has_filter() const override;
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

	virtual String get_caption() const override;

	virtual bool has_filter() const override;
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeAdd2();
};

class AnimationNodeAdd3 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeAdd3, AnimationNodeSync);

	StringName add_amount = PNAME("add_amount");

public:
	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

	virtual bool has_filter() const override;
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeAdd3();
};

class AnimationNodeBlend2 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeBlend2, AnimationNodeSync);

	StringName blend_amount = PNAME("blend_amount");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override;
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	virtual bool has_filter() const override;
	AnimationNodeBlend2();
};

class AnimationNodeBlend3 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeBlend3, AnimationNodeSync);

	StringName blend_amount = PNAME("blend_amount");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;
	AnimationNodeBlend3();
};

class AnimationNodeSub2 : public AnimationNodeSync {
	ORBLIT_CLASS(AnimationNodeSub2, AnimationNodeSync);

	StringName sub_amount = PNAME("sub_amount");

public:
	void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

	virtual bool has_filter() const override;
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeSub2();
};

class AnimationNodeTimeScale : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeTimeScale, AnimationNode);

	StringName scale = PNAME("scale");

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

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

	virtual String get_caption() const override;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	void set_explicit_elapse(bool in_enable);
	bool is_explicit_elapse() const;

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
	LocalVector<InputData> input_data;

	StringName prev_xfading = "prev_xfading";
	StringName prev_index = "prev_index";
	StringName current_index = PNAME("current_index");
	StringName current_state = PNAME("current_state");
	StringName transition_request = PNAME("transition_request");

	double xfade_time = 0.0;
	Ref<Curve> xfade_curve;
	bool allow_transition_to_self = false;

	bool pending_update = false;

	void _signal_state_change(const AnimationNodeInstance &in_instance, bool in_starting, int in_state_arg, bool in_test_only);

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	static void register_members();
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	virtual void get_parameter_list(LocalVector<PropertyInfo> *out_list) const override;
	virtual Variant get_parameter_default_value(const StringName &in_parameter) const override;
	virtual bool is_parameter_read_only(const StringName &in_parameter) const override;

	virtual String get_caption() const override;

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

	void set_xfade_time(double in_fade);
	double get_xfade_time() const;

	void set_xfade_curve(const Ref<Curve> &in_curve);
	Ref<Curve> get_xfade_curve() const;

	void set_allow_transition_to_self(bool in_enable);
	bool is_allow_transition_to_self() const;

	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	AnimationNodeTransition();
};

class AnimationNodeOutput : public AnimationNode {
	ORBLIT_CLASS(AnimationNodeOutput, AnimationNode);

public:
	virtual String get_caption() const override;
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

protected:
	static void register_members();
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void _tree_changed() override;
	virtual void _animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) override;
	virtual void _animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) override;

	virtual void reset_state() override;

public:
	enum ConnectionError {
		CONNECTION_OK,
		CONNECTION_ERROR_NO_INPUT,
		CONNECTION_ERROR_NO_INPUT_INDEX,
		CONNECTION_ERROR_NO_OUTPUT,
		CONNECTION_ERROR_SAME_NODE,
		CONNECTION_ERROR_CONNECTION_EXISTS,
		//no need to check for cycles due to tree topology
	};

	virtual void validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const override;

	void add_node(const StringName &in_name_arg, const Ref<AnimationNode> &in_node_arg, const Vector2 &in_position = Vector2());
	Ref<AnimationNode> get_node(const StringName &in_name_arg) const;
	void remove_node(const StringName &in_name_arg);
	void rename_node(const StringName &in_name_arg, const StringName &in_new_name);
	bool has_node(const StringName &in_name_arg) const;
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

	virtual String get_caption() const override;
	virtual NodeTimeInfo _process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only = false) override;

	LocalVector<StringName> get_node_list() const;
	TypedArray<StringName> get_node_list_as_typed_array() const;

	void set_graph_offset(const Vector2 &in_graph_offset);
	Vector2 get_graph_offset() const;

	virtual Ref<AnimationNode> get_child_by_name(const StringName &in_name_arg) const override;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	AnimationNodeBlendTree();
	~AnimationNodeBlendTree();
};

DECLARE_VARIANT_ENUM(AnimationNodeBlendTree::ConnectionError)
