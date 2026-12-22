/**************************************************************************/
/*  fbx_load.cpp                                                          */

#include "fbx_load.h"

#include "fbx_convert.h"

#include "core/object/worker_thread_pool.h"
#include "core/string/print_string.h"

namespace {

size_t read_file(void *in_file, void *r_data, size_t in_size) {
	return size_t(static_cast<FileAccess *>(in_file)->get_buffer(static_cast<uint8_t *>(r_data), uint64_t(in_size)));
}

bool skip_file(void *in_file, size_t in_size) {
	FileAccess *file = static_cast<FileAccess *>(in_file);
	file->seek(file->get_position() + in_size);
	return true;
}

// Runs the parser's jobs on the engine's worker threads. The parser fixes the
// signatures of all four callbacks.
struct ParserJobs {
	struct Group {
		ufbx_thread_pool_context context = {};
		WorkerThreadPool::GroupID task = {};
		uint32_t first = 0;
	};

	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	Group groups[UFBX_THREAD_GROUP_COUNT] = {};

	static void run_one(void *in_group, uint32_t in_index) {
		const Group *group = static_cast<const Group *>(in_group);
		ufbx_thread_pool_run_task(group->context, group->first + in_index);
	}

	static bool start(void *in_jobs, ufbx_thread_pool_context in_context, const ufbx_thread_pool_info *) {
		for (Group &group : static_cast<ParserJobs *>(in_jobs)->groups) {
			group.context = in_context;
		}
		return true;
	}

	static void run(void *in_jobs, ufbx_thread_pool_context, uint32_t in_group, uint32_t in_first, uint32_t in_count) {
		ParserJobs *jobs = static_cast<ParserJobs *>(in_jobs);
		Group &group = jobs->groups[in_group];
		group.first = in_first;
		group.task = jobs->pool->add_native_group_task(run_one, &group, int(in_count), -1, true, "ufbx");
	}

	static void wait(void *in_jobs, ufbx_thread_pool_context, uint32_t in_group, uint32_t) {
		ParserJobs *jobs = static_cast<ParserJobs *>(in_jobs);
		jobs->pool->wait_for_group_task_completion(jobs->groups[in_group].task);
	}
};

// The engine is right handed with Y up and works in meters. Pivots move onto the
// nodes, so a node's transform is all it needs.
void set_scene_space(ufbx_load_opts &r_opts) {
	r_opts.target_axes = ufbx_axes_right_handed_y_up;
	r_opts.target_camera_axes = ufbx_axes_right_handed_y_up;
	r_opts.target_light_axes = ufbx_axes_right_handed_y_up;
	r_opts.target_unit_meters = 1.0f;
	r_opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
	r_opts.pivot_handling = UFBX_PIVOT_HANDLING_ADJUST_TO_PIVOT;
}

// Transforms that a plain node tree cannot hold are baked into the geometry,
// unless the import allows helper nodes to carry them.
void set_helper_handling(ufbx_load_opts &r_opts, bool in_helper_nodes) {
	r_opts.geometry_transform_handling = in_helper_nodes ? UFBX_GEOMETRY_TRANSFORM_HANDLING_HELPER_NODES : UFBX_GEOMETRY_TRANSFORM_HANDLING_MODIFY_GEOMETRY_NO_FALLBACK;
	r_opts.inherit_mode_handling = in_helper_nodes ? UFBX_INHERIT_MODE_HANDLING_COMPENSATE : UFBX_INHERIT_MODE_HANDLING_COMPENSATE_NO_FALLBACK;
	r_opts.geometry_transform_helper_name.data = "GeometryTransformHelper";
	r_opts.geometry_transform_helper_name.length = SIZE_MAX;
	r_opts.scale_helper_name.data = "ScaleHelper";
	r_opts.scale_helper_name.length = SIZE_MAX;
}

// An element with no name of its own goes by its first instance's name.
String element_name(const ufbx_element &in_element) {
	if (in_element.name.length > 0) {
		return FBXConvert::to_string(in_element.name);
	}
	return in_element.instances.count > 0 ? element_name(in_element.instances[0]->element) : String();
}

void print_warning(const ufbx_scene &in_scene, const ufbx_warning &in_warning) {
	const String description = FBXConvert::to_string(in_warning.description);
	if (in_warning.count > 1) {
		PRINT_WARNING(vformat("FBX: ufbx warning: %s (x%d)", description, (int)in_warning.count));
		return;
	}
	String name;
	if (in_warning.element_id != UFBX_NO_INDEX) {
		name = element_name(*in_scene.elements[in_warning.element_id]);
	}
	if (name.is_empty()) {
		PRINT_WARNING(vformat("FBX: ufbx warning: %s", description));
	} else {
		PRINT_WARNING(vformat("FBX: ufbx warning in '%s': %s", name, description));
	}
}

} // namespace

namespace FBXLoad {

ufbx_scene *load_scene(FileAccess *in_file, const Options &in_options, ufbx_error &r_error) {
	ufbx_load_opts opts = {};
	set_scene_space(opts);
	set_helper_handling(opts, in_options.geometry_helper_nodes);
	opts.node_depth_limit = 512;
	opts.clean_skin_weights = true;
	opts.generate_missing_normals = true;
	opts.ignore_geometry = in_options.discard_meshes_and_materials;
	opts.ignore_embedded = in_options.discard_meshes_and_materials;

	ParserJobs jobs;
	opts.thread_opts.pool.init_fn = &ParserJobs::start;
	opts.thread_opts.pool.run_fn = &ParserJobs::run;
	opts.thread_opts.pool.wait_fn = &ParserJobs::wait;
	opts.thread_opts.pool.user = &jobs;
	opts.thread_opts.memory_limit = 64 * 1024 * 1024;

	ufbx_stream stream = {};
	stream.read_fn = &read_file;
	stream.skip_fn = &skip_file;
	stream.user = in_file;
	return ufbx_load_stream(&stream, &opts, &r_error);
}

void report_warnings(const ufbx_scene &in_scene) {
	constexpr int SHOWN_PER_TYPE = 10;
	int seen[UFBX_WARNING_TYPE_COUNT] = {};
	int hidden = 0;
	for (const ufbx_warning &warning : in_scene.metadata.warnings) {
		if (warning.type == UFBX_WARNING_INDEX_CLAMPED) {
			// Some exporters write -1 for a corner with no UV. The parser clamps
			// it to a valid index, and the user cannot act on it.
			print_verbose(vformat("FBX: clamped %d out-of-range vertex attribute indices.", (int)warning.count));
		} else if (seen[warning.type]++ < SHOWN_PER_TYPE) {
			print_warning(in_scene, warning);
		} else {
			hidden++;
		}
	}
	if (hidden > 0) {
		PRINT_WARNING(vformat("FBX: ignored %d further ufbx warnings", hidden));
	}
}

} // namespace FBXLoad
