/**************************************************************************/
/*  collada_parse_animation.cpp                                           */

#include "editor/import/spatial/collada_parse.h"
#include "editor/import/spatial/collada_reader.h"

// Animations and the clips that group them.
namespace ColladaParse {
namespace {

// Which of a channel's outputs a track follows, and how many it has.
struct ColladaOutputSlot {
	int index = 0;
	int count = 0;
};

// Two numbers per key and output, the outputs of one key side by side.
Vector2 tangent_at(const Vector<float> &in_tangents, int in_key, const ColladaOutputSlot &in_slot) {
	const int at = in_key * 2 * in_slot.count + in_slot.index * 2;
	return Vector2(in_tangents[at], in_tangents[at + 1]);
}

void set_key_interpolation(Collada::AnimationTrack &r_track, const Vector<String> &in_interps) {
	Collada::AnimationTrack::Key *keys = r_track.keys.ptrw();
	for (int i = 0; i < r_track.keys.size(); i++) {
		keys[i].interp_type = in_interps[i] == "BEZIER" ? Collada::AnimationTrack::INTERP_BEZIER : Collada::AnimationTrack::INTERP_LINEAR;
	}
}

// Splits a target such as "node/translate.x" into what it drives.
void set_track_target(Collada::AnimationTrack &r_track, const String &in_target, const String &in_output_name, bool in_many_outputs) {
	if (!in_target.contains_char('/')) {
		r_track.target = in_target;
		return;
	}
	r_track.target = in_target.get_slicec('/', 0);
	r_track.param = in_target.get_slicec('/', 1);
	if (r_track.param.contains_char('.')) {
		r_track.component = r_track.param.get_slicec('.', 1).to_upper();
	}
	r_track.param = r_track.param.get_slicec('.', 0);
	// The format leaves this open. With several named outputs and no component,
	// the output's name is taken to be the component.
	if (in_many_outputs && r_track.component.is_empty()) {
		r_track.component = in_output_name;
	}
}

// The tables one <animation> fills before its channels can become tracks.
struct ColladaAnimationReader final {
	explicit ColladaAnimationReader(Collada::State &in_state) :
			state(in_state) {}

	Collada::State &state;
	String id;
	HashMap<String, Vector<float>> float_sources;
	HashMap<String, Vector<String>> string_sources;
	HashMap<String, int> source_strides;
	HashMap<String, HashMap<String, String>> samplers;
	HashMap<String, Vector<String>> source_param_names;
	String current_source;
	String current_sampler;
	Vector<String> channel_sources;
	Vector<String> channel_targets;

	void read_source_part(XMLParser &in_parser, const String &in_name) {
		if (in_name == "source") {
			current_source = in_parser.get_named_attribute_value("id");
			source_param_names[current_source] = Vector<String>();
		} else if (in_name == "param") {
			const bool named = in_parser.has_attribute("name");
			source_param_names[current_source].push_back(named ? in_parser.get_named_attribute_value("name") : String());
		} else if (!current_source.is_empty()) {
			read_source_values(in_parser, in_name);
		}
	}

	void read_source_values(XMLParser &in_parser, const String &in_name) {
		if (in_name == "float_array") {
			float_sources[current_source] = ColladaXml::read_float_array(in_parser);
		} else if (in_name == "Name_array") {
			string_sources[current_source] = ColladaXml::read_string_array(in_parser);
		} else if (in_name == "accessor" && in_parser.has_attribute("stride")) {
			source_strides[current_source] = static_cast<int>(in_parser.get_named_attribute_value("stride").to_int());
		}
	}

	void read_element(XMLParser &in_parser) {
		const String name = in_parser.get_node_name();
		if (name == "sampler") {
			current_sampler = in_parser.get_named_attribute_value("id");
			samplers[current_sampler] = HashMap<String, String>();
		} else if (name == "input") {
			if (!current_sampler.is_empty()) {
				const String source = in_parser.get_named_attribute_value("source");
				samplers[current_sampler][in_parser.get_named_attribute_value("semantic")] = source;
			}
		} else if (name == "channel") {
			channel_sources.push_back(in_parser.get_named_attribute_value("source"));
			channel_targets.push_back(in_parser.get_named_attribute_value("target"));
		} else {
			read_source_part(in_parser, name);
		}
	}

	void add_tracks() {
		for (int i = 0; i < channel_sources.size(); i++) {
			const String source = ColladaXml::uri_to_id(channel_sources[i]);
			CONTINUE_IF(!samplers.has(source));
			HashMap<String, String> &sampler = samplers[source];

			CONTINUE_IF(!sampler.has("INPUT"));
			const String input_id = ColladaXml::uri_to_id(sampler["INPUT"]);
			CONTINUE_IF(!float_sources.has(input_id));

			CONTINUE_IF(!sampler.has("OUTPUT"));
			const String output_id = ColladaXml::uri_to_id(sampler["OUTPUT"]);
			CONTINUE_IF(!float_sources.has(output_id));

			CONTINUE_IF(!source_param_names.has(output_id));
			add_output_tracks(sampler, input_id, output_id, channel_targets[i]);
		}
	}

	[[nodiscard]] Collada::AnimationTrack make_timed_track(const Vector<float> &in_times) {
		Collada::AnimationTrack track;
		track.id = id;
		track.keys.resize(in_times.size());
		for (int i = 0; i < in_times.size(); i++) {
			track.keys.write[i].time = in_times[i];
			state.animation_length = MAX(state.animation_length, in_times[i]);
		}
		return track;
	}

	// One track per named output. Every check stays in this loop, so each output
	// reports its own broken input, and that makes it longer than the usual limit.
	void add_output_tracks(HashMap<String, String> &sampler, const String &input_id, const String &output_id, const String &target) {
		const Vector<String> &names = source_param_names[output_id];
		for (int l = 0; l < names.size(); l++) {
			const int key_count = float_sources[input_id].size();
			Collada::AnimationTrack track = make_timed_track(float_sources[input_id]);

			const int stride = source_strides.has(output_id) ? source_strides[output_id] : 1;
			const int output_len = static_cast<int>(stride / names.size());

			CONTINUE_IF(output_len == 0);
			CONTINUE_IF(!float_sources.has(output_id));

			const Vector<float> &output = float_sources[output_id];

			CONTINUE_IF_MSG((output.size() / stride) != key_count, "Wrong number of keys in output.");

			for (int i = 0; i < key_count; i++) {
				track.keys.write[i].data = output.slice(l + i * stride, l + i * stride + output_len);
			}

			if (sampler.has("INTERPOLATION")) {
				const String interp_id = ColladaXml::uri_to_id(sampler["INTERPOLATION"]);
				CONTINUE_IF(!string_sources.has(interp_id));
				const Vector<String> &interps = string_sources[interp_id];
				CONTINUE_IF(interps.size() != key_count);
				set_key_interpolation(track, interps);
			}

			if (sampler.has("IN_TANGENT") && sampler.has("OUT_TANGENT")) {
				const String intangent_id = ColladaXml::uri_to_id(sampler["IN_TANGENT"]);
				CONTINUE_IF(!float_sources.has(intangent_id));
				const Vector<float> &intangents = float_sources[intangent_id];

				CONTINUE_IF(intangents.size() != key_count * 2 * names.size());

				const String outangent_id = ColladaXml::uri_to_id(sampler["OUT_TANGENT"]);
				CONTINUE_IF(!float_sources.has(outangent_id));
				const Vector<float> &outangents = float_sources[outangent_id];
				CONTINUE_IF(outangents.size() != key_count * 2 * names.size());

				set_key_tangents(track, intangents, outangents, { l, static_cast<int>(names.size()) });
			}

			set_track_target(track, target, names[l], names.size() > 1);
			store_track(track, target);
		}
	}

	static void set_key_tangents(Collada::AnimationTrack &r_track, const Vector<float> &in_ins, const Vector<float> &in_outs, const ColladaOutputSlot &in_slot) {
		Collada::AnimationTrack::Key *keys = r_track.keys.ptrw();
		for (int i = 0; i < r_track.keys.size(); i++) {
			keys[i].in_tangent = tangent_at(in_ins, i, in_slot);
			keys[i].out_tangent = tangent_at(in_outs, i, in_slot);
		}
	}

	void store_track(const Collada::AnimationTrack &in_track, const String &in_target) {
		state.animation_tracks.push_back(in_track);
		const int index = static_cast<int>(state.animation_tracks.size()) - 1;
		state.referenced_tracks[in_target].push_back(index);
		if (!id.is_empty()) {
			state.by_id_tracks[id].push_back(index);
		}
	}
};

} // namespace

void read_animation(XMLParser &in_parser, Collada &in_collada) {
	ColladaAnimationReader reader{ in_collada.state };
	if (in_parser.has_attribute("id")) {
		reader.id = in_parser.get_named_attribute_value("id");
	}
	while (ColladaXml::next_element(in_parser, "animation")) {
		reader.read_element(in_parser);
	}
	reader.add_tracks();
}

void read_animation_clip(XMLParser &in_parser, Collada &in_collada) {
	Collada::AnimationClip clip;
	if (in_parser.has_attribute("name")) {
		clip.name = in_parser.get_named_attribute_value("name");
	} else if (in_parser.has_attribute("id")) {
		clip.name = in_parser.get_named_attribute_value("id");
	}
	if (in_parser.has_attribute("start")) {
		clip.begin = static_cast<float>(in_parser.get_named_attribute_value("start").to_float());
	}
	if (in_parser.has_attribute("end")) {
		clip.end = static_cast<float>(in_parser.get_named_attribute_value("end").to_float());
	}
	while (ColladaXml::next_element(in_parser, "animation_clip")) {
		if (in_parser.get_node_name() == "instance_animation") {
			clip.tracks.push_back(ColladaXml::uri_to_id(in_parser.get_named_attribute_value("url")));
		}
	}
	in_collada.state.animation_clips.push_back(clip);
}

} // namespace ColladaParse
