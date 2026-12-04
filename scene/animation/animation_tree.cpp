/**************************************************************************/
/*  animation_tree.cpp                                                    */

#include "animation_tree.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_player.h"

thread_local AnimationNode::ProcessState *AnimationNode::tls_process_state = nullptr;
thread_local AnimationNodeInstance *AnimationNode::current_instance = nullptr;

void AnimationNode::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	Array parameters;

	if (ORBLIT_VIRTUAL_CALL(_get_parameter_list, parameters)) {
		for (int i = 0; i < parameters.size(); i++) {
			Dictionary d = parameters[i];
			CONTINUE_IF(d.is_empty());
			out_list->push_back(PropertyInfo::from_dict(d));
		}
	}

	out_list->push_back(PropertyInfo(Variant::FLOAT, current_length, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY));
	out_list->push_back(PropertyInfo(Variant::FLOAT, current_position, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY));
	out_list->push_back(PropertyInfo(Variant::FLOAT, current_delta, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY));
}

Variant AnimationNode::get_parameter_default_value(const StringName &in_parameter) const {
	Variant ret;
	if (in_parameter == current_length || in_parameter == current_position || in_parameter == current_delta) {
		return 0.0;
	}
	if (in_parameter == observer) {
		return Ref<AnimationNodeObserver>();
	}
	ORBLIT_VIRTUAL_CALL(_get_parameter_default_value, in_parameter, ret);
	return ret;
}

bool AnimationNode::is_parameter_read_only(const StringName &in_parameter) const {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_is_parameter_read_only, in_parameter, ret) && ret) {
		return true;
	}

	if (in_parameter == current_length || in_parameter == current_position || in_parameter == current_delta) {
		return true;
	}

	return false;
}

void AnimationNode::set_parameter_ex(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_IF_NULL(tls_process_state);
	RETURN_IF_NULL(current_instance);
	current_instance->set_parameter(in_name_arg, in_value, tls_process_state->is_testing);
}

Variant AnimationNode::get_parameter_ex(const StringName &in_name_arg) const {
	RETURN_VALUE_IF_NULL(tls_process_state, Variant());
	RETURN_VALUE_IF_NULL(current_instance, Variant());
	return current_instance->get_parameter(in_name_arg);
}

void AnimationNode::get_child_nodes(LocalVector<ChildNode> *out_child_nodes) {
	Dictionary cn;
	if (ORBLIT_VIRTUAL_CALL(_get_child_nodes, cn)) {
		for (const KeyValue<Variant, Variant> &kv : cn) {
			ChildNode child;
			child.name = kv.key;
			child.node = kv.value;
			out_child_nodes->push_back(child);
		}
	}
}

void AnimationNode::blend_animation(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const StringName &in_animation, AnimationMixer::PlaybackInfo &in_playback_info) {
	in_playback_info.track_weights = in_instance.track_weights;
	in_process_state.tree->make_animation_instance(in_animation, in_playback_info);
}

AnimationNode::NodeTimeInfo AnimationNode::_pre_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	RETURN_VALUE_IF_NULL(tls_process_state, NodeTimeInfo()); // Should not ever happen.
	RETURN_VALUE_IF_MSG(tls_process_state != &in_process_state, NodeTimeInfo(), "AnimationNodes can only be processed from within their own AnimationTree.");

	AnimationNodeInstance *prev_instance = current_instance;

	current_instance = &in_instance;
	NodeTimeInfo nti = process(in_process_state, in_instance, in_playback_info, in_test_only);
	current_instance = prev_instance;

	return nti;
}

void AnimationNode::add_validation_error(const AnimationTree *in_tree_arg, const StringName &in_path, const String &in_error_arg, int in_input_index) const {
	in_tree_arg->_add_validation_error(in_path, in_error_arg, in_input_index);
}

void AnimationNode::make_invalid(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const String &in_reason) {
	in_process_state.valid = false;

	// TODO:
	// Currently, if the AnimationTree stops due to an error as valid state at runtime, there is no way for the user to be aware of the error.
	// I assume we should output an error when there is a change in in_process_state.valid between frames.
	// Caching invalid_instance and checking the difference every frame is accurate, but it is somewhat costly and therefore likely not preferred.
	// If we were to implement it, we should add an option in the project settings' animation tab, like `enum PrintErrorMode: {NONE, LOOSE, STRICT}`.
	InvalidInstance &invalid_instance = in_process_state.invalid_instances[in_instance.path];
	invalid_instance.errors.push_back(in_reason);
}

AnimationNode::NodeTimeInfo AnimationNode::blend_input(ProcessState &in_process_state, AnimationNodeInstance &in_instance, int in_input, const AnimationMixer::PlaybackInfo &in_playback_info, FilterAction in_filter, bool in_sync, bool in_test_only) {
	RETURN_VALUE_IF_BAD_INDEX(in_input, (int64_t)inputs.size(), NodeTimeInfo());

	AnimationNodeInstance *node_instance = nullptr;
	if (likely(in_instance.connection_instances.size() > 0)) {
		node_instance = in_instance.connection_instances[in_input];
	}
	if (unlikely(!node_instance)) {
		if (!in_test_only && in_instance.is_blended()) {
			make_invalid(in_process_state, in_instance, vformat(RTR("Nothing connected to input %d."), in_input));
		}
		return NodeTimeInfo();
	}

	real_t activity = 0.0;

	NodeTimeInfo nti = _blend_node(in_process_state, in_instance, *node_instance, in_playback_info, in_filter, in_sync, in_test_only, &activity);

#ifdef ENABLE_ACTIVITY_TRACKING
	LocalVector<AnimationNodeInstance::Activity> &input_activity = in_instance.input_activity;
	input_activity[in_input].last_pass = in_process_state.last_pass;
	input_activity[in_input].activity = activity;
#endif

	return nti;
}

AnimationNode::NodeTimeInfo AnimationNode::blend_node(ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeInstance *in_other, const AnimationMixer::PlaybackInfo &in_playback_info, FilterAction in_filter, bool in_sync, bool in_test_only) {
	RETURN_VALUE_IF_NULL(in_other, NodeTimeInfo());
	return _blend_node(in_process_state, in_instance, *in_other, in_playback_info, in_filter, in_sync, in_test_only, nullptr);
}

AnimationNode::NodeTimeInfo AnimationNode::_blend_node(ProcessState &in_process_state, AnimationNodeInstance &in_instance, AnimationNodeInstance &in_other, AnimationMixer::PlaybackInfo in_playback_info, FilterAction in_filter, bool in_sync, bool in_test_only, real_t *out_activity) {
	int blend_count = in_instance.track_weights.size();

	if ((int64_t)in_other.track_weights.size() != blend_count) {
		in_other.track_weights.resize(blend_count);
	}

	real_t *blendw = in_other.track_weights.ptr();
	const real_t *blendr = in_instance.track_weights.ptr();

	bool any_valid = false;

	if (has_filter() && is_filter_enabled() && in_filter != FILTER_IGNORE) {
		_update_filter_cache(in_process_state, in_instance);
		// All to zero by default.
		memset(blendw, 0, sizeof(real_t) * blend_count);

		for (const int idx : in_instance.filtered_track_indices_cache) {
			blendw[idx] = 1.0; // Filtered goes to one.
		}

		switch (in_filter) {
			case FILTER_IGNORE:
				break; // Will not happen anyway.
			case FILTER_PASS: {
				// Values filtered pass, the rest don't.
				for (int i = 0; i < blend_count; i++) {
					if (blendw[i] == 0) { // Not filtered, does not pass.
						continue;
					}

					blendw[i] = blendr[i] * in_playback_info.weight;
					if (!Math::is_zero_approx(blendw[i])) {
						any_valid = true;
					}
				}

			} break;
			case FILTER_STOP: {
				// Values filtered don't pass, the rest are blended.

				for (int i = 0; i < blend_count; i++) {
					if (blendw[i] > 0) { // Filtered, does not pass.
						continue;
					}

					blendw[i] = blendr[i] * in_playback_info.weight;
					if (!Math::is_zero_approx(blendw[i])) {
						any_valid = true;
					}
				}

			} break;
			case FILTER_BLEND: {
				// Filtered values are blended, the rest are passed without blending.

				for (int i = 0; i < blend_count; i++) {
					if (blendw[i] == 1.0) {
						blendw[i] = blendr[i] * in_playback_info.weight; // Filtered, blend.
					} else {
						blendw[i] = blendr[i]; // Not filtered, do not blend.
					}

					if (!Math::is_zero_approx(blendw[i])) {
						any_valid = true;
					}
				}

			} break;
		}
	} else {
		for (int i = 0; i < blend_count; i++) {
			// Regular blend.
			blendw[i] = blendr[i] * in_playback_info.weight;
			if (!Math::is_zero_approx(blendw[i])) {
				any_valid = true;
			}
		}
	}

	if (out_activity) {
		*out_activity = 0;
#ifdef ENABLE_ACTIVITY_TRACKING
		for (int i = 0; i < blend_count; i++) {
			*out_activity = MAX(*out_activity, Math::abs(blendw[i]));
		}
#endif
	}

	// This process, which depends on in_sync is needed to process sync correctly in the case of
	// that a synced AnimationNodeSync exists under the un-synced AnimationNodeSync.
	if (!in_playback_info.seeked && !in_sync && !any_valid) {
		in_playback_info.delta = 0.0;
	}
	in_other.blended = any_valid;
	return in_other.resource->_pre_process(in_process_state, in_other, in_playback_info, in_test_only);
}

String AnimationNode::get_caption() const {
	String ret = "Entity";
	ORBLIT_VIRTUAL_CALL(_get_caption, ret);
	return ret;
}

bool AnimationNode::add_input(const String &in_name_arg) {
	// Root nodes can't add inputs.
	RETURN_VALUE_IF(Object::cast_to<AnimationRootNode>(this) != nullptr, false);
	Input input;
	RETURN_VALUE_IF(in_name_arg.contains_char('.') || in_name_arg.contains_char('/'), false);
	input.name = in_name_arg;
	inputs.push_back(input);
	emit_changed();
	return true;
}

void AnimationNode::remove_input(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int64_t)inputs.size());
	inputs.remove_at(in_index);
	emit_changed();
}

bool AnimationNode::set_input_name(int in_input, const String &in_name_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_input, (int64_t)inputs.size(), false);
	RETURN_VALUE_IF(in_name_arg.contains_char('.') || in_name_arg.contains_char('/'), false);
	inputs[in_input].name = in_name_arg;
	emit_changed();
	return true;
}

String AnimationNode::get_input_name(int in_input) const {
	RETURN_VALUE_IF_BAD_INDEX(in_input, (int64_t)inputs.size(), String());
	return inputs[in_input].name;
}

int AnimationNode::get_input_count() const {
	return inputs.size();
}

int AnimationNode::find_input(const String &in_name_arg) const {
	int idx = -1;
	for (int i = 0; i < (int64_t)inputs.size(); i++) {
		if (inputs[i].name == in_name_arg) {
			idx = i;
			break;
		}
	}
	return idx;
}

AnimationNode::NodeTimeInfo AnimationNode::process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	in_process_state.is_testing = in_test_only;

	double &length = *VariantInternal::get_float(in_instance.parameter_ptrs_by_slot[AnimationNodeInstance::SLOT_CURRENT_LENGTH]);
	double &position = *VariantInternal::get_float(in_instance.parameter_ptrs_by_slot[AnimationNodeInstance::SLOT_CURRENT_POSITION]);
	double &delta = *VariantInternal::get_float(in_instance.parameter_ptrs_by_slot[AnimationNodeInstance::SLOT_CURRENT_DELTA]);

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	if (in_playback_info.seeked) {
		if (in_playback_info.is_external_seeking) {
			pi.delta = position - in_playback_info.time;
		}
	} else {
		pi.time = position + get_process_delta(in_instance, in_playback_info);
	}

	NodeTimeInfo nti = _process(in_process_state, in_instance, pi, in_test_only);

	if (!in_test_only) {
		length = nti.length;
		position = nti.position;
		delta = nti.delta;
	}

	return nti;
}

AnimationNode::NodeTimeInfo AnimationNode::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	return NodeTimeInfo();
}

void AnimationNode::set_filter_path(const EntityPath &in_path, bool in_enable) {
	if (in_enable) {
		(void)in_path.hash(); // Make sure the cache is valid.
		filter.insert(in_path);
	} else {
		filter.erase(in_path);
	}
	_mark_filters_dirty();
}

void AnimationNode::set_filter_enabled(bool in_enable) {
	filter_enabled = in_enable;
	_mark_filters_dirty();
}

bool AnimationNode::is_filter_enabled() const {
	return filter_enabled;
}

void AnimationNode::_mark_filters_dirty() {
	filters_version++;
	if (unlikely(filters_version == 0)) {
		filters_version = 1;
	}
}

void AnimationNode::set_deletable(bool in_closable) {
	closable = in_closable;
}

bool AnimationNode::is_deletable() const {
	return closable;
}

ObjectID AnimationNode::get_processing_animation_tree_instance_id() const {
	RETURN_VALUE_IF_NULL(tls_process_state, ObjectID());
	return tls_process_state->tree->get_instance_id();
}

bool AnimationNode::is_process_testing() const {
	RETURN_VALUE_IF_NULL(tls_process_state, false);
	return tls_process_state->is_testing;
}

bool AnimationNode::is_path_filtered(const EntityPath &in_path) const {
	return filter.has(in_path);
}

bool AnimationNode::has_filter() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_has_filter, ret);
	return ret;
}

Array AnimationNode::_get_filters() const {
	Array paths;

	for (const EntityPath &E : filter) {
		paths.push_back(String(E)); // Use strings, so sorting is possible.
	}
	paths.sort(); // Done so every time the scene is saved, it does not change.

	return paths;
}

void AnimationNode::_set_filters(const Array &in_filters) {
	filter.clear();
	for (int i = 0; i < in_filters.size(); i++) {
		set_filter_path(in_filters[i], true);
	}
}

void AnimationNode::_update_filter_cache(const ProcessState &in_process_state, const AnimationNodeInstance &in_instance) {
	bool filters_dirty = in_instance.filters_version != filters_version;
	if (!in_process_state.track_map_updated && !filters_dirty) {
		return; // Cache is valid.
	}

	in_instance.filtered_track_indices_cache.clear();
	if (in_instance.filtered_track_indices_cache.size() < filter.size()) {
		in_instance.filtered_track_indices_cache.reserve(filter.size());
	}

	for (const EntityPath &path : filter) {
		if (const int *p = in_process_state.track_map->getptr(path)) {
			in_instance.filtered_track_indices_cache.push_back(*p);
		}
	}
	in_instance.filters_version = filters_version;
}

void AnimationNode::_validate_property(PropertyInfo &in_property) const {
	if (!has_filter() && (in_property.name == "filter_enabled" || in_property.name == "filters")) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

Ref<AnimationNode> AnimationNode::get_child_by_name(const StringName &in_name_arg) const {
	Ref<AnimationNode> ret;
	ORBLIT_VIRTUAL_CALL(_get_child_by_name, in_name_arg, ret);
	return ret;
}

Ref<AnimationNode> AnimationNode::find_node_by_path(const String &in_name_arg) const {
	Vector<String> split = in_name_arg.split("/");
	Ref<AnimationNode> ret = const_cast<AnimationNode *>(this);
	for (int i = 0; i < split.size(); i++) {
		ret = ret->get_child_by_name(split[i]);
		if (ret.is_null()) {
			break;
		}
	}
	return ret;
}

void AnimationNode::blend_animation_ex(const StringName &in_animation, double in_time, double in_delta_arg, bool in_seeked, bool in_is_external_seeking, real_t in_blend, Animation::LoopedFlag in_looped_flag) {
	RETURN_IF_NULL(tls_process_state);
	RETURN_IF_NULL(current_instance);

	AnimationMixer::PlaybackInfo info;
	info.time = in_time;
	info.delta = in_delta_arg;
	info.seeked = in_seeked;
	info.is_external_seeking = in_is_external_seeking;
	info.weight = in_blend;
	info.looped_flag = in_looped_flag;

	blend_animation(*tls_process_state, *current_instance, in_animation, info);
}

double AnimationNode::blend_node_ex(const StringName &in_sub_path, const Ref<AnimationNode> &in_node_arg, double in_time, bool in_seek, bool in_is_external_seeking, real_t in_blend, FilterAction in_filter, bool in_sync, bool in_test_only) {
	RETURN_VALUE_IF_NULL(tls_process_state, 0.0);
	RETURN_VALUE_IF_NULL(current_instance, 0.0);

	AnimationNodeInstance *other_instance = current_instance->get_child_instance_by_path_or_null(in_sub_path);
	RETURN_VALUE_IF_NULL_MSG(other_instance, 0.0, vformat("The sub-path '%s' does not exist under the current node instance.", String(in_sub_path)));

	AnimationMixer::PlaybackInfo info;
	info.time = in_time;
	info.seeked = in_seek;
	info.is_external_seeking = in_is_external_seeking;
	info.weight = in_blend;

	NodeTimeInfo nti = blend_node(*tls_process_state, *current_instance, other_instance, info, in_filter, in_sync, in_test_only);
	return nti.length - nti.position;
}

double AnimationNode::blend_input_ex(int in_input, double in_time, bool in_seek, bool in_is_external_seeking, real_t in_blend, FilterAction in_filter, bool in_sync, bool in_test_only) {
	RETURN_VALUE_IF_NULL(tls_process_state, 0.0);
	RETURN_VALUE_IF_NULL(current_instance, 0.0);

	AnimationMixer::PlaybackInfo info;
	info.time = in_time;
	info.seeked = in_seek;
	info.is_external_seeking = in_is_external_seeking;
	info.weight = in_blend;

	NodeTimeInfo nti = blend_input(*tls_process_state, *current_instance, in_input, info, in_filter, in_sync, in_test_only);
	return nti.length - nti.position;
}

#ifdef TOOLS_ENABLED
void AnimationNode::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "find_input") {
			for (const AnimationNode::Input &E : inputs) {
				out_options->push_back(E.name.quote());
			}
		} else if (pf == "get_parameter" || pf == "set_parameter") {
			bool is_setter = pf == "set_parameter";
			LocalVector<PropertyInfo> parameters;
			get_parameter_list(&parameters);
			for (const PropertyInfo &E : parameters) {
				if (is_setter && is_parameter_read_only(E.name)) {
					continue;
				}
				out_options->push_back(E.name.quote());
			}
		} else if (pf == "set_filter_path" || pf == "is_path_filtered") {
			for (const EntityPath &E : filter) {
				out_options->push_back(String(E).quote());
			}
		}
	}
	Resource::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void AnimationNode::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_input", "name"), &AnimationNode::add_input);
	ClassRegistry::bind_method(D_METHOD("remove_input", "index"), &AnimationNode::remove_input);
	ClassRegistry::bind_method(D_METHOD("set_input_name", "input", "name"), &AnimationNode::set_input_name);
	ClassRegistry::bind_method(D_METHOD("get_input_name", "input"), &AnimationNode::get_input_name);
	ClassRegistry::bind_method(D_METHOD("get_input_count"), &AnimationNode::get_input_count);
	ClassRegistry::bind_method(D_METHOD("find_input", "name"), &AnimationNode::find_input);

	ClassRegistry::bind_method(D_METHOD("set_filter_path", "path", "enable"), &AnimationNode::set_filter_path);
	ClassRegistry::bind_method(D_METHOD("is_path_filtered", "path"), &AnimationNode::is_path_filtered);

	ClassRegistry::bind_method(D_METHOD("set_filter_enabled", "enable"), &AnimationNode::set_filter_enabled);
	ClassRegistry::bind_method(D_METHOD("is_filter_enabled"), &AnimationNode::is_filter_enabled);

	ClassRegistry::bind_method(D_METHOD("get_processing_animation_tree_instance_id"), &AnimationNode::get_processing_animation_tree_instance_id);

	ClassRegistry::bind_method(D_METHOD("is_process_testing"), &AnimationNode::is_process_testing);

	ClassRegistry::bind_method(D_METHOD("_set_filters", "filters"), &AnimationNode::_set_filters);
	ClassRegistry::bind_method(D_METHOD("_get_filters"), &AnimationNode::_get_filters);

	ClassRegistry::bind_method(D_METHOD("blend_animation", "animation", "time", "delta", "seeked", "is_external_seeking", "blend", "looped_flag"), &AnimationNode::blend_animation_ex, DEFVAL(Animation::LOOPED_FLAG_NONE));
	ClassRegistry::bind_method(D_METHOD("blend_node", "name", "node", "time", "seek", "is_external_seeking", "blend", "filter", "sync", "test_only"), &AnimationNode::blend_node_ex, DEFVAL(FILTER_IGNORE), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("blend_input", "input_index", "time", "seek", "is_external_seeking", "blend", "filter", "sync", "test_only"), &AnimationNode::blend_input_ex, DEFVAL(FILTER_IGNORE), DEFVAL(true), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_parameter", "name", "value"), &AnimationNode::set_parameter_ex);
	ClassRegistry::bind_method(D_METHOD("get_parameter", "name"), &AnimationNode::get_parameter_ex);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "filter_enabled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_filter_enabled", "is_filter_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "filters", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_filters", "_get_filters");

	ORBLIT_VIRTUAL_BIND(_get_child_nodes);
	ORBLIT_VIRTUAL_BIND(_get_parameter_list);
	ORBLIT_VIRTUAL_BIND(_get_child_by_name, "name");
	ORBLIT_VIRTUAL_BIND(_get_parameter_default_value, "parameter");
	ORBLIT_VIRTUAL_BIND(_is_parameter_read_only, "parameter");
	ORBLIT_VIRTUAL_BIND(_get_caption);
	ORBLIT_VIRTUAL_BIND(_has_filter);

	// For "tree_changed", wouldn't it be nice, if we could pass in the source?
	// That way we would be able to partially rebuild instances.
	ADD_SIGNAL(MethodInfo("tree_changed"));
	ADD_SIGNAL(MethodInfo("node_updated", PropertyInfo(Variant::INT, "object_id")));
	ADD_SIGNAL(MethodInfo("animation_node_renamed", PropertyInfo(Variant::INT, "object_id"), PropertyInfo(Variant::STRING, "old_name"), PropertyInfo(Variant::STRING, "new_name")));
	ADD_SIGNAL(MethodInfo("animation_node_removed", PropertyInfo(Variant::INT, "object_id"), PropertyInfo(Variant::STRING, "node_name")));

	BIND_ENUM_VALUE(FILTER_IGNORE);
	BIND_ENUM_VALUE(FILTER_PASS);
	BIND_ENUM_VALUE(FILTER_STOP);
	BIND_ENUM_VALUE(FILTER_BLEND);
}

AnimationNode::AnimationNode() {
}

////////////////////

void AnimationRootNode::_add_node(const Ref<AnimationNode> &in_node_arg) {
	in_node_arg->connect(CACHED_NAME("tree_changed"), member_callable(this, &AnimationRootNode::_tree_changed), CONNECT_REFERENCE_COUNTED);
	in_node_arg->connect(CACHED_NAME("node_updated"), member_callable(this, &AnimationRootNode::_node_updated), CONNECT_REFERENCE_COUNTED);
	in_node_arg->connect(CACHED_NAME("animation_node_renamed"), member_callable(this, &AnimationRootNode::_animation_node_renamed), CONNECT_REFERENCE_COUNTED);
	in_node_arg->connect(CACHED_NAME("animation_node_removed"), member_callable(this, &AnimationRootNode::_animation_node_removed), CONNECT_REFERENCE_COUNTED);
}

void AnimationRootNode::_remove_node(const Ref<AnimationNode> &in_node_arg) {
	in_node_arg->disconnect(CACHED_NAME("tree_changed"), member_callable(this, &AnimationRootNode::_tree_changed));
	in_node_arg->disconnect(CACHED_NAME("node_updated"), member_callable(this, &AnimationRootNode::_node_updated));
	in_node_arg->disconnect(CACHED_NAME("animation_node_renamed"), member_callable(this, &AnimationRootNode::_animation_node_renamed));
	in_node_arg->disconnect(CACHED_NAME("animation_node_removed"), member_callable(this, &AnimationRootNode::_animation_node_removed));
}

void AnimationRootNode::_tree_changed() {
	emit_signal(CACHED_NAME("tree_changed"));
}

void AnimationRootNode::_node_updated(const ObjectID &in_oid_arg) {
	emit_signal(CACHED_NAME("node_updated"), in_oid_arg);
}

void AnimationRootNode::_animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) {
	emit_signal(CACHED_NAME("animation_node_renamed"), in_oid_arg, in_old_name, in_new_name);
}

void AnimationRootNode::_animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) {
	emit_signal(CACHED_NAME("animation_node_removed"), in_oid_arg, in_node_arg);
}

////////////////////

void AnimationTree::set_root_animation_node(const Ref<AnimationRootNode> &in_animation_node) {
	if (root_animation_node.is_valid()) {
		root_animation_node->disconnect(CACHED_NAME("tree_changed"), member_callable(this, &AnimationTree::_tree_changed));
		root_animation_node->disconnect(CACHED_NAME("node_updated"), member_callable(this, &AnimationTree::_node_updated));
		root_animation_node->disconnect(CACHED_NAME("animation_node_renamed"), member_callable(this, &AnimationTree::_animation_node_renamed));
		root_animation_node->disconnect(CACHED_NAME("animation_node_removed"), member_callable(this, &AnimationTree::_animation_node_removed));
	}

	root_animation_node = in_animation_node;

	if (root_animation_node.is_valid()) {
		root_animation_node->connect(CACHED_NAME("tree_changed"), member_callable(this, &AnimationTree::_tree_changed));
		root_animation_node->connect(CACHED_NAME("node_updated"), member_callable(this, &AnimationTree::_node_updated));
		root_animation_node->connect(CACHED_NAME("animation_node_renamed"), member_callable(this, &AnimationTree::_animation_node_renamed));
		root_animation_node->connect(CACHED_NAME("animation_node_removed"), member_callable(this, &AnimationTree::_animation_node_removed));
	}

	properties_dirty = true;

	update_configuration_warnings();
}

Ref<AnimationRootNode> AnimationTree::get_root_animation_node() const {
	return root_animation_node;
}

bool AnimationTree::_blend_pre_process(double in_delta_arg, int in_track_count, const AHashMap<EntityPath, int> &in_track_map) {
	_update_properties(); // If properties need updating, update them.

	if (root_animation_node.is_null()) {
		process_state = AnimationNode::ProcessState();
		return false; // Abort after _update_properties() and init process_state.
	}

	if (validation_dirty) {
		_update_connections();
		validation_dirty = false;
	}

	AnimationNodeInstance &instance = get_node_instance_by_path(CACHED_NAME(Animation::PARAMETERS_BASE_PATH.ascii().get_data()));

	{ // Setup.
		process_pass++;
		if (unlikely(process_pass == 0)) {
			process_pass = 1;
		}

		// Init process state.
		process_state = AnimationNode::ProcessState();
		process_state.tree = this;
		process_state.valid = true;
		process_state.invalid_instances.clear();
		process_state.last_pass = process_pass;
		process_state.track_map = &in_track_map;
		process_state.track_map_updated = track_map_version != last_track_map_version;
		process_state.is_testing = false;

		last_track_map_version = track_map_version;

		// Init node state for root AnimationNode.
		instance.track_weights.resize(in_track_count);
		real_t *src_blendsw = instance.track_weights.ptr();
		for (int i = 0; i < in_track_count; i++) {
			src_blendsw[i] = 1.0; // By default all go to 1 for the root input.
		}
		instance.blended = true;
		instance.path = CACHED_NAME(Animation::PARAMETERS_BASE_PATH.ascii().get_data());
	}

	// Process.
	{
		PlaybackInfo pi;
		pi.delta = in_delta_arg;

		if (started) {
			started = false;
			// If started, seek.
			pi.seeked = true;
		} else {
			pi.seeked = false;
		}

		AnimationNode::tls_process_state = &process_state;
		root_animation_node->_pre_process(process_state, instance, pi, false);
		AnimationNode::tls_process_state = nullptr;
	}

	if (!process_state.valid) {
		return false; // State is not valid, abort process.
	}

	return true;
}

void AnimationTree::_set_active(bool in_active) {
	_set_process(in_active);
	started = in_active;
}

void AnimationTree::set_advance_expression_base_node(const EntityPath &in_path) {
	advance_expression_base_node = in_path;
}

EntityPath AnimationTree::get_advance_expression_base_node() const {
	return advance_expression_base_node;
}

bool AnimationTree::is_state_invalid() const {
	return !process_state.valid;
}

const AHashMap<StringName, AnimationNode::InvalidInstance> &AnimationTree::get_invalid_instances() const {
	return process_state.invalid_instances;
}

PackedStringArray AnimationTree::get_configuration_warnings() const {
	PackedStringArray warnings = AnimationMixer::get_configuration_warnings();
	if (root_animation_node.is_null()) {
		warnings.push_back(RTR("No root AnimationNode for the graph is set."));
	}
	return warnings;
}

void AnimationTree::_tree_changed() {
	if (properties_dirty) {
		return;
	}

	member_callable(this, &AnimationTree::_update_properties).call_deferred();
	properties_dirty = true;
}

void AnimationTree::_node_updated(const ObjectID &in_oid_arg) {
	// This is for when the animation in AnimationNodeAnimation changes.
	// or a connection in AnimationNodeBlendTree changes.

	// Ideally, we would only validate relevant instances, but for now, revalidate all.
	validation_dirty = true;
}

void AnimationTree::_animation_node_renamed(const ObjectID &in_oid_arg, const String &in_old_name, const String &in_new_name) {
	//print_line("Entity: " + ObjectRegistry::get_instance(in_oid_arg)->get_class() + " (" + itos(in_oid_arg) + ") renamed: " + in_old_name + " -> " + in_new_name);
	for (const StringName &pp : instance_paths[in_oid_arg]) {
		String parent_path = pp;
		String old_base = parent_path + in_old_name;
		String new_base = parent_path + in_new_name;
		//print_line(" - Updating " + pp + ": " + old_base + " -> " + new_base);
		for (const PropertyInfo &E : properties) {
			if (E.name.begins_with(old_base)) {
				StringName old_name = E.name;
				StringName new_name = E.name.replace_first(old_base, new_base);
				const Pair<Variant, bool> temp_copy = property_map[old_name];
				//print_line("   - Property: " + String(old_name) + " -> " + String(new_name));
				property_map[new_name] = temp_copy;
				property_map.erase(old_name);
			}
		}
	}

	// Update tree second.
	properties_dirty = true;
	_update_properties();
}

void AnimationTree::_animation_node_removed(const ObjectID &in_oid_arg, const StringName &in_node_arg) {
	for (const StringName &parent_path : instance_paths[in_oid_arg]) {
		String base_path = String(parent_path) + String(in_node_arg) + "/";

		for (const PropertyInfo &E : properties) {
			if (E.name.begins_with(base_path)) {
				property_map.erase(E.name);
			}
		}
	}

	// Update tree second.
	properties_dirty = true;
	_update_properties();
}

void AnimationTree::_update_properties_for_node(const StringName &in_base_path, const Ref<AnimationNode> &in_node_arg) const {
	RETURN_IF(in_node_arg.is_null());

	instance_paths[in_node_arg->get_instance_id()].insert(in_base_path);

	const String base_path_str = in_base_path;

	AnimationNodeInstance &instance = instance_map[in_base_path];
	instance.path = in_base_path;
	instance.resource = in_node_arg;

#ifdef ENABLE_ACTIVITY_TRACKING
	if (in_node_arg->get_input_count()) {
		for (int i = 0; i < in_node_arg->get_input_count(); i++) {
			AnimationNodeInstance::Activity a;
			a.activity = 0;
			a.last_pass = 0;
			instance.input_activity.push_back(a);
		}
	}
#endif

	LocalVector<PropertyInfo> plist;
	in_node_arg->get_parameter_list(&plist);
	for (PropertyInfo &pinfo : plist) {
		StringName pname = pinfo.name;
		StringName key = base_path_str + pname;

		Pair<Variant, bool> *param = property_map.getptr(key);
		if (!param) {
			param = &property_map.insert(key, Pair<Variant, bool>())->value;
			param->first = in_node_arg->get_parameter_default_value(pname);
			param->second = in_node_arg->is_parameter_read_only(pname);
		}

		pinfo.name = key;
		properties.push_back(pinfo);
	}

	LocalVector<AnimationNode::ChildNode> children;
	in_node_arg->get_child_nodes(&children);

	// These have to be done in two passes, because _update_properties_for_node invalidates the instance reference.
	for (const AnimationNode::ChildNode &E : children) {
		CONTINUE_IF(E.name.is_empty());
		instance.child_instances[E.name] = nullptr; // Will be set in _update_properties
	}

	for (const AnimationNode::ChildNode &E : children) {
		const StringName child_path = base_path_str + E.name + "/";
		_update_properties_for_node(child_path, E.node);
	}
}

void AnimationTree::_update_properties() const {
	if (!properties_dirty) {
		return;
	}

	// if properties are dirty, so is the validation state.
	validation_dirty = true;
	properties.clear();
	instance_map.clear();
	instance_paths.clear();

	if (root_animation_node.is_valid()) {
		_update_properties_for_node(Animation::PARAMETERS_BASE_PATH, root_animation_node);

		// Now that the properties and instances are stable, we can update them.
		for (KeyValue<StringName, AnimationNodeInstance> &E : instance_map) {
			const String &instance_path = E.key;
			AnimationNodeInstance &instance = E.value;

			// Update children.
			for (KeyValue<StringName, AnimationNodeInstance *> &kv : instance.child_instances) {
				const StringName child_path = instance_path + kv.key + "/";
				kv.value = instance_map.getptr(child_path);
				CRASH_IF(!kv.value); // Shouldn't ever happen.
			}

			// Now properties.
			const Ref<AnimationNode> &node = instance.resource;
			RETURN_IF(node.is_null());

			instance.parameter_ptrs_by_slot.resize_initialized(AnimationNodeInstance::SLOT_MAX);
			LocalVector<PropertyInfo> plist;
			node->get_parameter_list(&plist);
			for (const PropertyInfo &pinfo : plist) {
				StringName pname = pinfo.name;

				Pair<Variant, bool> *pair = property_map.getptr(instance_path + pname);
				CRASH_IF(!pair); // Shouldn't ever happen.

				instance.property_ptrs[pname] = &pair->first;

				// Some of these get special treatment.
				instance.maybe_bind_slot_property(pname, &pair->first);
			}
		}
	}

	properties_dirty = false;

	const_cast<AnimationTree *>(this)->notify_property_list_changed();
}

void AnimationTree::_update_connections() {
	for (KeyValue<StringName, AnimationNodeInstance> &E : instance_map) {
		AnimationNodeInstance &parent_instance = E.value;

		const AnimationNodeBlendTree *blend_tree = Object::cast_to<AnimationNodeBlendTree>(parent_instance.resource.ptr());

		if (!blend_tree) {
			continue;
		}

		{
			const LocalVector<StringName> *output_connections = blend_tree->get_node_connection_array(SCENE_NAME(output));
			parent_instance.connection_instances.resize(1);
			AnimationNodeInstance *connected_instance = parent_instance.get_child_instance_by_path_or_null(output_connections->operator[](0));
			parent_instance.connection_instances[0] = connected_instance;
		}

		for (const KeyValue<StringName, AnimationNodeInstance *> &kv : parent_instance.child_instances) {
			AnimationNodeInstance *child_instance = kv.value;
			const LocalVector<StringName> &child_connections = *blend_tree->get_node_connection_array(kv.key);
			child_instance->connection_instances.clear();
			child_instance->connection_instances.resize(child_connections.size());
			for (uint32_t input = 0; input < child_connections.size(); input++) {
				const StringName &connected_node_name = child_connections[input];
				AnimationNodeInstance *connected_instance = parent_instance.get_child_instance_by_path_or_null(connected_node_name);
				child_instance->connection_instances[input] = connected_instance;
			}
		}
	}
}

void AnimationTree::_add_validation_error(const StringName &in_path, const String &in_error_arg, int in_input_index) const {
	AnimationNode::InvalidInstance &invalid_instance = process_state.invalid_instances[in_path];

	if (in_input_index == -1) {
		if (invalid_instance.errors.find(in_error_arg) == -1) {
			invalid_instance.errors.push_back(in_error_arg);
		}
	} else {
		for (const AnimationNode::InvalidInstance::InputError &E : invalid_instance.input_errors) {
			if (E.index == in_input_index) {
				return;
			}
		}
		invalid_instance.input_errors.push_back({ in_input_index, in_error_arg });
	}
}

void AnimationTree::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_setup_animation_player();
			if (active) {
				_set_process(true);
			}
		} break;
	}
}

void AnimationTree::set_animation_player(const EntityPath &in_path) {
	animation_player = in_path;
	if (in_path.is_empty()) {
		set_root_node(EntityPath(".."));
		while (animation_libraries.size()) {
			remove_animation_library(animation_libraries[0].name);
		}
	}
	emit_signal(CACHED_NAME("animation_player_changed")); // Needs to unpin AnimationPlayerEditor.
	_setup_animation_player();
	notify_property_list_changed();
}

EntityPath AnimationTree::get_animation_player() const {
	return animation_player;
}

void AnimationTree::_setup_animation_player() {
	if (!is_inside_stage()) {
		return;
	}

	cache_valid = false;

	if (animation_player.is_empty()) {
		clear_caches();
		return;
	}

	// Using AnimationPlayer here is for compatibility. Changing to AnimationMixer needs extra work like error handling.
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(get_entity_or_null(animation_player));
	if (player) {
		if (!player->is_connected(CACHED_NAME("caches_cleared"), member_callable(this, &AnimationTree::_setup_animation_player))) {
			player->connect(CACHED_NAME("caches_cleared"), member_callable(this, &AnimationTree::_setup_animation_player), CONNECT_DEFERRED);
		}
		if (!player->is_connected(CACHED_NAME("animation_list_changed"), member_callable(this, &AnimationTree::_setup_animation_player))) {
			player->connect(CACHED_NAME("animation_list_changed"), member_callable(this, &AnimationTree::_setup_animation_player), CONNECT_DEFERRED);
		}
		Entity *root = player->get_entity_or_null(player->get_root_node());
		if (root) {
			set_root_node(get_path_to(root, true));
		}
		while (animation_libraries.size()) {
			remove_animation_library(animation_libraries[0].name);
		}
		LocalVector<StringName> list;
		player->get_animation_library_list(&list);
		for (const StringName &E : list) {
			Ref<AnimationLibrary> lib = player->get_animation_library(E);
			if (lib.is_valid()) {
				add_animation_library(E, lib);
			}
		}
	}

	clear_caches();
}

// `libraries` is a dynamic property, so we can't use `_validate_property` to change it.
uint32_t AnimationTree::_get_libraries_property_usage() const {
	if (!animation_player.is_empty()) {
		return PROPERTY_USAGE_READ_ONLY;
	}
	return PROPERTY_USAGE_STORAGE;
}

void AnimationTree::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	if (!animation_player.is_empty()) {
		if (in_property.name == "root_node") {
			in_property.usage |= PROPERTY_USAGE_READ_ONLY;
		}
	}
}

bool AnimationTree::_set(const StringName &in_name_arg, const Variant &in_value) {
	_update_properties();

	if (Pair<Variant, bool> *property_ptr = property_map.getptr(in_name_arg)) {
		Pair<Variant, bool> *&pair = property_ptr;
		if (is_inside_stage() && pair->second) {
			return false; // Prevent to set property by user.
		}

		Variant &prop = pair->first;
		// Only copy variant if needed.
		if (Animation::needs_type_cast(prop, in_value)) {
			Variant value = in_value;
			if (Animation::validate_type_match(prop, value)) {
				prop = value;
			}
		} else {
			prop = in_value;
		}

		return true;
	}

	return false;
}

bool AnimationTree::_get(const StringName &in_name_arg, Variant &out_ret) const {
	_update_properties();

	if (const Pair<Variant, bool> *p = property_map.getptr(in_name_arg)) {
		out_ret = p->first;
		return true;
	}

	return false;
}

void AnimationTree::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	_update_properties();

	for (const PropertyInfo &E : properties) {
		in_list_arg->push_back(E);
	}
}

#ifdef ENABLE_ACTIVITY_TRACKING
real_t AnimationTree::get_connection_activity(const StringName &in_path, int in_connection) const {
	const AnimationNodeInstance *a = get_node_instance_by_path_or_null(in_path);
	if (!a) {
		return 0;
	}

	const LocalVector<AnimationNodeInstance::Activity> &activity = a->input_activity;
	if (in_connection < 0 || in_connection >= (int64_t)activity.size() || activity[in_connection].last_pass != process_pass) {
		return 0;
	}

	return activity[in_connection].activity;
}
#endif

#ifdef TOOLS_ENABLED
String AnimationTree::get_editor_error_message() const {
	if (!is_active()) {
		return TTR("The AnimationTree is inactive.\nActivate it in the inspector to enable playback; check node warnings if activation fails.");
	} else if (!is_enabled()) {
		return TTR("The AnimationTree node (or one of its ancestors) has its process mode set to Disabled.\nChange the process mode in the inspector to allow playback.");
	}

	return "";
}
#endif

void AnimationTree::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tree_root", "animation_node"), &AnimationTree::set_root_animation_node);
	ClassRegistry::bind_method(D_METHOD("get_tree_root"), &AnimationTree::get_root_animation_node);

	ClassRegistry::bind_method(D_METHOD("set_advance_expression_base_node", "path"), &AnimationTree::set_advance_expression_base_node);
	ClassRegistry::bind_method(D_METHOD("get_advance_expression_base_node"), &AnimationTree::get_advance_expression_base_node);

	ClassRegistry::bind_method(D_METHOD("set_animation_player", "path"), &AnimationTree::set_animation_player);
	ClassRegistry::bind_method(D_METHOD("get_animation_player"), &AnimationTree::get_animation_player);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "tree_root", PROPERTY_HINT_RESOURCE_TYPE, AnimationRootNode::get_static_class_name()), "set_tree_root", "get_tree_root");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "advance_expression_base_node", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Entity"), "set_advance_expression_base_node", "get_advance_expression_base_node");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "anim_player", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "AnimationPlayer"), "set_animation_player", "get_animation_player");

	ADD_SIGNAL(MethodInfo("animation_player_changed"));
}

AnimationTree::AnimationTree() {
	deterministic = true;
	callback_mode_discrete = ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS;
}

AnimationTree::~AnimationTree() {
}
