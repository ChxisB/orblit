/**************************************************************************/
/*  gltf_animation_export.cpp                                             */

#include "gltf_animation_export.h"

#include "gltf_animation_sampling.h"
#include "gltf_document.h"
#include "gltf_template_convert.h"
#include "structures/gltf_accessor.h"
#include "structures/gltf_node.h"
#include "structures/gltf_object_model_property.h"
#include "structures/gltf_skeleton.h"

#include "scene/animation/animation_player.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

namespace gltf_animation_export_detail {

static constexpr const char *AXES[] = { "x", "y", "z", "w" };

static GLTFAccessorIndex _encode(const Ref<GLTFState> &in_state, const Vector<Vector3> &in_values) {
	return GLTFAccessor::encode_new_accessor_from_vector3s(in_state, in_values);
}

static GLTFAccessorIndex _encode(const Ref<GLTFState> &in_state, const Vector<Quaternion> &in_values) {
	return GLTFAccessor::encode_new_accessor_from_quaternions(in_state, in_values);
}

static GLTFAccessorIndex _encode(const Ref<GLTFState> &in_state, const Vector<double> &in_values) {
	return GLTFAccessor::encode_new_accessor_from_float64s(in_state, in_values);
}

static void _add_channel(const Dictionary &in_sampler, const Dictionary &in_target, Array &io_channels, Array &io_samplers) {
	Dictionary channel;
	channel["sampler"] = io_samplers.size();
	channel["target"] = in_target;
	io_channels.push_back(channel);
	io_samplers.push_back(in_sampler);
}

static Dictionary _node_target(const char *in_path, GLTFNodeIndex in_node) {
	Dictionary target;
	target["path"] = in_path;
	target["node"] = in_node;
	return target;
}

// Calls `in_read` at the export's bake rate over the whole animation, and keeps
// the times at which it had a value. The baked keys are linear ones.
template <typename Source, typename T, typename Read>
static void _bake(const Source &in_source, GLTFAnimation::Channel<T> &io_channel, const char *in_label, Read in_read) {
	io_channel.interpolation = GLTFAnimation::INTERP_LINEAR;
	io_channel.times.clear();
	io_channel.values.clear();
	const Ref<Animation> &animation = in_source.animation;
	gltf_sampling::for_each_step(0.0, animation->get_length(), 1.0 / in_source.state->get_bake_fps(), [&](double in_time) {
		T value;
		if (in_read(in_time, value)) {
			io_channel.values.push_back(value);
			io_channel.times.push_back(in_time);
		} else {
			PRINT_ERROR(vformat("Error interpolating animation %s %s track %d at time %f", animation->get_name(), in_label, in_source.track, in_time));
		}
	});
}

// glTF has no engine-style cubic curve, so those are baked to linear keys.
template <typename Source, typename T>
static void _convert_3d_keys(const Source &in_source, GLTFAnimation::Channel<T> &io_channel, const char *in_label, Error (Animation::*in_interpolate)(int, double, T *, bool) const, Error (Animation::*in_get_key)(int, int, T *) const) {
	const Animation *animation = in_source.animation.ptr();
	if (in_source.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE) {
		_bake(in_source, io_channel, in_label, [&](double in_time, T &out_value) {
			return (animation->*in_interpolate)(in_source.track, in_time, &out_value, false) == OK;
		});
		return;
	}
	io_channel.times = in_source.times;
	io_channel.values.resize(in_source.times.size());
	io_channel.interpolation = in_source.interpolation;
	for (int key = 0; key < in_source.times.size(); key++) {
		T value;
		CONTINUE_IF((animation->*in_get_key)(in_source.track, key, &value) != OK);
		io_channel.values.write[key] = value;
	}
}

struct ValueType {
	Variant::Type type;
	const char *label;
};

// A value track that animates one part of a transform. Cubic keys are baked.
template <typename Source, typename T, typename Read>
static void _convert_value_keys(const Source &in_source, GLTFAnimation::Channel<T> &io_channel, const ValueType &in_type, Read in_read) {
	const Ref<Animation> &animation = in_source.animation;
	io_channel.interpolation = in_source.interpolation;
	io_channel.times = in_source.times;
	io_channel.values.resize(in_source.times.size());
	if (in_source.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE) {
		_bake(in_source, io_channel, in_type.label, [&](double in_time, T &out_value) {
			const Variant value = animation->value_track_interpolate(in_source.track, in_time, false);
			if (value.get_type() != in_type.type) {
				return false;
			}
			out_value = in_read(value);
			return true;
		});
		return;
	}
	for (int key = 0; key < in_source.times.size(); key++) {
		io_channel.values.write[key] = in_read(animation->track_get_key_value(in_source.track, key));
	}
}

static Vector3 _read_vector3(const Variant &in_value) {
	const Vector3 value = in_value;
	return value;
}

static Quaternion _read_quaternion(const Variant &in_value) {
	const Quaternion value = in_value;
	return value;
}

static Quaternion _read_radians(const Variant &in_value) {
	return Quaternion::from_euler(_read_vector3(in_value));
}

static Quaternion _read_degrees(const Variant &in_value) {
	Vector3 euler = in_value;
	euler *= Math::TAU / 360.0;
	return Quaternion::from_euler(euler);
}

// A channel with one key per baked frame, for bezier curves to write into.
template <typename Source, typename T>
static void _start_curve(const Source &in_source, GLTFAnimation::Channel<T> &io_channel) {
	const double fps = in_source.state->get_bake_fps();
	const int frame_count = in_source.animation->get_length() * fps;
	io_channel.interpolation = in_source.interpolation;
	io_channel.times.resize(frame_count);
	for (int frame = 0; frame < frame_count; frame++) {
		io_channel.times.write[frame] = frame / fps;
	}
	io_channel.values.resize(frame_count);
}

// A bezier track holds one component, named by the second subname.
template <typename Source, typename T>
static void _apply_curve(const Source &in_source, GLTFAnimation::Channel<T> &io_channel, int in_component_count) {
	const Vector<StringName> subnames = in_source.path.get_subnames();
	int axis = 0;
	while (axis < in_component_count && !(subnames.size() == 2 && subnames[1] == StringName(AXES[axis]))) {
		axis++;
	}
	if (axis == in_component_count) {
		return;
	}
	const double fps = in_source.state->get_bake_fps();
	const int frame_count = MIN(int(in_source.animation->get_length() * fps), int(io_channel.values.size()));
	for (int frame = 0; frame < frame_count; frame++) {
		T value = io_channel.values[frame];
		value[axis] = in_source.animation->bezier_track_interpolate(in_source.track, frame / fps);
		io_channel.values.write[frame] = value;
	}
}

// A blend shape is keyed on a track of its own type, or on a plain value track.
template <typename Source>
static void _bake_weight(const Source &in_source, int in_shape_track, GLTFAnimation::Channel<real_t> &io_channel) {
	const Animation *animation = in_source.animation.ptr();
	const bool is_shape_track = animation->track_get_type(in_shape_track) == Animation::TYPE_BLEND_SHAPE;
	_bake(in_source, io_channel, "blend shape", [&](double in_time, real_t &out_value) {
		if (is_shape_track) {
			float weight = 0.0f;
			const bool found = animation->try_blend_shape_track_interpolate(in_shape_track, in_time, &weight) == OK;
			out_value = weight;
			return found;
		}
		const Variant value = animation->value_track_interpolate(in_shape_track, in_time, false);
		out_value = value;
		return value.get_type() == Variant::FLOAT;
	});
}

} // namespace gltf_animation_export_detail

using namespace gltf_animation_export_detail;

GLTFNodeIndex GLTFAnimationExport::_find_node_index(const Ref<GLTFState> &in_state, const Vector<StringName> &in_subnames, const Entity *in_node) {
	// A bone is addressed as `A/B/Skeleton3D:bone_name`.
	const Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node);
	if (skeleton && in_subnames.size() == 1) {
		const String &bone_name = in_subnames[0];
		const int32_t bone = skeleton->find_bone(bone_name);
		if (bone != -1) {
			for (const Ref<GLTFSkeleton> &gltf_skeleton : in_state->skeletons) {
				if (skeleton == gltf_skeleton->orblit_skeleton) {
					return gltf_skeleton->orblit_bone_node[bone];
				}
			}
			RETURN_VALUE_AFTER_ERROR_MSG(-1, vformat("glTF: Found a bone %s in a Skeleton3D that wasn't in the GLTFState. Ensure that all nodes referenced by the AnimationPlayer are in the scene you are exporting.", bone_name));
		}
	}
	for (const KeyValue<GLTFNodeIndex, Entity *> &scene_node : in_state->scene_nodes) {
		if (scene_node.value == in_node) {
			return scene_node.key;
		}
	}
	RETURN_VALUE_AFTER_ERROR_MSG(-1, vformat("glTF: A node was animated, but it wasn't found in the GLTFState. Ensure that all nodes referenced by the AnimationPlayer are in the scene you are exporting."));
}

// The first blend shape track met for a mesh exports all of its blend shapes.
void GLTFAnimationExport::_convert_blend_shapes(const Source &in_source) {
	const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_source.node);
	RETURN_IF_MSG(!instance, "glTF: Animation had a Blend Shape track, but the node wasn't a MeshInstance3D. Ignoring this track.");
	const Ref<Mesh> mesh = instance->get_mesh();
	RETURN_IF(mesh.is_null());
	GLTFNodeIndex node_index = -1;
	for (const KeyValue<GLTFNodeIndex, Entity *> &scene_node : in_source.state->scene_nodes) {
		if (scene_node.value == in_source.node) {
			node_index = scene_node.key;
		}
	}
	RETURN_IF(node_index == -1);
	HashMap<int, GLTFAnimation::NodeTrack> &node_tracks = in_source.output->get_node_tracks();
	const Ref<Animation> &animation = in_source.animation;
	GLTFAnimation::NodeTrack track;
	if (node_tracks.has(node_index)) {
		track = node_tracks[node_index];
	}
	RETURN_IF(!track.weight_tracks.is_empty());
	for (int shape = 0; shape < mesh->get_blend_shape_count(); shape++) {
		const String shape_name = mesh->get_blend_shape_name(shape);
		int shape_track = animation->find_track(EntityPath(in_source.path.get_names(), { shape_name }, false), Animation::TYPE_BLEND_SHAPE);
		if (shape_track == -1) {
			shape_track = animation->find_track(EntityPath(in_source.path.get_names(), { "blend_shapes/" + shape_name }, false), Animation::TYPE_VALUE);
		}
		GLTFAnimation::Channel<real_t> weight;
		if (shape_track == -1) {
			// Every shape needs a channel, so an untracked one is held at zero.
			weight.times = { 0.0, 0.0 };
			weight.values = { 0.0f, 0.0f };
		} else if (in_source.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE) {
			_bake_weight(in_source, shape_track, weight);
		} else {
			weight.interpolation = in_source.interpolation;
			for (int key = 0; key < animation->track_get_key_count(shape_track); key++) {
				weight.times.push_back(animation->track_get_key_time(shape_track, key));
				weight.values.push_back(animation->track_get_key_value(shape_track, key));
			}
		}
		track.weight_tracks.push_back(weight);
	}
	node_tracks[node_index] = track;
}

void GLTFAnimationExport::_convert_transform_values(const Source &in_source, GLTFAnimation::NodeTrack &io_track) {
	const Ref<Animation> &animation = in_source.animation;
	const int key_count = in_source.times.size();
	const auto prepare = [&](auto &io_channel) {
		io_channel.interpolation = in_source.interpolation;
		io_channel.times = in_source.times;
		io_channel.values.resize(key_count);
	};
	prepare(io_track.position_track);
	prepare(io_track.rotation_track);
	prepare(io_track.scale_track);
	if (in_source.interpolation != GLTFAnimation::INTERP_CUBIC_SPLINE) {
		for (int key = 0; key < key_count; key++) {
			const Transform3D transform = animation->track_get_key_value(in_source.track, key);
			io_track.position_track.values.write[key] = transform.get_origin();
			io_track.rotation_track.values.write[key] = transform.basis.get_rotation_quaternion();
			io_track.scale_track.values.write[key] = transform.basis.get_scale();
		}
		return;
	}
	const auto clear = [](auto &io_channel) {
		io_channel.interpolation = GLTFAnimation::INTERP_LINEAR;
		io_channel.times.clear();
		io_channel.values.clear();
	};
	clear(io_track.position_track);
	clear(io_track.rotation_track);
	clear(io_track.scale_track);
	gltf_sampling::for_each_step(0.0, animation->get_length(), 1.0 / in_source.state->get_bake_fps(), [&](double in_time) {
		const Variant value = animation->value_track_interpolate(in_source.track, in_time, false);
		if (value.get_type() != Variant::TRANSFORM3D) {
			PRINT_ERROR(vformat("Error interpolating animation %s transform track %d at time %f", animation->get_name(), in_source.track, in_time));
			return;
		}
		const Transform3D transform = value;
		io_track.position_track.values.push_back(transform.get_origin());
		io_track.position_track.times.push_back(in_time);
		io_track.rotation_track.values.push_back(transform.basis.get_rotation_quaternion());
		io_track.rotation_track.times.push_back(in_time);
		io_track.scale_track.values.push_back(transform.basis.get_scale());
		io_track.scale_track.times.push_back(in_time);
	});
}

bool GLTFAnimationExport::_try_convert_value_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track) {
	const StringName property = in_source.path.get_subnames()[0];
	if (property == "position") {
		_convert_value_keys(in_source, io_track.position_track, { Variant::VECTOR3, "value position" }, _read_vector3);
	} else if (property == "quaternion") {
		_convert_value_keys(in_source, io_track.rotation_track, { Variant::QUATERNION, "value rotation" }, _read_quaternion);
	} else if (property == "rotation") {
		_convert_value_keys(in_source, io_track.rotation_track, { Variant::VECTOR3, "value rotation" }, _read_radians);
	} else if (property == "rotation_degrees") {
		_convert_value_keys(in_source, io_track.rotation_track, { Variant::VECTOR3, "value rotation" }, _read_degrees);
	} else if (property == "scale") {
		_convert_value_keys(in_source, io_track.scale_track, { Variant::VECTOR3, "scale" }, _read_vector3);
	} else if (property == "transform") {
		_convert_transform_values(in_source, io_track);
	} else {
		return false;
	}
	return true;
}

bool GLTFAnimationExport::_try_convert_bezier_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track) {
	const StringName property = in_source.path.get_subnames()[0];
	if (property == "position") {
		if (io_track.position_track.times.is_empty()) {
			_start_curve(in_source, io_track.position_track);
		}
		_apply_curve(in_source, io_track.position_track, 3);
	} else if (property == "quaternion") {
		if (io_track.rotation_track.times.is_empty()) {
			_start_curve(in_source, io_track.rotation_track);
		}
		_apply_curve(in_source, io_track.rotation_track, 4);
	} else if (property == "scale") {
		if (io_track.scale_track.times.is_empty()) {
			_start_curve(in_source, io_track.scale_track);
			io_track.scale_track.values.fill(Vector3(1, 1, 1));
		}
		_apply_curve(in_source, io_track.scale_track, 3);
	} else {
		return false;
	}
	return true;
}

bool GLTFAnimationExport::_try_convert_node_track(const Source &in_source, GLTFAnimation::NodeTrack &io_track) {
	const Animation::TrackType type = in_source.animation->track_get_type(in_source.track);
	switch (type) {
		case Animation::TYPE_SCALE_3D:
			_convert_3d_keys(in_source, io_track.scale_track, "scale", &Animation::try_scale_track_interpolate, &Animation::scale_track_get_key);
			return true;
		case Animation::TYPE_POSITION_3D:
			_convert_3d_keys(in_source, io_track.position_track, "position", &Animation::try_position_track_interpolate, &Animation::position_track_get_key);
			return true;
		case Animation::TYPE_ROTATION_3D:
			_convert_3d_keys(in_source, io_track.rotation_track, "value rotation", &Animation::try_rotation_track_interpolate, &Animation::rotation_track_get_key);
			return true;
		default:
			break;
	}
	if (in_source.path.get_subnames().is_empty()) {
		return false;
	}
	if (type == Animation::TYPE_VALUE) {
		return _try_convert_value_track(in_source, io_track);
	}
	return type == Animation::TYPE_BEZIER && _try_convert_bezier_track(in_source, io_track);
}

void GLTFAnimationExport::_convert_pointer_track(const Source &in_source) {
	const Ref<GLTFObjectModelProperty> property = GLTFDocument::export_object_model_property(in_source.state, in_source.path, in_source.node, in_source.node_index);
	if (property.is_null() || !property->has_json_pointers()) {
		return;
	}
	GLTFAnimation::Channel<Variant> channel;
	channel.interpolation = in_source.interpolation;
	// KHR_animation_pointer requires STEP for whole numbers and booleans.
	const GLTFObjectModelProperty::GLTFObjectModelType type = property->get_object_model_type();
	if (type == GLTFObjectModelProperty::GLTF_OBJECT_MODEL_TYPE_BOOL || type == GLTFObjectModelProperty::GLTF_OBJECT_MODEL_TYPE_INT) {
		channel.interpolation = GLTFAnimation::INTERP_STEP;
		if (in_source.interpolation != GLTFAnimation::INTERP_STEP) {
			PRINT_WARNING(vformat("glTF export: Animation track %d on property %s is animating an int or bool, so it MUST use STEP interpolation (Orblit \"Nearest\"), but the track in the Orblit AnimationPlayer is using a different interpolation. Forcing STEP interpolation. Correct this track's interpolation in the source AnimationPlayer to avoid this warning.", in_source.track, String(in_source.path)));
		}
	}
	channel.times = in_source.times;
	channel.values.resize(in_source.times.size());
	const Ref<Expression> expression = property->get_orblit_to_gltf_expression();
	// The expression may read other properties of the animated object.
	Object *base = nullptr;
	if (expression.is_valid()) {
		Ref<Resource> resource;
		Vector<StringName> leftover;
		base = in_source.root->get_entity_and_resource(in_source.path, resource, leftover);
		if (resource.is_valid()) {
			base = resource.ptr();
		}
	}
	for (int key = 0; key < in_source.times.size(); key++) {
		Variant value = in_source.animation->track_get_key_value(in_source.track, key);
		if (expression.is_valid()) {
			value = expression->execute({ value }, base);
		}
		channel.values.write[key] = value;
	}
	for (const PackedStringArray &split : property->get_json_pointers()) {
		const String pointer = "/" + String("/").join(split);
		in_source.state->object_model_properties[pointer] = property;
		in_source.output->get_pointer_tracks()[pointer] = channel;
	}
}

void GLTFAnimationExport::_convert_track(Source &io_source, AnimationPlayer *in_player) {
	const EntityPath root_path = in_player->get_root_node();
	io_source.root = in_player->get_entity_or_null(root_path);
	RETURN_IF_MSG(!io_source.root, "glTF: Cannot get root node for animation player: " + String(root_path));
	io_source.node = io_source.root->get_entity_or_null(io_source.path);
	RETURN_IF_MSG(!io_source.node, "glTF: Cannot get node for animated track using path: " + String(io_source.path));
	const Ref<Animation> &animation = io_source.animation;
	io_source.interpolation = GLTFAnimation::orblit_to_gltf_interpolation(animation, io_source.track);
	const Vector<StringName> subnames = io_source.path.get_subnames();
	const Animation::TrackType type = animation->track_get_type(io_source.track);
	const bool is_blend_value = type == Animation::TYPE_VALUE && subnames.size() == 1 && subnames[0].string().begins_with("blend_shapes/");
	if (type == Animation::TYPE_BLEND_SHAPE || is_blend_value) {
		_convert_blend_shapes(io_source);
		return;
	}
	io_source.node_index = _find_node_index(io_source.state, subnames, io_source.node);
	RETURN_IF_MSG(io_source.node_index == -1, "glTF: Cannot get glTF node index for animated track using path: " + String(io_source.path));
	for (int key = 0; key < animation->track_get_key_count(io_source.track); key++) {
		io_source.times.push_back(animation->track_get_key_time(io_source.track, key));
	}
	HashMap<int, GLTFAnimation::NodeTrack> &node_tracks = io_source.output->get_node_tracks();
	GLTFAnimation::NodeTrack track;
	const HashMap<int, GLTFAnimation::NodeTrack>::Iterator existing = node_tracks.find(io_source.node_index);
	if (existing) {
		track = existing->value;
	}
	if (_try_convert_node_track(io_source, track)) {
		node_tracks[io_source.node_index] = track;
		return;
	}
	_convert_pointer_track(io_source);
}

void GLTFAnimationExport::_convert_animation(const Ref<GLTFState> &in_state, AnimationPlayer *in_player, const String &in_name) {
	const Ref<Animation> animation = in_player->get_animation(in_name);
	Ref<GLTFAnimation> output;
	output.instantiate();
	output->set_original_name(in_name);
	output->set_name(GLTFDocument::_gen_unique_name_static(in_state->unique_names, in_name));
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (animation->track_is_enabled(track)) {
			Source source{ in_state, animation, output, track, animation->track_get_path(track) };
			_convert_track(source, in_player);
		}
	}
	if (!output->is_empty_of_tracks()) {
		in_state->animations.push_back(output);
	}
}

template <typename T>
void GLTFAnimationExport::_write_node_channel(const char *in_path, GLTFNodeIndex in_node, const GLTFAnimation::Channel<T> &in_channel, Output &io_output) {
	if (in_channel.times.is_empty()) {
		return;
	}
	Dictionary sampler;
	sampler["interpolation"] = gltf_sampling::INTERPOLATION_NAMES[in_channel.interpolation];
	sampler["input"] = _encode(io_output.state, in_channel.times);
	sampler["output"] = _encode(io_output.state, in_channel.values);
	_add_channel(sampler, _node_target(in_path, in_node), io_output.channels, io_output.samplers);
}

// glTF has one weights channel per node, so every blend shape is resampled onto
// shared times and interleaved frame by frame.
void GLTFAnimationExport::_write_weight_channel(GLTFNodeIndex in_node, const Vector<GLTFAnimation::Channel<real_t>> &in_weights, Output &io_output) {
	if (in_weights.is_empty()) {
		return;
	}
	double length = 0.0;
	for (const GLTFAnimation::Channel<real_t> &weight : in_weights) {
		if (!weight.times.is_empty()) {
			length = MAX(length, weight.times[weight.times.size() - 1]);
		}
	}
	Vector<double> times;
	gltf_sampling::for_each_step(0.0, length, 1.0 / io_output.state->get_bake_fps(), [&times](double in_time) {
		times.push_back(in_time);
	});
	const int shape_count = in_weights.size();
	Vector<double> values;
	values.resize(shape_count * times.size());
	double *written = values.ptrw();
	for (int shape = 0; shape < shape_count; shape++) {
		const GLTFAnimation::Channel<real_t> &weight = in_weights[shape];
		for (int frame = 0; frame < times.size(); frame++) {
			written[frame * shape_count + shape] = gltf_sampling::sample(weight.times, weight.values, times[frame], weight.interpolation);
		}
	}
	Dictionary sampler;
	sampler["interpolation"] = gltf_sampling::INTERPOLATION_NAMES[in_weights[shape_count - 1].interpolation];
	sampler["input"] = _encode(io_output.state, times);
	sampler["output"] = _encode(io_output.state, values);
	_add_channel(sampler, _node_target("weights", in_node), io_output.channels, io_output.samplers);
}

void GLTFAnimationExport::_write_node_tracks(const Ref<GLTFAnimation> &in_animation, Output &io_output) {
	for (const KeyValue<int, GLTFAnimation::NodeTrack> &track : in_animation->get_node_tracks()) {
		_write_node_channel("translation", track.key, track.value.position_track, io_output);
		_write_node_channel("rotation", track.key, track.value.rotation_track, io_output);
		_write_node_channel("scale", track.key, track.value.scale_track, io_output);
		_write_weight_channel(track.key, track.value.weight_tracks, io_output);
	}
}

void GLTFAnimationExport::_write_pointer_tracks(const Ref<GLTFAnimation> &in_animation, Output &io_output) {
	const HashMap<String, GLTFAnimation::Channel<Variant>> &tracks = in_animation->get_pointer_tracks();
	if (tracks.is_empty()) {
		return;
	}
	const Ref<GLTFState> &state = io_output.state;
	if (!state->extensions_used.has("KHR_animation_pointer")) {
		state->extensions_used.push_back("KHR_animation_pointer");
	}
	for (const KeyValue<String, GLTFAnimation::Channel<Variant>> &track : tracks) {
		const Ref<GLTFObjectModelProperty> &property = state->object_model_properties[track.key];
		Dictionary pointer;
		pointer["pointer"] = track.key;
		Dictionary extensions;
		extensions["KHR_animation_pointer"] = pointer;
		Dictionary target;
		target["path"] = "pointer";
		target["extensions"] = extensions;
		Dictionary sampler;
		sampler["input"] = _encode(state, track.value.times);
		sampler["interpolation"] = gltf_sampling::INTERPOLATION_NAMES[track.value.interpolation];
		const Array values = GLTFTemplateConvert::to_array(track.value.values);
		sampler["output"] = GLTFAccessor::encode_new_accessor_from_variants(state, values, property->get_variant_type(), property->get_accessor_type(), property->get_component_type(track.value.values));
		_add_channel(sampler, target, io_output.channels, io_output.samplers);
	}
}

Error GLTFAnimationExport::serialize(const Ref<GLTFState> &in_state) {
	if (in_state->animation_players.is_empty()) {
		return OK;
	}
	for (AnimationPlayer *player : in_state->animation_players) {
		for (const StringName &name : player->get_sorted_animation_list()) {
			_convert_animation(in_state, player, name);
		}
	}
	Array animations;
	for (const Ref<GLTFAnimation> &animation : in_state->animations) {
		if (animation->is_empty_of_tracks()) {
			continue;
		}
		Output output{ in_state, {}, {} };
		_write_node_tracks(animation, output);
		_write_pointer_tracks(animation, output);
		if (output.channels.is_empty()) {
			continue;
		}
		Dictionary json;
		if (!animation->get_name().is_empty()) {
			json["name"] = animation->get_name();
		}
		json["channels"] = output.channels;
		json["samplers"] = output.samplers;
		animations.push_back(json);
	}
	if (animations.is_empty()) {
		return OK;
	}
	in_state->json["animations"] = animations;
	print_verbose("glTF: Total animations '" + itos(in_state->animations.size()) + "'.");
	return OK;
}
