/**************************************************************************/
/*  rendering_device.cpp                                                  */

#include "rendering_device.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/fixed_vector.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/profiling/profiling.h"
#include "systems/rendering/renderer_rendering_device/uniform_set_cache_rendering_device.h"
#include "systems/rendering/rendering_device_binds.h"
#include "systems/rendering/rendering_shader_container.h"
#include "systems/rendering/shader_include_db.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_GLSLANG_ENABLED
#include "modules/rendering/glslang/shader_compile.h"
#endif

#define FORCE_SEPARATE_PRESENT_QUEUE 0
#define PRINT_FRAMEBUFFER_FORMAT 0

#define ERR_RENDER_THREAD_MSG String("This function (") + String(__func__) + String(") can only be called from the render thread. ")
#define ERR_RENDER_THREAD_GUARD() RETURN_IF_MSG(render_thread_id != Thread::get_caller_id(), ERR_RENDER_THREAD_MSG);
#define ERR_RENDER_THREAD_GUARD_V(m_ret) RETURN_VALUE_IF_MSG(render_thread_id != Thread::get_caller_id(), (m_ret), ERR_RENDER_THREAD_MSG);

/**************************/
/**** HELPER FUNCTIONS ****/
/**************************/

static String _get_device_vendor_name(const RenderingContextDriver::Device &in_device_arg) {
	switch (in_device_arg.vendor) {
		case RenderingContextDriver::Vendor::VENDOR_AMD:
			return "AMD";
		case RenderingContextDriver::Vendor::VENDOR_IMGTEC:
			return "ImgTec";
		case RenderingContextDriver::Vendor::VENDOR_APPLE:
			return "Apple";
		case RenderingContextDriver::Vendor::VENDOR_NVIDIA:
			return "NVIDIA";
		case RenderingContextDriver::Vendor::VENDOR_ARM:
			return "ARM";
		case RenderingContextDriver::Vendor::VENDOR_MICROSOFT:
			return "Microsoft";
		case RenderingContextDriver::Vendor::VENDOR_QUALCOMM:
			return "Qualcomm";
		case RenderingContextDriver::Vendor::VENDOR_INTEL:
			return "Intel";
		default:
			return "Unknown";
	}
}

static String _get_device_type_name(const RenderingContextDriver::Device &in_device_arg) {
	switch (in_device_arg.type) {
		case RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU:
			return "Integrated";
		case RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU:
			return "Discrete";
		case RenderingContextDriver::DEVICE_TYPE_VIRTUAL_GPU:
			return "Virtual";
		case RenderingContextDriver::DEVICE_TYPE_CPU:
			return "CPU";
		case RenderingContextDriver::DEVICE_TYPE_OTHER:
		default:
			return "Other";
	}
}

static uint32_t _get_device_type_score(const RenderingContextDriver::Device &in_device_arg) {
	static const bool prefer_integrated = OS::get_singleton()->get_user_prefers_integrated_gpu();
	switch (in_device_arg.type) {
		case RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU:
			return prefer_integrated ? 5 : 4;
		case RenderingContextDriver::DEVICE_TYPE_DISCRETE_GPU:
			return prefer_integrated ? 4 : 5;
		case RenderingContextDriver::DEVICE_TYPE_VIRTUAL_GPU:
			return 3;
		case RenderingContextDriver::DEVICE_TYPE_CPU:
			return 2;
		case RenderingContextDriver::DEVICE_TYPE_OTHER:
		default:
			return 1;
	}
}

static uint32_t _decode_hit_sbt_range_offset(RenderingDevice::HitShaderBindingTableRange in_range_arg) {
	return uint32_t(uint64_t(in_range_arg) & 0xFFFFFFFF);
}

static uint32_t _decode_hit_sbt_range_count(RenderingDevice::HitShaderBindingTableRange in_range_arg) {
	return uint32_t((uint64_t(in_range_arg) >> 32) & 0xFFFFFFFF);
}

static RenderingDevice::HitShaderBindingTableRange _encode_hit_sbt_range(uint32_t in_offset_arg, uint32_t in_count) {
	return RenderingDevice::HitShaderBindingTableRange((uint64_t(in_count) << 32) | uint64_t(in_offset_arg));
}

/**************************/
/**** RENDERING DEVICE ****/
/**************************/

// When true, the command graph will attempt to reorder the rendering commands submitted by the user based on the dependencies detected from
// the commands automatically. This should improve rendering performance in most scenarios at the cost of some extra CPU overhead.
//
// This behavior can be disabled if it's suspected that the graph is not detecting dependencies correctly and more control over the order of
// the commands is desired (e.g. debugging).

#define RENDER_GRAPH_REORDER 1

// Synchronization barriers are issued between the graph's levels only with the necessary amount of detail to achieve the correct result. If
// it's suspected that the graph is not doing this correctly, full barriers can be issued instead that will block all types of operations
// between the synchronization levels. This setting will have a very negative impact on performance when enabled, so it's only intended for
// debugging purposes.

#define RENDER_GRAPH_FULL_BARRIERS 0

// The command graph can automatically issue secondary command buffers and record them on background threads when they reach an arbitrary
// size threshold. This can be very beneficial towards reducing the time the main thread takes to record all the rendering commands. However,
// this setting is not enabled by default as it's been shown to cause some strange issues with certain IHVs that have yet to be understood.

#define SECONDARY_COMMAND_BUFFERS_PER_FRAME 0

#ifdef DEBUG_ENABLED

// The settings above can also be overridden at runtime with environment variables for debugging purposes.

void RenderingDevice::_configure_draw_graph_flags() {
	draw_graph_reorder_commands = (RENDER_GRAPH_REORDER == 1);
	draw_graph_full_barriers = (RENDER_GRAPH_FULL_BARRIERS == 1);

	String reorder = OS::get_singleton()->get_environment("ORBLIT_RG_REORDER");
	String full_barriers = OS::get_singleton()->get_environment("ORBLIT_RG_FULL_BARRIERS");

	if (!reorder.is_empty()) {
		draw_graph_reorder_commands = (reorder == "1");
	}
	if (!full_barriers.is_empty()) {
		draw_graph_full_barriers = (full_barriers == "1");
	}

	if (!draw_graph_reorder_commands) {
		print_line("RG: Disable reordering");
	}
	if (draw_graph_full_barriers) {
		print_line("RG: Enable full barriers");
	}
}

#endif

RenderingDevice *RenderingDevice::singleton = nullptr;

RenderingDevice *RenderingDevice::get_singleton() {
	return singleton;
}

/***************************/
/**** ID INFRASTRUCTURE ****/
/***************************/

void RenderingDevice::_add_dependency(RID in_id_arg, RID in_depends_on) {
	_THREAD_SAFE_METHOD_

	HashSet<RID> *set = dependency_map.getptr(in_depends_on);
	if (set == nullptr) {
		set = &dependency_map.insert(in_depends_on, HashSet<RID>())->value;
	}
	set->insert(in_id_arg);

	set = reverse_dependency_map.getptr(in_id_arg);
	if (set == nullptr) {
		set = &reverse_dependency_map.insert(in_id_arg, HashSet<RID>())->value;
	}
	set->insert(in_depends_on);
}

void RenderingDevice::_remove_dependency(RID in_id_arg, RID in_depends_on) {
	_THREAD_SAFE_METHOD_

	HashSet<RID> *set = dependency_map.getptr(in_depends_on);
	if (set != nullptr) {
		set->erase(in_id_arg);
	}

	set = reverse_dependency_map.getptr(in_id_arg);
	if (set != nullptr) {
		set->erase(in_depends_on);
	}
}

void RenderingDevice::_free_dependencies(RID in_id_arg) {
	_THREAD_SAFE_METHOD_

	// Direct dependencies must be freed.

	HashMap<RID, HashSet<RID>>::Iterator E = dependency_map.find(in_id_arg);
	if (E) {
		while (E->value.size()) {
			free_rid(*E->value.begin());
		}
		dependency_map.remove(E);
	}

	// Reverse dependencies must be unreferenced.
	E = reverse_dependency_map.find(in_id_arg);

	if (E) {
		for (const RID &F : E->value) {
			HashMap<RID, HashSet<RID>>::Iterator G = dependency_map.find(F);
			CONTINUE_IF(!G);
			CONTINUE_IF(!G->value.has(in_id_arg));
			G->value.erase(in_id_arg);
		}

		reverse_dependency_map.remove(E);
	}
}

void RenderingDevice::_replace_dependency(RID in_dependent, RID in_old_dependency, RID in_new_dependency) {
	// Remove the edge: in_old_dependency -> in_dependent.
	{
		HashSet<RID> *set = dependency_map.getptr(in_old_dependency);
		if (set) {
			set->erase(in_dependent);
		}
	}

	// Remove the reverse edge: in_dependent -> in_old_dependency.
	{
		HashSet<RID> *set = reverse_dependency_map.getptr(in_dependent);
		if (set) {
			set->erase(in_old_dependency);
		}
	}

	// Add the new edge: in_new_dependency -> in_dependent.
	_add_dependency(in_dependent, in_new_dependency);
}

/*******************************/
/**** SHADER INFRASTRUCTURE ****/
/*******************************/

Vector<uint8_t> RenderingDevice::shader_compile_spirv_from_source(ShaderStage in_stage, const String &in_source_code, ShaderLanguage in_language, String *out_error_arg, bool in_allow_cache) {
	switch (in_language) {
#ifdef MODULE_GLSLANG_ENABLED
		case ShaderLanguage::SHADER_LANGUAGE_GLSL: {
			ShaderLanguageVersion language_version = driver->get_shader_container_format().get_shader_language_version();
			ShaderSpirvVersion spirv_version = driver->get_shader_container_format().get_shader_spirv_version(in_stage);
			return compile_glslang_shader(in_stage, ShaderIncludeDB::parse_include_files(in_source_code), language_version, spirv_version, out_error_arg);
		}
#endif
		default:
			RETURN_VALUE_AFTER_ERROR_MSG(Vector<uint8_t>(), "Shader language is not supported.");
	}
}

RID RenderingDevice::shader_create_from_spirv(const Vector<ShaderStageSPIRVData> &in_spirv, const String &in_shader_name) {
	Vector<uint8_t> bytecode = shader_compile_binary_from_spirv(in_spirv, in_shader_name);
	RETURN_VALUE_IF(bytecode.is_empty(), RID());
	return shader_create_from_bytecode(bytecode);
}

/********************************/
/**** ACCELERATION STRUCTURE ****/
/********************************/

Error RenderingDevice::_acceleration_structure_scratch_buffer_create(AccelerationStructure *in_acceleration_structure) {
	uint64_t scratch_size = driver->acceleration_structure_get_scratch_size_bytes(in_acceleration_structure->driver_id);

	if (in_acceleration_structure->scratch_buffer) {
		uint64_t scratch_buffer_size = driver->buffer_get_allocation_size(in_acceleration_structure->scratch_buffer);
		if (scratch_buffer_size < scratch_size) {
			Buffer to_dispose = Buffer();
			to_dispose.driver_id = in_acceleration_structure->scratch_buffer;
			ASSERT_IN_DEV_BUILD(scratch_buffer_size <= UINT32_MAX);
			to_dispose.size = scratch_buffer_size;
			frames[frame].buffers_to_dispose_of.push_back(to_dispose);
			in_acceleration_structure->scratch_buffer = RenderingDeviceDriver::BufferID();
		}
	}

	if (!in_acceleration_structure->scratch_buffer) {
		in_acceleration_structure->scratch_buffer = driver->buffer_create(scratch_size, RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT | RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU, frames_drawn);
		RETURN_VALUE_IF(!in_acceleration_structure->scratch_buffer, ERR_CANT_CREATE);

		buffer_memory.add(scratch_size);
	}

	return OK;
}

void RenderingDevice::_blas_remove_tlas_dependencies(AccelerationStructure *in_blas, RID in_blas_id) {
	for (RID id : in_blas->acceleration_structure_dependencies) {
		AccelerationStructure *tlas = acceleration_structure_owner.get_or_null(id);
		RETURN_IF_NULL(tlas);
		RETURN_IF(tlas->type != ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL);

		tlas->invalidated = true;
		tlas->acceleration_structure_dependencies.erase(in_blas_id);
	}

	in_blas->acceleration_structure_dependencies.clear();
}

void RenderingDevice::_tlas_remove_blas_dependencies(AccelerationStructure *in_tlas, RID in_tlas_id) {
	for (RID id : in_tlas->acceleration_structure_dependencies) {
		AccelerationStructure *blas = acceleration_structure_owner.get_or_null(id);
		RETURN_IF_NULL(blas);
		RETURN_IF(blas->type != ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL);

		blas->acceleration_structure_dependencies.erase(in_tlas_id);
	}

	in_tlas->acceleration_structure_dependencies.clear();
}

RID RenderingDevice::blas_create(Span<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), RID(), "The current rendering device has neither raytracing pipeline nor ray query support.");

	thread_local LocalVector<RenderingDeviceDriver::AccelerationStructureGeometry> rdd_geometries;
	rdd_geometries.resize(in_geometries.size());

	Vector<RDG::ResourceTracker *> draw_trackers;
	HashSet<RID> untracked_buffers;

	for (uint64_t i = 0; i < in_geometries.size(); i++) {
		const AccelerationStructureGeometry &rd_geometry = in_geometries[i];
		if (rd_geometry.index_buffer.is_valid()) {
			RETURN_VALUE_IF_MSG((rd_geometry.index_count % 3) != 0, RID(), "An indexed geometry must have an index count that is a multiple of 3.");
		} else {
			RETURN_VALUE_IF_MSG((rd_geometry.vertex_count % 3) != 0, RID(), "A non-indexed geometry must have a vertex count that is a multiple of 3.");
		}

		RenderingDeviceDriver::AccelerationStructureGeometry &rdd_geometry = rdd_geometries[i];
		rdd_geometry = {};
		rdd_geometry.flags = rd_geometry.flags;

		Buffer *vertex_buffer = vertex_buffer_owner.get_or_null(rd_geometry.vertex_buffer);
		RETURN_VALUE_IF_NULL(vertex_buffer, RID());

		RETURN_VALUE_IF_MSG((rd_geometry.vertex_offset + rd_geometry.vertex_count * rd_geometry.vertex_stride) > vertex_buffer->size, RID(), "The specified vertex offset and count are outside the range of the vertex buffer.");
		RETURN_VALUE_IF_MSG(rd_geometry.vertex_format >= DataFormat::DATA_FORMAT_MAX, RID(), "An invalid vertex format was specified.");

		rdd_geometry.vertex_buffer = vertex_buffer->driver_id;
		rdd_geometry.vertex_offset = rd_geometry.vertex_offset;
		rdd_geometry.vertex_stride = rd_geometry.vertex_stride;
		rdd_geometry.vertex_count = rd_geometry.vertex_count;
		rdd_geometry.vertex_format = rd_geometry.vertex_format;

		if (vertex_buffer->draw_tracker != nullptr) {
			draw_trackers.push_back(vertex_buffer->draw_tracker);
		} else {
			untracked_buffers.insert(rd_geometry.vertex_buffer);
		}

		_check_transfer_worker_buffer(vertex_buffer);

		if (rd_geometry.index_buffer.is_valid()) {
			IndexBuffer *index_buffer = index_buffer_owner.get_or_null(rd_geometry.index_buffer);
			RETURN_VALUE_IF_NULL(index_buffer, RID());

			uint32_t index_stride = (index_buffer->format == INDEX_BUFFER_FORMAT_UINT32 ? sizeof(uint32_t) : sizeof(uint16_t));
			RETURN_VALUE_IF_MSG((rd_geometry.index_offset + rd_geometry.index_count * index_stride) > index_buffer->size, RID(), "The specified index offset and count are outside the range of the index buffer.");
#ifdef DEBUG_ENABLED
			RETURN_VALUE_IF_MSG(index_buffer->max_index != 0xFFFFFFFF && index_buffer->max_index >= rd_geometry.vertex_count, RID(), "The index buffer contains an index that is outside the specified vertex range.");
#endif
			rdd_geometry.index_buffer = index_buffer->driver_id;
			rdd_geometry.index_offset = rd_geometry.index_offset;
			rdd_geometry.index_count = rd_geometry.index_count;
			rdd_geometry.index_format = index_buffer->format;

			if (index_buffer->draw_tracker != nullptr) {
				draw_trackers.push_back(index_buffer->draw_tracker);
			} else {
				untracked_buffers.insert(rd_geometry.index_buffer);
			}

			_check_transfer_worker_buffer(index_buffer);
		}
	}

	AccelerationStructure acceleration_structure;
	acceleration_structure.type = RenderingDeviceDriver::ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
	acceleration_structure.driver_id = driver->blas_create(rdd_geometries, in_flags_arg);
	RETURN_VALUE_IF_MSG(!acceleration_structure.driver_id, RID(), "Failed to create BLAS.");

	acceleration_structure.draw_tracker = RDG::resource_tracker_create();
	acceleration_structure.draw_tracker->acceleration_structure_driver_id = acceleration_structure.driver_id;
	// Assume we are going to build this acceleration structure
	acceleration_structure.draw_tracker->usage = RDG::RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ_WRITE;

	acceleration_structure.draw_trackers = std::move(draw_trackers);
	acceleration_structure.untracked_buffers = std::move(untracked_buffers);

	RID id = acceleration_structure_owner.make_rid(acceleration_structure);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	for (uint32_t i = 0; i < in_geometries.size(); i++) {
		const AccelerationStructureGeometry &geometry = in_geometries[i];
		_add_dependency(id, geometry.vertex_buffer);

		if (geometry.index_buffer.is_valid()) {
			_add_dependency(id, geometry.index_buffer);
		}
	}

	return id;
}

BitField<RenderingDeviceDriver::BufferUsageBits> RenderingDevice::_creation_to_usage_bits(BitField<RenderingDevice::BufferCreationBits> in_creation_bits) {
	BitField<RenderingDeviceDriver::BufferUsageBits> usage = 0;

	if (in_creation_bits.has_flag(BUFFER_CREATION_AS_STORAGE_BIT)) {
		usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT);
	}

	if (in_creation_bits.has_flag(BUFFER_CREATION_DEVICE_ADDRESS_BIT)) {
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_BUFFER_DEVICE_ADDRESS), 0,
				"The GPU doesn't support buffer address flag.");
#endif
		usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT);
	}

	if (in_creation_bits.has_flag(BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT)) {
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), 0,
				"The GPU doesn't support acceleration structure build input flag.");
#endif
		usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT);
	}

	return usage;
}

RID RenderingDevice::tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), RID(), "The current rendering device has neither raytracing pipeline nor ray query support.");

	AccelerationStructure acceleration_structure;
	acceleration_structure.type = RenderingDeviceDriver::ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
	acceleration_structure.driver_id = driver->tlas_create(in_max_instance_count, in_flags_arg);
	RETURN_VALUE_IF_MSG(!acceleration_structure.driver_id, RID(), "Failed to create TLAS.");

	acceleration_structure.draw_tracker = RDG::resource_tracker_create();
	acceleration_structure.draw_tracker->acceleration_structure_driver_id = acceleration_structure.driver_id;
	// Assume we are going to build this acceleration structure
	acceleration_structure.draw_tracker->usage = RDG::RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ_WRITE;

	acceleration_structure.max_instance_count = in_max_instance_count;

	RID id = acceleration_structure_owner.make_rid(acceleration_structure);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

Error RenderingDevice::blas_build(RID in_blas) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER, "Building BLAS is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER, "Building BLAS is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER, "Building BLAS is forbidden during creation of a raytracing list.");

	AccelerationStructure *blas = acceleration_structure_owner.get_or_null(in_blas);
	RETURN_VALUE_IF_NULL_MSG(blas, ERR_INVALID_PARAMETER, "BLAS argument is not valid.");

	Error err = _acceleration_structure_scratch_buffer_create(blas);
	RETURN_VALUE_IF(err != OK, err);

	draw_graph.add_blas_build(blas->driver_id, blas->scratch_buffer, blas->draw_tracker, blas->draw_trackers);

	blas->invalidated = false;
	_blas_remove_tlas_dependencies(blas, in_blas);

	return OK;
}

Error RenderingDevice::tlas_build(RID in_tlas, Span<AccelerationStructureInstance> in_instances) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER, "Building TLAS is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER, "Building TLAS is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER, "Building TLAS is forbidden during creation of a raytracing list.");

	AccelerationStructure *tlas = acceleration_structure_owner.get_or_null(in_tlas);
	RETURN_VALUE_IF_NULL_MSG(tlas, ERR_INVALID_PARAMETER, "TLAS argument is not valid.");
	RETURN_VALUE_IF_MSG(in_instances.size() > tlas->max_instance_count, ERR_INVALID_PARAMETER, "Exceeded the maximum amount of instances allowed in the TLAS.");

	Error err = _acceleration_structure_scratch_buffer_create(tlas);
	RETURN_VALUE_IF(err != OK, err);

	uint32_t instance_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_ACCELERATION_STRUCTURE_INSTANCE_SIZE);
	uint32_t instance_buffer_size = instance_size * tlas->max_instance_count;

	uint32_t instance_buffer_offset = 0;
	uint32_t instance_buffer_used_size = instance_size * in_instances.size();

	uint32_t instance_buffer_index = UINT32_MAX;
	for (uint32_t i = 0; i < tlas->instance_buffers.size(); i++) {
		AccelerationStructure::InstanceBuffer &instance_buffer = tlas->instance_buffers[i];

		if ((frames_drawn - instance_buffer.frame_used) >= frames.size()) {
			instance_buffer.frame_used = frames_drawn;
			instance_buffer.used_size = 0;
		}

		if (frames_drawn == instance_buffer.frame_used && (instance_buffer.used_size + instance_buffer_used_size) <= instance_buffer_size) {
			instance_buffer_offset = instance_buffer.used_size;
			instance_buffer.used_size += instance_buffer_used_size;
			instance_buffer_index = i;
			break;
		}
	}

	if (instance_buffer_index == UINT32_MAX) {
		RenderingDeviceDriver::BufferID instance_buffer_driver_id = driver->buffer_create(instance_buffer_size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT | RenderingDeviceDriver::BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_CPU, frames_drawn);
		RETURN_VALUE_IF(!instance_buffer_driver_id, ERR_CANT_CREATE);

		uint8_t *data_ptr = driver->buffer_map(instance_buffer_driver_id);
		if (unlikely(!data_ptr)) {
			driver->buffer_free(instance_buffer_driver_id);
			RETURN_VALUE_AFTER_ERROR(ERR_CANT_CREATE);
		}

		buffer_memory.add(instance_buffer_size);

		AccelerationStructure::InstanceBuffer instance_buffer;
		instance_buffer.driver_id = instance_buffer_driver_id;
		instance_buffer.frame_used = frames_drawn;
		instance_buffer.used_size = 0;
		instance_buffer.data_ptr = data_ptr;

		instance_buffer_index = tlas->instance_buffers.size();
		tlas->instance_buffers.push_back(instance_buffer);
	}

	AccelerationStructure::InstanceBuffer &instance_buffer = tlas->instance_buffers[instance_buffer_index];

	_tlas_remove_blas_dependencies(tlas, in_tlas);

	thread_local LocalVector<RDG::ResourceTracker *> draw_trackers;
	draw_trackers.clear();

	for (uint32_t i = 0; i < in_instances.size(); i++) {
		const AccelerationStructureInstance &rd_instance = in_instances[i];

		RenderingDeviceDriver::AccelerationStructureInstance rdd_instance;
		rdd_instance.transform = rd_instance.transform;
		rdd_instance.id = rd_instance.id;
		rdd_instance.mask = rd_instance.mask;
		rdd_instance.hit_sbt_offset = _decode_hit_sbt_range_offset(rd_instance.hit_sbt_range);
		rdd_instance.flags = rd_instance.flags;

		if (rd_instance.blas.is_valid()) {
			RETURN_VALUE_IF_MSG(!rd_instance.hit_sbt_range, ERR_INVALID_PARAMETER, "Instance " + itos(i) + " has an invalid hit shader binding table range.");

			AccelerationStructure *blas = acceleration_structure_owner.get_or_null(rd_instance.blas);
			RETURN_VALUE_IF_NULL(blas, ERR_INVALID_PARAMETER);
			RETURN_VALUE_IF(blas->type != RenderingDeviceDriver::ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL, ERR_INVALID_PARAMETER);
			RETURN_VALUE_IF_MSG(blas->invalidated, ERR_INVALID_PARAMETER, "BLAS either has not been built yet, or has been invalidated by an operation and needs to be rebuilt.");
			rdd_instance.blas = blas->driver_id;

			if (!tlas->acceleration_structure_dependencies.has(rd_instance.blas)) {
				tlas->acceleration_structure_dependencies.insert(rd_instance.blas);
				blas->acceleration_structure_dependencies.insert(in_tlas);

				if (blas->draw_tracker != nullptr) {
					draw_trackers.push_back(blas->draw_tracker);
				}
			}
		}

		driver->acceleration_structure_instance_write(instance_buffer.data_ptr + instance_buffer_offset + (instance_size * i), rdd_instance);
	}

	draw_graph.add_tlas_build(tlas->driver_id, tlas->scratch_buffer, instance_buffer.driver_id, instance_buffer_offset, in_instances.size(), tlas->draw_tracker, draw_trackers);

	tlas->invalidated = false;

	return OK;
}

/**********************************/
/**** HIT SHADER BINDING TABLE ****/
/**********************************/

RenderingDeviceDriver::BufferID RenderingDevice::_hit_sbt_buffer_create(uint32_t in_buffer_size) {
	RenderingDeviceDriver::BufferID buffer = driver->buffer_create(in_buffer_size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT | RenderingDeviceDriver::BUFFER_USAGE_SHADER_BINDING_TABLE_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU, frames_drawn);
	if (buffer) {
		buffer_memory.add(in_buffer_size);
	}

	return buffer;
}

Error RenderingDevice::_hit_sbt_buffer_update(HitShaderBindingTable *in_hit_sbt, RID in_hit_sbt_id, RenderingDeviceDriver::ShaderBindingTable &out_sbt) {
	uint32_t shader_group_handle_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_SIZE);
	uint32_t shader_group_handle_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_ALIGNMENT);
	uint32_t shader_group_stride = STEPIFY(shader_group_handle_size, shader_group_handle_alignment);

	uint32_t buffer_size = in_hit_sbt->hit_group_indices.size() * shader_group_stride;

	if (in_hit_sbt->size != buffer_size) {
		RenderingDeviceDriver::BufferID buffer = _hit_sbt_buffer_create(buffer_size);
		RETURN_VALUE_IF(!buffer, ERR_CANT_CREATE);

		RDG::resource_tracker_free(in_hit_sbt->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*in_hit_sbt);

		in_hit_sbt->driver_id = buffer;
		in_hit_sbt->size = buffer_size;
		in_hit_sbt->draw_tracker = RDG::resource_tracker_create();
		in_hit_sbt->draw_tracker->buffer_driver_id = buffer;

		_hit_sbt_add_dirty_range(in_hit_sbt, 0, in_hit_sbt->used_hit_group_count);
	}

	if (in_hit_sbt->first_dirty_index != UINT32_MAX) {
		uint32_t count = in_hit_sbt->last_dirty_index - in_hit_sbt->first_dirty_index;
		uint32_t offset = shader_group_stride * in_hit_sbt->first_dirty_index;
		uint32_t size = shader_group_stride * count;

		thread_local LocalVector<uint8_t> data;
		data.resize(size);

		bool success = driver->raytracing_pipeline_get_shader_group_handles(
				in_hit_sbt->raytracing_pipeline,
				in_hit_sbt->index_offset,
				VectorView<uint32_t>(in_hit_sbt->hit_group_indices.ptr() + in_hit_sbt->first_dirty_index, count),
				data.ptr(),
				shader_group_stride);
		RETURN_VALUE_IF(!success, ERR_CANT_CREATE);

		Error err = _buffer_update(in_hit_sbt, in_hit_sbt_id, offset, size, data.ptr());
		RETURN_VALUE_IF(err != OK, err);

		in_hit_sbt->first_dirty_index = UINT32_MAX;
		in_hit_sbt->last_dirty_index = 0;
	}

	out_sbt.buffer = in_hit_sbt->driver_id;
	out_sbt.offset = 0;
	out_sbt.stride = shader_group_stride;
	out_sbt.size = buffer_size;

	return OK;
}

void RenderingDevice::_hit_sbt_add_dirty_range(HitShaderBindingTable *in_hit_sbt, uint32_t in_offset_arg, uint32_t in_count) {
	in_hit_sbt->first_dirty_index = MIN(in_hit_sbt->first_dirty_index, in_offset_arg);
	in_hit_sbt->last_dirty_index = MAX(in_hit_sbt->last_dirty_index, in_offset_arg + in_count);
}

RID RenderingDevice::hit_sbt_create(RID in_raytracing_pipeline, uint32_t in_initial_hit_group_capacity) {
	RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), RID(), "The current rendering device has neither raytracing pipeline nor ray query support.");

	RaytracingPipeline *raytracing_pipeline = raytracing_pipeline_owner.get_or_null(in_raytracing_pipeline);
	RETURN_VALUE_IF_NULL(raytracing_pipeline, RID());
	RETURN_VALUE_IF(in_initial_hit_group_capacity == 0, RID());

	uint32_t shader_group_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_SIZE);

	HitShaderBindingTable hit_sbt;
	hit_sbt.size = in_initial_hit_group_capacity * shader_group_size;
	hit_sbt.driver_id = _hit_sbt_buffer_create(hit_sbt.size);
	RETURN_VALUE_IF(!hit_sbt.driver_id, RID());

	hit_sbt.draw_tracker = RDG::resource_tracker_create();
	hit_sbt.draw_tracker->buffer_driver_id = hit_sbt.driver_id;

	hit_sbt.raytracing_pipeline_id = in_raytracing_pipeline;
	hit_sbt.raytracing_pipeline = raytracing_pipeline->driver_id;
	hit_sbt.index_offset = raytracing_pipeline->raygen_shader_count + raytracing_pipeline->miss_shader_count;
	hit_sbt.raytracing_pipeline_hit_group_count = raytracing_pipeline->hit_group_count;
	hit_sbt.hit_group_indices.resize_initialized(in_initial_hit_group_capacity);

	RID id = hit_sbt_owner.make_rid(hit_sbt);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	_add_dependency(id, in_raytracing_pipeline);

	return id;
}

Error RenderingDevice::hit_sbt_set_pipeline(RID in_hit_sbt, RID in_raytracing_pipeline) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_hit_sbt);
	RETURN_VALUE_IF_NULL(hit_sbt, ERR_INVALID_PARAMETER);

	if (hit_sbt->raytracing_pipeline_id != in_raytracing_pipeline) {
		RaytracingPipeline *raytracing_pipeline = raytracing_pipeline_owner.get_or_null(in_raytracing_pipeline);
		RETURN_VALUE_IF_NULL(raytracing_pipeline, ERR_INVALID_PARAMETER);
		RETURN_VALUE_IF_MSG(raytracing_pipeline->hit_group_count < hit_sbt->raytracing_pipeline_hit_group_count, ERR_INVALID_PARAMETER, "The new pipeline must be a superset of the existing pipeline.");

		_remove_dependency(in_hit_sbt, hit_sbt->raytracing_pipeline_id);

		hit_sbt->raytracing_pipeline_id = in_raytracing_pipeline;
		hit_sbt->raytracing_pipeline = raytracing_pipeline->driver_id;
		hit_sbt->index_offset = raytracing_pipeline->raygen_shader_count + raytracing_pipeline->miss_shader_count;
		hit_sbt->raytracing_pipeline_hit_group_count = raytracing_pipeline->hit_group_count;

		_add_dependency(in_hit_sbt, in_raytracing_pipeline);

		_hit_sbt_add_dirty_range(hit_sbt, 0, hit_sbt->used_hit_group_count);
	}

	return OK;
}

RenderingDevice::HitShaderBindingTableRange RenderingDevice::hit_sbt_range_alloc(RID in_hit_sbt, uint32_t in_hit_group_count) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_hit_sbt);
	RETURN_VALUE_IF_NULL(hit_sbt, RenderingDevice::HitShaderBindingTableRange());
	RETURN_VALUE_IF(in_hit_group_count == 0, RenderingDevice::HitShaderBindingTableRange());

	uint32_t offset;

	HitShaderBindingTable::FreeList::Element *free_list_elem = hit_sbt->free_list.lower_bound(in_hit_group_count);
	if (free_list_elem) {
		uint32_t free_count = free_list_elem->key();
		RBSet<uint32_t> &free_offsets = free_list_elem->value();
		RBSet<uint32_t>::Element *free_offset_elem = free_offsets.front();
		ASSERT_IN_DEV_BUILD(free_offset_elem);

		offset = free_offset_elem->get();

		free_offsets.erase(free_offset_elem);
		if (free_offsets.is_empty()) {
			hit_sbt->free_list.erase(free_list_elem);
		}
		hit_sbt->reverse_free_list.erase(offset);

		uint32_t remaining = free_count - in_hit_group_count;
		if (remaining > 0) {
			uint32_t new_offset = offset + in_hit_group_count;
			hit_sbt->free_list[remaining].insert(new_offset);
			hit_sbt->reverse_free_list[new_offset] = remaining;
		}
	} else {
		offset = hit_sbt->used_hit_group_count;
		hit_sbt->used_hit_group_count += in_hit_group_count;

		if (hit_sbt->hit_group_indices.size() < hit_sbt->used_hit_group_count) {
			hit_sbt->hit_group_indices.resize_initialized(MAX(hit_sbt->hit_group_indices.size() * 2, hit_sbt->used_hit_group_count));
		}
	}

	_hit_sbt_add_dirty_range(hit_sbt, offset, in_hit_group_count);

	return _encode_hit_sbt_range(offset, in_hit_group_count);
}

Error RenderingDevice::hit_sbt_range_free(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_hit_sbt);
	RETURN_VALUE_IF_NULL(hit_sbt, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(!in_range_arg, ERR_INVALID_PARAMETER);

	uint32_t offset = _decode_hit_sbt_range_offset(in_range_arg);
	uint32_t count = _decode_hit_sbt_range_count(in_range_arg);

	RETURN_VALUE_IF((offset + count) > hit_sbt->used_hit_group_count, ERR_INVALID_PARAMETER);

	HitShaderBindingTable::ReverseFreeList::Element *next_reverse_free_list_elem = hit_sbt->reverse_free_list.lower_bound(offset);
	if (next_reverse_free_list_elem) {
		HitShaderBindingTable::ReverseFreeList::Element *prev_reverse_free_list_elem = next_reverse_free_list_elem->prev();
		if (prev_reverse_free_list_elem) {
			uint32_t prev_free_offset = prev_reverse_free_list_elem->key();
			uint32_t prev_free_count = prev_reverse_free_list_elem->value();

			if ((prev_free_offset + prev_free_count) == offset) {
				offset = prev_free_offset;
				count += prev_free_count;

				HitShaderBindingTable::FreeList::Element *prev_free_list_elem = hit_sbt->free_list.find(prev_free_count);
				ASSERT_IN_DEV_BUILD(prev_free_list_elem);

				prev_free_list_elem->value().erase(prev_free_offset);
				if (prev_free_list_elem->value().is_empty()) {
					hit_sbt->free_list.erase(prev_free_list_elem);
				}

				hit_sbt->reverse_free_list.erase(prev_reverse_free_list_elem);
			}
		}

		uint32_t next_free_offset = next_reverse_free_list_elem->key();
		uint32_t next_free_count = next_reverse_free_list_elem->value();

		if ((offset + count) == next_free_offset) {
			count += next_free_count;

			HitShaderBindingTable::FreeList::Element *next_free_list_elem = hit_sbt->free_list.find(next_free_count);
			ASSERT_IN_DEV_BUILD(next_free_list_elem);

			next_free_list_elem->value().erase(next_free_offset);
			if (next_free_list_elem->value().is_empty()) {
				hit_sbt->free_list.erase(next_free_list_elem);
			}

			hit_sbt->reverse_free_list.erase(next_reverse_free_list_elem);
		}
	}

	if ((offset + count) == hit_sbt->used_hit_group_count) {
		hit_sbt->used_hit_group_count = offset;
	} else {
		hit_sbt->free_list[count].insert(offset);
		hit_sbt->reverse_free_list[offset] = count;
	}

	return OK;
}

Error RenderingDevice::hit_sbt_range_update(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg, uint32_t in_offset_arg, Span<uint32_t> in_hit_group_indices) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_hit_sbt);
	RETURN_VALUE_IF_NULL(hit_sbt, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(!in_range_arg, ERR_INVALID_PARAMETER);

	uint32_t offset = _decode_hit_sbt_range_offset(in_range_arg);
	uint32_t count = _decode_hit_sbt_range_count(in_range_arg);

	RETURN_VALUE_IF((offset + count) > hit_sbt->used_hit_group_count, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF((in_offset_arg + in_hit_group_indices.size()) > count, ERR_INVALID_PARAMETER);

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < in_hit_group_indices.size(); i++) {
		RETURN_VALUE_IF(in_hit_group_indices[i] >= hit_sbt->raytracing_pipeline_hit_group_count, ERR_INVALID_PARAMETER);
	}
#endif

	memcpy(hit_sbt->hit_group_indices.ptrw() + (offset + in_offset_arg), in_hit_group_indices.ptr(), sizeof(uint32_t) * in_hit_group_indices.size());

	_hit_sbt_add_dirty_range(hit_sbt, offset + in_offset_arg, in_hit_group_indices.size());

	return OK;
}

/***************************/
/**** BUFFER MANAGEMENT ****/
/***************************/

RenderingDeviceDriver::MemoryAllocationType RenderingDevice::_get_buffer_alloc_type(bool in_has_initial_data, Thread::ID in_thread_id) const {
	bool gpu_mappable = false;

	if (in_has_initial_data && driver->has_feature(SUPPORTS_GPU_MAPPABLE_BUFFER)) {
		// Integrated GPUs have no cost when copying to GPU mappable buffers.
		if (device.type == RenderingContextDriver::DEVICE_TYPE_INTEGRATED_GPU) {
			gpu_mappable = true;
		} else {
			// Discrete GPUs can have extra cost when copying to GPU mappable buffers. Avoid that work on the render thread.
			if (in_thread_id != render_thread_id) {
				gpu_mappable = true;
			}
		}
	}

	return gpu_mappable ? RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU_MAPPABLE : RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU;
}

RenderingDevice::Buffer *RenderingDevice::_get_buffer_from_owner(RID in_buffer_arg) {
	Buffer *buffer = nullptr;
	if (vertex_buffer_owner.owns(in_buffer_arg)) {
		buffer = vertex_buffer_owner.get_or_null(in_buffer_arg);
	} else if (index_buffer_owner.owns(in_buffer_arg)) {
		buffer = index_buffer_owner.get_or_null(in_buffer_arg);
	} else if (uniform_buffer_owner.owns(in_buffer_arg)) {
		buffer = uniform_buffer_owner.get_or_null(in_buffer_arg);
	} else if (texture_buffer_owner.owns(in_buffer_arg)) {
		ASSERT_IN_DEV_BUILD(false && "FIXME: Broken.");
		//buffer = texture_buffer_owner.get_or_null(in_buffer_arg)->buffer;
	} else if (storage_buffer_owner.owns(in_buffer_arg)) {
		buffer = storage_buffer_owner.get_or_null(in_buffer_arg);
	}
	return buffer;
}

Error RenderingDevice::_buffer_initialize(Buffer *in_buffer_arg, Span<uint8_t> in_data_arg, uint32_t in_required_align) {
	if (in_buffer_arg->alloc_type == RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU_MAPPABLE) {
		// Copy directly to the buffer if available.
		uint8_t *data_ptr = driver->buffer_map(in_buffer_arg->driver_id);
		RETURN_VALUE_IF_NULL(data_ptr, ERR_CANT_CREATE);

		memcpy(data_ptr, in_data_arg.ptr(), in_data_arg.size());

		driver->buffer_unmap(in_buffer_arg->driver_id);
	} else {
		// Otherwise, use a transfer worker.
		uint32_t transfer_worker_offset;
		TransferWorker *transfer_worker = _acquire_transfer_worker(in_data_arg.size(), in_required_align, transfer_worker_offset);
		in_buffer_arg->transfer_worker_index = transfer_worker->index;

		{
			MutexLock lock(transfer_worker->operations_mutex);
			in_buffer_arg->transfer_worker_operation = ++transfer_worker->operations_counter;
		}

		// Copy to the worker's staging buffer.
		uint8_t *data_ptr = driver->buffer_map(transfer_worker->staging_buffer);
		RETURN_VALUE_IF_NULL(data_ptr, ERR_CANT_CREATE);

		memcpy(data_ptr + transfer_worker_offset, in_data_arg.ptr(), in_data_arg.size());
		driver->buffer_unmap(transfer_worker->staging_buffer);

		// Copy from the staging buffer to the real buffer.
		RenderingDeviceDriver::BufferCopyRegion region;
		region.src_offset = transfer_worker_offset;
		region.dst_offset = 0;
		region.size = in_data_arg.size();
		driver->command_copy_buffer(transfer_worker->command_buffer, transfer_worker->staging_buffer, in_buffer_arg->driver_id, region);

		_release_transfer_worker(transfer_worker);
	}

	return OK;
}

Error RenderingDevice::_insert_staging_block(StagingBuffers &in_staging_buffers) {
	StagingBufferBlock block;

	block.driver_id = driver->buffer_create(in_staging_buffers.block_size, in_staging_buffers.usage_bits, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_CPU, frames_drawn);
	RETURN_VALUE_IF(!block.driver_id, ERR_CANT_CREATE);
#if DEV_ENABLED
	driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, block.driver_id, "Staging");
#endif

	block.frame_used = 0;
	block.fill_amount = 0;
	block.data_ptr = driver->buffer_map(block.driver_id);

	if (block.data_ptr == nullptr) {
		driver->buffer_free(block.driver_id);
		return ERR_CANT_CREATE;
	}

	in_staging_buffers.blocks.insert(in_staging_buffers.current, block);
	return OK;
}

Error RenderingDevice::_staging_buffer_allocate(StagingBuffers &in_staging_buffers, uint32_t in_amount, uint32_t in_required_align, uint32_t &out_alloc_offset, uint32_t &out_alloc_size, StagingRequiredAction &out_required_action, bool in_can_segment) {
	// Determine a block to use.

	out_alloc_size = in_amount;
	out_required_action = STAGING_REQUIRED_ACTION_NONE;

	while (true) {
		out_alloc_offset = 0;

		// See if we can use current block.
		if (in_staging_buffers.blocks[in_staging_buffers.current].frame_used == frames_drawn) {
			// We used this block this frame, let's see if there is still room.

			uint32_t write_from = in_staging_buffers.blocks[in_staging_buffers.current].fill_amount;

			{
				uint32_t align_remainder = write_from % in_required_align;
				if (align_remainder != 0) {
					write_from += in_required_align - align_remainder;
				}
			}

			int32_t available_bytes = int32_t(in_staging_buffers.block_size) - int32_t(write_from);

			if ((int32_t)in_amount < available_bytes) {
				// All is good, we should be ok, all will fit.
				out_alloc_offset = write_from;
			} else if (in_can_segment && available_bytes >= (int32_t)in_required_align) {
				// Ok all won't fit but at least we can fit a chunkie.
				// All is good, update what needs to be written to.
				out_alloc_offset = write_from;
				out_alloc_size = available_bytes - (available_bytes % in_required_align);

			} else {
				// Can't fit it into this buffer.
				// Will need to try next buffer.

				in_staging_buffers.current = (in_staging_buffers.current + 1) % in_staging_buffers.blocks.size();

				// Before doing anything, though, let's check that we didn't manage to fill all blocks.
				// Possible in a single frame.
				if (in_staging_buffers.blocks[in_staging_buffers.current].frame_used == frames_drawn) {
					// Guess we did.. ok, let's see if we can insert a new block.
					if ((uint64_t)in_staging_buffers.blocks.size() * in_staging_buffers.block_size < in_staging_buffers.max_size) {
						// We can, so we are safe.
						RETURN_IF_ERROR(_insert_staging_block(in_staging_buffers));
						// Claim for this frame.
						in_staging_buffers.blocks.write[in_staging_buffers.current].frame_used = frames_drawn;
					} else {
						// Ok, worst case scenario, all the staging buffers belong to this frame
						// and this frame is not even done.
						// If this is the main thread, it means the user is likely loading a lot of resources at once,.
						// Otherwise, the thread should just be blocked until the next frame (currently unimplemented).
						out_required_action = STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL;
					}

				} else {
					// Not from current frame, so continue and try again.
					continue;
				}
			}

		} else if (in_staging_buffers.blocks[in_staging_buffers.current].frame_used <= frames_drawn - frames.size()) {
			// This is an old block, which was already processed, let's reuse.
			in_staging_buffers.blocks.write[in_staging_buffers.current].frame_used = frames_drawn;
			in_staging_buffers.blocks.write[in_staging_buffers.current].fill_amount = 0;
		} else {
			// This block may still be in use, let's not touch it unless we have to, so.. can we create a new one?
			if ((uint64_t)in_staging_buffers.blocks.size() * in_staging_buffers.block_size < in_staging_buffers.max_size) {
				// We are still allowed to create a new block, so let's do that and insert it for current pos.
				RETURN_IF_ERROR(_insert_staging_block(in_staging_buffers));
				// Claim for this frame.
				in_staging_buffers.blocks.write[in_staging_buffers.current].frame_used = frames_drawn;
			} else {
				// Oops, we are out of room and we can't create more.
				// Let's flush older frames.
				// The logic here is that if a game is loading a lot of data from the main thread, it will need to be stalled anyway.
				// If loading from a separate thread, we can block that thread until next frame when more room is made (not currently implemented, though).
				out_required_action = STAGING_REQUIRED_ACTION_STALL_PREVIOUS;
			}
		}

		// All was good, break.
		break;
	}

	in_staging_buffers.used = true;

	return OK;
}

void RenderingDevice::_staging_buffer_execute_required_action(StagingBuffers &in_staging_buffers, StagingRequiredAction in_required_action) {
	switch (in_required_action) {
		case STAGING_REQUIRED_ACTION_NONE: {
			// Do nothing.
		} break;
		case STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL: {
			_flush_and_stall_for_all_frames();

			// Clear the whole staging buffer.
			for (int i = 0; i < in_staging_buffers.blocks.size(); i++) {
				in_staging_buffers.blocks.write[i].frame_used = 0;
				in_staging_buffers.blocks.write[i].fill_amount = 0;
			}

			// Claim for current frame.
			in_staging_buffers.blocks.write[in_staging_buffers.current].frame_used = frames_drawn;
		} break;
		case STAGING_REQUIRED_ACTION_STALL_PREVIOUS: {
			_stall_for_previous_frames();

			for (int i = 0; i < in_staging_buffers.blocks.size(); i++) {
				// Clear all blocks but the ones from this frame.
				int block_idx = (i + in_staging_buffers.current) % in_staging_buffers.blocks.size();
				if (in_staging_buffers.blocks[block_idx].frame_used == frames_drawn) {
					break; // Ok, we reached something from this frame, abort.
				}

				in_staging_buffers.blocks.write[block_idx].frame_used = 0;
				in_staging_buffers.blocks.write[block_idx].fill_amount = 0;
			}

			// Claim for current frame.
			in_staging_buffers.blocks.write[in_staging_buffers.current].frame_used = frames_drawn;
		} break;
		default: {
			ASSERT_IN_DEV_BUILD(false && "Unknown required action.");
		} break;
	}
}

Error RenderingDevice::buffer_copy(RID in_src_buffer, RID in_dst_buffer, uint32_t in_src_offset, uint32_t in_dst_offset, uint32_t in_size_arg) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER,
			"Copying buffers is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER,
			"Copying buffers is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER,
			"Copying buffers is forbidden during creation of a raytracing list.");

	Buffer *src_buffer = _get_buffer_from_owner(in_src_buffer);
	if (!src_buffer) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Source buffer argument is not a valid buffer of any type.");
	}

	Buffer *dst_buffer = _get_buffer_from_owner(in_dst_buffer);
	if (!dst_buffer) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Destination buffer argument is not a valid buffer of any type.");
	}

	// Validate the copy's dimensions for both buffers.
	RETURN_VALUE_IF_MSG((in_size_arg + in_src_offset) > src_buffer->size, ERR_INVALID_PARAMETER, "Size is larger than the source buffer.");
	RETURN_VALUE_IF_MSG((in_size_arg + in_dst_offset) > dst_buffer->size, ERR_INVALID_PARAMETER, "Size is larger than the destination buffer.");

	_check_transfer_worker_buffer(src_buffer);
	_check_transfer_worker_buffer(dst_buffer);

	// Perform the copy.
	RenderingDeviceDriver::BufferCopyRegion region;
	region.src_offset = in_src_offset;
	region.dst_offset = in_dst_offset;
	region.size = in_size_arg;

	if (_buffer_make_mutable(dst_buffer, in_dst_buffer)) {
		// The destination buffer must be mutable to be used as a copy destination.
		draw_graph.add_synchronization();
	}

	draw_graph.add_buffer_copy(src_buffer->driver_id, src_buffer->draw_tracker, dst_buffer->driver_id, dst_buffer->draw_tracker, region);

	return OK;
}

Error RenderingDevice::_buffer_update(Buffer *in_buffer_arg, RID in_buffer_id, uint32_t in_offset_arg, uint32_t in_size_arg, const void *in_data_arg) {
	copy_bytes_count += in_size_arg;

	if (in_buffer_arg->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT)) {
		uint8_t *dst_data = driver->buffer_persistent_map_advance(in_buffer_arg->driver_id, frames_drawn);

		memcpy(dst_data + in_offset_arg, in_data_arg, in_size_arg);
		direct_copy_count++;
		buffer_flush(in_buffer_id);
		return OK;
	}

	_check_transfer_worker_buffer(in_buffer_arg);

	// Submitting may get chunked for various reasons, so convert this to a task.
	size_t to_submit = in_size_arg;
	size_t submit_from = 0;

	thread_local LocalVector<RDG::RecordedBufferCopy> command_buffer_copies_vector;
	command_buffer_copies_vector.clear();

	const uint8_t *src_data = reinterpret_cast<const uint8_t *>(in_data_arg);
	const uint32_t required_align = 32;
	while (to_submit > 0) {
		uint32_t block_write_offset;
		uint32_t block_write_amount;
		StagingRequiredAction required_action;

		RETURN_IF_ERROR(_staging_buffer_allocate(upload_staging_buffers, MIN(to_submit, upload_staging_buffers.block_size), required_align, block_write_offset, block_write_amount, required_action));

		if (!command_buffer_copies_vector.is_empty() && required_action == STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL) {
			if (_buffer_make_mutable(in_buffer_arg, in_buffer_id)) {
				// The buffer must be mutable to be used as a copy destination.
				draw_graph.add_synchronization();
			}

			draw_graph.add_buffer_update(in_buffer_arg->driver_id, in_buffer_arg->draw_tracker, command_buffer_copies_vector);
			command_buffer_copies_vector.clear();
		}

		_staging_buffer_execute_required_action(upload_staging_buffers, required_action);

		// Copy to staging buffer.
		memcpy(upload_staging_buffers.blocks[upload_staging_buffers.current].data_ptr + block_write_offset, src_data + submit_from, block_write_amount);

		// Insert a command to copy this.
		RenderingDeviceDriver::BufferCopyRegion region;
		region.src_offset = block_write_offset;
		region.dst_offset = submit_from + in_offset_arg;
		region.size = block_write_amount;

		RDG::RecordedBufferCopy buffer_copy;
		buffer_copy.source = upload_staging_buffers.blocks[upload_staging_buffers.current].driver_id;
		buffer_copy.region = region;
		command_buffer_copies_vector.push_back(buffer_copy);

		upload_staging_buffers.blocks.write[upload_staging_buffers.current].fill_amount = block_write_offset + block_write_amount;

		to_submit -= block_write_amount;
		submit_from += block_write_amount;
	}

	if (!command_buffer_copies_vector.is_empty()) {
		if (_buffer_make_mutable(in_buffer_arg, in_buffer_id)) {
			// The buffer must be mutable to be used as a copy destination.
			draw_graph.add_synchronization();
		}

		draw_graph.add_buffer_update(in_buffer_arg->driver_id, in_buffer_arg->draw_tracker, command_buffer_copies_vector);
	}

	gpu_copy_count++;

	return OK;
}

Error RenderingDevice::buffer_update(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, const void *in_data_arg, bool in_skip_check) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active && !in_skip_check, ERR_INVALID_PARAMETER,
			"Updating buffers is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active && !in_skip_check, ERR_INVALID_PARAMETER,
			"Updating buffers is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active && !in_skip_check, ERR_INVALID_PARAMETER,
			"Updating buffers is forbidden during creation of a raytracing list.");

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	RETURN_VALUE_IF_NULL_MSG(buffer, ERR_INVALID_PARAMETER, "Buffer argument is not a valid buffer of any type.");
	RETURN_VALUE_IF_MSG(in_offset_arg + in_size_arg > buffer->size, ERR_INVALID_PARAMETER, "Attempted to write buffer (" + itos((in_offset_arg + in_size_arg) - buffer->size) + " bytes) past the end.");

	return _buffer_update(buffer, in_buffer_arg, in_offset_arg, in_size_arg, in_data_arg);
}

Error RenderingDevice::driver_callback_add(RenderingDeviceDriver::DriverCallback in_callback, void *in_userdata, VectorView<CallbackResource> in_resources) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER,
			"Driver callback is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER,
			"Driver callback is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER,
			"Driver callback is forbidden during creation of a raytracing list.");

	thread_local LocalVector<RDG::ResourceTracker *> trackers;
	thread_local LocalVector<RDG::ResourceUsage> usages;

	uint32_t resource_count = in_resources.size();
	trackers.resize(resource_count);
	usages.resize(resource_count);

	if (resource_count > 0) {
		for (uint32_t i = 0; i < in_resources.size(); i++) {
			const CallbackResource &cr = in_resources[i];
			switch (cr.type) {
				case CALLBACK_RESOURCE_TYPE_BUFFER: {
					Buffer *buffer = _get_buffer_from_owner(cr.rid);
					if (!buffer) {
						RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, vformat("Argument %d is not a valid buffer of any type.", i));
					}
					if (_buffer_make_mutable(buffer, cr.rid)) {
						draw_graph.add_synchronization();
					}
					trackers[i] = buffer->draw_tracker;
					usages[i] = (RDG::ResourceUsage)cr.usage;
				} break;
				case CALLBACK_RESOURCE_TYPE_TEXTURE: {
					Texture *texture = texture_owner.get_or_null(cr.rid);
					if (!texture) {
						RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, vformat("Argument %d is not a valid texture.", i));
					}
					if (_texture_make_mutable(texture, cr.rid)) {
						draw_graph.add_synchronization();
					}
					trackers[i] = texture->draw_tracker;
					usages[i] = (RDG::ResourceUsage)cr.usage;
				} break;
				default: {
					CRASH_ALWAYS_MSG("Invalid callback resource type.");
				} break;
			}
		}
	}

	draw_graph.add_driver_callback(in_callback, in_userdata, trackers, usages);

	return OK;
}

String RenderingDevice::get_perf_report() const {
	String perf_report_text;
	perf_report_text += " gpu:" + String::num_int64(gpu_copy_count);
	perf_report_text += " direct:" + String::num_int64(direct_copy_count);
	perf_report_text += " bytes:" + String::num_int64(copy_bytes_count);

	perf_report_text += " lazily alloc:" + String::num_int64(driver->get_lazily_memory_used());
	return perf_report_text;
}

void RenderingDevice::update_perf_report() {
	prev_gpu_copy_count = gpu_copy_count;
	prev_copy_bytes_count = copy_bytes_count;
	gpu_copy_count = 0;
	direct_copy_count = 0;
	copy_bytes_count = 0;
}

Error RenderingDevice::buffer_clear(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG((in_size_arg % 4) != 0, ERR_INVALID_PARAMETER,
			"Size must be a multiple of four.");
	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER,
			"Updating buffers in is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER,
			"Updating buffers is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER,
			"Updating buffers is forbidden during creation of a raytracing list.");

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	if (!buffer) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Buffer argument is not a valid buffer of any type.");
	}

	RETURN_VALUE_IF_MSG(in_offset_arg + in_size_arg > buffer->size, ERR_INVALID_PARAMETER,
			"Attempted to write buffer (" + itos((in_offset_arg + in_size_arg) - buffer->size) + " bytes) past the end.");

	_check_transfer_worker_buffer(buffer);

	if (_buffer_make_mutable(buffer, in_buffer_arg)) {
		// The destination buffer must be mutable to be used as a clear destination.
		draw_graph.add_synchronization();
	}

	draw_graph.add_buffer_clear(buffer->driver_id, buffer->draw_tracker, in_offset_arg, in_size_arg);

	return OK;
}

Vector<uint8_t> RenderingDevice::buffer_get_data(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg) {
	ERR_RENDER_THREAD_GUARD_V(Vector<uint8_t>());

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	if (!buffer) {
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<uint8_t>(), "Buffer is either invalid or this type of buffer can't be retrieved.");
	}

	// Size of buffer to retrieve.
	if (!in_size_arg) {
		in_size_arg = buffer->size;
	} else {
		RETURN_VALUE_IF_MSG(in_size_arg + in_offset_arg > buffer->size, Vector<uint8_t>(),
				"Size is larger than the buffer.");
	}

	_check_transfer_worker_buffer(buffer);

	RenderingDeviceDriver::BufferID tmp_buffer = driver->buffer_create(buffer->size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_CPU, frames_drawn);
	RETURN_VALUE_IF(!tmp_buffer, Vector<uint8_t>());

	RenderingDeviceDriver::BufferCopyRegion region;
	region.src_offset = in_offset_arg;
	region.size = in_size_arg;

	draw_graph.add_buffer_get_data(buffer->driver_id, buffer->draw_tracker, tmp_buffer, region);

	// Flush everything so memory can be safely mapped.
	_flush_and_stall_for_all_frames();

	uint8_t *buffer_mem = driver->buffer_map(tmp_buffer);
	RETURN_VALUE_IF_NULL(buffer_mem, Vector<uint8_t>());

	Vector<uint8_t> buffer_data;
	{
		buffer_data.resize(in_size_arg);
		uint8_t *w = buffer_data.ptrw();
		memcpy(w, buffer_mem, in_size_arg);
	}

	driver->buffer_unmap(tmp_buffer);

	driver->buffer_free(tmp_buffer);

	return buffer_data;
}

Error RenderingDevice::buffer_get_data_async(RID in_buffer_arg, const Callable &in_callback, uint32_t in_offset_arg, uint32_t in_size_arg) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	if (buffer == nullptr) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Buffer is either invalid or this type of buffer can't be retrieved.");
	}

	if (in_size_arg == 0) {
		in_size_arg = buffer->size;
	}

	RETURN_VALUE_IF_MSG(in_size_arg + in_offset_arg > buffer->size, ERR_INVALID_PARAMETER, "Size is larger than the buffer.");
	RETURN_VALUE_IF_MSG(!in_callback.is_valid(), ERR_INVALID_PARAMETER, "Callback must be valid.");

	_check_transfer_worker_buffer(buffer);

	BufferGetDataRequest get_data_request;
	get_data_request.callback = in_callback;
	get_data_request.frame_local_index = frames[frame].download_buffer_copy_regions.size();
	get_data_request.size = in_size_arg;

	const uint32_t required_align = 32;
	uint32_t block_write_offset;
	uint32_t block_write_amount;
	StagingRequiredAction required_action;
	uint32_t to_submit = in_size_arg;
	uint32_t submit_from = 0;
	while (to_submit > 0) {
		RETURN_IF_ERROR(_staging_buffer_allocate(download_staging_buffers, MIN(to_submit, download_staging_buffers.block_size), required_align, block_write_offset, block_write_amount, required_action));

		const bool flush_frames = (get_data_request.frame_local_count > 0) && required_action == STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL;
		if (flush_frames) {
			if (_buffer_make_mutable(buffer, in_buffer_arg)) {
				// The buffer must be mutable to be used as a copy source.
				draw_graph.add_synchronization();
			}

			for (uint32_t i = 0; i < get_data_request.frame_local_count; i++) {
				uint32_t local_index = get_data_request.frame_local_index + i;
				draw_graph.add_buffer_get_data(buffer->driver_id, buffer->draw_tracker, frames[frame].download_buffer_staging_buffers[local_index], frames[frame].download_buffer_copy_regions[local_index]);
			}
		}

		_staging_buffer_execute_required_action(download_staging_buffers, required_action);

		if (flush_frames) {
			get_data_request.frame_local_count = 0;
			get_data_request.frame_local_index = frames[frame].download_buffer_copy_regions.size();
		}

		RenderingDeviceDriver::BufferCopyRegion region;
		region.src_offset = submit_from + in_offset_arg;
		region.dst_offset = block_write_offset;
		region.size = block_write_amount;

		frames[frame].download_buffer_staging_buffers.push_back(download_staging_buffers.blocks[download_staging_buffers.current].driver_id);
		frames[frame].download_buffer_copy_regions.push_back(region);
		get_data_request.frame_local_count++;

		download_staging_buffers.blocks.write[download_staging_buffers.current].fill_amount = block_write_offset + block_write_amount;

		to_submit -= block_write_amount;
		submit_from += block_write_amount;
	}

	if (get_data_request.frame_local_count > 0) {
		if (_buffer_make_mutable(buffer, in_buffer_arg)) {
			// The buffer must be mutable to be used as a copy source.
			draw_graph.add_synchronization();
		}

		for (uint32_t i = 0; i < get_data_request.frame_local_count; i++) {
			uint32_t local_index = get_data_request.frame_local_index + i;
			draw_graph.add_buffer_get_data(buffer->driver_id, buffer->draw_tracker, frames[frame].download_buffer_staging_buffers[local_index], frames[frame].download_buffer_copy_regions[local_index]);
		}

		frames[frame].download_buffer_get_data_requests.push_back(get_data_request);
	}

	return OK;
}

uint64_t RenderingDevice::buffer_get_device_address(RID in_buffer_arg) {
	ERR_RENDER_THREAD_GUARD_V(0);

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	RETURN_VALUE_IF_NULL_MSG(buffer, 0, "Buffer argument is not a valid buffer of any type.");
	RETURN_VALUE_IF_MSG(!buffer->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT), 0, "Buffer was not created with device address flag.");

	return driver->buffer_get_device_address(buffer->driver_id);
}

uint8_t *RenderingDevice::buffer_persistent_map_advance(RID in_buffer_arg) {
	ERR_RENDER_THREAD_GUARD_V(0);

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	RETURN_VALUE_IF_NULL_MSG(buffer, nullptr, "Buffer argument is not a valid buffer of any type.");
	direct_copy_count++;
	return driver->buffer_persistent_map_advance(buffer->driver_id, frames_drawn);
}

void RenderingDevice::buffer_flush(RID in_buffer_arg) {
	ERR_RENDER_THREAD_GUARD();

	Buffer *buffer = _get_buffer_from_owner(in_buffer_arg);
	RETURN_IF_NULL_MSG(buffer, "Buffer argument is not a valid buffer of any type.");
	driver->buffer_flush(buffer->driver_id);
}

RID RenderingDevice::storage_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg, BitField<StorageBufferUsage> in_usage, BitField<BufferCreationBits> in_creation_bits) {
	RETURN_VALUE_IF(in_data_arg.size() && (uint32_t)in_data_arg.size() != in_size_bytes, RID());

	Buffer buffer;
	buffer.size = in_size_bytes;
	buffer.usage = (RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT);
	if (in_creation_bits.has_flag(BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT);

		// This is a precaution: Persistent buffers are meant for frequent CPU -> GPU transfers.
		// Writing to this buffer from GPU might cause sync issues if both CPU & GPU try to write at the
		// same time. It's probably fine (since CPU always advances the pointer before writing) but let's
		// stick to the known/intended use cases and scream if we deviate from it.
		buffer.usage.clear_flag(RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT);
	}
	if (in_usage.has_flag(STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_INDIRECT_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_DEVICE_ADDRESS_BIT)) {
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_BUFFER_DEVICE_ADDRESS), RID(),
				"The GPU doesn't support buffer address flag.");
#endif

		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT)) {
#ifdef DEBUG_ENABLED
		RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), RID(),
				"The GPU doesn't support acceleration structure build input flag.");
#endif
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT);
	}

	buffer.alloc_type = _get_buffer_alloc_type(!in_data_arg.is_empty(), Thread::get_caller_id());

	buffer.driver_id = driver->buffer_create(buffer.size, buffer.usage, buffer.alloc_type, frames_drawn);
	RETURN_VALUE_IF(!buffer.driver_id, RID());

	// Storage buffers are assumed to be mutable.
	buffer.draw_tracker = RDG::resource_tracker_create();
	buffer.draw_tracker->buffer_driver_id = buffer.driver_id;

	if (in_data_arg.size()) {
		_buffer_initialize(&buffer, in_data_arg);
	}

	buffer_memory.add(buffer.size);

	RID id = storage_buffer_owner.make_rid(buffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

RID RenderingDevice::texture_buffer_create(uint32_t in_size_elements, DataFormat in_format_arg, Span<uint8_t> in_data_arg) {
	uint32_t element_size = get_format_vertex_size(in_format_arg);
	RETURN_VALUE_IF_MSG(element_size == 0, RID(), "Format requested is not supported for texture buffers");
	uint64_t size_bytes = uint64_t(element_size) * in_size_elements;

	RETURN_VALUE_IF(in_data_arg.size() && (uint32_t)in_data_arg.size() != size_bytes, RID());

	Buffer texture_buffer;
	texture_buffer.size = size_bytes;
	BitField<RenderingDeviceDriver::BufferUsageBits> usage = (RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_TEXEL_BIT);
	texture_buffer.driver_id = driver->buffer_create(size_bytes, usage, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU, frames_drawn);
	RETURN_VALUE_IF(!texture_buffer.driver_id, RID());

	// Texture buffers are assumed to be immutable unless they don't have initial data.
	if (in_data_arg.is_empty()) {
		texture_buffer.draw_tracker = RDG::resource_tracker_create();
		texture_buffer.draw_tracker->buffer_driver_id = texture_buffer.driver_id;
	}

	bool ok = driver->buffer_set_texel_format(texture_buffer.driver_id, in_format_arg);
	if (!ok) {
		driver->buffer_free(texture_buffer.driver_id);
		RETURN_VALUE_AFTER_ERROR(RID());
	}

	if (in_data_arg.size()) {
		_buffer_initialize(&texture_buffer, in_data_arg);
	}

	buffer_memory.add(size_bytes);

	RID id = texture_buffer_owner.make_rid(texture_buffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

/*****************/
/**** TEXTURE ****/
/*****************/

RID RenderingDevice::texture_create(const TextureFormat &in_format_arg, const TextureView &in_view, const Vector<Vector<uint8_t>> &in_data_arg) {
	// Some adjustments will happen.
	TextureFormat format = in_format_arg;

	if (format.shareable_formats.size()) {
		RETURN_VALUE_IF_MSG(!format.shareable_formats.has(format.format), RID(),
				"If supplied a list of shareable formats, the current format must be present in the list");
		RETURN_VALUE_IF_MSG(in_view.format_override != DATA_FORMAT_MAX && !format.shareable_formats.has(in_view.format_override), RID(),
				"If supplied a list of shareable formats, the current view format override must be present in the list");
	}

	RETURN_VALUE_IF_BAD_INDEX(format.texture_type, RenderingDeviceDriver::TEXTURE_TYPE_MAX, RID());

	RETURN_VALUE_IF_MSG(format.width < 1, RID(), "Width must be equal or greater than 1 for all textures");

	if (format.texture_type != TEXTURE_TYPE_1D && format.texture_type != TEXTURE_TYPE_1D_ARRAY) {
		RETURN_VALUE_IF_MSG(format.height < 1, RID(), "Height must be equal or greater than 1 for 2D and 3D textures");
	}

	if (format.texture_type == TEXTURE_TYPE_3D) {
		RETURN_VALUE_IF_MSG(format.depth < 1, RID(), "Depth must be equal or greater than 1 for 3D textures");
	}

	RETURN_VALUE_IF(format.mipmaps < 1, RID());

	if (format.texture_type == TEXTURE_TYPE_1D_ARRAY || format.texture_type == TEXTURE_TYPE_2D_ARRAY || format.texture_type == TEXTURE_TYPE_CUBE_ARRAY || format.texture_type == TEXTURE_TYPE_CUBE) {
		RETURN_VALUE_IF_MSG(format.array_layers < 1, RID(),
				"Number of layers must be equal or greater than 1 for arrays and cubemaps.");
		RETURN_VALUE_IF_MSG((format.texture_type == TEXTURE_TYPE_CUBE_ARRAY || format.texture_type == TEXTURE_TYPE_CUBE) && (format.array_layers % 6) != 0, RID(),
				"Cubemap and cubemap array textures must provide a layer number that is multiple of 6");
		RETURN_VALUE_IF_MSG(((format.texture_type == TEXTURE_TYPE_CUBE_ARRAY || format.texture_type == TEXTURE_TYPE_CUBE)) && (format.width != format.height), RID(),
				"Cubemap and cubemap array textures must have equal width and height.");
		RETURN_VALUE_IF_MSG(format.array_layers > driver->limit_get(LIMIT_MAX_TEXTURE_ARRAY_LAYERS), RID(), "Number of layers exceeds device maximum.");
	} else {
		format.array_layers = 1;
	}

	RETURN_VALUE_IF_BAD_INDEX(format.samples, TEXTURE_SAMPLES_MAX, RID());

	RETURN_VALUE_IF_MSG(format.usage_bits == 0, RID(), "No usage bits specified (at least one is needed)");

	format.height = format.texture_type != TEXTURE_TYPE_1D && format.texture_type != TEXTURE_TYPE_1D_ARRAY ? format.height : 1;
	format.depth = format.texture_type == TEXTURE_TYPE_3D ? format.depth : 1;

	uint64_t size_max = 0;
	switch (format.texture_type) {
		case TEXTURE_TYPE_1D:
		case TEXTURE_TYPE_1D_ARRAY:
			size_max = driver->limit_get(LIMIT_MAX_TEXTURE_SIZE_1D);
			break;
		case TEXTURE_TYPE_2D:
		case TEXTURE_TYPE_2D_ARRAY:
			size_max = driver->limit_get(LIMIT_MAX_TEXTURE_SIZE_2D);
			break;
		case TEXTURE_TYPE_CUBE:
		case TEXTURE_TYPE_CUBE_ARRAY:
			size_max = driver->limit_get(LIMIT_MAX_TEXTURE_SIZE_CUBE);
			break;
		case TEXTURE_TYPE_3D:
			size_max = driver->limit_get(LIMIT_MAX_TEXTURE_SIZE_3D);
			break;
		case TEXTURE_TYPE_MAX:
			break;
	}
	RETURN_VALUE_IF_MSG(format.width > size_max || format.height > size_max || format.depth > size_max, RID(), "Texture dimensions exceed device maximum.");

	uint32_t required_mipmaps = get_image_required_mipmaps(format.width, format.height, format.depth);

	RETURN_VALUE_IF_MSG(required_mipmaps < format.mipmaps, RID(),
			"Too many mipmaps requested for texture format and dimensions (" + itos(format.mipmaps) + "), maximum allowed: (" + itos(required_mipmaps) + ").");

	Vector<Vector<uint8_t>> data = in_data_arg;
	bool immediate_flush = false;

	// If this is a VRS texture, we make sure that it is created with valid initial data. This prevents a crash on Qualcomm Snapdragon XR2 Gen 1
	// (used in Quest 2, Quest Pro, Pico 4, HTC Vive XR Elite and others) where the driver will read the texture before we've had time to finish updating it.
	if (data.is_empty() && (in_format_arg.usage_bits & TEXTURE_USAGE_VRS_ATTACHMENT_BIT)) {
		immediate_flush = true;
		for (uint32_t i = 0; i < format.array_layers; i++) {
			uint32_t required_size = get_image_format_required_size(format.format, format.width, format.height, format.depth, format.mipmaps);
			Vector<uint8_t> layer;
			layer.resize(required_size);
			layer.fill(255);
			data.push_back(layer);
		}
	}

	uint32_t forced_usage_bits = _texture_vrs_method_to_usage_bits();
	if (data.size()) {
		RETURN_VALUE_IF_MSG(data.size() != (int)format.array_layers, RID(),
				"Default supplied data for image format is of invalid length (" + itos(data.size()) + "), should be (" + itos(format.array_layers) + ").");

		for (uint32_t i = 0; i < format.array_layers; i++) {
			uint32_t required_size = get_image_format_required_size(format.format, format.width, format.height, format.depth, format.mipmaps);
			RETURN_VALUE_IF_MSG((uint32_t)data[i].size() != required_size, RID(),
					"Data for slice index " + itos(i) + " (mapped to layer " + itos(i) + ") differs in size (supplied: " + itos(data[i].size()) + ") than what is required by the format (" + itos(required_size) + ").");
		}

		RETURN_VALUE_IF_MSG(format.usage_bits & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, RID(),
				"Textures created as depth attachments can't be initialized with data directly. Use RenderingDevice::texture_update() instead.");

		if (!(format.usage_bits & TEXTURE_USAGE_CAN_UPDATE_BIT)) {
			forced_usage_bits |= TEXTURE_USAGE_CAN_UPDATE_BIT;
		}
	}

	{
		// Validate that this image is supported for the intended use.
		bool cpu_readable = (format.usage_bits & RenderingDeviceDriver::TEXTURE_USAGE_CPU_READ_BIT);
		BitField<RenderingDeviceDriver::TextureUsageBits> supported_usage = driver->texture_get_usages_supported_by_format(format.format, cpu_readable);

		String format_text = "'" + String(FORMAT_NAMES[format.format]) + "'";

		if ((format.usage_bits & TEXTURE_USAGE_SAMPLING_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_SAMPLING_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as sampling texture.");
		}
		if ((format.usage_bits & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_COLOR_ATTACHMENT_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as color attachment.");
		}
		if ((format.usage_bits & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as depth-stencil attachment.");
		}
		if ((format.usage_bits & TEXTURE_USAGE_STORAGE_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_STORAGE_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as storage image.");
		}
		if ((format.usage_bits & TEXTURE_USAGE_STORAGE_ATOMIC_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_STORAGE_ATOMIC_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as atomic storage image.");
		}
		if ((format.usage_bits & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) && !supported_usage.has_flag(TEXTURE_USAGE_VRS_ATTACHMENT_BIT)) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Format " + format_text + " does not support usage as variable shading rate attachment.");
		}
	}

	// Transfer and validate view info.

	RenderingDeviceDriver::TextureView tv;
	if (in_view.format_override == DATA_FORMAT_MAX) {
		tv.format = format.format;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_view.format_override, DATA_FORMAT_MAX, RID());
		tv.format = in_view.format_override;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_view.swizzle_r, TEXTURE_SWIZZLE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_view.swizzle_g, TEXTURE_SWIZZLE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_view.swizzle_b, TEXTURE_SWIZZLE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_view.swizzle_a, TEXTURE_SWIZZLE_MAX, RID());
	tv.swizzle_r = in_view.swizzle_r;
	tv.swizzle_g = in_view.swizzle_g;
	tv.swizzle_b = in_view.swizzle_b;
	tv.swizzle_a = in_view.swizzle_a;

	// Create.

	Texture texture;
	format.usage_bits |= forced_usage_bits;
	texture.driver_id = driver->texture_create(format, tv);
	RETURN_VALUE_IF(!texture.driver_id, RID());
	texture.type = format.texture_type;
	texture.format = format.format;
	texture.width = format.width;
	texture.height = format.height;
	texture.depth = format.depth;
	texture.layers = format.array_layers;
	texture.mipmaps = format.mipmaps;
	texture.base_mipmap = 0;
	texture.base_layer = 0;
	texture.is_resolve_buffer = format.is_resolve_buffer;
	texture.is_discardable = format.is_discardable;
	texture.is_subsampled = format.is_subsampled;
	texture.usage_flags = format.usage_bits & ~forced_usage_bits;
	texture.samples = format.samples;
	texture.allowed_shared_formats = format.shareable_formats;
	texture.has_initial_data = !data.is_empty();

	if (driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_OUTPUTS_REQUIRE_CLEARS)) {
		// Check if a clear for this texture must be performed the first time it's used if the driver requires explicit clears after initialization.
		texture.pending_clear = !texture.has_initial_data && (format.usage_bits & (TEXTURE_USAGE_STORAGE_BIT | TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT));
	}

	if ((format.usage_bits & (TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT))) {
		texture.read_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
		texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
		if (format_has_stencil(format.format)) {
			texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
		}
	} else {
		texture.read_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT);
		texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT);
	}

	texture.bound = false;

	// Textures are only assumed to be immutable if they have initial data and none of the other bits that indicate write usage are enabled.
	bool texture_mutable_by_default = texture.usage_flags & (TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT | TEXTURE_USAGE_STORAGE_BIT | TEXTURE_USAGE_STORAGE_ATOMIC_BIT);
	if (data.is_empty() || texture_mutable_by_default) {
		_texture_make_mutable(&texture, RID());
	}

	texture_memory.add(driver->texture_get_allocation_size(texture.driver_id));

	RID id = texture_owner.make_rid(texture);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	if (data.size()) {
		const bool use_general_in_copy_queues = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_USE_GENERAL_IN_COPY_QUEUES);
		const RenderingDeviceDriver::TextureLayout dst_layout = use_general_in_copy_queues ? RenderingDeviceDriver::TEXTURE_LAYOUT_GENERAL : RenderingDeviceDriver::TEXTURE_LAYOUT_COPY_DST_OPTIMAL;
		for (uint32_t i = 0; i < format.array_layers; i++) {
			_texture_initialize(id, i, data[i], dst_layout, immediate_flush);
		}

		if (texture.draw_tracker != nullptr) {
			texture.draw_tracker->usage = use_general_in_copy_queues ? RDG::RESOURCE_USAGE_GENERAL : RDG::RESOURCE_USAGE_COPY_TO;
		}
	}

	return id;
}

RID RenderingDevice::texture_create_shared(const TextureView &in_view, RID in_with_texture) {
	Texture *src_texture = texture_owner.get_or_null(in_with_texture);
	RETURN_VALUE_IF_NULL(src_texture, RID());

	if (src_texture->owner.is_valid()) { // Ahh this is a share. The RenderingDeviceDriver needs the actual owner.
		in_with_texture = src_texture->owner;
		src_texture = texture_owner.get_or_null(src_texture->owner);
		RETURN_VALUE_IF_NULL(src_texture, RID()); // This is a bug.
	}

	// Create view.

	Texture texture = *src_texture;
	texture.slice_trackers = nullptr;
	texture.shared_fallback = nullptr;

	RenderingDeviceDriver::TextureView tv;
	bool create_shared = true;
	bool raw_reintepretation = false;
	if (in_view.format_override == DATA_FORMAT_MAX || in_view.format_override == texture.format) {
		tv.format = texture.format;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_view.format_override, DATA_FORMAT_MAX, RID());

		RETURN_VALUE_IF_MSG(!texture.allowed_shared_formats.has(in_view.format_override), RID(),
				"Format override is not in the list of allowed shareable formats for original texture.");
		tv.format = in_view.format_override;
		create_shared = driver->texture_can_make_shared_with_format(texture.driver_id, in_view.format_override, raw_reintepretation);
	}
	tv.swizzle_r = in_view.swizzle_r;
	tv.swizzle_g = in_view.swizzle_g;
	tv.swizzle_b = in_view.swizzle_b;
	tv.swizzle_a = in_view.swizzle_a;

	if (create_shared) {
		texture.driver_id = driver->texture_create_shared(texture.driver_id, tv);
	} else {
		// The regular view will use the same format as the main texture.
		RenderingDeviceDriver::TextureView regular_view = tv;
		regular_view.format = src_texture->format;
		texture.driver_id = driver->texture_create_shared(texture.driver_id, regular_view);

		// Create the independent texture for the alias.
		RenderingDeviceDriver::TextureFormat alias_format = texture.texture_format();
		alias_format.format = tv.format;
		alias_format.usage_bits = TEXTURE_USAGE_SAMPLING_BIT | TEXTURE_USAGE_CAN_COPY_TO_BIT;

		_texture_check_shared_fallback(src_texture);
		_texture_check_shared_fallback(&texture);

		texture.shared_fallback->texture = driver->texture_create(alias_format, tv);
		texture.shared_fallback->raw_reinterpretation = raw_reintepretation;
		texture_memory.add(driver->texture_get_allocation_size(texture.shared_fallback->texture));

		RDG::ResourceTracker *tracker = RDG::resource_tracker_create();
		tracker->texture_driver_id = texture.shared_fallback->texture;
		tracker->texture_size = Size2i(texture.width, texture.height);
		tracker->texture_subresources = texture.barrier_range();
		tracker->texture_usage = alias_format.usage_bits;
		tracker->is_discardable = texture.is_discardable;
		tracker->reference_count = 1;
		texture.shared_fallback->texture_tracker = tracker;
		texture.shared_fallback->revision = 0;

		if (raw_reintepretation && src_texture->shared_fallback->buffer.id == 0) {
			// For shared textures of the same size, we create the buffer on the main texture if it doesn't have it already.
			_texture_create_reinterpret_buffer(src_texture);
		}
	}

	RETURN_VALUE_IF(!texture.driver_id, RID());

	if (texture.draw_tracker != nullptr) {
		texture.draw_tracker->reference_count++;
	}

	texture.owner = in_with_texture;
	RID id = texture_owner.make_rid(texture);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	_add_dependency(id, in_with_texture);

	return id;
}

RID RenderingDevice::texture_create_from_extension(TextureType in_type_arg, DataFormat in_format_arg, TextureSamples in_samples_arg, BitField<RenderingDevice::TextureUsageBits> in_usage, uint64_t in_image_arg, uint64_t in_width_arg, uint64_t in_height_arg, uint64_t in_depth, uint64_t in_layers, uint64_t in_mipmaps) {
	// This method creates a texture object using a VkImage created by an extension, module or other external source (OpenXR uses this).

	Texture texture;
	texture.type = in_type_arg;
	texture.format = in_format_arg;
	texture.samples = in_samples_arg;
	texture.width = in_width_arg;
	texture.height = in_height_arg;
	texture.depth = in_depth;
	texture.layers = in_layers;
	texture.mipmaps = in_mipmaps;
	texture.usage_flags = in_usage;
	texture.base_mipmap = 0;
	texture.base_layer = 0;
	texture.allowed_shared_formats.push_back(RenderingDevice::DATA_FORMAT_R8G8B8A8_UNORM);
	texture.allowed_shared_formats.push_back(RenderingDevice::DATA_FORMAT_R8G8B8A8_SRGB);

	if (in_usage.has_flag(TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) || in_usage.has_flag(TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT)) {
		texture.read_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
		texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
		/*if (format_has_stencil(in_format_arg.format)) {
			texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
		}*/
	} else {
		texture.read_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT);
		texture.barrier_aspect_flags.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT);
	}

	texture.driver_id = driver->texture_create_from_extension(in_image_arg, in_type_arg, in_format_arg, in_layers, (texture.usage_flags & (TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT)), in_mipmaps);
	RETURN_VALUE_IF(!texture.driver_id, RID());

	_texture_make_mutable(&texture, RID());

	RID id = texture_owner.make_rid(texture);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	return id;
}

RID RenderingDevice::texture_create_shared_from_slice(const TextureView &in_view, RID in_with_texture, uint32_t in_layer, uint32_t in_mipmap, uint32_t in_mipmaps, TextureSliceType in_slice_type, uint32_t in_layers) {
	Texture *src_texture = texture_owner.get_or_null(in_with_texture);
	RETURN_VALUE_IF_NULL(src_texture, RID());

	if (src_texture->owner.is_valid()) { // // Ahh this is a share. The RenderingDeviceDriver needs the actual owner.
		in_with_texture = src_texture->owner;
		src_texture = texture_owner.get_or_null(src_texture->owner);
		RETURN_VALUE_IF_NULL(src_texture, RID()); // This is a bug.
	}

	RETURN_VALUE_IF_MSG(in_slice_type == TEXTURE_SLICE_CUBEMAP && (src_texture->type != TEXTURE_TYPE_CUBE && src_texture->type != TEXTURE_TYPE_CUBE_ARRAY), RID(),
			"Can only create a cubemap slice from a cubemap or cubemap array mipmap");

	RETURN_VALUE_IF_MSG(in_slice_type == TEXTURE_SLICE_3D && src_texture->type != TEXTURE_TYPE_3D, RID(),
			"Can only create a 3D slice from a 3D texture");

	RETURN_VALUE_IF_MSG(in_slice_type == TEXTURE_SLICE_2D_ARRAY && (src_texture->type != TEXTURE_TYPE_2D_ARRAY), RID(),
			"Can only create an array slice from a 2D array mipmap");

	// Create view.

	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_mipmap, src_texture->mipmaps, RID());
	RETURN_VALUE_IF(in_mipmap + in_mipmaps > src_texture->mipmaps, RID());
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_layer, src_texture->layers, RID());

	int slice_layers = 1;
	if (in_layers != 0) {
		RETURN_VALUE_IF_MSG(in_layers > 1 && in_slice_type != TEXTURE_SLICE_2D_ARRAY, RID(), "layer slicing only supported for 2D arrays");
		RETURN_VALUE_IF_MSG(in_layer + in_layers > src_texture->layers, RID(), "layer slice is out of bounds");
		slice_layers = in_layers;
	} else if (in_slice_type == TEXTURE_SLICE_2D_ARRAY) {
		RETURN_VALUE_IF_MSG(in_layer != 0, RID(), "layer must be 0 when obtaining a 2D array mipmap slice");
		slice_layers = src_texture->layers;
	} else if (in_slice_type == TEXTURE_SLICE_CUBEMAP) {
		slice_layers = 6;
	}

	Texture texture = *src_texture;
	texture.slice_trackers = nullptr;
	texture.shared_fallback = nullptr;

	get_image_format_required_size(texture.format, texture.width, texture.height, texture.depth, in_mipmap + 1, &texture.width, &texture.height);
	texture.mipmaps = in_mipmaps;
	texture.layers = slice_layers;
	texture.base_mipmap = in_mipmap;
	texture.base_layer = in_layer;

	if (in_slice_type == TEXTURE_SLICE_2D) {
		texture.type = TEXTURE_TYPE_2D;
	} else if (in_slice_type == TEXTURE_SLICE_3D) {
		texture.type = TEXTURE_TYPE_3D;
	}

	RenderingDeviceDriver::TextureView tv;
	bool create_shared = true;
	bool raw_reintepretation = false;
	if (in_view.format_override == DATA_FORMAT_MAX || in_view.format_override == texture.format) {
		tv.format = texture.format;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_view.format_override, DATA_FORMAT_MAX, RID());

		RETURN_VALUE_IF_MSG(!texture.allowed_shared_formats.has(in_view.format_override), RID(),
				"Format override is not in the list of allowed shareable formats for original texture.");
		tv.format = in_view.format_override;
		create_shared = driver->texture_can_make_shared_with_format(texture.driver_id, in_view.format_override, raw_reintepretation);
	}

	tv.swizzle_r = in_view.swizzle_r;
	tv.swizzle_g = in_view.swizzle_g;
	tv.swizzle_b = in_view.swizzle_b;
	tv.swizzle_a = in_view.swizzle_a;

	if (in_slice_type == TEXTURE_SLICE_CUBEMAP) {
		RETURN_VALUE_IF_MSG(in_layer >= src_texture->layers, RID(),
				"Specified layer is invalid for cubemap");
		RETURN_VALUE_IF_MSG((in_layer % 6) != 0, RID(),
				"Specified layer must be a multiple of 6.");
	}

	if (create_shared) {
		texture.driver_id = driver->texture_create_shared_from_slice(src_texture->driver_id, tv, in_slice_type, in_layer, slice_layers, in_mipmap, in_mipmaps);
	} else {
		// The regular view will use the same format as the main texture.
		RenderingDeviceDriver::TextureView regular_view = tv;
		regular_view.format = src_texture->format;
		texture.driver_id = driver->texture_create_shared_from_slice(src_texture->driver_id, regular_view, in_slice_type, in_layer, slice_layers, in_mipmap, in_mipmaps);

		// Create the independent texture for the slice.
		RenderingDeviceDriver::TextureSubresourceRange slice_range = texture.barrier_range();
		slice_range.base_mipmap = 0;
		slice_range.base_layer = 0;

		RenderingDeviceDriver::TextureFormat slice_format = texture.texture_format();
		slice_format.width = MAX(texture.width >> in_mipmap, 1U);
		slice_format.height = MAX(texture.height >> in_mipmap, 1U);
		slice_format.depth = MAX(texture.depth >> in_mipmap, 1U);
		slice_format.format = tv.format;
		slice_format.usage_bits = TEXTURE_USAGE_SAMPLING_BIT | TEXTURE_USAGE_CAN_COPY_TO_BIT;

		_texture_check_shared_fallback(src_texture);
		_texture_check_shared_fallback(&texture);

		texture.shared_fallback->texture = driver->texture_create(slice_format, tv);
		texture.shared_fallback->raw_reinterpretation = raw_reintepretation;
		texture_memory.add(driver->texture_get_allocation_size(texture.shared_fallback->texture));

		RDG::ResourceTracker *tracker = RDG::resource_tracker_create();
		tracker->texture_driver_id = texture.shared_fallback->texture;
		tracker->texture_size = Size2i(texture.width, texture.height);
		tracker->texture_subresources = slice_range;
		tracker->texture_usage = slice_format.usage_bits;
		tracker->is_discardable = slice_format.is_discardable;
		tracker->reference_count = 1;
		texture.shared_fallback->texture_tracker = tracker;
		texture.shared_fallback->revision = 0;

		if (raw_reintepretation && src_texture->shared_fallback->buffer.id == 0) {
			// For shared texture slices, we create the buffer on the slice if the source texture has no reinterpretation buffer.
			_texture_create_reinterpret_buffer(&texture);
		}
	}

	RETURN_VALUE_IF(!texture.driver_id, RID());

	const Rect2i slice_rect(in_mipmap, in_layer, in_mipmaps, slice_layers);
	texture.owner = in_with_texture;
	texture.slice_type = in_slice_type;
	texture.slice_rect = slice_rect;

	// If parent is mutable, make slice mutable by default.
	if (src_texture->draw_tracker != nullptr) {
		texture.draw_tracker = nullptr;
		_texture_make_mutable(&texture, RID());
	}

	RID id = texture_owner.make_rid(texture);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	_add_dependency(id, in_with_texture);

	return id;
}

static _ALWAYS_INLINE_ void _copy_region(const uint8_t *__restrict in_src, uint8_t *__restrict in_dst, uint32_t in_src_x, uint32_t in_src_y, uint32_t in_src_w, uint32_t in_src_h, uint32_t in_src_full_w, uint32_t in_dst_pitch, uint32_t in_unit_size) {
	uint32_t src_offset = (in_src_y * in_src_full_w + in_src_x) * in_unit_size;
	uint32_t dst_offset = 0;
	for (uint32_t y = in_src_h; y > 0; y--) {
		const uint8_t *__restrict src = in_src + src_offset;
		uint8_t *__restrict dst = in_dst + dst_offset;
		memcpy(dst, src, size_t(in_src_w) * in_unit_size);
		src_offset += in_src_full_w * in_unit_size;
		dst_offset += in_dst_pitch;
	}
}

static _ALWAYS_INLINE_ void _copy_region_block_or_regular(const uint8_t *in_read_ptr, uint8_t *in_write_ptr, uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_width_arg, uint32_t in_region_w, uint32_t in_region_h, uint32_t in_block_w, uint32_t in_block_h, uint32_t in_dst_pitch, uint32_t in_pixel_size, uint32_t in_block_size) {
	if (in_block_w != 1 || in_block_h != 1) {
		// Block format.
		uint32_t xb = in_x_arg / in_block_w;
		uint32_t yb = in_y_arg / in_block_h;
		uint32_t wb = in_width_arg / in_block_w;
		uint32_t region_wb = in_region_w / in_block_w;
		uint32_t region_hb = in_region_h / in_block_h;
		_copy_region(in_read_ptr, in_write_ptr, xb, yb, region_wb, region_hb, wb, in_dst_pitch, in_block_size);
	} else {
		// Regular format.
		_copy_region(in_read_ptr, in_write_ptr, in_x_arg, in_y_arg, in_region_w, in_region_h, in_width_arg, in_dst_pitch, in_pixel_size);
	}
}

uint32_t RenderingDevice::_texture_layer_count(Texture *in_texture) const {
	switch (in_texture->type) {
		case TEXTURE_TYPE_CUBE:
		case TEXTURE_TYPE_CUBE_ARRAY:
			return in_texture->layers * 6;
		default:
			return in_texture->layers;
	}
}

uint32_t greatest_common_denominator(uint32_t a, uint32_t b) {
	// Euclidean algorithm.
	uint32_t t;
	while (b != 0) {
		t = b;
		b = a % b;
		a = t;
	}

	return a;
}

uint32_t least_common_multiple(uint32_t a, uint32_t b) {
	if (a == 0 || b == 0) {
		return 0;
	}

	return (a / greatest_common_denominator(a, b)) * b;
}

uint32_t RenderingDevice::_texture_alignment(Texture *in_texture) const {
	uint32_t alignment = get_compressed_image_format_block_byte_size(in_texture->format);
	if (alignment == 1) {
		alignment = get_image_format_pixel_size(in_texture->format);
	}

	return least_common_multiple(alignment, driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT));
}

Error RenderingDevice::_texture_initialize(RID in_texture, uint32_t in_layer, const Vector<uint8_t> &in_data_arg, RenderingDeviceDriver::TextureLayout in_dst_layout, bool in_immediate_flush) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, ERR_INVALID_PARAMETER);

	if (texture->owner != RID()) {
		in_texture = texture->owner;
		texture = texture_owner.get_or_null(texture->owner);
		RETURN_VALUE_IF_NULL(texture, ERR_BUG); // This is a bug.
	}

	uint32_t layer_count = _texture_layer_count(texture);
	RETURN_VALUE_IF(in_layer >= layer_count, ERR_INVALID_PARAMETER);

	uint32_t width, height;
	uint32_t tight_mip_size = get_image_format_required_size(texture->format, texture->width, texture->height, texture->depth, texture->mipmaps, &width, &height);
	uint32_t required_size = tight_mip_size;
	uint32_t required_align = _texture_alignment(texture);

	RETURN_VALUE_IF_MSG(required_size != (uint32_t)in_data_arg.size(), ERR_INVALID_PARAMETER,
			"Required size for texture update (" + itos(required_size) + ") does not match data supplied size (" + itos(in_data_arg.size()) + ").");

	uint32_t block_w, block_h;
	get_compressed_image_format_block_dimensions(texture->format, block_w, block_h);

	uint32_t pixel_size = get_image_format_pixel_size(texture->format);
	uint32_t block_size = get_compressed_image_format_block_byte_size(texture->format);

	// The algorithm operates on two passes, one to figure out the total size the staging buffer will require to allocate and another one where the copy is actually performed.
	uint32_t staging_worker_offset = 0;
	uint32_t staging_local_offset = 0;
	TransferWorker *transfer_worker = nullptr;
	const uint8_t *read_ptr = in_data_arg.ptr();
	uint8_t *write_ptr = nullptr;
	for (uint32_t pass = 0; pass < 2; pass++) {
		const bool copy_pass = (pass == 1);
		if (copy_pass) {
			transfer_worker = _acquire_transfer_worker(staging_local_offset, required_align, staging_worker_offset);
			texture->transfer_worker_index = transfer_worker->index;

			{
				MutexLock lock(transfer_worker->operations_mutex);
				texture->transfer_worker_operation = ++transfer_worker->operations_counter;
			}

			staging_local_offset = 0;

			write_ptr = driver->buffer_map(transfer_worker->staging_buffer);
			RETURN_VALUE_IF_NULL(write_ptr, ERR_CANT_CREATE);

			if (driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS) && driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS)) {
				// Transition the texture to the optimal layout.
				RenderingDeviceDriver::TextureBarrier tb;
				tb.texture = texture->driver_id;
				tb.dst_access = RenderingDeviceDriver::BARRIER_ACCESS_COPY_WRITE_BIT;
				tb.prev_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
				tb.next_layout = in_dst_layout;
				tb.subresources.aspect = texture->barrier_aspect_flags;
				tb.subresources.mipmap_count = texture->mipmaps;
				tb.subresources.base_layer = in_layer;
				tb.subresources.layer_count = 1;
				driver->command_pipeline_barrier(transfer_worker->command_buffer, RenderingDeviceDriver::PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, RenderingDeviceDriver::PIPELINE_STAGE_COPY_BIT, {}, {}, tb, {});
			}
		}

		uint32_t mipmap_offset = 0;
		uint32_t logic_width = texture->width;
		uint32_t logic_height = texture->height;
		for (uint32_t mm_i = 0; mm_i < texture->mipmaps; mm_i++) {
			uint32_t depth = 0;
			uint32_t image_total = get_image_format_required_size(texture->format, texture->width, texture->height, texture->depth, mm_i + 1, &width, &height, &depth);

			const uint8_t *read_ptr_mipmap = read_ptr + mipmap_offset;
			tight_mip_size = image_total - mipmap_offset;

			for (uint32_t z = 0; z < depth; z++) {
				if (required_align > 0) {
					uint32_t align_offset = staging_local_offset % required_align;
					if (align_offset != 0) {
						staging_local_offset += required_align - align_offset;
					}
				}

				uint32_t pitch = get_compressed_image_format_pixels_shifted(texture->format, width * pixel_size * block_w);
				uint32_t pitch_step = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP);
				pitch = STEPIFY(pitch, pitch_step);
				uint32_t to_allocate = get_compressed_image_format_pixels_shifted(texture->format, pitch * height);

				if (copy_pass) {
					const uint8_t *read_ptr_mipmap_layer = read_ptr_mipmap + (tight_mip_size / depth) * z;
					uint64_t staging_buffer_offset = staging_worker_offset + staging_local_offset;
					uint8_t *write_ptr_mipmap_layer = write_ptr + staging_buffer_offset;
					_copy_region_block_or_regular(read_ptr_mipmap_layer, write_ptr_mipmap_layer, 0, 0, width, width, height, block_w, block_h, pitch, pixel_size, block_size);

					RenderingDeviceDriver::BufferTextureCopyRegion copy_region;
					copy_region.buffer_offset = staging_buffer_offset;
					copy_region.row_pitch = pitch;
					copy_region.texture_subresource.aspect = texture->read_aspect_flags.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT) ? RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH : RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
					copy_region.texture_subresource.mipmap = mm_i;
					copy_region.texture_subresource.layer = in_layer;
					copy_region.texture_offset = Vector3i(0, 0, z);
					copy_region.texture_region_size = Vector3i(logic_width, logic_height, 1);
					driver->command_copy_buffer_to_texture(transfer_worker->command_buffer, transfer_worker->staging_buffer, texture->driver_id, in_dst_layout, copy_region);
				}

				staging_local_offset += to_allocate;
			}

			mipmap_offset = image_total;
			logic_width = MAX(1u, logic_width >> 1);
			logic_height = MAX(1u, logic_height >> 1);
		}

		if (copy_pass) {
			driver->buffer_unmap(transfer_worker->staging_buffer);

			// If the texture does not have a tracker, it means it must be transitioned to the sampling state.
			if (texture->draw_tracker == nullptr && driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS) && driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS)) {
				RenderingDeviceDriver::TextureBarrier tb;
				tb.texture = texture->driver_id;
				tb.src_access = RenderingDeviceDriver::BARRIER_ACCESS_COPY_WRITE_BIT;
				tb.prev_layout = in_dst_layout;
				tb.next_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
				tb.subresources.aspect = texture->barrier_aspect_flags;
				tb.subresources.mipmap_count = texture->mipmaps;
				tb.subresources.base_layer = in_layer;
				tb.subresources.layer_count = 1;
				transfer_worker->texture_barriers.push_back(tb);
			}

			if (in_immediate_flush) {
				_end_transfer_worker(transfer_worker);
				_submit_transfer_worker(transfer_worker);
				_wait_for_transfer_worker(transfer_worker);
			}

			_release_transfer_worker(transfer_worker);
		}
	}

	return OK;
}

Error RenderingDevice::texture_update(RID in_texture, uint32_t in_layer, const Vector<uint8_t> &in_data_arg) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	RETURN_VALUE_IF_MSG(draw_list.active, ERR_INVALID_PARAMETER, "Updating textures is forbidden during creation of a draw list.");
	RETURN_VALUE_IF_MSG(compute_list.active, ERR_INVALID_PARAMETER, "Updating textures is forbidden during creation of a compute list.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, ERR_INVALID_PARAMETER, "Updating textures is forbidden during creation of a raytracing list.");

	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, ERR_INVALID_PARAMETER);

	if (texture->owner != RID()) {
		in_texture = texture->owner;
		texture = texture_owner.get_or_null(texture->owner);
		RETURN_VALUE_IF_NULL(texture, ERR_BUG); // This is a bug.
	}

	RETURN_VALUE_IF_MSG(texture->bound, ERR_CANT_ACQUIRE_RESOURCE,
			"Texture can't be updated while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to update this texture.");

	RETURN_VALUE_IF_MSG(!(texture->usage_flags & TEXTURE_USAGE_CAN_UPDATE_BIT), ERR_INVALID_PARAMETER, "Texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_UPDATE_BIT` to be set to be updatable.");

	uint32_t layer_count = _texture_layer_count(texture);
	RETURN_VALUE_IF(in_layer >= layer_count, ERR_INVALID_PARAMETER);

	uint32_t width, height;
	uint32_t tight_mip_size = get_image_format_required_size(texture->format, texture->width, texture->height, texture->depth, texture->mipmaps, &width, &height);
	uint32_t required_size = tight_mip_size;
	uint32_t required_align = _texture_alignment(texture);

	RETURN_VALUE_IF_MSG(required_size != (uint32_t)in_data_arg.size(), ERR_INVALID_PARAMETER,
			"Required size for texture update (" + itos(required_size) + ") does not match data supplied size (" + itos(in_data_arg.size()) + ").");

	// Clear the texture if the driver requires it during its first use.
	_texture_check_pending_clear(in_texture, texture);

	_check_transfer_worker_texture(texture);

	uint32_t block_w, block_h;
	get_compressed_image_format_block_dimensions(texture->format, block_w, block_h);

	uint32_t pixel_size = get_image_format_pixel_size(texture->format);
	uint32_t block_size = get_compressed_image_format_block_byte_size(texture->format);

	uint32_t region_size = texture_upload_region_size_px;

	const uint8_t *read_ptr = in_data_arg.ptr();

	thread_local LocalVector<RDG::RecordedBufferToTextureCopy> command_buffer_to_texture_copies_vector;
	command_buffer_to_texture_copies_vector.clear();

	// Indicate the texture will get modified for the shared texture fallback.
	_texture_update_shared_fallback(in_texture, texture, true);

	uint32_t mipmap_offset = 0;

	uint32_t logic_width = texture->width;
	uint32_t logic_height = texture->height;

	for (uint32_t mm_i = 0; mm_i < texture->mipmaps; mm_i++) {
		uint32_t depth = 0;
		uint32_t image_total = get_image_format_required_size(texture->format, texture->width, texture->height, texture->depth, mm_i + 1, &width, &height, &depth);

		const uint8_t *read_ptr_mipmap = read_ptr + mipmap_offset;
		tight_mip_size = image_total - mipmap_offset;

		for (uint32_t z = 0; z < depth; z++) {
			const uint8_t *read_ptr_mipmap_layer = read_ptr_mipmap + (tight_mip_size / depth) * z;
			for (uint32_t y = 0; y < height; y += region_size) {
				for (uint32_t x = 0; x < width; x += region_size) {
					uint32_t region_w = MIN(region_size, width - x);
					uint32_t region_h = MIN(region_size, height - y);

					uint32_t region_logic_w = MIN(region_size, logic_width - x);
					uint32_t region_logic_h = MIN(region_size, logic_height - y);

					uint32_t region_pitch = get_compressed_image_format_pixels_shifted(texture->format, region_w * pixel_size * block_w);
					uint32_t pitch_step = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP);
					region_pitch = STEPIFY(region_pitch, pitch_step);
					uint32_t to_allocate = region_pitch * region_h;
					uint32_t alloc_offset = 0, alloc_size = 0;
					StagingRequiredAction required_action;
					Error err = _staging_buffer_allocate(upload_staging_buffers, to_allocate, required_align, alloc_offset, alloc_size, required_action, false);
					RETURN_VALUE_IF(err, ERR_CANT_CREATE);

					if (!command_buffer_to_texture_copies_vector.is_empty() && required_action == STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL) {
						if (_texture_make_mutable(texture, in_texture)) {
							// The texture must be mutable to be used as a copy destination.
							draw_graph.add_synchronization();
						}

						// If the staging buffer requires flushing everything, we submit the command early and clear the current vector.
						draw_graph.add_texture_update(texture->driver_id, texture->draw_tracker, command_buffer_to_texture_copies_vector);
						command_buffer_to_texture_copies_vector.clear();
					}

					_staging_buffer_execute_required_action(upload_staging_buffers, required_action);

					uint8_t *write_ptr = upload_staging_buffers.blocks[upload_staging_buffers.current].data_ptr + alloc_offset;

					RETURN_VALUE_IF(region_w % block_w, ERR_BUG);
					RETURN_VALUE_IF(region_h % block_h, ERR_BUG);

					_copy_region_block_or_regular(read_ptr_mipmap_layer, write_ptr, x, y, width, region_w, region_h, block_w, block_h, region_pitch, pixel_size, block_size);

					RenderingDeviceDriver::BufferTextureCopyRegion copy_region;
					copy_region.buffer_offset = alloc_offset;
					copy_region.row_pitch = region_pitch;
					copy_region.texture_subresource.aspect = texture->read_aspect_flags.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT) ? RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH : RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
					copy_region.texture_subresource.mipmap = mm_i;
					copy_region.texture_subresource.layer = in_layer;
					copy_region.texture_offset = Vector3i(x, y, z);
					copy_region.texture_region_size = Vector3i(region_logic_w, region_logic_h, 1);

					RDG::RecordedBufferToTextureCopy buffer_to_texture_copy;
					buffer_to_texture_copy.from_buffer = upload_staging_buffers.blocks[upload_staging_buffers.current].driver_id;
					buffer_to_texture_copy.region = copy_region;
					command_buffer_to_texture_copies_vector.push_back(buffer_to_texture_copy);

					upload_staging_buffers.blocks.write[upload_staging_buffers.current].fill_amount = alloc_offset + alloc_size;
				}
			}
		}

		mipmap_offset = image_total;
		logic_width = MAX(1u, logic_width >> 1);
		logic_height = MAX(1u, logic_height >> 1);
	}

	if (_texture_make_mutable(texture, in_texture)) {
		// The texture must be mutable to be used as a copy destination.
		draw_graph.add_synchronization();
	}

	draw_graph.add_texture_update(texture->driver_id, texture->draw_tracker, command_buffer_to_texture_copies_vector);

	return OK;
}

void RenderingDevice::_texture_check_shared_fallback(Texture *in_texture) {
	if (in_texture->shared_fallback == nullptr) {
		in_texture->shared_fallback = heap_new(Texture::SharedFallback);
	}
}

void RenderingDevice::_texture_update_shared_fallback(RID in_texture_rid, Texture *in_texture, bool in_for_writing) {
	if (in_texture->shared_fallback == nullptr) {
		// This texture does not use any of the shared texture fallbacks.
		return;
	}

	if (in_texture->owner.is_valid()) {
		Texture *owner_texture = texture_owner.get_or_null(in_texture->owner);
		RETURN_IF_NULL(owner_texture);
		if (in_for_writing) {
			// Only the main texture is used for writing when using the shared fallback.
			owner_texture->shared_fallback->revision++;
		} else if (in_texture->shared_fallback->revision != owner_texture->shared_fallback->revision) {
			// Copy the contents of the main texture into the shared texture fallback slice. Update the revision.
			_texture_copy_shared(in_texture->owner, owner_texture, in_texture_rid, in_texture);
			in_texture->shared_fallback->revision = owner_texture->shared_fallback->revision;
		}
	} else if (in_for_writing) {
		// Increment the revision of the texture so shared texture fallback slices must be updated.
		in_texture->shared_fallback->revision++;
	}
}

void RenderingDevice::_texture_free_shared_fallback(Texture *in_texture) {
	if (in_texture->shared_fallback != nullptr) {
		if (in_texture->shared_fallback->texture_tracker != nullptr) {
			RDG::resource_tracker_free(in_texture->shared_fallback->texture_tracker);
		}

		if (in_texture->shared_fallback->buffer_tracker != nullptr) {
			RDG::resource_tracker_free(in_texture->shared_fallback->buffer_tracker);
		}

		if (in_texture->shared_fallback->texture.id != 0) {
			texture_memory.sub(driver->texture_get_allocation_size(in_texture->shared_fallback->texture));
			driver->texture_free(in_texture->shared_fallback->texture);
		}

		if (in_texture->shared_fallback->buffer.id != 0) {
			buffer_memory.sub(driver->buffer_get_allocation_size(in_texture->shared_fallback->buffer));
			driver->buffer_free(in_texture->shared_fallback->buffer);
		}

		heap_delete(in_texture->shared_fallback);
		in_texture->shared_fallback = nullptr;
	}
}

void RenderingDevice::_texture_copy_shared(RID in_src_texture_rid, Texture *in_src_texture, RID in_dst_texture_rid, Texture *in_dst_texture) {
	// The only type of copying allowed is from the main texture to the slice texture, as slice textures are not allowed to be used for writing when using this fallback.
	ASSERT_IN_DEV_BUILD(in_src_texture != nullptr);
	ASSERT_IN_DEV_BUILD(in_dst_texture != nullptr);
	ASSERT_IN_DEV_BUILD(in_src_texture->owner.is_null());
	ASSERT_IN_DEV_BUILD(in_dst_texture->owner == in_src_texture_rid);

	bool src_made_mutable = _texture_make_mutable(in_src_texture, in_src_texture_rid);
	bool dst_made_mutable = _texture_make_mutable(in_dst_texture, in_dst_texture_rid);
	if (src_made_mutable || dst_made_mutable) {
		draw_graph.add_synchronization();
	}

	if (in_dst_texture->shared_fallback->raw_reinterpretation) {
		// If one of the textures is a main texture and they have a reinterpret buffer, we prefer using that as it's guaranteed to be big enough to hold
		// anything and it's how the shared textures that don't use slices are created.
		bool src_has_buffer = in_src_texture->shared_fallback->buffer.id != 0;
		bool dst_has_buffer = in_dst_texture->shared_fallback->buffer.id != 0;
		bool from_src = in_src_texture->owner.is_null() && src_has_buffer;
		bool from_dst = in_dst_texture->owner.is_null() && dst_has_buffer;
		if (!from_src && !from_dst) {
			// If neither texture passed the condition, we just pick whichever texture has a reinterpretation buffer.
			from_src = src_has_buffer;
			from_dst = dst_has_buffer;
		}

		// Pick the buffer and tracker to use from the right texture.
		RenderingDeviceDriver::BufferID shared_buffer;
		RDG::ResourceTracker *shared_buffer_tracker = nullptr;
		if (from_src) {
			shared_buffer = in_src_texture->shared_fallback->buffer;
			shared_buffer_tracker = in_src_texture->shared_fallback->buffer_tracker;
		} else if (from_dst) {
			shared_buffer = in_dst_texture->shared_fallback->buffer;
			shared_buffer_tracker = in_dst_texture->shared_fallback->buffer_tracker;
		} else {
			ASSERT_IN_DEV_BUILD(false && "This path should not be reachable.");
		}

		// Copying each mipmap from main texture to a buffer and then to the slice texture.
		thread_local LocalVector<RenderingDeviceDriver::BufferTextureCopyRegion> get_data_vector;
		thread_local LocalVector<RDG::RecordedBufferToTextureCopy> update_vector;
		get_data_vector.clear();
		update_vector.clear();

		uint32_t buffer_size = 0;
		uint32_t transfer_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT);

		for (uint32_t i = 0; i < in_dst_texture->layers; i++) {
			for (uint32_t j = 0; j < in_dst_texture->mipmaps; j++) {
				// FIXME: When using reinterpretation buffers, the only texture aspect supported is color. Depth or stencil contents won't get copied.
				RenderingDeviceDriver::TextureSubresource texture_subresource;
				texture_subresource.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
				texture_subresource.layer = i;
				texture_subresource.mipmap = j;

				RenderingDeviceDriver::TextureCopyableLayout copyable_layout;
				driver->texture_get_copyable_layout(in_dst_texture->shared_fallback->texture, texture_subresource, &copyable_layout);

				uint32_t mipmap = in_dst_texture->base_mipmap + j;

				RenderingDeviceDriver::BufferTextureCopyRegion get_data_region;
				get_data_region.buffer_offset = STEPIFY(buffer_size, transfer_alignment);
				get_data_region.row_pitch = copyable_layout.row_pitch;
				get_data_region.texture_subresource.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
				get_data_region.texture_subresource.layer = in_dst_texture->base_layer + i;
				get_data_region.texture_subresource.mipmap = mipmap;
				get_data_region.texture_region_size.x = MAX(1U, in_src_texture->width >> mipmap);
				get_data_region.texture_region_size.y = MAX(1U, in_src_texture->height >> mipmap);
				get_data_region.texture_region_size.z = MAX(1U, in_src_texture->depth >> mipmap);
				get_data_vector.push_back(get_data_region);

				RDG::RecordedBufferToTextureCopy update_copy;
				update_copy.from_buffer = shared_buffer;
				update_copy.region.buffer_offset = get_data_region.buffer_offset;
				update_copy.region.row_pitch = get_data_region.row_pitch;
				update_copy.region.texture_subresource.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
				update_copy.region.texture_subresource.layer = texture_subresource.layer;
				update_copy.region.texture_subresource.mipmap = texture_subresource.mipmap;
				update_copy.region.texture_region_size.x = get_data_region.texture_region_size.x;
				update_copy.region.texture_region_size.y = get_data_region.texture_region_size.y;
				update_copy.region.texture_region_size.z = get_data_region.texture_region_size.z;
				update_vector.push_back(update_copy);

				buffer_size = get_data_region.buffer_offset + copyable_layout.size;
			}
		}

		ASSERT_IN_DEV_BUILD(buffer_size <= driver->buffer_get_allocation_size(shared_buffer));

		draw_graph.add_texture_get_data(in_src_texture->driver_id, in_src_texture->draw_tracker, shared_buffer, get_data_vector, shared_buffer_tracker);
		draw_graph.add_texture_update(in_dst_texture->shared_fallback->texture, in_dst_texture->shared_fallback->texture_tracker, update_vector, shared_buffer_tracker);
	} else {
		// Raw reinterpretation is not required. Use a regular texture copy.
		RenderingDeviceDriver::TextureCopyRegion copy_region;
		copy_region.src_subresources.aspect = in_src_texture->read_aspect_flags;
		copy_region.src_subresources.base_layer = in_dst_texture->base_layer;
		copy_region.src_subresources.layer_count = in_dst_texture->layers;
		copy_region.dst_subresources.aspect = in_dst_texture->read_aspect_flags;
		copy_region.dst_subresources.base_layer = 0;
		copy_region.dst_subresources.layer_count = copy_region.src_subresources.layer_count;

		// Copying each mipmap from main texture to to the slice texture.
		thread_local LocalVector<RenderingDeviceDriver::TextureCopyRegion> region_vector;
		region_vector.clear();
		for (uint32_t i = 0; i < in_dst_texture->mipmaps; i++) {
			uint32_t mipmap = in_dst_texture->base_mipmap + i;
			copy_region.src_subresources.mipmap = mipmap;
			copy_region.dst_subresources.mipmap = i;
			copy_region.size.x = MAX(1U, in_src_texture->width >> mipmap);
			copy_region.size.y = MAX(1U, in_src_texture->height >> mipmap);
			copy_region.size.z = MAX(1U, in_src_texture->depth >> mipmap);
			region_vector.push_back(copy_region);
		}

		draw_graph.add_texture_copy(in_src_texture->driver_id, in_src_texture->draw_tracker, in_dst_texture->shared_fallback->texture, in_dst_texture->shared_fallback->texture_tracker, region_vector);
	}
}

void RenderingDevice::_texture_create_reinterpret_buffer(Texture *in_texture) {
	uint64_t row_pitch_step = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP);
	uint64_t transfer_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT);
	uint32_t pixel_bytes = get_image_format_pixel_size(in_texture->format);
	uint32_t row_pitch = STEPIFY(in_texture->width * pixel_bytes, row_pitch_step);
	uint64_t buffer_size = STEPIFY(pixel_bytes * row_pitch * in_texture->height * in_texture->depth, transfer_alignment);
	in_texture->shared_fallback->buffer = driver->buffer_create(buffer_size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU, frames_drawn);
	buffer_memory.add(driver->buffer_get_allocation_size(in_texture->shared_fallback->buffer));

	RDG::ResourceTracker *tracker = RDG::resource_tracker_create();
	tracker->buffer_driver_id = in_texture->shared_fallback->buffer;
	in_texture->shared_fallback->buffer_tracker = tracker;
}

uint32_t RenderingDevice::_texture_vrs_method_to_usage_bits() const {
	switch (vrs_method) {
		case VRS_METHOD_FRAGMENT_SHADING_RATE:
			return RenderingDeviceDriver::TEXTURE_USAGE_VRS_FRAGMENT_SHADING_RATE_BIT;
		case VRS_METHOD_FRAGMENT_DENSITY_MAP:
			return RenderingDeviceDriver::TEXTURE_USAGE_VRS_FRAGMENT_DENSITY_MAP_BIT;
		case VRS_METHOD_RASTERIZATION_RATE_MAP:
			// Rasterization rate map is not a real texture and it's readonly from shaders.
			// Its usage is managed by the Metal rendering driver, so it doesn't need any usage bits.
			return 0;
		default:
			return 0;
	}
}

void RenderingDevice::_texture_ensure_shareable_format(RID in_texture, const DataFormat &in_shareable_format) {
	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);
	if (!texture->allowed_shared_formats.has(in_shareable_format)) {
		texture->allowed_shared_formats.push_back(in_shareable_format);
	}
}

void RenderingDevice::_texture_check_pending_clear(RID in_texture_rid, Texture *in_texture) {
	ASSERT_IN_DEV_BUILD(in_texture != nullptr);

	if (!in_texture->pending_clear) {
		return;
	}

	bool clear = true;
	in_texture->pending_clear = false;

	if (in_texture->owner.is_valid()) {
		// Check the owner texture instead if it exists.
		in_texture_rid = in_texture->owner;
		in_texture = texture_owner.get_or_null(in_texture_rid);
		clear = in_texture->pending_clear;
	}

	if (in_texture != nullptr && clear) {
		if (in_texture->usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
			_texture_clear_depth_stencil(in_texture_rid, in_texture, 0.0f, 0, 0, in_texture->mipmaps, 0, in_texture->layers);
		} else {
			_texture_clear_color(in_texture_rid, in_texture, Color(), 0, in_texture->mipmaps, 0, in_texture->layers);
		}
		in_texture->pending_clear = false;
	}
}

void RenderingDevice::_texture_clear_color(RID in_texture_rid, Texture *in_texture, const Color &in_color, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers) {
	_check_transfer_worker_texture(in_texture);

	RenderingDeviceDriver::TextureSubresourceRange range;
	range.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT;
	range.base_mipmap = in_texture->base_mipmap + in_base_mipmap;
	range.mipmap_count = in_mipmaps;
	range.base_layer = in_texture->base_layer + in_base_layer;
	range.layer_count = in_layers;

	// Indicate the texture will get modified for the shared texture fallback.
	_texture_update_shared_fallback(in_texture_rid, in_texture, true);

	if (_texture_make_mutable(in_texture, in_texture_rid)) {
		// The texture must be mutable to be used as a clear destination.
		draw_graph.add_synchronization();
	}

	draw_graph.add_texture_clear_color(in_texture->driver_id, in_texture->draw_tracker, in_color, range);
}

void RenderingDevice::_texture_clear_depth_stencil(RID in_texture_rid, Texture *in_texture, float in_depth, uint8_t in_stencil, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers) {
	_check_transfer_worker_texture(in_texture);

	RenderingDeviceDriver::TextureSubresourceRange range;
	if (format_has_depth(in_texture->format)) {
		range.aspect.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
	}
	if (format_has_stencil(in_texture->format)) {
		range.aspect.set_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);
	}
	range.base_mipmap = in_texture->base_mipmap + in_base_mipmap;
	range.mipmap_count = in_mipmaps;
	range.base_layer = in_texture->base_layer + in_base_layer;
	range.layer_count = in_layers;

	// Indicate the texture will get modified for the shared texture fallback.
	_texture_update_shared_fallback(in_texture_rid, in_texture, true);

	if (_texture_make_mutable(in_texture, in_texture_rid)) {
		// The texture must be mutable to be used as a clear destination.
		draw_graph.add_synchronization();
	}

	draw_graph.add_texture_clear_depth_stencil(in_texture->driver_id, in_texture->draw_tracker, in_depth, in_stencil, range);
}

Vector<uint8_t> RenderingDevice::texture_get_data(RID in_texture, uint32_t in_layer) {
	ERR_RENDER_THREAD_GUARD_V(Vector<uint8_t>());

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Vector<uint8_t>());

	RETURN_VALUE_IF_MSG(tex->bound, Vector<uint8_t>(),
			"Texture can't be retrieved while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to retrieve this texture.");
	RETURN_VALUE_IF_MSG(!(tex->usage_flags & TEXTURE_USAGE_CAN_COPY_FROM_BIT), Vector<uint8_t>(),
			"Texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT` to be set to be retrieved.");

	RETURN_VALUE_IF(in_layer >= tex->layers, Vector<uint8_t>());

	// Clear the texture if the driver requires it during its first use.
	_texture_check_pending_clear(in_texture, tex);

	_check_transfer_worker_texture(tex);

	if (tex->usage_flags & TEXTURE_USAGE_CPU_READ_BIT) {
		return driver->texture_get_data(tex->driver_id, in_layer);
	} else {
		RenderingDeviceDriver::TextureAspect aspect = tex->read_aspect_flags.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT) ? RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH : RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
		uint32_t mip_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT);
		uint32_t buffer_size = 0;

		thread_local LocalVector<RenderingDeviceDriver::TextureCopyableLayout> mip_layouts;
		thread_local LocalVector<RenderingDeviceDriver::BufferTextureCopyRegion> copy_regions;
		mip_layouts.resize(tex->mipmaps);
		copy_regions.resize(tex->mipmaps);

		for (uint32_t i = 0; i < tex->mipmaps; i++) {
			RenderingDeviceDriver::TextureSubresource subres;
			subres.aspect = aspect;
			subres.layer = in_layer;
			subres.mipmap = i;

			RenderingDeviceDriver::TextureCopyableLayout &mip_layout = mip_layouts[i];
			driver->texture_get_copyable_layout(tex->driver_id, subres, &mip_layout);

			uint32_t mip_offset = STEPIFY(buffer_size, mip_alignment);
			buffer_size = mip_offset + mip_layout.size;

			RenderingDeviceDriver::BufferTextureCopyRegion &copy_region = copy_regions[i];
			copy_region.buffer_offset = mip_offset;
			copy_region.row_pitch = mip_layout.row_pitch;
			copy_region.texture_subresource.aspect = aspect;
			copy_region.texture_subresource.mipmap = i;
			copy_region.texture_subresource.layer = in_layer;
			copy_region.texture_region_size.x = MAX(1u, tex->width >> i);
			copy_region.texture_region_size.y = MAX(1u, tex->height >> i);
			copy_region.texture_region_size.z = MAX(1u, tex->depth >> i);
		}

		RenderingDeviceDriver::BufferID tmp_buffer = driver->buffer_create(buffer_size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_CPU, frames_drawn);
		RETURN_VALUE_IF(!tmp_buffer, Vector<uint8_t>());

		if (_texture_make_mutable(tex, in_texture)) {
			// The texture must be mutable to be used as a copy source due to layout transitions.
			draw_graph.add_synchronization();
		}

		draw_graph.add_texture_get_data(tex->driver_id, tex->draw_tracker, tmp_buffer, copy_regions);

		// Flush everything so memory can be safely mapped.
		_flush_and_stall_for_all_frames();

		const uint8_t *read_ptr = driver->buffer_map(tmp_buffer);
		RETURN_VALUE_IF_NULL(read_ptr, Vector<uint8_t>());

		uint32_t block_w = 0;
		uint32_t block_h = 0;
		get_compressed_image_format_block_dimensions(tex->format, block_w, block_h);

		Vector<uint8_t> buffer_data;
		uint32_t tight_buffer_size = get_image_format_required_size(tex->format, tex->width, tex->height, tex->depth, tex->mipmaps);
		buffer_data.resize(tight_buffer_size);

		uint8_t *write_ptr = buffer_data.ptrw();

		for (uint32_t i = 0; i < tex->mipmaps; i++) {
			uint32_t width = 0, height = 0, depth = 0;

			uint32_t tight_mip_size = get_image_format_required_size(
					tex->format,
					MAX(1u, tex->width >> i),
					MAX(1u, tex->height >> i),
					MAX(1u, tex->depth >> i),
					1,
					&width,
					&height,
					&depth);

			uint32_t row_count = (height / block_h) * depth;
			uint32_t tight_row_pitch = tight_mip_size / row_count;

			const uint8_t *rp = read_ptr + copy_regions[i].buffer_offset;
			uint32_t row_pitch = mip_layouts[i].row_pitch;

			if (tight_row_pitch == row_pitch) {
				// Same row pitch, we can copy directly.
				memcpy(write_ptr, rp, tight_mip_size);
				write_ptr += tight_mip_size;
			} else {
				// Copy row-by-row to erase padding.
				for (uint32_t j = 0; j < row_count; j++) {
					memcpy(write_ptr, rp, tight_row_pitch);
					rp += row_pitch;
					write_ptr += tight_row_pitch;
				}
			}
		}

		driver->buffer_unmap(tmp_buffer);
		driver->buffer_free(tmp_buffer);

		return buffer_data;
	}
}

Error RenderingDevice::texture_get_data_async(RID in_texture, uint32_t in_layer, const Callable &in_callback) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(tex->bound, ERR_INVALID_PARAMETER, "Texture can't be retrieved while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to retrieve this texture.");
	RETURN_VALUE_IF_MSG(!(tex->usage_flags & TEXTURE_USAGE_CAN_COPY_FROM_BIT), ERR_INVALID_PARAMETER, "Texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT` to be set to be retrieved.");
	RETURN_VALUE_IF(in_layer >= tex->layers, ERR_INVALID_PARAMETER);

	// Clear the texture if the driver requires it during its first use.
	_texture_check_pending_clear(in_texture, tex);

	_check_transfer_worker_texture(tex);

	if (_texture_make_mutable(tex, in_texture)) {
		// The texture must be mutable to be used as a copy source due to layout transitions.
		draw_graph.add_synchronization();
	}

	TextureGetDataRequest get_data_request;
	get_data_request.callback = in_callback;
	get_data_request.frame_local_index = frames[frame].download_buffer_texture_copy_regions.size();
	get_data_request.width = tex->width;
	get_data_request.height = tex->height;
	get_data_request.depth = tex->depth;
	get_data_request.format = tex->format;
	get_data_request.mipmaps = tex->mipmaps;

	uint32_t block_w, block_h;
	get_compressed_image_format_block_dimensions(tex->format, block_w, block_h);

	uint32_t w, h, d;
	uint32_t pixel_size = get_image_format_pixel_size(tex->format);
	uint32_t required_align = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_TRANSFER_ALIGNMENT);
	uint32_t pitch_step = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_TEXTURE_DATA_ROW_PITCH_STEP);
	uint32_t region_size = texture_download_region_size_px;
	uint32_t logic_w = tex->width;
	uint32_t logic_h = tex->height;
	uint32_t mipmap_offset = 0;
	uint32_t block_write_offset;
	uint32_t block_write_amount;
	StagingRequiredAction required_action;
	for (uint32_t i = 0; i < tex->mipmaps; i++) {
		uint32_t image_total = get_image_format_required_size(tex->format, tex->width, tex->height, tex->depth, i + 1, &w, &h, &d);
		uint32_t tight_mip_size = image_total - mipmap_offset;
		for (uint32_t z = 0; z < d; z++) {
			for (uint32_t y = 0; y < h; y += region_size) {
				for (uint32_t x = 0; x < w; x += region_size) {
					uint32_t region_w = MIN(region_size, w - x);
					uint32_t region_h = MIN(region_size, h - y);
					RETURN_VALUE_IF(region_w % block_w, ERR_BUG);
					RETURN_VALUE_IF(region_h % block_h, ERR_BUG);

					uint32_t region_logic_w = MIN(region_size, logic_w - x);
					uint32_t region_logic_h = MIN(region_size, logic_h - y);
					uint32_t region_pitch = get_compressed_image_format_pixels_shifted(tex->format, region_w * pixel_size * block_w);
					region_pitch = STEPIFY(region_pitch, pitch_step);

					uint32_t to_allocate = region_pitch * region_h;
					Error err = _staging_buffer_allocate(download_staging_buffers, to_allocate, required_align, block_write_offset, block_write_amount, required_action, false);
					RETURN_VALUE_IF(err, ERR_CANT_CREATE);

					const bool flush_frames = (get_data_request.frame_local_count > 0) && required_action == STAGING_REQUIRED_ACTION_FLUSH_AND_STALL_ALL;
					if (flush_frames) {
						for (uint32_t j = 0; j < get_data_request.frame_local_count; j++) {
							uint32_t local_index = get_data_request.frame_local_index + j;
							draw_graph.add_texture_get_data(tex->driver_id, tex->draw_tracker, frames[frame].download_texture_staging_buffers[local_index], frames[frame].download_buffer_texture_copy_regions[local_index]);
						}
					}

					_staging_buffer_execute_required_action(download_staging_buffers, required_action);

					if (flush_frames) {
						get_data_request.frame_local_count = 0;
						get_data_request.frame_local_index = frames[frame].download_buffer_texture_copy_regions.size();
					}

					RenderingDeviceDriver::BufferTextureCopyRegion copy_region;
					copy_region.buffer_offset = block_write_offset;
					copy_region.row_pitch = region_pitch;
					copy_region.texture_subresource.aspect = tex->read_aspect_flags.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT) ? RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH : RenderingDeviceDriver::TEXTURE_ASPECT_COLOR;
					copy_region.texture_subresource.mipmap = i;
					copy_region.texture_subresource.layer = in_layer;
					copy_region.texture_offset = Vector3i(x, y, z);
					copy_region.texture_region_size = Vector3i(region_logic_w, region_logic_h, 1);
					frames[frame].download_texture_staging_buffers.push_back(download_staging_buffers.blocks[download_staging_buffers.current].driver_id);
					frames[frame].download_buffer_texture_copy_regions.push_back(copy_region);
					frames[frame].download_texture_mipmap_offsets.push_back(mipmap_offset + (tight_mip_size / d) * z);
					get_data_request.frame_local_count++;

					download_staging_buffers.blocks.write[download_staging_buffers.current].fill_amount = block_write_offset + block_write_amount;
				}
			}
		}

		mipmap_offset = image_total;
		logic_w = MAX(1u, logic_w >> 1);
		logic_h = MAX(1u, logic_h >> 1);
	}

	if (get_data_request.frame_local_count > 0) {
		for (uint32_t i = 0; i < get_data_request.frame_local_count; i++) {
			uint32_t local_index = get_data_request.frame_local_index + i;
			draw_graph.add_texture_get_data(tex->driver_id, tex->draw_tracker, frames[frame].download_texture_staging_buffers[local_index], frames[frame].download_buffer_texture_copy_regions[local_index]);
		}

		frames[frame].download_texture_get_data_requests.push_back(get_data_request);
	}

	return OK;
}

bool RenderingDevice::texture_is_shared(RID in_texture) {
	ERR_RENDER_THREAD_GUARD_V(false);

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, false);
	return tex->owner.is_valid();
}

bool RenderingDevice::texture_is_valid(RID in_texture) {
	ERR_RENDER_THREAD_GUARD_V(false);

	return texture_owner.owns(in_texture);
}

RenderingDevice::TextureFormat RenderingDevice::texture_get_format(RID in_texture) {
	ERR_RENDER_THREAD_GUARD_V(TextureFormat());

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, TextureFormat());

	TextureFormat tf;

	tf.format = tex->format;
	tf.width = tex->width;
	tf.height = tex->height;
	tf.depth = tex->depth;
	tf.array_layers = tex->layers;
	tf.mipmaps = tex->mipmaps;
	tf.texture_type = tex->type;
	tf.samples = tex->samples;
	tf.usage_bits = tex->usage_flags;
	tf.shareable_formats = tex->allowed_shared_formats;
	tf.is_resolve_buffer = tex->is_resolve_buffer;
	tf.is_discardable = tex->is_discardable;

	return tf;
}

Size2i RenderingDevice::texture_size(RID in_texture) {
	ERR_RENDER_THREAD_GUARD_V(Size2i());

	Texture *tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(tex, Size2i());
	return Size2i(tex->width, tex->height);
}

Error RenderingDevice::texture_copy(RID in_from_texture, RID in_to_texture, const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_size_arg, uint32_t in_src_mipmap, uint32_t in_dst_mipmap, uint32_t in_src_layer, uint32_t in_dst_layer) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Texture *src_tex = texture_owner.get_or_null(in_from_texture);
	RETURN_VALUE_IF_NULL(src_tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(src_tex->bound, ERR_INVALID_PARAMETER,
			"Source texture can't be copied while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to copy this texture.");
	RETURN_VALUE_IF_MSG(!(src_tex->usage_flags & TEXTURE_USAGE_CAN_COPY_FROM_BIT), ERR_INVALID_PARAMETER,
			"Source texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT` to be set to be retrieved.");

	RETURN_VALUE_IF(in_size_arg.x == 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_size_arg.y == 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_size_arg.z == 0, ERR_INVALID_PARAMETER);

	uint32_t src_width, src_height, src_depth;
	get_image_format_required_size(src_tex->format, src_tex->width, src_tex->height, src_tex->depth, in_src_mipmap + 1, &src_width, &src_height, &src_depth);

	RETURN_VALUE_IF(in_from.x < 0 || in_from.x + in_size_arg.x > src_width, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_from.y < 0 || in_from.y + in_size_arg.y > src_height, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_from.z < 0 || in_from.z + in_size_arg.z > src_depth, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_src_mipmap >= src_tex->mipmaps, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_src_layer >= src_tex->layers, ERR_INVALID_PARAMETER);

	Texture *dst_tex = texture_owner.get_or_null(in_to_texture);
	RETURN_VALUE_IF_NULL(dst_tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(dst_tex->bound, ERR_INVALID_PARAMETER,
			"Destination texture can't be copied while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to copy this texture.");
	RETURN_VALUE_IF_MSG(!(dst_tex->usage_flags & TEXTURE_USAGE_CAN_COPY_TO_BIT), ERR_INVALID_PARAMETER,
			"Destination texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT` to be set to be retrieved.");

	uint32_t dst_width, dst_height, dst_depth;
	get_image_format_required_size(dst_tex->format, dst_tex->width, dst_tex->height, dst_tex->depth, in_dst_mipmap + 1, &dst_width, &dst_height, &dst_depth);

	RETURN_VALUE_IF(in_to.x < 0 || in_to.x + in_size_arg.x > dst_width, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_to.y < 0 || in_to.y + in_size_arg.y > dst_height, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_to.z < 0 || in_to.z + in_size_arg.z > dst_depth, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_dst_mipmap >= dst_tex->mipmaps, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_dst_layer >= dst_tex->layers, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(src_tex->read_aspect_flags != dst_tex->read_aspect_flags, ERR_INVALID_PARAMETER,
			"Source and destination texture must be of the same type (color or depth).");

	// Clear the textures if the driver requires it during its first use.
	_texture_check_pending_clear(in_from_texture, src_tex);
	_texture_check_pending_clear(in_to_texture, dst_tex);

	_check_transfer_worker_texture(src_tex);
	_check_transfer_worker_texture(dst_tex);

	RenderingDeviceDriver::TextureCopyRegion copy_region;
	copy_region.src_subresources.aspect = src_tex->read_aspect_flags;
	copy_region.src_subresources.mipmap = in_src_mipmap;
	copy_region.src_subresources.base_layer = in_src_layer;
	copy_region.src_subresources.layer_count = 1;
	copy_region.src_offset = in_from;

	copy_region.dst_subresources.aspect = dst_tex->read_aspect_flags;
	copy_region.dst_subresources.mipmap = in_dst_mipmap;
	copy_region.dst_subresources.base_layer = in_dst_layer;
	copy_region.dst_subresources.layer_count = 1;
	copy_region.dst_offset = in_to;

	copy_region.size = in_size_arg;

	// Indicate the texture will get modified for the shared texture fallback.
	_texture_update_shared_fallback(in_to_texture, dst_tex, true);

	// The textures must be mutable to be used in the copy operation.
	bool src_made_mutable = _texture_make_mutable(src_tex, in_from_texture);
	bool dst_made_mutable = _texture_make_mutable(dst_tex, in_to_texture);
	if (src_made_mutable || dst_made_mutable) {
		draw_graph.add_synchronization();
	}

	draw_graph.add_texture_copy(src_tex->driver_id, src_tex->draw_tracker, dst_tex->driver_id, dst_tex->draw_tracker, copy_region);

	return OK;
}

Error RenderingDevice::texture_resolve_multisample(RID in_from_texture, RID in_to_texture) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Texture *src_tex = texture_owner.get_or_null(in_from_texture);
	RETURN_VALUE_IF_NULL(src_tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(src_tex->bound, ERR_INVALID_PARAMETER,
			"Source texture can't be copied while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to copy this texture.");
	RETURN_VALUE_IF_MSG(!(src_tex->usage_flags & TEXTURE_USAGE_CAN_COPY_FROM_BIT), ERR_INVALID_PARAMETER,
			"Source texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_FROM_BIT` to be set to be retrieved.");

	RETURN_VALUE_IF_MSG(src_tex->type != TEXTURE_TYPE_2D, ERR_INVALID_PARAMETER, "Source texture must be 2D (or a slice of a 3D/Cube texture)");
	RETURN_VALUE_IF_MSG(src_tex->samples == TEXTURE_SAMPLES_1, ERR_INVALID_PARAMETER, "Source texture must be multisampled.");

	Texture *dst_tex = texture_owner.get_or_null(in_to_texture);
	RETURN_VALUE_IF_NULL(dst_tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(dst_tex->bound, ERR_INVALID_PARAMETER,
			"Destination texture can't be copied while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to copy this texture.");
	RETURN_VALUE_IF_MSG(!(dst_tex->usage_flags & TEXTURE_USAGE_CAN_COPY_TO_BIT), ERR_INVALID_PARAMETER,
			"Destination texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT` to be set to be retrieved.");

	RETURN_VALUE_IF_MSG(dst_tex->type != TEXTURE_TYPE_2D, ERR_INVALID_PARAMETER, "Destination texture must be 2D (or a slice of a 3D/Cube texture).");
	RETURN_VALUE_IF_MSG(dst_tex->samples != TEXTURE_SAMPLES_1, ERR_INVALID_PARAMETER, "Destination texture must not be multisampled.");

	RETURN_VALUE_IF_MSG(src_tex->format != dst_tex->format, ERR_INVALID_PARAMETER, "Source and Destination textures must be the same format.");
	RETURN_VALUE_IF_MSG(src_tex->width != dst_tex->width && src_tex->height != dst_tex->height && src_tex->depth != dst_tex->depth, ERR_INVALID_PARAMETER, "Source and Destination textures must have the same dimensions.");

	RETURN_VALUE_IF_MSG(src_tex->read_aspect_flags != dst_tex->read_aspect_flags, ERR_INVALID_PARAMETER,
			"Source and destination texture must be of the same type (color or depth).");

	// Indicate the texture will get modified for the shared texture fallback.
	_texture_update_shared_fallback(in_to_texture, dst_tex, true);

	// Clear the textures if the driver requires it during its first use.
	_texture_check_pending_clear(in_from_texture, src_tex);
	_texture_check_pending_clear(in_to_texture, dst_tex);

	_check_transfer_worker_texture(src_tex);
	_check_transfer_worker_texture(dst_tex);

	// The textures must be mutable to be used in the resolve operation.
	bool src_made_mutable = _texture_make_mutable(src_tex, in_from_texture);
	bool dst_made_mutable = _texture_make_mutable(dst_tex, in_to_texture);
	if (src_made_mutable || dst_made_mutable) {
		draw_graph.add_synchronization();
	}

	draw_graph.add_texture_resolve(src_tex->driver_id, src_tex->draw_tracker, dst_tex->driver_id, dst_tex->draw_tracker, src_tex->base_layer, src_tex->base_mipmap, dst_tex->base_layer, dst_tex->base_mipmap);

	return OK;
}

void RenderingDevice::texture_set_discardable(RID in_texture, bool in_discardable) {
	ERR_RENDER_THREAD_GUARD();

	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_IF_NULL(texture);

	texture->is_discardable = in_discardable;

	if (texture->draw_tracker != nullptr) {
		texture->draw_tracker->is_discardable = in_discardable;
	}

	if (texture->shared_fallback != nullptr && texture->shared_fallback->texture_tracker != nullptr) {
		texture->shared_fallback->texture_tracker->is_discardable = in_discardable;
	}
}

bool RenderingDevice::texture_is_discardable(RID in_texture) {
	ERR_RENDER_THREAD_GUARD_V(false);

	Texture *texture = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(texture, false);

	return texture->is_discardable;
}

Error RenderingDevice::texture_clear(RID in_texture, const Color &in_color, uint32_t in_base_mipmap, uint32_t in_mipmaps, uint32_t in_base_layer, uint32_t in_layers) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Texture *src_tex = texture_owner.get_or_null(in_texture);
	RETURN_VALUE_IF_NULL(src_tex, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(src_tex->bound, ERR_INVALID_PARAMETER,
			"Source texture can't be cleared while a draw list that uses it as part of a framebuffer is being created. Ensure the draw list is finalized (and that the color/depth texture using it is not set to `RenderingDevice.FINAL_ACTION_CONTINUE`) to clear this texture.");

	RETURN_VALUE_IF(in_layers == 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_mipmaps == 0, ERR_INVALID_PARAMETER);

	RETURN_VALUE_IF_MSG(!(src_tex->usage_flags & TEXTURE_USAGE_CAN_COPY_TO_BIT), ERR_INVALID_PARAMETER,
			"Source texture requires the `RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT` to be set to be cleared.");

	RETURN_VALUE_IF(in_base_mipmap + in_mipmaps > src_tex->mipmaps, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_base_layer + in_layers > src_tex->layers, ERR_INVALID_PARAMETER);

	// Clear the texture if the driver requires it during its first use.
	_texture_check_pending_clear(in_texture, src_tex);

	_texture_clear_color(in_texture, src_tex, in_color, in_base_mipmap, in_mipmaps, in_base_layer, in_layers);

	return OK;
}

bool RenderingDevice::texture_is_format_supported_for_usage(DataFormat in_format_arg, BitField<RenderingDevice::TextureUsageBits> in_usage) const {
	RETURN_VALUE_IF_BAD_INDEX(in_format_arg, DATA_FORMAT_MAX, false);

	bool cpu_readable = (in_usage & RenderingDeviceDriver::TEXTURE_USAGE_CPU_READ_BIT);
	BitField<TextureUsageBits> supported = driver->texture_get_usages_supported_by_format(in_format_arg, cpu_readable);
	bool any_unsupported = (((int64_t)supported) | ((int64_t)in_usage)) != ((int64_t)supported);
	return !any_unsupported;
}

/*********************/
/**** FRAMEBUFFER ****/
/*********************/

RenderingDeviceDriver::RenderPassID RenderingDevice::_render_pass_create(RenderingDeviceDriver *in_driver, const Vector<AttachmentFormat> &in_attachments, const Vector<FramebufferPass> &in_passes, VectorView<RenderingDeviceDriver::AttachmentLoadOp> in_load_ops, VectorView<RenderingDeviceDriver::AttachmentStoreOp> in_store_ops, uint32_t in_view_count, VRSMethod in_vrs_method, int32_t in_vrs_attachment, Size2i in_vrs_texel_size, Vector<TextureSamples> *out_samples_arg) {
	// NOTE:
	// Before the refactor to RenderingDevice-RenderingDeviceDriver, there was commented out code to
	// specify dependencies to external subpasses. Since it had been unused for a long timel it wasn't ported
	// to the new architecture.

	LocalVector<int32_t> attachment_last_pass;
	attachment_last_pass.resize(in_attachments.size());

	if (in_view_count > 1) {
		const RenderingDeviceDriver::MultiviewCapabilities &capabilities = in_driver->get_multiview_capabilities();

		// This only works with multiview!
		RETURN_VALUE_IF_MSG(!capabilities.is_supported, RenderingDeviceDriver::RenderPassID(), "Multiview not supported");

		// Make sure we limit this to the number of views we support.
		RETURN_VALUE_IF_MSG(in_view_count > capabilities.max_view_count, RenderingDeviceDriver::RenderPassID(), "Hardware does not support requested number of views for Multiview render pass");
	}

	LocalVector<RenderingDeviceDriver::Attachment> attachments;
	LocalVector<uint32_t> attachment_remap;

	for (int i = 0; i < in_attachments.size(); i++) {
		if (in_attachments[i].usage_flags == AttachmentFormat::UNUSED_ATTACHMENT) {
			attachment_remap.push_back(RenderingDeviceDriver::AttachmentReference::UNUSED);
			continue;
		}

		RETURN_VALUE_IF_BAD_INDEX(in_attachments[i].format, DATA_FORMAT_MAX, RenderingDeviceDriver::RenderPassID());
		RETURN_VALUE_IF_BAD_INDEX(in_attachments[i].samples, TEXTURE_SAMPLES_MAX, RenderingDeviceDriver::RenderPassID());
		RETURN_VALUE_IF_MSG(!(in_attachments[i].usage_flags & (TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT | TEXTURE_USAGE_INPUT_ATTACHMENT_BIT | TEXTURE_USAGE_VRS_ATTACHMENT_BIT)),
				RenderingDeviceDriver::RenderPassID(), "Texture format for index (" + itos(i) + ") requires an attachment (color, depth-stencil, input or VRS) bit set.");

		RenderingDeviceDriver::Attachment description;
		description.format = in_attachments[i].format;
		description.samples = in_attachments[i].samples;

		// We can setup a framebuffer where we write to our VRS texture to set it up.
		// We make the assumption here that if our texture is actually used as our VRS attachment.
		// It is used as such for each subpass. This is fairly certain seeing the restrictions on subpasses.
		bool is_vrs = (in_attachments[i].usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) && i == in_vrs_attachment;
		if (is_vrs) {
			description.load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_LOAD;
			description.store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE;
			description.stencil_load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_DONT_CARE;
			description.stencil_store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE;
			description.initial_layout = _vrs_layout_from_method(in_vrs_method);
			description.final_layout = _vrs_layout_from_method(in_vrs_method);
		} else {
			if (in_attachments[i].usage_flags & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT) {
				description.load_op = in_load_ops[i];
				description.store_op = in_store_ops[i];
				description.stencil_load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_DONT_CARE;
				description.stencil_store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE;
				description.initial_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				description.final_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
			} else if (in_attachments[i].usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
				description.load_op = in_load_ops[i];
				description.store_op = in_store_ops[i];
				description.stencil_load_op = in_load_ops[i];
				description.stencil_store_op = in_store_ops[i];
				description.initial_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
				description.final_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
			} else if (in_attachments[i].usage_flags & TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT) {
				description.load_op = in_load_ops[i];
				description.store_op = in_store_ops[i];
				description.stencil_load_op = in_load_ops[i];
				description.stencil_store_op = in_store_ops[i];
				description.initial_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
				description.final_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
			} else {
				description.load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_DONT_CARE;
				description.store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE;
				description.stencil_load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_DONT_CARE;
				description.stencil_store_op = RenderingDeviceDriver::ATTACHMENT_STORE_OP_DONT_CARE;
				description.initial_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
				description.final_layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
			}
		}

		attachment_last_pass[i] = -1;
		attachment_remap.push_back(attachments.size());
		attachments.push_back(description);
	}

	LocalVector<RenderingDeviceDriver::Subpass> subpasses;
	subpasses.resize(in_passes.size());
	LocalVector<RenderingDeviceDriver::SubpassDependency> subpass_dependencies;

	for (int i = 0; i < in_passes.size(); i++) {
		const FramebufferPass *pass = &in_passes[i];
		RenderingDeviceDriver::Subpass &subpass = subpasses[i];

		TextureSamples texture_samples = TEXTURE_SAMPLES_1;
		bool is_multisample_first = true;

		for (int j = 0; j < pass->color_attachments.size(); j++) {
			int32_t attachment = pass->color_attachments[j];
			RenderingDeviceDriver::AttachmentReference reference;
			if (attachment == ATTACHMENT_UNUSED) {
				reference.attachment = RenderingDeviceDriver::AttachmentReference::UNUSED;
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
			} else {
				RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), color attachment (" + itos(j) + ").");
				RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it's marked as depth, but it's not usable as color attachment.");
				RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");

				if (is_multisample_first) {
					texture_samples = in_attachments[attachment].samples;
					is_multisample_first = false;
				} else {
					RETURN_VALUE_IF_MSG(texture_samples != in_attachments[attachment].samples, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), if an attachment is marked as multisample, all of them should be multisample and use the same number of samples.");
				}
				reference.attachment = attachment_remap[attachment];
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				attachment_last_pass[attachment] = i;
			}
			reference.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT;
			subpass.color_references.push_back(reference);
		}

		for (int j = 0; j < pass->input_attachments.size(); j++) {
			int32_t attachment = pass->input_attachments[j];
			RenderingDeviceDriver::AttachmentReference reference;
			if (attachment == ATTACHMENT_UNUSED) {
				reference.attachment = RenderingDeviceDriver::AttachmentReference::UNUSED;
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
			} else {
				RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), input attachment (" + itos(j) + ").");
				RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_INPUT_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it isn't marked as an input texture.");
				RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");
				reference.attachment = attachment_remap[attachment];
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
				attachment_last_pass[attachment] = i;
			}
			reference.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT;
			subpass.input_references.push_back(reference);
		}

		if (pass->resolve_attachments.size() > 0) {
			RETURN_VALUE_IF_MSG(pass->resolve_attachments.size() != pass->color_attachments.size(), RenderingDeviceDriver::RenderPassID(), "The amount of resolve attachments (" + itos(pass->resolve_attachments.size()) + ") must match the number of color attachments (" + itos(pass->color_attachments.size()) + ").");
			RETURN_VALUE_IF_MSG(texture_samples == TEXTURE_SAMPLES_1, RenderingDeviceDriver::RenderPassID(), "Resolve attachments specified, but color attachments are not multisample.");
		}
		for (int j = 0; j < pass->resolve_attachments.size(); j++) {
			int32_t attachment = pass->resolve_attachments[j];
			attachments[attachment].load_op = RenderingDeviceDriver::ATTACHMENT_LOAD_OP_DONT_CARE;

			RenderingDeviceDriver::AttachmentReference reference;
			if (attachment == ATTACHMENT_UNUSED) {
				reference.attachment = RenderingDeviceDriver::AttachmentReference::UNUSED;
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
			} else {
				RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), resolve attachment (" + itos(j) + ").");
				RETURN_VALUE_IF_MSG(pass->color_attachments[j] == ATTACHMENT_UNUSED, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), resolve attachment (" + itos(j) + "), the respective color attachment is marked as unused.");
				RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), resolve attachment, it isn't marked as a color texture.");
				RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");
				bool multisample = in_attachments[attachment].samples > TEXTURE_SAMPLES_1;
				RETURN_VALUE_IF_MSG(multisample, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), resolve attachments can't be multisample.");
				reference.attachment = attachment_remap[attachment];
				reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; // RenderingDeviceDriver::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
				attachment_last_pass[attachment] = i;
			}
			reference.aspect = RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT;
			subpass.resolve_references.push_back(reference);
		}

		if (pass->depth_attachment != ATTACHMENT_UNUSED) {
			int32_t attachment = pass->depth_attachment;
			RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), depth attachment.");
			RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it's marked as depth, but it's not a depth attachment.");
			RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");
			subpass.depth_stencil_reference.attachment = attachment_remap[attachment];
			subpass.depth_stencil_reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
			attachment_last_pass[attachment] = i;

			if (is_multisample_first) {
				texture_samples = in_attachments[attachment].samples;
				is_multisample_first = false;
			} else {
				RETURN_VALUE_IF_MSG(texture_samples != in_attachments[attachment].samples, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), if an attachment is marked as multisample, all of them should be multisample and use the same number of samples including the depth.");
			}

			if (pass->depth_resolve_attachment != ATTACHMENT_UNUSED) {
				attachment = pass->depth_resolve_attachment;

				// As our fallbacks are handled outside of our pass, we should never be setting up a render pass with a depth resolve attachment when not supported.
				RETURN_VALUE_IF_MSG(!in_driver->has_feature(SUPPORTS_FRAMEBUFFER_DEPTH_RESOLVE), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), a depth resolve attachment was supplied when driver doesn't support this feature.");

				RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth resolve format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), depth resolve attachment.");
				RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth resolve format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it's marked as depth, but it's not a depth resolve attachment.");
				RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer depth resolve format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");

				subpass.depth_resolve_reference.attachment = attachment_remap[attachment];
				subpass.depth_resolve_reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
				attachment_last_pass[attachment] = i;
			}

		} else {
			subpass.depth_stencil_reference.attachment = RenderingDeviceDriver::AttachmentReference::UNUSED;
			subpass.depth_stencil_reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
		}

		if (in_vrs_method == VRS_METHOD_FRAGMENT_SHADING_RATE && in_vrs_attachment >= 0) {
			int32_t attachment = in_vrs_attachment;
			RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer VRS format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), VRS attachment.");
			RETURN_VALUE_IF_MSG(!(in_attachments[attachment].usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer VRS format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it's marked as VRS, but it's not a VRS attachment.");
			RETURN_VALUE_IF_MSG(attachment_last_pass[attachment] == i, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer VRS attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), it already was used for something else before in this pass.");

			subpass.fragment_shading_rate_reference.attachment = attachment_remap[attachment];
			subpass.fragment_shading_rate_reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL;
			subpass.fragment_shading_rate_texel_size = in_vrs_texel_size;

			attachment_last_pass[attachment] = i;
		}

		for (int j = 0; j < pass->preserve_attachments.size(); j++) {
			int32_t attachment = pass->preserve_attachments[j];

			RETURN_VALUE_IF_MSG(attachment == ATTACHMENT_UNUSED, RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), preserve attachment (" + itos(j) + "). Preserve attachments can't be unused.");

			RETURN_VALUE_IF_BAD_INDEX_MSG(attachment, in_attachments.size(), RenderingDeviceDriver::RenderPassID(), "Invalid framebuffer format attachment(" + itos(attachment) + "), in pass (" + itos(i) + "), preserve attachment (" + itos(j) + ").");

			if (attachment_last_pass[attachment] != i) {
				// Preserve can still be used to keep depth or color from being discarded after use.
				attachment_last_pass[attachment] = i;
				subpasses[i].preserve_attachments.push_back(attachment);
			}
		}

		if (out_samples_arg) {
			out_samples_arg->push_back(texture_samples);
		}

		if (i > 0) {
			RenderingDeviceDriver::SubpassDependency dependency;
			dependency.src_subpass = i - 1;
			dependency.dst_subpass = i;
			dependency.src_stages = (RenderingDeviceDriver::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | RenderingDeviceDriver::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | RenderingDeviceDriver::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);
			dependency.dst_stages = (RenderingDeviceDriver::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | RenderingDeviceDriver::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | RenderingDeviceDriver::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | RenderingDeviceDriver::PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
			dependency.src_access = (RenderingDeviceDriver::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | RenderingDeviceDriver::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
			dependency.dst_access = (RenderingDeviceDriver::BARRIER_ACCESS_COLOR_ATTACHMENT_READ_BIT | RenderingDeviceDriver::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | RenderingDeviceDriver::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | RenderingDeviceDriver::BARRIER_ACCESS_INPUT_ATTACHMENT_READ_BIT);
			subpass_dependencies.push_back(dependency);
		}
	}

	// Note: We can ignore the case when the method is VRS_METHOD_RASTERIZATION_RATE_MAP, as
	// the fragment_density_map_attachment_reference parameter is ignored by the Metal rendering driver
	RenderingDeviceDriver::AttachmentReference fragment_density_map_attachment_reference;
	if (in_vrs_method == VRS_METHOD_FRAGMENT_DENSITY_MAP && in_vrs_attachment >= 0) {
		fragment_density_map_attachment_reference.attachment = in_vrs_attachment;
		fragment_density_map_attachment_reference.layout = RenderingDeviceDriver::TEXTURE_LAYOUT_FRAGMENT_DENSITY_MAP_ATTACHMENT_OPTIMAL;
	}

	RenderingDeviceDriver::RenderPassID render_pass = in_driver->render_pass_create(attachments, subpasses, subpass_dependencies, in_view_count, fragment_density_map_attachment_reference);
	RETURN_VALUE_IF(!render_pass, RenderingDeviceDriver::RenderPassID());

	return render_pass;
}

RenderingDeviceDriver::RenderPassID RenderingDevice::_render_pass_create_from_graph(RenderingDeviceDriver *in_driver, VectorView<RenderingDeviceDriver::AttachmentLoadOp> in_load_ops, VectorView<RenderingDeviceDriver::AttachmentStoreOp> in_store_ops, void *in_user_data) {
	ASSERT_IN_DEV_BUILD(in_driver != nullptr);
	ASSERT_IN_DEV_BUILD(in_user_data != nullptr);

	// The graph delegates the creation of the render pass to the user according to the load and store ops that were determined as necessary after
	// resolving the dependencies between commands. This function creates a render pass for the framebuffer accordingly.
	const FramebufferFormatKey *key = (const FramebufferFormatKey *)(in_user_data);
	return _render_pass_create(in_driver, key->attachments, key->passes, in_load_ops, in_store_ops, key->view_count, key->vrs_method, key->vrs_attachment, key->vrs_texel_size);
}

RDG::ResourceUsage RenderingDevice::_vrs_usage_from_method(VRSMethod in_method) {
	switch (in_method) {
		case VRS_METHOD_FRAGMENT_SHADING_RATE:
			return RDG::RESOURCE_USAGE_ATTACHMENT_FRAGMENT_SHADING_RATE_READ;
		case VRS_METHOD_FRAGMENT_DENSITY_MAP:
			return RDG::RESOURCE_USAGE_ATTACHMENT_FRAGMENT_DENSITY_MAP_READ;
		case VRS_METHOD_RASTERIZATION_RATE_MAP:
			return RDG::RESOURCE_USAGE_ATTACHMENT_RASTERIZATION_RATE_MAP_READ;
		default:
			return RDG::RESOURCE_USAGE_NONE;
	}
}

RenderingDeviceDriver::PipelineStageBits RenderingDevice::_vrs_stages_from_method(VRSMethod in_method) {
	switch (in_method) {
		case VRS_METHOD_FRAGMENT_SHADING_RATE:
			return RenderingDeviceDriver::PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT;
		case VRS_METHOD_FRAGMENT_DENSITY_MAP:
			return RenderingDeviceDriver::PIPELINE_STAGE_FRAGMENT_DENSITY_PROCESS_BIT;
		case VRS_METHOD_RASTERIZATION_RATE_MAP:
			// Rasterization rate map is not a real texture and it's readonly from shaders.
			// Its usage is managed by the Metal rendering driver, so it doesn't need any pipeline stage bits.
			return RenderingDeviceDriver::PipelineStageBits(0);
		default:
			return RenderingDeviceDriver::PipelineStageBits(0);
	}
}

RenderingDeviceDriver::TextureLayout RenderingDevice::_vrs_layout_from_method(VRSMethod in_method) {
	switch (in_method) {
		case VRS_METHOD_FRAGMENT_SHADING_RATE:
			return RenderingDeviceDriver::TEXTURE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL;
		case VRS_METHOD_FRAGMENT_DENSITY_MAP:
			return RenderingDeviceDriver::TEXTURE_LAYOUT_FRAGMENT_DENSITY_MAP_ATTACHMENT_OPTIMAL;
		case VRS_METHOD_RASTERIZATION_RATE_MAP:
			// Rasterization rate map is not a real texture and it's readonly from shaders.
			// Its usage is managed by the Metal rendering driver, so it doesn't need a layout.
			return RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
		default:
			return RenderingDeviceDriver::TEXTURE_LAYOUT_UNDEFINED;
	}
}

void RenderingDevice::_vrs_detect_method() {
	const RenderingDeviceDriver::FragmentShadingRateCapabilities &fsr_capabilities = driver->get_fragment_shading_rate_capabilities();
	const RenderingDeviceDriver::FragmentDensityMapCapabilities &fdm_capabilities = driver->get_fragment_density_map_capabilities();
	if (fsr_capabilities.attachment_supported) {
		vrs_method = VRS_METHOD_FRAGMENT_SHADING_RATE;
	} else if (fdm_capabilities.attachment_supported) {
		vrs_method = VRS_METHOD_FRAGMENT_DENSITY_MAP;
	} else if (driver->has_feature(SUPPORTS_RASTERIZATION_RATE_MAP)) {
		vrs_method = VRS_METHOD_RASTERIZATION_RATE_MAP;
	}

	switch (vrs_method) {
		case VRS_METHOD_FRAGMENT_SHADING_RATE:
			vrs_format = DATA_FORMAT_R8_UINT;
			vrs_texel_size = Vector2i(16, 16).clamp(fsr_capabilities.min_texel_size, fsr_capabilities.max_texel_size);
			break;
		case VRS_METHOD_FRAGMENT_DENSITY_MAP:
			vrs_format = DATA_FORMAT_R8G8_UNORM;
			vrs_texel_size = Vector2i(32, 32).clamp(fdm_capabilities.min_texel_size, fdm_capabilities.max_texel_size);
			break;
		case VRS_METHOD_RASTERIZATION_RATE_MAP:
			// Rasterization rate map is not a real texture. It's a opaque object that contains screen space distortion metadata.
			// For the sake of consistency with other APIs, we wrap it as a texture.
			vrs_format = DATA_FORMAT_R8_UINT;
			vrs_texel_size = Vector2i(16, 16);
			break;
		default:
			break;
	}
}

RenderingDevice::VRSMethod RenderingDevice::vrs_get_method() const {
	return vrs_method;
}

RenderingDevice::DataFormat RenderingDevice::vrs_get_format() const {
	return vrs_format;
}

Size2i RenderingDevice::vrs_get_texel_size() const {
	return vrs_texel_size;
}

RenderingDevice::FramebufferFormatID RenderingDevice::framebuffer_format_create(const Vector<AttachmentFormat> &in_format_arg, uint32_t in_view_count, int32_t in_fragment_density_map_attachment) {
	FramebufferPass pass;
	for (int i = 0; i < in_format_arg.size(); i++) {
		if (in_format_arg[i].usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
			pass.depth_attachment = i;
		} else if (in_format_arg[i].usage_flags & TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT) {
			pass.depth_resolve_attachment = i;
		} else {
			pass.color_attachments.push_back(i);
		}
	}

	Vector<FramebufferPass> passes;
	passes.push_back(pass);
	return framebuffer_format_create_multipass(in_format_arg, passes, in_view_count, in_fragment_density_map_attachment);
}

RenderingDevice::FramebufferFormatID RenderingDevice::framebuffer_format_create_multipass(const Vector<AttachmentFormat> &in_attachments, const Vector<FramebufferPass> &in_passes, uint32_t in_view_count, int32_t in_vrs_attachment) {
	_THREAD_SAFE_METHOD_

	FramebufferFormatKey key;
	key.attachments = in_attachments;
	key.passes = in_passes;
	key.view_count = in_view_count;
	key.vrs_method = vrs_method;
	key.vrs_attachment = in_vrs_attachment;
	key.vrs_texel_size = vrs_texel_size;

	const RBMap<FramebufferFormatKey, FramebufferFormatID>::Element *E = framebuffer_format_cache.find(key);
	if (E) {
		// Exists, return.
		return E->get();
	}

	Vector<TextureSamples> samples;
	LocalVector<RenderingDeviceDriver::AttachmentLoadOp> load_ops;
	LocalVector<RenderingDeviceDriver::AttachmentStoreOp> store_ops;
	for (int64_t i = 0; i < in_attachments.size(); i++) {
		load_ops.push_back(RenderingDeviceDriver::ATTACHMENT_LOAD_OP_CLEAR);
		store_ops.push_back(RenderingDeviceDriver::ATTACHMENT_STORE_OP_STORE);
	}

	RenderingDeviceDriver::RenderPassID render_pass = _render_pass_create(driver, in_attachments, in_passes, load_ops, store_ops, in_view_count, vrs_method, in_vrs_attachment, vrs_texel_size, &samples); // Actions don't matter for this use case.
	if (!render_pass) { // Was likely invalid.
		return INVALID_ID;
	}

	FramebufferFormatID id = FramebufferFormatID(framebuffer_format_cache.size()) | (FramebufferFormatID(ID_TYPE_FRAMEBUFFER_FORMAT) << FramebufferFormatID(ID_BASE_SHIFT));
	E = framebuffer_format_cache.insert(key, id);

	FramebufferFormat fb_format;
	fb_format.E = E;
	fb_format.render_pass = render_pass;
	fb_format.pass_samples = samples;
	fb_format.view_count = in_view_count;
	framebuffer_formats[id] = fb_format;

#if PRINT_FRAMEBUFFER_FORMAT
	print_line("FRAMEBUFFER FORMAT:", id, "ATTACHMENTS:", in_attachments.size(), "PASSES:", in_passes.size());
	for (RenderingDevice::AttachmentFormat attachment : in_attachments) {
		print_line("FORMAT:", attachment.format, "SAMPLES:", attachment.samples, "USAGE FLAGS:", attachment.usage_flags);
	}
#endif

	return id;
}

RenderingDevice::FramebufferFormatID RenderingDevice::framebuffer_format_create_empty(TextureSamples in_samples_arg) {
	_THREAD_SAFE_METHOD_

	FramebufferFormatKey key;
	key.passes.push_back(FramebufferPass());

	const RBMap<FramebufferFormatKey, FramebufferFormatID>::Element *E = framebuffer_format_cache.find(key);
	if (E) {
		// Exists, return.
		return E->get();
	}

	LocalVector<RenderingDeviceDriver::Subpass> subpass;
	subpass.resize(1);

	RenderingDeviceDriver::RenderPassID render_pass = driver->render_pass_create({}, subpass, {}, 1, RenderingDeviceDriver::AttachmentReference());
	RETURN_VALUE_IF(!render_pass, FramebufferFormatID());

	FramebufferFormatID id = FramebufferFormatID(framebuffer_format_cache.size()) | (FramebufferFormatID(ID_TYPE_FRAMEBUFFER_FORMAT) << FramebufferFormatID(ID_BASE_SHIFT));

	E = framebuffer_format_cache.insert(key, id);

	FramebufferFormat fb_format;
	fb_format.E = E;
	fb_format.render_pass = render_pass;
	fb_format.pass_samples.push_back(in_samples_arg);
	framebuffer_formats[id] = fb_format;

#if PRINT_FRAMEBUFFER_FORMAT
	print_line("FRAMEBUFFER FORMAT:", id, "ATTACHMENTS: EMPTY");
#endif

	return id;
}

RenderingDevice::TextureSamples RenderingDevice::framebuffer_format_get_texture_samples(FramebufferFormatID in_format_arg, uint32_t in_pass) {
	_THREAD_SAFE_METHOD_

	HashMap<FramebufferFormatID, FramebufferFormat>::Iterator E = framebuffer_formats.find(in_format_arg);
	RETURN_VALUE_IF(!E, TEXTURE_SAMPLES_1);
	RETURN_VALUE_IF(in_pass >= uint32_t(E->value.pass_samples.size()), TEXTURE_SAMPLES_1);

	return E->value.pass_samples[in_pass];
}

RID RenderingDevice::framebuffer_create_empty(const Size2i &in_size_arg, TextureSamples in_samples_arg, FramebufferFormatID in_format_check) {
	_THREAD_SAFE_METHOD_

	Framebuffer framebuffer;
	framebuffer.format_id = framebuffer_format_create_empty(in_samples_arg);
	RETURN_VALUE_IF(in_format_check != INVALID_FORMAT_ID && framebuffer.format_id != in_format_check, RID());
	framebuffer.size = in_size_arg;
	framebuffer.view_count = 1;

	RDG::FramebufferCache *framebuffer_cache = RDG::framebuffer_cache_create();
	framebuffer_cache->width = in_size_arg.width;
	framebuffer_cache->height = in_size_arg.height;
	framebuffer.framebuffer_cache = framebuffer_cache;

	RID id = framebuffer_owner.make_rid(framebuffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	// This relies on the fact that HashMap will not change the address of an object after it's been inserted into the container.
	framebuffer_cache->render_pass_creation_user_data = (void *)(&framebuffer_formats[framebuffer.format_id].E->key());

	return id;
}

RID RenderingDevice::framebuffer_create(const Vector<RID> &in_texture_attachments, FramebufferFormatID in_format_check, uint32_t in_view_count) {
	_THREAD_SAFE_METHOD_

	FramebufferPass pass;

	for (int i = 0; i < in_texture_attachments.size(); i++) {
		Texture *texture = texture_owner.get_or_null(in_texture_attachments[i]);

		RETURN_VALUE_IF_MSG(texture && texture->layers != in_view_count, RID(), "Layers of our texture doesn't match view count for this framebuffer");

		if (texture != nullptr) {
			_check_transfer_worker_texture(texture);
		}

		if (texture && texture->usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
			pass.depth_attachment = i;
		} else if (texture && texture->usage_flags & TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT) {
			pass.depth_resolve_attachment = i;
		} else if (texture && texture->usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) {
			// Prevent the VRS attachment from being added to the color_attachments.
		} else {
			if (texture && texture->is_resolve_buffer) {
				pass.resolve_attachments.push_back(i);
			} else {
				pass.color_attachments.push_back(texture ? i : ATTACHMENT_UNUSED);
			}
		}
	}

	Vector<FramebufferPass> passes;
	passes.push_back(pass);

	return framebuffer_create_multipass(in_texture_attachments, passes, in_format_check, in_view_count);
}

RID RenderingDevice::framebuffer_create_multipass(const Vector<RID> &in_texture_attachments, const Vector<FramebufferPass> &in_passes, FramebufferFormatID in_format_check, uint32_t in_view_count) {
	_THREAD_SAFE_METHOD_

	Vector<AttachmentFormat> attachments;
	LocalVector<RenderingDeviceDriver::TextureID> textures;
	LocalVector<RDG::ResourceTracker *> trackers;
	int32_t vrs_attachment = -1;
	attachments.resize(in_texture_attachments.size());
	Size2i size;
	bool size_set = false;
	Size2i vrs_overridden_size;
	for (int i = 0; i < in_texture_attachments.size(); i++) {
		AttachmentFormat af;
		Texture *texture = texture_owner.get_or_null(in_texture_attachments[i]);
		if (!texture) {
			af.usage_flags = AttachmentFormat::UNUSED_ATTACHMENT;
			trackers.push_back(nullptr);
		} else {
			RETURN_VALUE_IF_MSG(texture->layers != in_view_count, RID(), "Layers of our texture doesn't match view count for this framebuffer");

			_check_transfer_worker_texture(texture);

			if (i != 0 && texture->usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) {
				// Detect if the texture is the fragment density map and it's not the first attachment.
				vrs_attachment = i;
			}

			// Rasterization map enables a bigger logical viewport than the physical texture.
			if (texture->usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT && vrs_method == VRS_METHOD_RASTERIZATION_RATE_MAP) {
				vrs_overridden_size.width = texture->width;
				vrs_overridden_size.height = texture->height;
			}

			if (!size_set) {
				size.width = texture->width;
				size.height = texture->height;
				size_set = true;
			} else if (texture->usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT) {
				// If this is not the first attachment we assume this is used as the VRS attachment.
				// In this case this texture will be 1/16th the size of the color attachment.
				// So we skip the size check.
			} else {
				RETURN_VALUE_IF_MSG((uint32_t)size.width != texture->width || (uint32_t)size.height != texture->height, RID(),
						"All textures in a framebuffer should be the same size.");
			}

			af.format = texture->format;
			af.samples = texture->samples;
			af.usage_flags = texture->usage_flags;

			_texture_make_mutable(texture, in_texture_attachments[i]);

			textures.push_back(texture->driver_id);
			trackers.push_back(texture->draw_tracker);
		}
		attachments.write[i] = af;
	}

	RETURN_VALUE_IF_MSG(!size_set, RID(), "All attachments unused.");

	if (vrs_overridden_size != Size2i()) {
		size = vrs_overridden_size;
	}

	FramebufferFormatID format_id = framebuffer_format_create_multipass(attachments, in_passes, in_view_count, vrs_attachment);
	if (format_id == INVALID_ID) {
		return RID();
	}

	RETURN_VALUE_IF_MSG(in_format_check != INVALID_ID && format_id != in_format_check, RID(),
			"The format used to check this framebuffer differs from the intended framebuffer format.");

	Framebuffer framebuffer;
	framebuffer.format_id = format_id;
	framebuffer.texture_ids = in_texture_attachments;
	framebuffer.size = size;
	framebuffer.view_count = in_view_count;

	RDG::FramebufferCache *framebuffer_cache = RDG::framebuffer_cache_create();
	framebuffer_cache->width = size.width;
	framebuffer_cache->height = size.height;
	framebuffer_cache->textures = textures;
	framebuffer_cache->trackers = trackers;
	framebuffer.framebuffer_cache = framebuffer_cache;

	RID id = framebuffer_owner.make_rid(framebuffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	for (int i = 0; i < in_texture_attachments.size(); i++) {
		if (in_texture_attachments[i].is_valid()) {
			_add_dependency(id, in_texture_attachments[i]);
		}
	}

	// This relies on the fact that HashMap will not change the address of an object after it's been inserted into the container.
	framebuffer_cache->render_pass_creation_user_data = (void *)(&framebuffer_formats[framebuffer.format_id].E->key());

	return id;
}

RenderingDevice::FramebufferFormatID RenderingDevice::framebuffer_get_format(RID in_framebuffer) {
	_THREAD_SAFE_METHOD_

	Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_framebuffer);
	RETURN_VALUE_IF_NULL(framebuffer, INVALID_ID);

	return framebuffer->format_id;
}

Size2 RenderingDevice::framebuffer_get_size(RID in_framebuffer) {
	_THREAD_SAFE_METHOD_

	Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_framebuffer);
	RETURN_VALUE_IF_NULL(framebuffer, Size2(0, 0));

	return framebuffer->size;
}

bool RenderingDevice::framebuffer_is_valid(RID in_framebuffer) const {
	_THREAD_SAFE_METHOD_

	return framebuffer_owner.owns(in_framebuffer);
}

void RenderingDevice::framebuffer_set_invalidation_callback(RID in_framebuffer, InvalidationCallback in_callback, void *in_userdata) {
	_THREAD_SAFE_METHOD_

	Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_framebuffer);
	RETURN_IF_NULL(framebuffer);

	framebuffer->invalidated_callback = in_callback;
	framebuffer->invalidated_callback_userdata = in_userdata;
}

/*****************/
/**** SAMPLER ****/
/*****************/

RID RenderingDevice::sampler_create(const SamplerState &in_state_arg) {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF_BAD_INDEX(in_state_arg.repeat_u, SAMPLER_REPEAT_MODE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_state_arg.repeat_v, SAMPLER_REPEAT_MODE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_state_arg.repeat_w, SAMPLER_REPEAT_MODE_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_state_arg.compare_op, COMPARE_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_state_arg.border_color, SAMPLER_BORDER_COLOR_MAX, RID());

	RenderingDeviceDriver::SamplerID sampler = driver->sampler_create(in_state_arg);
	RETURN_VALUE_IF(!sampler, RID());

	RID id = sampler_owner.make_rid(sampler);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

bool RenderingDevice::sampler_is_format_supported_for_filter(DataFormat in_format_arg, SamplerFilter in_sampler_filter) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF_BAD_INDEX(in_format_arg, DATA_FORMAT_MAX, false);

	return driver->sampler_is_format_supported_for_filter(in_format_arg, in_sampler_filter);
}

/***********************/
/**** VERTEX BUFFER ****/
/***********************/

RID RenderingDevice::vertex_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg, BitField<BufferCreationBits> in_creation_bits) {
	RETURN_VALUE_IF(in_data_arg.size() && (uint32_t)in_data_arg.size() != in_size_bytes, RID());

	Buffer buffer;
	buffer.size = in_size_bytes;
	buffer.usage = RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_VERTEX_BIT;
	if (in_creation_bits.has_flag(BUFFER_CREATION_AS_STORAGE_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT);

		// Persistent buffers expect frequent CPU -> GPU writes, so GPU writes should avoid the same path.
		buffer.usage.clear_flag(RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_DEVICE_ADDRESS_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT);
	}

	buffer.alloc_type = _get_buffer_alloc_type(!in_data_arg.is_empty(), Thread::get_caller_id());

	buffer.driver_id = driver->buffer_create(buffer.size, buffer.usage, buffer.alloc_type, frames_drawn);
	RETURN_VALUE_IF(!buffer.driver_id, RID());

	// Vertex buffers are assumed to be immutable unless they don't have initial data or they've been marked for storage explicitly.
	if (in_data_arg.is_empty() || in_creation_bits.has_flag(BUFFER_CREATION_AS_STORAGE_BIT) || in_creation_bits.has_flag(BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT)) {
		buffer.draw_tracker = RDG::resource_tracker_create();
		buffer.draw_tracker->buffer_driver_id = buffer.driver_id;
	}

	if (in_data_arg.size()) {
		_buffer_initialize(&buffer, in_data_arg);
	}

	buffer_memory.add(buffer.size);

	RID id = vertex_buffer_owner.make_rid(buffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

// Internally reference counted, this ID is warranted to be unique for the same description, but needs to be freed as many times as it was allocated.
RenderingDevice::VertexFormatID RenderingDevice::vertex_format_create(const Vector<VertexAttribute> &in_vertex_descriptions) {
	_THREAD_SAFE_METHOD_

	VertexDescriptionKey key;
	key.vertex_formats = in_vertex_descriptions;

	VertexFormatID *idptr = vertex_format_cache.getptr(key);
	if (idptr) {
		return *idptr;
	}

	VertexAttributeBindingsMap bindings;
	bool has_implicit = false;
	bool has_explicit = false;
	Vector<VertexAttribute> vertex_descriptions = in_vertex_descriptions;
	HashSet<int> used_locations;
	for (int i = 0; i < vertex_descriptions.size(); i++) {
		VertexAttribute &attr = vertex_descriptions.write[i];
		CONTINUE_IF(attr.format >= DATA_FORMAT_MAX);
		RETURN_VALUE_IF(used_locations.has(attr.location), INVALID_ID);

		RETURN_VALUE_IF_MSG(get_format_vertex_size(attr.format) == 0, INVALID_ID,
				vformat("Data format for attribute (%d), '%s', is not valid for a vertex array.", attr.location, String(FORMAT_NAMES[attr.format])));

		if (attr.binding == UINT32_MAX) {
			attr.binding = i; // Implicitly assigned binding
			has_implicit = true;
		} else {
			has_explicit = true;
		}
		RETURN_VALUE_IF_MSG(!(has_implicit ^ has_explicit), INVALID_ID, "Vertex attributes must use either all explicit or all implicit bindings.");

		const VertexAttributeBinding *existing = bindings.getptr(attr.binding);
		if (!existing) {
			bindings.insert(attr.binding, VertexAttributeBinding(attr.stride, attr.frequency));
		} else {
			RETURN_VALUE_IF_MSG(existing->stride != attr.stride, INVALID_ID,
					vformat("Vertex attributes with binding (%d) have an inconsistent stride.", attr.binding));
			RETURN_VALUE_IF_MSG(existing->frequency != attr.frequency, INVALID_ID,
					vformat("Vertex attributes with binding (%d) have an inconsistent frequency.", attr.binding));
		}

		used_locations.insert(attr.location);
	}

	RenderingDeviceDriver::VertexFormatID driver_id = driver->vertex_format_create(vertex_descriptions, bindings);
	RETURN_VALUE_IF(!driver_id, INVALID_ID);

	VertexFormatID id = (vertex_format_cache.size() | ((int64_t)ID_TYPE_VERTEX_FORMAT << ID_BASE_SHIFT));
	vertex_format_cache[key] = id;
	VertexDescriptionCache &ce = vertex_formats.insert(id, VertexDescriptionCache())->value;
	ce.vertex_formats = vertex_descriptions;
	ce.bindings = std::move(bindings);
	ce.driver_id = driver_id;
	return id;
}

RID RenderingDevice::vertex_array_create(uint32_t in_vertex_count, VertexFormatID in_vertex_format, const Vector<RID> &in_src_buffers, const Vector<uint64_t> &in_offsets) {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!vertex_formats.has(in_vertex_format), RID());
	const VertexDescriptionCache &vd = vertex_formats[in_vertex_format];

	VertexArray vertex_array;

	if (in_offsets.is_empty()) {
		vertex_array.offsets.resize_initialized(in_src_buffers.size());
	} else {
		RETURN_VALUE_IF(in_offsets.size() != in_src_buffers.size(), RID());
		vertex_array.offsets = in_offsets;
	}

	vertex_array.vertex_count = in_vertex_count;
	vertex_array.description = in_vertex_format;
	vertex_array.max_instances_allowed = 0xFFFFFFFF; // By default as many as you want.
	vertex_array.buffers.resize(in_src_buffers.size());

	HashSet<RID> unique_buffers;
	unique_buffers.reserve(in_src_buffers.size());

	for (const VertexAttribute &atf : vd.vertex_formats) {
		RETURN_VALUE_IF_MSG(atf.binding >= in_src_buffers.size(), RID(), vformat("Vertex attribute location (%d) is missing a buffer for binding (%d).", atf.location, atf.binding));
		RID buf = in_src_buffers[atf.binding];
		RETURN_VALUE_IF(!vertex_buffer_owner.owns(buf), RID());

		Buffer *buffer = vertex_buffer_owner.get_or_null(buf);

		// Validate with buffer.
		{
			uint32_t element_size = get_format_vertex_size(atf.format);
			RETURN_VALUE_IF(element_size == 0, RID()); // Should never happen since this was prevalidated.

			if (atf.frequency == VERTEX_FREQUENCY_VERTEX) {
				// Validate size for regular drawing.
				uint64_t total_size = uint64_t(atf.stride) * (in_vertex_count - 1) + atf.offset + element_size;
				RETURN_VALUE_IF_MSG(total_size > buffer->size, RID(),
						vformat("Vertex attribute (%d) will read past the end of the buffer.", atf.location));

			} else {
				// Validate size for instances drawing.
				uint64_t available = buffer->size - atf.offset;
				RETURN_VALUE_IF_MSG(available < element_size, RID(),
						vformat("Vertex attribute (%d) uses instancing, but it's just too small.", atf.location));

				uint32_t instances_allowed = available / atf.stride;

				// The remaining space might be able to fit another instance.
				if ((available % atf.stride) >= element_size) {
					++instances_allowed;
				}

				vertex_array.max_instances_allowed = MIN(instances_allowed, vertex_array.max_instances_allowed);
			}
		}

		vertex_array.buffers.write[atf.binding] = buffer->driver_id;

		if (unique_buffers.has(buf)) {
			// No need to add dependencies multiple times.
			continue;
		}

		unique_buffers.insert(buf);

		if (buffer->draw_tracker != nullptr) {
			vertex_array.draw_trackers.push_back(buffer->draw_tracker);
		} else {
			vertex_array.untracked_buffers.insert(buf);
		}

		if (buffer->transfer_worker_index >= 0) {
			vertex_array.transfer_worker_indices.push_back(buffer->transfer_worker_index);
			vertex_array.transfer_worker_operations.push_back(buffer->transfer_worker_operation);
		}
	}

	RID id = vertex_array_owner.make_rid(vertex_array);
	for (const RID &buf : unique_buffers) {
		_add_dependency(id, buf);
	}

	return id;
}

RID RenderingDevice::index_buffer_create(uint32_t in_index_count, IndexBufferFormat in_format_arg, Span<uint8_t> in_data_arg, bool in_use_restart_indices, BitField<BufferCreationBits> in_creation_bits) {
	RETURN_VALUE_IF(in_index_count == 0, RID());

	IndexBuffer index_buffer;
	index_buffer.format = in_format_arg;
	index_buffer.supports_restart_indices = in_use_restart_indices;
	index_buffer.index_count = in_index_count;
	uint32_t size_bytes = in_index_count * ((in_format_arg == INDEX_BUFFER_FORMAT_UINT16) ? 2 : 4);
#ifdef DEBUG_ENABLED
	if (in_data_arg.size()) {
		index_buffer.max_index = 0;
		RETURN_VALUE_IF_MSG((uint32_t)in_data_arg.size() != size_bytes, RID(),
				"Default index buffer initializer array size (" + itos(in_data_arg.size()) + ") does not match format required size (" + itos(size_bytes) + ").");
		const uint8_t *r = in_data_arg.ptr();
		if (in_format_arg == INDEX_BUFFER_FORMAT_UINT16) {
			const uint16_t *index16 = (const uint16_t *)r;
			for (uint32_t i = 0; i < in_index_count; i++) {
				if (in_use_restart_indices && index16[i] == 0xFFFF) {
					continue; // Restart index, ignore.
				}
				index_buffer.max_index = MAX(index16[i], index_buffer.max_index);
			}
		} else {
			const uint32_t *index32 = (const uint32_t *)r;
			for (uint32_t i = 0; i < in_index_count; i++) {
				if (in_use_restart_indices && index32[i] == 0xFFFFFFFF) {
					continue; // Restart index, ignore.
				}
				index_buffer.max_index = MAX(index32[i], index_buffer.max_index);
			}
		}
	} else {
		index_buffer.max_index = 0xFFFFFFFF;
	}
#else
	index_buffer.max_index = 0xFFFFFFFF;
#endif
	index_buffer.size = size_bytes;
	index_buffer.usage = (RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT | RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_INDEX_BIT);
	if (in_creation_bits.has_flag(BUFFER_CREATION_AS_STORAGE_BIT)) {
		index_buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_DEVICE_ADDRESS_BIT)) {
		index_buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT)) {
		index_buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT);
	}

	index_buffer.alloc_type = _get_buffer_alloc_type(!in_data_arg.is_empty(), Thread::get_caller_id());

	index_buffer.driver_id = driver->buffer_create(index_buffer.size, index_buffer.usage, index_buffer.alloc_type, frames_drawn);
	RETURN_VALUE_IF(!index_buffer.driver_id, RID());

	// Index buffers are assumed to be immutable unless they don't have initial data.
	if (in_data_arg.is_empty()) {
		index_buffer.draw_tracker = RDG::resource_tracker_create();
		index_buffer.draw_tracker->buffer_driver_id = index_buffer.driver_id;
	}

	if (in_data_arg.size()) {
		_buffer_initialize(&index_buffer, in_data_arg);
	}

	buffer_memory.add(index_buffer.size);

	RID id = index_buffer_owner.make_rid(index_buffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

RID RenderingDevice::index_array_create(RID in_index_buffer, uint32_t in_index_offset, uint32_t in_index_count) {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!index_buffer_owner.owns(in_index_buffer), RID());

	IndexBuffer *index_buffer = index_buffer_owner.get_or_null(in_index_buffer);

	RETURN_VALUE_IF(in_index_count == 0, RID());
	RETURN_VALUE_IF(in_index_offset + in_index_count > index_buffer->index_count, RID());

	IndexArray index_array;
	index_array.max_index = index_buffer->max_index;
	index_array.driver_id = index_buffer->driver_id;
	index_array.draw_tracker = index_buffer->draw_tracker;
	index_array.offset = in_index_offset;
	index_array.indices = in_index_count;
	index_array.format = index_buffer->format;
	index_array.supports_restart_indices = index_buffer->supports_restart_indices;
	index_array.transfer_worker_index = index_buffer->transfer_worker_index;
	index_array.transfer_worker_operation = index_buffer->transfer_worker_operation;

	RID id = index_array_owner.make_rid(index_array);
	_add_dependency(id, in_index_buffer);
	return id;
}

/****************/
/**** SHADER ****/
/****************/

// Keep the values in sync with the `UniformType` enum (file rendering_device_commons.h).
static const char *SHADER_UNIFORM_NAMES[RenderingDevice::UNIFORM_TYPE_MAX] = {
	"Sampler",
	"CombinedSampler", // UNIFORM_TYPE_SAMPLER_WITH_TEXTURE
	"Texture",
	"Image",
	"TextureBuffer",
	"SamplerTextureBuffer",
	"ImageBuffer",
	"UniformBuffer",
	"StorageBuffer",
	"InputAttachment",
	"UniformBufferDynamic",
	"StorageBufferDynamic",
	"AccelerationStructure",
};

String RenderingDevice::_shader_uniform_debug(RID in_shader, int in_set_arg) {
	String ret;
	const Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, String());
	for (int i = 0; i < shader->uniform_sets.size(); i++) {
		if (in_set_arg >= 0 && i != in_set_arg) {
			continue;
		}
		for (int j = 0; j < shader->uniform_sets[i].size(); j++) {
			const ShaderUniform &ui = shader->uniform_sets[i][j];
			if (!ret.is_empty()) {
				ret += "\n";
			}
			ret += "Set: " + itos(i) + " Binding: " + itos(ui.binding) + " Type: " + SHADER_UNIFORM_NAMES[ui.type] + " Writable: " + (ui.writable ? "Y" : "N") + " Length: " + itos(ui.length);

			if (ui.texture_type != TEXTURE_TYPE_MAX) {
				ret += " Texture Type: ";
				ret += TEXTURE_TYPE_NAMES[ui.texture_type];
			}

			if (ui.texture_format != DATA_FORMAT_MAX) {
				ret += " Texture Format: ";
				ret += FORMAT_NAMES[ui.texture_format];
			}
		}
	}
	return ret;
}

Vector<uint8_t> RenderingDevice::shader_compile_binary_from_spirv(const Vector<ShaderStageSPIRVData> &in_spirv, const String &in_shader_name) {
	const RenderingShaderContainerFormat &container_format = driver->get_shader_container_format();
	Ref<RenderingShaderContainer> shader_container = container_format.create_container();
	RETURN_VALUE_IF(shader_container.is_null(), Vector<uint8_t>());

	// Compile shader binary from SPIR-V.
	bool code_compiled = shader_container->set_code_from_spirv(in_shader_name, in_spirv);
	RETURN_VALUE_IF_MSG(!code_compiled, Vector<uint8_t>(), vformat("Failed to compile code to native for SPIR-V."));

	return shader_container->to_bytes();
}

RID RenderingDevice::shader_create_from_bytecode(const Vector<uint8_t> &in_shader_binary, RID in_placeholder) {
	// Immutable samplers :
	// Expanding api when creating shader to allow passing optionally a set of immutable samplers
	// keeping existing api but extending it by sending an empty set.
	Vector<PipelineImmutableSampler> immutable_samplers;
	return shader_create_from_bytecode_with_samplers(in_shader_binary, in_placeholder, immutable_samplers);
}

RID RenderingDevice::shader_create_from_bytecode_with_samplers(const Vector<uint8_t> &in_shader_binary, RID in_placeholder, const Vector<PipelineImmutableSampler> &in_immutable_samplers) {
	Ref<RenderingShaderContainer> shader_container = driver->get_shader_container_format().create_container();
	RETURN_VALUE_IF(shader_container.is_null(), RID());

	bool parsed_container = shader_container->from_bytes(in_shader_binary);
	RETURN_VALUE_IF_MSG(!parsed_container, RID(), "Failed to parse shader container from binary.");

	Vector<RenderingDeviceDriver::ImmutableSampler> driver_immutable_samplers;
	for (const PipelineImmutableSampler &source_sampler : in_immutable_samplers) {
		RenderingDeviceDriver::ImmutableSampler driver_sampler;
		driver_sampler.type = source_sampler.uniform_type;
		driver_sampler.binding = source_sampler.binding;

		for (uint32_t j = 0; j < source_sampler.get_id_count(); j++) {
			RenderingDeviceDriver::SamplerID *sampler_driver_id = sampler_owner.get_or_null(source_sampler.get_id(j));
			driver_sampler.ids.push_back(*sampler_driver_id);
		}

		driver_immutable_samplers.append(driver_sampler);
	}

	RenderingDeviceDriver::ShaderID shader_id = driver->shader_create_from_container(shader_container, driver_immutable_samplers);
	RETURN_VALUE_IF(!shader_id, RID());

	_THREAD_SAFE_METHOD_

	// All good, let's create modules.

	RID id;
	if (in_placeholder.is_null()) {
		id = shader_owner.make_rid();
	} else {
		id = in_placeholder;
	}

	Shader *shader = shader_owner.get_or_null(id);
	RETURN_VALUE_IF_NULL(shader, RID());

	*((ShaderReflection *)shader) = shader_container->get_shader_reflection();
	shader->name.clear();
	shader->name.append_utf8(shader_container->shader_name);
	shader->driver_id = shader_id;
	shader->layout_hash = driver->shader_get_layout_hash(shader_id);

	for (int i = 0; i < shader->uniform_sets.size(); i++) {
		uint32_t format = 0; // No format, default.

		if (shader->uniform_sets[i].size()) {
			// Sort and hash.

			shader->uniform_sets.write[i].sort();

			UniformSetFormat usformat;
			usformat.uniforms = shader->uniform_sets[i];
			RBMap<UniformSetFormat, uint32_t>::Element *E = uniform_set_format_cache.find(usformat);
			if (E) {
				format = E->get();
			} else {
				format = uniform_set_format_cache.size() + 1;
				uniform_set_format_cache.insert(usformat, format);
			}
		}

		shader->set_formats.push_back(format);
	}

	for (ShaderStage stage : shader->stages_vector) {
		switch (stage) {
			case SHADER_STAGE_VERTEX:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_VERTEX_SHADER_BIT);
				break;
			case SHADER_STAGE_FRAGMENT:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
				break;
			case SHADER_STAGE_TESSELATION_CONTROL:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_TESSELLATION_CONTROL_SHADER_BIT);
				break;
			case SHADER_STAGE_TESSELATION_EVALUATION:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_TESSELLATION_EVALUATION_SHADER_BIT);
				break;
			case SHADER_STAGE_COMPUTE:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_COMPUTE_SHADER_BIT);
				break;
			case SHADER_STAGE_RAYGEN:
			case SHADER_STAGE_ANY_HIT:
			case SHADER_STAGE_CLOSEST_HIT:
			case SHADER_STAGE_MISS:
			case SHADER_STAGE_INTERSECTION:
				shader->stage_bits.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_RAY_TRACING_SHADER_BIT);
				break;
			default:
				ASSERT_IN_DEV_BUILD(false && "Unknown shader stage.");
				break;
		}
	}

#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

void RenderingDevice::shader_destroy_modules(RID in_shader) {
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_IF_NULL(shader);
	driver->shader_destroy_modules(shader->driver_id);
}

RID RenderingDevice::shader_create_placeholder() {
	_THREAD_SAFE_METHOD_

	Shader shader;
	return shader_owner.make_rid(shader);
}

uint64_t RenderingDevice::shader_get_vertex_input_attribute_mask(RID in_shader) {
	_THREAD_SAFE_METHOD_

	const Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, 0);
	return shader->vertex_input_mask;
}

/******************/
/**** UNIFORMS ****/
/******************/

RID RenderingDevice::uniform_buffer_create(uint32_t in_size_bytes, Span<uint8_t> in_data_arg, BitField<BufferCreationBits> in_creation_bits) {
	RETURN_VALUE_IF(in_data_arg.size() && (uint32_t)in_data_arg.size() != in_size_bytes, RID());

	Buffer buffer;
	buffer.size = in_size_bytes;
	buffer.usage = (RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_UNIFORM_BIT);
	if (in_creation_bits.has_flag(BUFFER_CREATION_DEVICE_ADDRESS_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT);
	}
	if (in_creation_bits.has_flag(BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT)) {
		buffer.usage.set_flag(RenderingDeviceDriver::BUFFER_USAGE_DYNAMIC_PERSISTENT_BIT);

		// This is a precaution: Persistent buffers are meant for frequent CPU -> GPU transfers.
		// Writing to this buffer from GPU might cause sync issues if both CPU & GPU try to write at the
		// same time. It's probably fine (since CPU always advances the pointer before writing) but let's
		// stick to the known/intended use cases and scream if we deviate from it.
		buffer.usage.clear_flag(RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT);
	}

	buffer.alloc_type = _get_buffer_alloc_type(!in_data_arg.is_empty(), Thread::get_caller_id());

	buffer.driver_id = driver->buffer_create(buffer.size, buffer.usage, buffer.alloc_type, frames_drawn);
	RETURN_VALUE_IF(!buffer.driver_id, RID());

	// Uniform buffers are assumed to be immutable unless they don't have initial data.
	if (in_data_arg.is_empty()) {
		buffer.draw_tracker = RDG::resource_tracker_create();
		buffer.draw_tracker->buffer_driver_id = buffer.driver_id;
	}

	if (in_data_arg.size()) {
		_buffer_initialize(&buffer, in_data_arg);
	}

	buffer_memory.add(buffer.size);

	RID id = uniform_buffer_owner.make_rid(buffer);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	return id;
}

void RenderingDevice::_uniform_set_update_shared(UniformSet *in_uniform_set) {
	for (UniformSet::SharedTexture shared : in_uniform_set->shared_textures_to_update) {
		Texture *texture = texture_owner.get_or_null(shared.texture);
		CONTINUE_IF(texture == nullptr);
		_texture_update_shared_fallback(shared.texture, texture, shared.writing);
	}
}

void RenderingDevice::_uniform_set_update_clears(UniformSet *in_uniform_set) {
	if (in_uniform_set->pending_clear_textures.is_empty()) {
		return;
	}

	for (RID texture_id : in_uniform_set->pending_clear_textures) {
		Texture *texture = texture_owner.get_or_null(texture_id);
		if (texture != nullptr) {
			_texture_check_pending_clear(texture_id, texture);
		}
	}

	in_uniform_set->pending_clear_textures.clear();
}

RID RenderingDevice::uniform_set_create(const VectorView<RenderingDevice::Uniform> &in_uniforms, RID in_shader, uint32_t in_shader_set, bool in_linear_pool) {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(in_uniforms.size() == 0, RID());

	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, RID());

	RETURN_VALUE_IF_MSG(in_shader_set >= (uint32_t)shader->uniform_sets.size() || shader->uniform_sets[in_shader_set].is_empty(), RID(),
			"Desired set (" + itos(in_shader_set) + ") not used by shader.");
	// See that all sets in shader are satisfied.

	const Vector<ShaderUniform> &set = shader->uniform_sets[in_shader_set];

	uint32_t uniform_count = in_uniforms.size();
	const Uniform *uniforms = in_uniforms.ptr();

	uint32_t set_uniform_count = set.size();
	const ShaderUniform *set_uniforms = set.ptr();

	LocalVector<RenderingDeviceDriver::BoundUniform> driver_uniforms;
	driver_uniforms.resize(set_uniform_count);

	// Used for verification to make sure a uniform set does not use a framebuffer bound texture.
	LocalVector<UniformSet::AttachableTexture> attachable_textures;
	Vector<RDG::ResourceTracker *> draw_trackers;
	Vector<RDG::ResourceUsage> draw_trackers_usage;
	HashMap<RID, RDG::ResourceUsage> untracked_usage;
	Vector<UniformSet::SharedTexture> shared_textures_to_update;
	LocalVector<RID> pending_clear_textures;
	Vector<RID> acceleration_structures;

	for (uint32_t i = 0; i < set_uniform_count; i++) {
		const ShaderUniform &set_uniform = set_uniforms[i];
		int uniform_idx = -1;
		for (int j = 0; j < (int)uniform_count; j++) {
			if (uniforms[j].binding == set_uniform.binding) {
				uniform_idx = j;
				break;
			}
		}
		RETURN_VALUE_IF_MSG(uniform_idx == -1, RID(),
				"All the shader bindings for the given set must be covered by the uniforms provided. Binding (" + itos(set_uniform.binding) + "), set (" + itos(in_shader_set) + ") was not provided.");

		const Uniform &uniform = uniforms[uniform_idx];

		RETURN_VALUE_IF_BAD_INDEX(uniform.uniform_type, RenderingDevice::UNIFORM_TYPE_MAX, RID());
		RETURN_VALUE_IF_MSG(uniform.uniform_type != set_uniform.type, RID(), "Shader '" + shader->name + "' Mismatch uniform type for binding (" + itos(set_uniform.binding) + "), set (" + itos(in_shader_set) + "). Expected '" + SHADER_UNIFORM_NAMES[set_uniform.type] + "', supplied: '" + SHADER_UNIFORM_NAMES[uniform.uniform_type] + "'.");

		RenderingDeviceDriver::BoundUniform &driver_uniform = driver_uniforms[i];
		driver_uniform.type = uniform.uniform_type;
		driver_uniform.binding = uniform.binding;

		// Mark immutable samplers to be skipped when creating uniform set.
		driver_uniform.immutable_sampler = uniform.immutable_sampler;

		switch (uniform.uniform_type) {
			case UNIFORM_TYPE_SAMPLER: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Sampler (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") sampler elements, so it should be provided equal number of sampler IDs to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Sampler (binding: " + itos(uniform.binding) + ") should provide one ID referencing a sampler (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j++) {
					RenderingDeviceDriver::SamplerID *sampler_driver_id = sampler_owner.get_or_null(uniform.get_id(j));
					RETURN_VALUE_IF_NULL_MSG(sampler_driver_id, RID(), "Sampler (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid sampler.");

					driver_uniform.ids.push_back(*sampler_driver_id);
				}
			} break;
			case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length * 2) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "SamplerTexture (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") sampler&texture elements, so it should provided twice the amount of IDs (sampler,texture pairs) to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "SamplerTexture (binding: " + itos(uniform.binding) + ") should provide two IDs referencing a sampler and then a texture (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j += 2) {
					RenderingDeviceDriver::SamplerID *sampler_driver_id = sampler_owner.get_or_null(uniform.get_id(j + 0));
					RETURN_VALUE_IF_NULL_MSG(sampler_driver_id, RID(), "SamplerBuffer (binding: " + itos(uniform.binding) + ", index " + itos(j + 1) + ") is not a valid sampler.");

					RID texture_id = uniform.get_id(j + 1);
					Texture *texture = texture_owner.get_or_null(texture_id);
					RETURN_VALUE_IF_NULL_MSG(texture, RID(), "Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid texture.");

					RETURN_VALUE_IF_MSG(texture->type != set_uniform.texture_type, RID(),
							"Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs to have the same type as the uniform (expected: " + String(TEXTURE_TYPE_NAMES[set_uniform.texture_type]) + ", actual: " + String(TEXTURE_TYPE_NAMES[texture->type]) + ").");

					RETURN_VALUE_IF_MSG(!(texture->usage_flags & TEXTURE_USAGE_SAMPLING_BIT), RID(),
							"Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs the TEXTURE_USAGE_SAMPLING_BIT usage flag set in order to be used as uniform.");

					if ((texture->usage_flags & (TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT | TEXTURE_USAGE_INPUT_ATTACHMENT_BIT))) {
						UniformSet::AttachableTexture attachable_texture;
						attachable_texture.bind = set_uniform.binding;
						attachable_texture.texture = texture->owner.is_valid() ? texture->owner : uniform.get_id(j + 1);
						attachable_textures.push_back(attachable_texture);
					}

					if (texture->pending_clear) {
						pending_clear_textures.push_back(texture_id);
					}

					RenderingDeviceDriver::TextureID driver_id = texture->driver_id;
					RDG::ResourceTracker *tracker = texture->draw_tracker;
					if (texture->shared_fallback != nullptr && texture->shared_fallback->texture.id != 0) {
						driver_id = texture->shared_fallback->texture;
						tracker = texture->shared_fallback->texture_tracker;
						shared_textures_to_update.push_back({ false, texture_id });
					}

					if (tracker != nullptr) {
						draw_trackers.push_back(tracker);
						draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_TEXTURE_SAMPLE);
					} else {
						untracked_usage[texture_id] = RDG::RESOURCE_USAGE_TEXTURE_SAMPLE;
					}

					ASSERT_IN_DEV_BUILD(!texture->owner.is_valid() || texture_owner.get_or_null(texture->owner));

					driver_uniform.ids.push_back(*sampler_driver_id);
					driver_uniform.ids.push_back(driver_id);
					_check_transfer_worker_texture(texture);
				}
			} break;
			case UNIFORM_TYPE_TEXTURE: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Texture (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") textures, so it should be provided equal number of texture IDs to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Texture (binding: " + itos(uniform.binding) + ") should provide one ID referencing a texture (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j++) {
					RID texture_id = uniform.get_id(j);
					Texture *texture = texture_owner.get_or_null(texture_id);
					RETURN_VALUE_IF_NULL_MSG(texture, RID(), "Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid texture.");

					RETURN_VALUE_IF_MSG(texture->type != set_uniform.texture_type, RID(),
							"Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs to have the same type as the uniform (expected: " + String(TEXTURE_TYPE_NAMES[set_uniform.texture_type]) + ", actual: " + String(TEXTURE_TYPE_NAMES[texture->type]) + ").");

					RETURN_VALUE_IF_MSG(!(texture->usage_flags & TEXTURE_USAGE_SAMPLING_BIT), RID(),
							"Texture (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs the TEXTURE_USAGE_SAMPLING_BIT usage flag set in order to be used as uniform.");

					if ((texture->usage_flags & (TEXTURE_USAGE_COLOR_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT | TEXTURE_USAGE_INPUT_ATTACHMENT_BIT))) {
						UniformSet::AttachableTexture attachable_texture;
						attachable_texture.bind = set_uniform.binding;
						attachable_texture.texture = texture->owner.is_valid() ? texture->owner : uniform.get_id(j);
						attachable_textures.push_back(attachable_texture);
					}

					if (texture->pending_clear) {
						pending_clear_textures.push_back(texture_id);
					}

					RenderingDeviceDriver::TextureID driver_id = texture->driver_id;
					RDG::ResourceTracker *tracker = texture->draw_tracker;
					if (texture->shared_fallback != nullptr && texture->shared_fallback->texture.id != 0) {
						driver_id = texture->shared_fallback->texture;
						tracker = texture->shared_fallback->texture_tracker;
						shared_textures_to_update.push_back({ false, texture_id });
					}

					if (tracker != nullptr) {
						draw_trackers.push_back(tracker);
						draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_TEXTURE_SAMPLE);
					} else {
						untracked_usage[texture_id] = RDG::RESOURCE_USAGE_TEXTURE_SAMPLE;
					}

					ASSERT_IN_DEV_BUILD(!texture->owner.is_valid() || texture_owner.get_or_null(texture->owner));

					driver_uniform.ids.push_back(driver_id);
					_check_transfer_worker_texture(texture);
				}
			} break;
			case UNIFORM_TYPE_IMAGE: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Image (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") textures, so it should be provided equal number of texture IDs to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Image (binding: " + itos(uniform.binding) + ") should provide one ID referencing a texture (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j++) {
					RID texture_id = uniform.get_id(j);
					Texture *texture = texture_owner.get_or_null(texture_id);

					RETURN_VALUE_IF_NULL_MSG(texture, RID(),
							"Image (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid texture.");

					RETURN_VALUE_IF_MSG(texture->type != set_uniform.texture_type, RID(),
							"Image (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs to have the same texture type as the uniform (expected: " + String(TEXTURE_TYPE_NAMES[set_uniform.texture_type]) + ", actual: " + String(TEXTURE_TYPE_NAMES[texture->type]) + ").");

					if (likely(set_uniform.texture_format != RenderingDevice::DATA_FORMAT_MAX) && unlikely(texture->format != set_uniform.texture_format)) {
						print_verbose("Image (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs to have the same texture format as the uniform (expected: " + String(FORMAT_NAMES[set_uniform.texture_format]) + ", actual: " + String(FORMAT_NAMES[texture->format]) + ").");
					}

					RETURN_VALUE_IF_MSG(!(texture->usage_flags & TEXTURE_USAGE_STORAGE_BIT), RID(),
							"Image (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs the TEXTURE_USAGE_STORAGE_BIT usage flag set in order to be used as uniform.");

					if (texture->owner.is_null() && texture->shared_fallback != nullptr) {
						shared_textures_to_update.push_back({ true, texture_id });
					}

					if (texture->pending_clear) {
						pending_clear_textures.push_back(texture_id);
					}

					if (_texture_make_mutable(texture, texture_id)) {
						// The texture must be mutable as a layout transition will be required.
						draw_graph.add_synchronization();
					}

					if (texture->draw_tracker != nullptr) {
						draw_trackers.push_back(texture->draw_tracker);

						if (set_uniform.writable) {
							draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE);
						} else {
							draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_STORAGE_IMAGE_READ);
						}
					}

					ASSERT_IN_DEV_BUILD(!texture->owner.is_valid() || texture_owner.get_or_null(texture->owner));

					driver_uniform.ids.push_back(texture->driver_id);
					_check_transfer_worker_texture(texture);
				}
			} break;
			case UNIFORM_TYPE_TEXTURE_BUFFER: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Buffer (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") texture buffer elements, so it should be provided equal number of texture buffer IDs to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Buffer (binding: " + itos(uniform.binding) + ") should provide one ID referencing a texture buffer (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j++) {
					RID buffer_id = uniform.get_id(j);
					Buffer *buffer = texture_buffer_owner.get_or_null(buffer_id);
					RETURN_VALUE_IF_NULL_MSG(buffer, RID(), "Texture Buffer (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid texture buffer.");

					if (set_uniform.writable && _buffer_make_mutable(buffer, buffer_id)) {
						// The buffer must be mutable if it's used for writing.
						draw_graph.add_synchronization();
					}

					if (buffer->draw_tracker != nullptr) {
						draw_trackers.push_back(buffer->draw_tracker);

						if (set_uniform.writable) {
							draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ_WRITE);
						} else {
							draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ);
						}
					} else {
						untracked_usage[buffer_id] = RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ;
					}

					driver_uniform.ids.push_back(buffer->driver_id);
					_check_transfer_worker_buffer(buffer);
				}
			} break;
			case UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER: {
				if (uniform.get_id_count() != (uint32_t)set_uniform.length * 2) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "SamplerBuffer (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") sampler buffer elements, so it should provided twice the amount of IDs (sampler,buffer pairs) to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "SamplerBuffer (binding: " + itos(uniform.binding) + ") should provide two IDs referencing a sampler and then a texture buffer (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j += 2) {
					RenderingDeviceDriver::SamplerID *sampler_driver_id = sampler_owner.get_or_null(uniform.get_id(j + 0));
					RETURN_VALUE_IF_NULL_MSG(sampler_driver_id, RID(), "SamplerBuffer (binding: " + itos(uniform.binding) + ", index " + itos(j + 1) + ") is not a valid sampler.");

					RID buffer_id = uniform.get_id(j + 1);
					Buffer *buffer = texture_buffer_owner.get_or_null(buffer_id);
					RETURN_VALUE_IF_NULL_MSG(buffer, RID(), "SamplerBuffer (binding: " + itos(uniform.binding) + ", index " + itos(j + 1) + ") is not a valid texture buffer.");

					if (buffer->draw_tracker != nullptr) {
						draw_trackers.push_back(buffer->draw_tracker);
						draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ);
					} else {
						untracked_usage[buffer_id] = RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ;
					}

					driver_uniform.ids.push_back(*sampler_driver_id);
					driver_uniform.ids.push_back(buffer->driver_id);
					_check_transfer_worker_buffer(buffer);
				}
			} break;
			case UNIFORM_TYPE_IMAGE_BUFFER: {
				// Todo.
			} break;
			case UNIFORM_TYPE_UNIFORM_BUFFER:
			case UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC: {
				RETURN_VALUE_IF_MSG(uniform.get_id_count() != 1, RID(),
						"Uniform buffer supplied (binding: " + itos(uniform.binding) + ") must provide one ID (" + itos(uniform.get_id_count()) + " provided).");

				RID buffer_id = uniform.get_id(0);
				Buffer *buffer = uniform_buffer_owner.get_or_null(buffer_id);
				RETURN_VALUE_IF_NULL_MSG(buffer, RID(), "Uniform buffer supplied (binding: " + itos(uniform.binding) + ") is invalid.");

				RETURN_VALUE_IF_MSG(buffer->size < (uint32_t)set_uniform.length, RID(),
						"Uniform buffer supplied (binding: " + itos(uniform.binding) + ") size (" + itos(buffer->size) + ") is smaller than size of shader uniform: (" + itos(set_uniform.length) + ").");

				if (buffer->draw_tracker != nullptr) {
					draw_trackers.push_back(buffer->draw_tracker);
					draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_UNIFORM_BUFFER_READ);
				} else {
					untracked_usage[buffer_id] = RDG::RESOURCE_USAGE_UNIFORM_BUFFER_READ;
				}

				driver_uniform.ids.push_back(buffer->driver_id);
				_check_transfer_worker_buffer(buffer);
			} break;
			case UNIFORM_TYPE_STORAGE_BUFFER:
			case UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC: {
				RETURN_VALUE_IF_MSG(uniform.get_id_count() != 1, RID(),
						"Storage buffer supplied (binding: " + itos(uniform.binding) + ") must provide one ID (" + itos(uniform.get_id_count()) + " provided).");

				Buffer *buffer = nullptr;

				RID buffer_id = uniform.get_id(0);
				if (storage_buffer_owner.owns(buffer_id)) {
					buffer = storage_buffer_owner.get_or_null(buffer_id);
				} else if (vertex_buffer_owner.owns(buffer_id)) {
					buffer = vertex_buffer_owner.get_or_null(buffer_id);

					RETURN_VALUE_IF_MSG(!(buffer->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT)), RID(), "Vertex buffer supplied (binding: " + itos(uniform.binding) + ") was not created with storage flag.");
				} else if (index_buffer_owner.owns(buffer_id)) {
					buffer = index_buffer_owner.get_or_null(buffer_id);

					RETURN_VALUE_IF_MSG(!(buffer->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_STORAGE_BIT)), RID(), "Index buffer supplied (binding: " + itos(uniform.binding) + ") was not created with storage flag.");
				}
				RETURN_VALUE_IF_NULL_MSG(buffer, RID(), "Storage buffer supplied (binding: " + itos(uniform.binding) + ") is invalid.");

				// If 0, then it's sized on link time.
				RETURN_VALUE_IF_MSG(set_uniform.length > 0 && buffer->size != (uint32_t)set_uniform.length, RID(),
						"Storage buffer supplied (binding: " + itos(uniform.binding) + ") size (" + itos(buffer->size) + ") does not match size of shader uniform: (" + itos(set_uniform.length) + ").");

				if (set_uniform.writable && _buffer_make_mutable(buffer, buffer_id)) {
					// The buffer must be mutable if it's used for writing.
					draw_graph.add_synchronization();
				}

				if (buffer->draw_tracker != nullptr) {
					draw_trackers.push_back(buffer->draw_tracker);

					if (set_uniform.writable) {
						draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ_WRITE);
					} else {
						draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ);
					}
				} else {
					untracked_usage[buffer_id] = RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ;
				}

				driver_uniform.ids.push_back(buffer->driver_id);
				_check_transfer_worker_buffer(buffer);
			} break;
			case UNIFORM_TYPE_INPUT_ATTACHMENT: {
				RETURN_VALUE_IF_MSG(shader->pipeline_type != PIPELINE_TYPE_RASTERIZATION, RID(), "InputAttachment (binding: " + itos(uniform.binding) + ") supplied for non-render shader (this is not allowed).");

				if (uniform.get_id_count() != (uint32_t)set_uniform.length) {
					if (set_uniform.length > 1) {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "InputAttachment (binding: " + itos(uniform.binding) + ") is an array of (" + itos(set_uniform.length) + ") textures, so it should be provided equal number of texture IDs to satisfy it (IDs provided: " + itos(uniform.get_id_count()) + ").");
					} else {
						RETURN_VALUE_AFTER_ERROR_MSG(RID(), "InputAttachment (binding: " + itos(uniform.binding) + ") should provide one ID referencing a texture (IDs provided: " + itos(uniform.get_id_count()) + ").");
					}
				}

				for (uint32_t j = 0; j < uniform.get_id_count(); j++) {
					RID texture_id = uniform.get_id(j);
					Texture *texture = texture_owner.get_or_null(texture_id);

					RETURN_VALUE_IF_NULL_MSG(texture, RID(),
							"InputAttachment (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") is not a valid texture.");

					RETURN_VALUE_IF_MSG(!(texture->usage_flags & TEXTURE_USAGE_SAMPLING_BIT), RID(),
							"InputAttachment (binding: " + itos(uniform.binding) + ", index " + itos(j) + ") needs the TEXTURE_USAGE_SAMPLING_BIT usage flag set in order to be used as uniform.");

					ASSERT_IN_DEV_BUILD(!texture->owner.is_valid() || texture_owner.get_or_null(texture->owner));

					driver_uniform.ids.push_back(texture->driver_id);
					_check_transfer_worker_texture(texture);
				}
			} break;
			case UNIFORM_TYPE_ACCELERATION_STRUCTURE: {
				RETURN_VALUE_IF_MSG(uniform.get_id_count() != 1, RID(),
						"Acceleration structure supplied (binding: " + itos(uniform.binding) + ") must provide one ID (" + itos(uniform.get_id_count()) + " provided).");

				RID accel_id = uniform.get_id(0);
				AccelerationStructure *accel = acceleration_structure_owner.get_or_null(accel_id);
				RETURN_VALUE_IF_NULL_MSG(accel, RID(), "Acceleration Structure supplied (binding: " + itos(uniform.binding) + ") is invalid.");

				if (accel->draw_tracker != nullptr) {
					draw_trackers.push_back(accel->draw_tracker);
					// Acceleration structure is never going to be writable from raytracing shaders
					draw_trackers_usage.push_back(RDG::RESOURCE_USAGE_ACCELERATION_STRUCTURE_READ);
				}

				driver_uniform.ids.push_back(accel->driver_id);
				acceleration_structures.push_back(accel_id);
			} break;
			default: {
			}
		}
	}

	RenderingDeviceDriver::UniformSetID driver_uniform_set = driver->uniform_set_create(driver_uniforms, shader->driver_id, in_shader_set, in_linear_pool ? frame : -1);
	RETURN_VALUE_IF(!driver_uniform_set, RID());

	UniformSet uniform_set;
	uniform_set.driver_id = driver_uniform_set;
	uniform_set.format = shader->set_formats[in_shader_set];
	uniform_set.attachable_textures = attachable_textures;
	uniform_set.draw_trackers = draw_trackers;
	uniform_set.draw_trackers_usage = draw_trackers_usage;
	uniform_set.untracked_usage = untracked_usage;
	uniform_set.shared_textures_to_update = shared_textures_to_update;
	uniform_set.pending_clear_textures = pending_clear_textures;
	uniform_set.acceleration_structures = acceleration_structures;
	uniform_set.shader_set = in_shader_set;
	uniform_set.shader_id = in_shader;
	uniform_set.is_linear_pool = in_linear_pool;

	// Store the original uniforms so the set can be re-created if a texture is replaced.
	uniform_set.bound_uniforms.resize(uniform_count);
	for (uint32_t i = 0; i < uniform_count; i++) {
		uniform_set.bound_uniforms[i] = uniforms[i];
	}

	RID id = uniform_set_owner.make_rid(uniform_set);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
	// Add dependencies.
	_add_dependency(id, in_shader);
	for (uint32_t i = 0; i < uniform_count; i++) {
		const Uniform &uniform = uniforms[i];
		int id_count = uniform.get_id_count();
		for (int j = 0; j < id_count; j++) {
			_add_dependency(id, uniform.get_id(j));
		}
	}

	return id;
}

bool RenderingDevice::uniform_set_is_valid(RID in_uniform_set) {
	_THREAD_SAFE_METHOD_

	return uniform_set_owner.owns(in_uniform_set);
}

void RenderingDevice::uniform_set_set_invalidation_callback(RID in_uniform_set, InvalidationCallback in_callback, void *in_userdata) {
	_THREAD_SAFE_METHOD_

	UniformSet *us = uniform_set_owner.get_or_null(in_uniform_set);
	RETURN_IF_NULL(us);
	us->invalidated_callback = in_callback;
	us->invalidated_callback_userdata = in_userdata;
}

bool RenderingDevice::uniform_sets_have_linear_pools() const {
	return driver->uniform_sets_have_linear_pools();
}

/*******************/
/**** PIPELINES ****/
/*******************/

RID RenderingDevice::render_pipeline_create(RID in_shader, FramebufferFormatID in_framebuffer_format, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, const PipelineRasterizationState &in_rasterization_state, const PipelineMultisampleState &in_multisample_state, const PipelineDepthStencilState &in_depth_stencil_state, const PipelineColorBlendState &in_blend_state, BitField<PipelineDynamicStateFlags> in_dynamic_state_flags, uint32_t in_for_render_pass, const Vector<PipelineSpecializationConstant> &in_specialization_constants) {
	// Needs a shader.
	Shader *shader = shader_owner.get_or_null(in_shader);
	RETURN_VALUE_IF_NULL(shader, RID());
	RETURN_VALUE_IF_MSG(shader->pipeline_type != PIPELINE_TYPE_RASTERIZATION, RID(),
			"Only render shaders can be used in render pipelines");

	// Validate pre-raster shader. One of stages must be vertex shader or mesh shader (not implemented yet).
	RETURN_VALUE_IF_MSG(!shader->stage_bits.has_flag(RenderingDeviceDriver::PIPELINE_STAGE_VERTEX_SHADER_BIT), RID(), "Pre-raster shader (vertex shader) is not provided for pipeline creation.");

	FramebufferFormat fb_format;
	{
		_THREAD_SAFE_METHOD_

		if (in_framebuffer_format == INVALID_ID) {
			// If nothing provided, use an empty one (no attachments).
			in_framebuffer_format = framebuffer_format_create(Vector<AttachmentFormat>());
		}
		RETURN_VALUE_IF(!framebuffer_formats.has(in_framebuffer_format), RID());
		fb_format = framebuffer_formats[in_framebuffer_format];
	}

	// Validate shader vs. framebuffer.
	{
		RETURN_VALUE_IF_MSG(in_for_render_pass >= uint32_t(fb_format.E->key().passes.size()), RID(), "Render pass requested for pipeline creation (" + itos(in_for_render_pass) + ") is out of bounds");
		const FramebufferPass &pass = fb_format.E->key().passes[in_for_render_pass];
		uint32_t output_mask = 0;
		for (int i = 0; i < pass.color_attachments.size(); i++) {
			if (pass.color_attachments[i] != ATTACHMENT_UNUSED) {
				output_mask |= 1 << i;
			}
		}
		RETURN_VALUE_IF_MSG(shader->fragment_output_mask != output_mask, RID(),
				"Mismatch fragment shader output mask (" + itos(shader->fragment_output_mask) + ") and framebuffer color output mask (" + itos(output_mask) + ") when binding both in render pipeline.");
	}

	RenderingDeviceDriver::VertexFormatID driver_vertex_format;
	if (in_vertex_format != INVALID_ID) {
		// Uses vertices, else it does not.
		const VertexDescriptionCache *vd;
		{
			_THREAD_SAFE_METHOD_
			vd = vertex_formats.getptr(in_vertex_format);
		}
		RETURN_VALUE_IF_NULL(vd, RID());

		driver_vertex_format = vd->driver_id;

		// Validate with inputs.
		for (uint32_t i = 0; i < 64; i++) {
			if (!(shader->vertex_input_mask & ((uint64_t)1) << i)) {
				continue;
			}
			bool found = false;
			for (int j = 0; j < vd->vertex_formats.size(); j++) {
				if (vd->vertex_formats[j].location == i) {
					found = true;
					break;
				}
			}

			RETURN_VALUE_IF_MSG(!found, RID(),
					"Shader vertex input location (" + itos(i) + ") not provided in vertex input description for pipeline creation.");
		}

	} else {
		RETURN_VALUE_IF_MSG(shader->vertex_input_mask != 0, RID(),
				"Shader contains vertex inputs, but no vertex input description was provided for pipeline creation.");
	}

	RETURN_VALUE_IF_BAD_INDEX(in_render_primitive, RENDER_PRIMITIVE_MAX, RID());

	RETURN_VALUE_IF_BAD_INDEX(in_rasterization_state.cull_mode, 3, RID());

	if (in_multisample_state.sample_mask.size()) {
		// Use sample mask.
		RETURN_VALUE_IF((int)TEXTURE_SAMPLES_COUNT[in_multisample_state.sample_count] != in_multisample_state.sample_mask.size(), RID());
	}

	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.depth_compare_operator, COMPARE_OP_MAX, RID());

	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.front_op.fail, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.front_op.pass, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.front_op.depth_fail, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.front_op.compare, COMPARE_OP_MAX, RID());

	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.back_op.fail, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.back_op.pass, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.back_op.depth_fail, STENCIL_OP_MAX, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_depth_stencil_state.back_op.compare, COMPARE_OP_MAX, RID());

	RETURN_VALUE_IF_BAD_INDEX(in_blend_state.logic_op, LOGIC_OP_MAX, RID());

	const FramebufferPass &pass = fb_format.E->key().passes[in_for_render_pass];
	RETURN_VALUE_IF(in_blend_state.attachments.size() < pass.color_attachments.size(), RID());
	for (int i = 0; i < pass.color_attachments.size(); i++) {
		if (pass.color_attachments[i] != ATTACHMENT_UNUSED) {
			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].src_color_blend_factor, BLEND_FACTOR_MAX, RID());
			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].dst_color_blend_factor, BLEND_FACTOR_MAX, RID());
			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].color_blend_op, BLEND_OP_MAX, RID());

			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].src_alpha_blend_factor, BLEND_FACTOR_MAX, RID());
			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].dst_alpha_blend_factor, BLEND_FACTOR_MAX, RID());
			RETURN_VALUE_IF_BAD_INDEX(in_blend_state.attachments[i].alpha_blend_op, BLEND_OP_MAX, RID());
		}
	}

	for (int i = 0; i < shader->specialization_constants.size(); i++) {
		const ShaderSpecializationConstant &sc = shader->specialization_constants[i];
		for (int j = 0; j < in_specialization_constants.size(); j++) {
			const PipelineSpecializationConstant &psc = in_specialization_constants[j];
			if (psc.constant_id == sc.constant_id) {
				RETURN_VALUE_IF_MSG(psc.type != sc.type, RID(), "Specialization constant provided for id (" + itos(sc.constant_id) + ") is of the wrong type.");
				break;
			}
		}
	}

	RenderPipeline pipeline;
	pipeline.driver_id = driver->render_pipeline_create(
			shader->driver_id,
			driver_vertex_format,
			in_render_primitive,
			in_rasterization_state,
			in_multisample_state,
			in_depth_stencil_state,
			in_blend_state,
			pass.color_attachments,
			in_dynamic_state_flags,
			fb_format.render_pass,
			in_for_render_pass,
			in_specialization_constants);

	// Don't print error when it's expected.
	if (unlikely(!pipeline.driver_id && driver->get_driver_workarounds().dont_print_on_render_pipeline_creation_failure)) {
		return RID();
	}

	RETURN_VALUE_IF(!pipeline.driver_id, RID());

	if (pipeline_cache_enabled) {
		update_pipeline_cache();
	}

	pipeline.shader = in_shader;
	pipeline.shader_driver_id = shader->driver_id;
	pipeline.shader_layout_hash = shader->layout_hash;
	pipeline.set_formats = shader->set_formats;
	pipeline.push_constant_size = shader->push_constant_size;
	pipeline.stage_bits = shader->stage_bits;

#ifdef DEBUG_ENABLED
	pipeline.validation.dynamic_state = in_dynamic_state_flags;
	pipeline.validation.framebuffer_format = in_framebuffer_format;
	pipeline.validation.render_pass = in_for_render_pass;
	pipeline.validation.vertex_format = in_vertex_format;
	pipeline.validation.uses_restart_indices = in_render_primitive == RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX;

	static const uint32_t primitive_divisor[RENDER_PRIMITIVE_MAX] = {
		1, 2, 1, 1, 1, 3, 1, 1, 1, 1, 1
	};
	pipeline.validation.primitive_divisor = primitive_divisor[in_render_primitive];
	static const uint32_t primitive_minimum[RENDER_PRIMITIVE_MAX] = {
		1,
		2,
		2,
		2,
		2,
		3,
		3,
		3,
		3,
		3,
		1,
	};
	pipeline.validation.primitive_minimum = primitive_minimum[in_render_primitive];
#endif

	// Create ID to associate with this pipeline.
	RID id = render_pipeline_owner.make_rid(pipeline);
	{
		_THREAD_SAFE_METHOD_

#ifdef DEV_ENABLED
		set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
		// Now add all the dependencies.
		_add_dependency(id, in_shader);
	}

	return id;
}

bool RenderingDevice::render_pipeline_is_valid(RID in_pipeline) {
	_THREAD_SAFE_METHOD_

	return render_pipeline_owner.owns(in_pipeline);
}

RID RenderingDevice::compute_pipeline_create(RID in_shader, const Vector<PipelineSpecializationConstant> &in_specialization_constants) {
	Shader *shader;

	{
		_THREAD_SAFE_METHOD_

		// Needs a shader.
		shader = shader_owner.get_or_null(in_shader);
		RETURN_VALUE_IF_NULL(shader, RID());

		RETURN_VALUE_IF_MSG(shader->pipeline_type != PIPELINE_TYPE_COMPUTE, RID(),
				"Non-compute shaders can't be used in compute pipelines");
	}

	for (int i = 0; i < shader->specialization_constants.size(); i++) {
		const ShaderSpecializationConstant &sc = shader->specialization_constants[i];
		for (int j = 0; j < in_specialization_constants.size(); j++) {
			const PipelineSpecializationConstant &psc = in_specialization_constants[j];
			if (psc.constant_id == sc.constant_id) {
				RETURN_VALUE_IF_MSG(psc.type != sc.type, RID(), "Specialization constant provided for id (" + itos(sc.constant_id) + ") is of the wrong type.");
				break;
			}
		}
	}

	ComputePipeline pipeline;
	pipeline.driver_id = driver->compute_pipeline_create(shader->driver_id, in_specialization_constants);
	RETURN_VALUE_IF(!pipeline.driver_id, RID());

	if (pipeline_cache_enabled) {
		update_pipeline_cache();
	}

	pipeline.shader = in_shader;
	pipeline.shader_driver_id = shader->driver_id;
	pipeline.shader_layout_hash = shader->layout_hash;
	pipeline.set_formats = shader->set_formats;
	pipeline.push_constant_size = shader->push_constant_size;
	pipeline.local_group_size[0] = shader->compute_local_size[0];
	pipeline.local_group_size[1] = shader->compute_local_size[1];
	pipeline.local_group_size[2] = shader->compute_local_size[2];

	// Create ID to associate with this pipeline.
	RID id = compute_pipeline_owner.make_rid(pipeline);
	{
		_THREAD_SAFE_METHOD_

#ifdef DEV_ENABLED
		set_resource_name(id, "RID:" + itos(id.get_id()));
#endif
		// Now add all the dependencies.
		_add_dependency(id, in_shader);
	}

	return id;
}

bool RenderingDevice::compute_pipeline_is_valid(RID in_pipeline) {
	_THREAD_SAFE_METHOD_

	return compute_pipeline_owner.owns(in_pipeline);
}

Error RenderingDevice::_raytracing_pipeline_create_sbt_buffer(RenderingDeviceDriver::RaytracingPipelineID in_raytracing_pipeline, uint32_t in_raygen_shader_count, uint32_t in_miss_shader_count, Buffer &out_sbt_buffer) {
	// Ray generation and miss shader group handles are placed next to each other in the same buffer.

	uint32_t shader_group_handle_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_SIZE);
	uint32_t shader_group_handle_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_ALIGNMENT);
	uint32_t shader_group_base_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_BASE_ALIGNMENT);

	uint32_t shader_group_stride = STEPIFY(shader_group_handle_size, shader_group_handle_alignment);
	uint32_t raygen_shader_group_stride = STEPIFY(shader_group_stride, shader_group_base_alignment);

	// Make sure to reserve a full base-aligned slot for every raygen shader.
	uint32_t raygen_sbt_size = in_raygen_shader_count * raygen_shader_group_stride;
	uint32_t miss_sbt_offset = STEPIFY(raygen_sbt_size, shader_group_base_alignment);
	// Reserve handle-aligned slots for miss shaders.
	uint32_t miss_sbt_size = in_miss_shader_count * shader_group_stride;

	out_sbt_buffer.size = miss_sbt_offset + miss_sbt_size;
	out_sbt_buffer.driver_id = driver->buffer_create(out_sbt_buffer.size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT | RenderingDeviceDriver::BUFFER_USAGE_SHADER_BINDING_TABLE_BIT | RenderingDeviceDriver::BUFFER_USAGE_DEVICE_ADDRESS_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_GPU, frames_drawn);
	RETURN_VALUE_IF(!out_sbt_buffer.driver_id, ERR_CANT_CREATE);

	thread_local LocalVector<uint8_t> sbt_data;
	sbt_data.resize(out_sbt_buffer.size);

	thread_local LocalVector<uint32_t> raygen_shader_group_indices;
	raygen_shader_group_indices.resize(in_raygen_shader_count);
	for (uint32_t i = 0; i < in_raygen_shader_count; i++) {
		raygen_shader_group_indices[i] = i;
	}
	bool success = driver->raytracing_pipeline_get_shader_group_handles(in_raytracing_pipeline, 0, VectorView<uint32_t>(raygen_shader_group_indices), sbt_data.ptr(), raygen_shader_group_stride);
	if (unlikely(!success)) {
		driver->buffer_free(out_sbt_buffer.driver_id);
		RETURN_VALUE_AFTER_ERROR(ERR_CANT_CREATE);
	}

	thread_local LocalVector<uint32_t> miss_shader_group_indices;
	miss_shader_group_indices.resize(in_miss_shader_count);
	for (uint32_t i = 0; i < in_miss_shader_count; i++) {
		miss_shader_group_indices[i] = i;
	}
	success = driver->raytracing_pipeline_get_shader_group_handles(in_raytracing_pipeline, in_raygen_shader_count, VectorView<uint32_t>(miss_shader_group_indices), sbt_data.ptr() + miss_sbt_offset, shader_group_stride);
	if (unlikely(!success)) {
		driver->buffer_free(out_sbt_buffer.driver_id);
		RETURN_VALUE_AFTER_ERROR(ERR_CANT_CREATE);
	}

	Error err = _buffer_initialize(&out_sbt_buffer, sbt_data);
	if (unlikely(err != OK)) {
		driver->buffer_free(out_sbt_buffer.driver_id);
		RETURN_VALUE_AFTER_ERROR(err);
	}

	buffer_memory.add(out_sbt_buffer.size);

	return OK;
}

RID RenderingDevice::raytracing_pipeline_create(Span<PipelineShader> in_raygen_shaders, Span<PipelineShader> in_miss_shaders, Span<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth) {
	RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE) && !has_feature(SUPPORTS_RAY_QUERY), RID(), "The current rendering device has neither raytracing pipeline nor ray query support.");

	struct PipelineShaderKey : PipelineShader {
		ShaderStage shader_stage = {};

		uint32_t hash() const {
			uint32_t h = hash_murmur3_one_64(shader.get_id());
			h = hash_murmur3_one_32(shader_stage, h);

			for (uint32_t i = 0; i < specialization_constants.size(); i++) {
				const PipelineSpecializationConstant &specialization_constant = specialization_constants[i];
				h = hash_murmur3_one_32(specialization_constant.type, h);
				h = hash_murmur3_one_32(specialization_constant.constant_id, h);
				h = hash_murmur3_one_32(specialization_constant.int_value, h);
			}

			return hash_fmix32(h);
		}

		bool operator==(const PipelineShaderKey &in_rhs) const {
			if (shader != in_rhs.shader) {
				return false;
			}
			if (shader_stage != in_rhs.shader_stage) {
				return false;
			}
			if (specialization_constants != in_rhs.specialization_constants) {
				return false;
			}
			return true;
		}
	};

	thread_local LocalVector<RenderingDeviceDriver::PipelineShader> shaders;
	thread_local AHashMap<PipelineShaderKey, uint32_t> shader_indices;
	thread_local LocalVector<uint32_t> raygen_and_miss_shader_indices;
	thread_local LocalVector<RenderingDeviceDriver::HitGroup> hit_groups;
	shaders.clear();
	shader_indices.clear();
	raygen_and_miss_shader_indices.clear();
	hit_groups.clear();

	RID layout_defining_shader_rid;
	Shader *layout_defining_shader = nullptr;

	auto _get_shader_index = [&](const PipelineShader &in_shader, ShaderStage in_shader_stage) -> uint32_t {
		PipelineShaderKey shader_key;
		shader_key.shader = in_shader.shader;
		shader_key.specialization_constants = in_shader.specialization_constants;
		shader_key.shader_stage = in_shader_stage;

		uint32_t &index = shader_indices[shader_key];
		if (!index) {
			Shader *shader = shader_owner.get_or_null(in_shader.shader);
			RETURN_VALUE_IF_NULL(shader, UINT32_MAX);
			RETURN_VALUE_IF_MSG(shader->pipeline_type != PIPELINE_TYPE_RAYTRACING, UINT32_MAX, "Only raytracing shaders can be used in raytracing pipelines.");
			RETURN_VALUE_IF_MSG(!(shader->stages_bits & (1 << in_shader_stage)), UINT32_MAX, "Shader does not contain the required stage.");

			for (int i = 0; i < shader->specialization_constants.size(); i++) {
				const ShaderSpecializationConstant &sc = shader->specialization_constants[i];
				for (int j = 0; j < in_shader.specialization_constants.size(); j++) {
					const PipelineSpecializationConstant &psc = in_shader.specialization_constants[j];
					if (psc.constant_id == sc.constant_id) {
						RETURN_VALUE_IF_MSG(psc.type != sc.type, UINT32_MAX, "Specialization constant provided for id (" + itos(sc.constant_id) + ") is of the wrong type.");
						break;
					}
				}
			}

			if (layout_defining_shader) {
				bool compatible_layout = true;

				for (uint32_t i = 0; i < MIN(layout_defining_shader->set_formats.size(), shader->set_formats.size()); i++) {
					if (layout_defining_shader->set_formats[i] != shader->set_formats[i]) {
						compatible_layout = false;
						break;
					}
				}

				if (layout_defining_shader->push_constant_size != shader->push_constant_size || layout_defining_shader->push_constant_stages != shader->push_constant_stages) {
					compatible_layout = false;
				}

				RETURN_VALUE_IF_MSG(!compatible_layout, UINT32_MAX, "All shaders must have compatible layouts.");
			}

			if (!layout_defining_shader || layout_defining_shader->set_formats.size() < shader->set_formats.size()) {
				layout_defining_shader_rid = in_shader.shader;
				layout_defining_shader = shader;
			}

			index = shaders.size() + 1;

			RenderingDeviceDriver::PipelineShader rdd_shader;
			rdd_shader.shader = shader->driver_id;
			rdd_shader.shader_stage = in_shader_stage;
			rdd_shader.specialization_constants = in_shader.specialization_constants;
			shaders.push_back(rdd_shader);
		}

		return index - 1;
	};

	for (uint32_t i = 0; i < in_raygen_shaders.size(); i++) {
		uint32_t raygen_shader_index = _get_shader_index(in_raygen_shaders[i], SHADER_STAGE_RAYGEN);
		RETURN_VALUE_IF(raygen_shader_index == UINT32_MAX, RID());

		raygen_and_miss_shader_indices.push_back(raygen_shader_index);
	}

	for (uint32_t i = 0; i < in_miss_shaders.size(); i++) {
		uint32_t miss_shader_index = _get_shader_index(in_miss_shaders[i], SHADER_STAGE_MISS);
		RETURN_VALUE_IF(miss_shader_index == UINT32_MAX, RID());

		raygen_and_miss_shader_indices.push_back(miss_shader_index);
	}

	for (uint32_t i = 0; i < in_hit_groups.size(); i++) {
		const HitGroup &hit_group = in_hit_groups[i];

		RenderingDeviceDriver::HitGroup rdd_hit_group;

		if (hit_group.closest_hit_shader.is_valid()) {
			rdd_hit_group.closest_hit_shader_index = _get_shader_index(hit_group.closest_hit_shader, SHADER_STAGE_CLOSEST_HIT);
			RETURN_VALUE_IF(rdd_hit_group.closest_hit_shader_index == UINT32_MAX, RID());
		}

		if (hit_group.any_hit_shader.is_valid()) {
			rdd_hit_group.any_hit_shader_index = _get_shader_index(hit_group.any_hit_shader, SHADER_STAGE_ANY_HIT);
			RETURN_VALUE_IF(rdd_hit_group.any_hit_shader_index == UINT32_MAX, RID());
		}

		if (hit_group.intersection_shader.is_valid()) {
			rdd_hit_group.intersection_shader_index = _get_shader_index(hit_group.intersection_shader, SHADER_STAGE_INTERSECTION);
			RETURN_VALUE_IF(rdd_hit_group.intersection_shader_index == UINT32_MAX, RID());
		}

		hit_groups.push_back(rdd_hit_group);
	}

	RETURN_VALUE_IF_NULL(layout_defining_shader, RID());

	RaytracingPipeline pipeline;
	pipeline.driver_id = driver->raytracing_pipeline_create(
			shaders,
			VectorView(raygen_and_miss_shader_indices.ptr(), in_raygen_shaders.size()),
			VectorView(raygen_and_miss_shader_indices.ptr() + in_raygen_shaders.size(), in_miss_shaders.size()),
			hit_groups,
			in_max_trace_recursion_depth,
			layout_defining_shader->driver_id);

	RETURN_VALUE_IF(!pipeline.driver_id, RID());

	if (pipeline_cache_enabled) {
		update_pipeline_cache();
	}

	pipeline.layout_defining_shader = layout_defining_shader_rid;
	pipeline.layout_defining_shader_driver_id = layout_defining_shader->driver_id;
	pipeline.layout_defining_shader_layout_hash = layout_defining_shader->layout_hash;
	pipeline.set_formats = layout_defining_shader->set_formats;
	pipeline.push_constant_size = layout_defining_shader->push_constant_size;

	Error err = _raytracing_pipeline_create_sbt_buffer(pipeline.driver_id, in_raygen_shaders.size(), in_miss_shaders.size(), pipeline.sbt_buffer);
	if (unlikely(err != OK)) {
		driver->raytracing_pipeline_free(pipeline.driver_id);
		RETURN_VALUE_AFTER_ERROR(RID());
	}

	pipeline.raygen_shader_count = in_raygen_shaders.size();
	pipeline.miss_shader_count = in_miss_shaders.size();
	pipeline.hit_group_count = in_hit_groups.size();

	// Create ID to associate with this pipeline.
	RID id = raytracing_pipeline_owner.make_rid(pipeline);
#ifdef DEV_ENABLED
	set_resource_name(id, "RID:" + itos(id.get_id()));
#endif

	// Now add all the dependencies.
	for (uint32_t i = 0; i < in_raygen_shaders.size(); i++) {
		_add_dependency(id, in_raygen_shaders[i].shader);
	}
	for (uint32_t i = 0; i < in_miss_shaders.size(); i++) {
		_add_dependency(id, in_miss_shaders[i].shader);
	}
	for (uint32_t i = 0; i < in_hit_groups.size(); i++) {
		const HitGroup &hit_group = in_hit_groups[i];

		if (hit_group.closest_hit_shader.is_valid()) {
			_add_dependency(id, hit_group.closest_hit_shader.shader);
		}

		if (hit_group.any_hit_shader.is_valid()) {
			_add_dependency(id, hit_group.any_hit_shader.shader);
		}

		if (hit_group.intersection_shader.is_valid()) {
			_add_dependency(id, hit_group.intersection_shader.shader);
		}
	}

	return id;
}

bool RenderingDevice::raytracing_pipeline_is_valid(RID in_pipeline) {
	return raytracing_pipeline_owner.owns(in_pipeline);
}

/****************/
/**** SCREEN ****/
/****************/

uint32_t RenderingDevice::_get_swap_chain_desired_count() const {
	return MAX(2U, uint32_t(GET_PROJECT_SETTING_CACHED(uint32_t, "rendering/rendering_device/vsync/swapchain_image_count")));
}

Error RenderingDevice::screen_create(DisplaySystemEnums::WindowID in_screen) {
	_THREAD_SAFE_METHOD_

	RenderingContextDriver::SurfaceID surface = context->surface_get_from_window(in_screen);
	RETURN_VALUE_IF_MSG(surface == 0, ERR_CANT_CREATE, "A surface was not created for the screen.");

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it != screen_swap_chains.end(), ERR_CANT_CREATE, "A swap chain was already created for the screen.");

	RenderingDeviceDriver::SwapChainID swap_chain = driver->swap_chain_create(surface);
	RETURN_VALUE_IF_MSG(swap_chain.id == 0, ERR_CANT_CREATE, "Unable to create swap chain.");

	screen_swap_chains[in_screen] = swap_chain;

	return OK;
}

Error RenderingDevice::screen_prepare_for_drawing(DisplaySystemEnums::WindowID in_screen) {
	_THREAD_SAFE_METHOD_

	// After submitting work, acquire the swapchain image(s).
	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), ERR_CANT_CREATE, "A swap chain was not created for the screen.");

	// Erase the framebuffer corresponding to this screen from the map in case any of the operations fail.
	screen_framebuffers.erase(in_screen);

	// If this frame has already queued this swap chain for presentation, we present it and remove it from the pending list.
	uint32_t to_present_index = 0;
	while (to_present_index < frames[frame].swap_chains_to_present.size()) {
		if (frames[frame].swap_chains_to_present[to_present_index] == it->value) {
			driver->command_queue_execute_and_present(present_queue, {}, {}, {}, {}, it->value);
			frames[frame].swap_chains_to_present.remove_at(to_present_index);
		} else {
			to_present_index++;
		}
	}

	bool resize_required = false;
	RenderingDeviceDriver::FramebufferID framebuffer = driver->swap_chain_acquire_framebuffer(main_queue, it->value, resize_required);
	if (resize_required) {
		// Flush everything so nothing can be using the swap chain before resizing it.
		_flush_and_stall_for_all_frames();

		Error err = driver->swap_chain_resize(main_queue, it->value, _get_swap_chain_desired_count());
		if (err != OK) {
			// Resize is allowed to fail silently because the window can be minimized.
			return err;
		}

		framebuffer = driver->swap_chain_acquire_framebuffer(main_queue, it->value, resize_required);
	}

	if (framebuffer.id == 0) {
		// Some drivers like NVIDIA are fast enough to invalidate the swap chain between resizing and acquisition (GH-94104).
		// This typically occurs during continuous window resizing operations, especially if done quickly.
		// Allow this to fail silently since it has no visual consequences.
		return ERR_CANT_CREATE;
	}

	// Store the framebuffer that will be used next to draw to this screen.
	screen_framebuffers[in_screen] = framebuffer;
	frames[frame].swap_chains_to_present.push_back(it->value);

	return OK;
}

int RenderingDevice::screen_get_width(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	RenderingContextDriver::SurfaceID surface = context->surface_get_from_window(in_screen);
	RETURN_VALUE_IF_MSG(surface == 0, 0, "A surface was not created for the screen.");
	return context->surface_get_width(surface);
}

int RenderingDevice::screen_get_height(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	RenderingContextDriver::SurfaceID surface = context->surface_get_from_window(in_screen);
	RETURN_VALUE_IF_MSG(surface == 0, 0, "A surface was not created for the screen.");
	return context->surface_get_height(surface);
}

int RenderingDevice::screen_get_pre_rotation_degrees(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), ERR_CANT_CREATE, "A swap chain was not created for the screen.");

	return driver->swap_chain_get_pre_rotation_degrees(it->value);
}

RenderingDevice::FramebufferFormatID RenderingDevice::screen_get_framebuffer_format(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), INVALID_ID, "Screen was never prepared.");

	DataFormat format = driver->swap_chain_get_format(it->value);
	RETURN_VALUE_IF(format == DATA_FORMAT_MAX, INVALID_ID);

	AttachmentFormat attachment;
	attachment.format = format;
	attachment.samples = TEXTURE_SAMPLES_1;
	attachment.usage_flags = TEXTURE_USAGE_COLOR_ATTACHMENT_BIT;
	Vector<AttachmentFormat> screen_attachment;
	screen_attachment.push_back(attachment);
	return const_cast<RenderingDevice *>(this)->framebuffer_format_create(screen_attachment);
}

RenderingDevice::ColorSpace RenderingDevice::screen_get_color_space(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), COLOR_SPACE_MAX, "Screen was never prepared.");

	ColorSpace color_space = driver->swap_chain_get_color_space(it->value);
	RETURN_VALUE_IF_MSG(color_space == COLOR_SPACE_MAX, COLOR_SPACE_MAX, "Unknown color space.");
	return color_space;
}

bool RenderingDevice::screen_get_hdr_output_supported(DisplaySystemEnums::WindowID in_screen) const {
	_THREAD_SAFE_METHOD_

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), false, "Screen was never prepared.");

	return driver->swap_chain_get_hdr_output_supported(it->value);
}

Error RenderingDevice::screen_free(DisplaySystemEnums::WindowID in_screen) {
	_THREAD_SAFE_METHOD_

	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator it = screen_swap_chains.find(in_screen);
	RETURN_VALUE_IF_MSG(it == screen_swap_chains.end(), FAILED, "Screen was never created.");

	// Flush everything so nothing can be using the swap chain before erasing it.
	_flush_and_stall_for_all_frames();

	const DisplaySystemEnums::WindowID screen = it->key;
	const RenderingDeviceDriver::SwapChainID swap_chain = it->value;
	driver->swap_chain_free(swap_chain);
	screen_framebuffers.erase(screen);
	screen_swap_chains.erase(screen);

	return OK;
}

/*******************/
/**** DRAW LIST ****/
/*******************/

RenderingDevice::DrawListID RenderingDevice::draw_list_begin_for_screen(DisplaySystemEnums::WindowID in_screen, const Color &in_clear_color) {
	ERR_RENDER_THREAD_GUARD_V(INVALID_ID);

	RETURN_VALUE_IF_MSG(draw_list.active, INVALID_ID, "Only one draw list can be active at the same time.");
	RETURN_VALUE_IF_MSG(compute_list.active, INVALID_ID, "Only one draw/compute list can be active at the same time.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, INVALID_ID, "Only one draw/raytracing list can be active at the same time.");

	RenderingContextDriver::SurfaceID surface = context->surface_get_from_window(in_screen);
	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID>::ConstIterator sc_it = screen_swap_chains.find(in_screen);
	HashMap<DisplaySystemEnums::WindowID, RenderingDeviceDriver::FramebufferID>::ConstIterator fb_it = screen_framebuffers.find(in_screen);
	RETURN_VALUE_IF_MSG(surface == 0, 0, "A surface was not created for the screen.");
	RETURN_VALUE_IF_MSG(sc_it == screen_swap_chains.end(), INVALID_ID, "Screen was never prepared.");
	RETURN_VALUE_IF_MSG(fb_it == screen_framebuffers.end(), INVALID_ID, "Framebuffer was never prepared.");

	Rect2i viewport = Rect2i(0, 0, context->surface_get_width(surface), context->surface_get_height(surface));

	_draw_list_start(viewport);
#ifdef DEBUG_ENABLED
	draw_list_framebuffer_format = screen_get_framebuffer_format(in_screen);
#endif
	draw_list_subpass_count = 1;

	RenderingDeviceDriver::RenderPassClearValue clear_value;
	clear_value.color = in_clear_color;

	RenderingDeviceDriver::RenderPassID render_pass = driver->swap_chain_get_render_pass(sc_it->value);
	draw_graph.add_draw_list_begin(render_pass, fb_it->value, viewport, RDG::ATTACHMENT_OPERATION_CLEAR, clear_value, RenderingDeviceDriver::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, RenderingDeviceDriver::BreadcrumbMarker::BLIT_PASS, split_swapchain_into_its_own_cmd_buffer);

	draw_graph.add_draw_list_set_viewport(viewport);
	draw_graph.add_draw_list_set_scissor(viewport);

	return int64_t(ID_TYPE_DRAW_LIST) << ID_BASE_SHIFT;
}

RenderingDevice::DrawListID RenderingDevice::_draw_list_begin_bind(RID in_framebuffer, BitField<DrawFlags> in_draw_flags, const Vector<Color> &in_clear_color_values, float in_clear_depth_value, uint32_t in_clear_stencil_value, const Rect2 &in_region_arg, uint32_t in_breadcrumb) {
	return draw_list_begin(in_framebuffer, in_draw_flags, in_clear_color_values, in_clear_depth_value, in_clear_stencil_value, in_region_arg, in_breadcrumb);
}

RenderingDevice::DrawListID RenderingDevice::draw_list_begin(RID in_framebuffer, BitField<DrawFlags> in_draw_flags, VectorView<Color> in_clear_color_values, float in_clear_depth_value, uint32_t in_clear_stencil_value, const Rect2 &in_region_arg, uint32_t in_breadcrumb) {
	ERR_RENDER_THREAD_GUARD_V(INVALID_ID);

	RETURN_VALUE_IF_MSG(draw_list.active, INVALID_ID, "Only one draw list can be active at the same time.");

	Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_framebuffer);
	RETURN_VALUE_IF_NULL(framebuffer, INVALID_ID);

	const FramebufferFormatKey *framebuffer_key;
	{
		_THREAD_SAFE_METHOD_
		framebuffer_key = &framebuffer_formats[framebuffer->format_id].E->key();
	}

	Point2i viewport_offset;
	Point2i viewport_size = framebuffer->size;

	if (in_region_arg != Rect2() && in_region_arg != Rect2(Vector2(), viewport_size)) { // Check custom region.
		Rect2i viewport(viewport_offset, viewport_size);
		Rect2i regioni = in_region_arg;
		if (!((regioni.position.x >= viewport.position.x) && (regioni.position.y >= viewport.position.y) &&
					((regioni.position.x + regioni.size.x) <= (viewport.position.x + viewport.size.x)) &&
					((regioni.position.y + regioni.size.y) <= (viewport.position.y + viewport.size.y)))) {
			RETURN_VALUE_AFTER_ERROR_MSG(INVALID_ID, "When supplying a custom region, it must be contained within the framebuffer rectangle");
		}

		viewport_offset = regioni.position;
		viewport_size = regioni.size;
	}

	thread_local LocalVector<RDG::AttachmentOperation> operations;
	thread_local LocalVector<RenderingDeviceDriver::RenderPassClearValue> clear_values;
	thread_local LocalVector<RDG::ResourceTracker *> resource_trackers;
	thread_local LocalVector<RDG::ResourceUsage> resource_usages;
	BitField<RenderingDeviceDriver::PipelineStageBits> stages = {};
	operations.resize(framebuffer->texture_ids.size());
	clear_values.resize(framebuffer->texture_ids.size());
	resource_trackers.clear();
	resource_usages.clear();
	stages.clear();

	uint32_t color_index = 0;
	for (int i = 0; i < framebuffer->texture_ids.size(); i++) {
		RID texture_rid = framebuffer->texture_ids[i];
		Texture *texture = texture_owner.get_or_null(texture_rid);
		if (texture == nullptr) {
			operations[i] = RDG::ATTACHMENT_OPERATION_DEFAULT;
			clear_values[i] = RenderingDeviceDriver::RenderPassClearValue();
			continue;
		}

		// Clear the texture if the driver requires it during its first use.
		_texture_check_pending_clear(texture_rid, texture);

		// Indicate the texture will get modified for the shared texture fallback.
		_texture_update_shared_fallback(texture_rid, texture, true);

		RDG::AttachmentOperation operation = RDG::ATTACHMENT_OPERATION_DEFAULT;
		RenderingDeviceDriver::RenderPassClearValue clear_value;
		if (framebuffer_key->vrs_attachment == i && (texture->usage_flags & TEXTURE_USAGE_VRS_ATTACHMENT_BIT)) {
			resource_trackers.push_back(texture->draw_tracker);
			resource_usages.push_back(_vrs_usage_from_method(framebuffer_key->vrs_method));
			stages.set_flag(_vrs_stages_from_method(framebuffer_key->vrs_method));
		} else if (texture->usage_flags & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT) {
			if (in_draw_flags.has_flag(DrawFlags(DRAW_CLEAR_COLOR_0 << color_index))) {
				RETURN_VALUE_IF_MSG(color_index >= in_clear_color_values.size(), INVALID_ID, vformat("Color texture (%d) was specified to be cleared but no color value was provided.", color_index));
				operation = RDG::ATTACHMENT_OPERATION_CLEAR;
				clear_value.color = in_clear_color_values[color_index];
			} else if (in_draw_flags.has_flag(DrawFlags(DRAW_IGNORE_COLOR_0 << color_index))) {
				operation = RDG::ATTACHMENT_OPERATION_IGNORE;
			}

			resource_trackers.push_back(texture->draw_tracker);
			resource_usages.push_back(RDG::RESOURCE_USAGE_ATTACHMENT_COLOR_READ_WRITE);
			stages.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
			color_index++;
		} else if (texture->usage_flags & (TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT)) {
			if (in_draw_flags.has_flag(DRAW_CLEAR_DEPTH) || in_draw_flags.has_flag(DRAW_CLEAR_STENCIL)) {
				operation = RDG::ATTACHMENT_OPERATION_CLEAR;
				clear_value.depth = in_clear_depth_value;
				clear_value.stencil = in_clear_stencil_value;
			} else if (in_draw_flags.has_flag(DRAW_IGNORE_DEPTH) || in_draw_flags.has_flag(DRAW_IGNORE_STENCIL)) {
				operation = RDG::ATTACHMENT_OPERATION_IGNORE;
			}

			resource_trackers.push_back(texture->draw_tracker);
			resource_usages.push_back(RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE);
			stages.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);
			stages.set_flag(RenderingDeviceDriver::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);
		}

		operations[i] = operation;
		clear_values[i] = clear_value;
	}

	draw_graph.add_draw_list_begin(framebuffer->framebuffer_cache, Rect2i(viewport_offset, viewport_size), operations, clear_values, stages, in_breadcrumb);
	draw_graph.add_draw_list_usages(resource_trackers, resource_usages);

	// Mark textures as bound.
	draw_list_bound_textures.clear();

	for (int i = 0; i < framebuffer->texture_ids.size(); i++) {
		Texture *texture = texture_owner.get_or_null(framebuffer->texture_ids[i]);
		if (texture == nullptr) {
			continue;
		}

		texture->bound = true;
		draw_list_bound_textures.push_back(framebuffer->texture_ids[i]);
	}

	_draw_list_start(Rect2i(viewport_offset, viewport_size));
#ifdef DEBUG_ENABLED
	draw_list_framebuffer_format = framebuffer->format_id;
#endif
	draw_list_current_subpass = 0;
	draw_list_subpass_count = framebuffer_key->passes.size();

	Rect2i viewport_rect(viewport_offset, viewport_size);
	draw_graph.add_draw_list_set_viewport(viewport_rect);
	draw_graph.add_draw_list_set_scissor(viewport_rect);

	return int64_t(ID_TYPE_DRAW_LIST) << ID_BASE_SHIFT;
}

void RenderingDevice::draw_list_set_blend_constants(DrawListID in_list_arg, const Color &in_color) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	draw_graph.add_draw_list_set_blend_constants(in_color);
}

void RenderingDevice::draw_list_bind_render_pipeline(DrawListID in_list_arg, RID in_render_pipeline) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	const RenderPipeline *pipeline = render_pipeline_owner.get_or_null(in_render_pipeline);
	RETURN_IF_NULL(pipeline);
#ifdef DEBUG_ENABLED
	RETURN_IF(pipeline->validation.framebuffer_format != draw_list_framebuffer_format && pipeline->validation.render_pass != draw_list_current_subpass);
#endif

	if (in_render_pipeline == draw_list.state.pipeline) {
		return; // Redundant state, return.
	}

	draw_list.state.pipeline = in_render_pipeline;

	draw_graph.add_draw_list_bind_pipeline(pipeline->driver_id, pipeline->stage_bits);

	if (draw_list.state.pipeline_shader != pipeline->shader) {
		// Shader changed, so descriptor sets may become incompatible.

		uint32_t pcount = pipeline->set_formats.size(); // Formats count in this pipeline.
		draw_list.state.set_count = MAX(draw_list.state.set_count, pcount);
		const uint32_t *pformats = pipeline->set_formats.ptr(); // Pipeline set formats.

		uint32_t first_invalid_set = UINT32_MAX; // All valid by default.
		if (pipeline->push_constant_size != draw_list.state.pipeline_push_constant_size) {
			// All sets must be invalidated as the pipeline layout is not compatible if the push constant range is different.
			draw_list.state.pipeline_push_constant_size = pipeline->push_constant_size;
			first_invalid_set = 0;
		} else {
			switch (driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_CHANGE_INVALIDATION)) {
				case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_BOUND_UNIFORM_SETS: {
					first_invalid_set = 0;
				} break;
				case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_INCOMPATIBLE_SETS_PLUS_CASCADE: {
					for (uint32_t i = 0; i < pcount; i++) {
						if (draw_list.state.sets[i].pipeline_expected_format != pformats[i]) {
							first_invalid_set = i;
							break;
						}
					}
				} break;
				case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_OR_NONE_ACCORDING_TO_LAYOUT_HASH: {
					if (draw_list.state.pipeline_shader_layout_hash != pipeline->shader_layout_hash) {
						first_invalid_set = 0;
					}
				} break;
			}
		}

		if (pipeline->push_constant_size) {
#ifdef DEBUG_ENABLED
			draw_list.validation.pipeline_push_constant_supplied = false;
#endif
		}

		for (uint32_t i = 0; i < pcount; i++) {
			draw_list.state.sets[i].bound = draw_list.state.sets[i].bound && i < first_invalid_set;
			draw_list.state.sets[i].pipeline_expected_format = pformats[i];
		}

		for (uint32_t i = pcount; i < draw_list.state.set_count; i++) {
			// Unbind the ones above (not used) if exist.
			draw_list.state.sets[i].bound = false;
		}

		draw_list.state.set_count = pcount; // Update set count.

		draw_list.state.pipeline_shader = pipeline->shader;
		draw_list.state.pipeline_shader_driver_id = pipeline->shader_driver_id;
		draw_list.state.pipeline_shader_layout_hash = pipeline->shader_layout_hash;
	}

#ifdef DEBUG_ENABLED
	// Update render pass pipeline info.
	draw_list.validation.pipeline_active = true;
	draw_list.validation.pipeline_dynamic_state = pipeline->validation.dynamic_state;
	draw_list.validation.pipeline_vertex_format = pipeline->validation.vertex_format;
	draw_list.validation.pipeline_uses_restart_indices = pipeline->validation.uses_restart_indices;
	draw_list.validation.pipeline_primitive_divisor = pipeline->validation.primitive_divisor;
	draw_list.validation.pipeline_primitive_minimum = pipeline->validation.primitive_minimum;
	draw_list.validation.pipeline_push_constant_size = pipeline->push_constant_size;
#endif
}

void RenderingDevice::draw_list_bind_uniform_set(DrawListID in_list_arg, RID in_uniform_set, uint32_t in_index) {
	ERR_RENDER_THREAD_GUARD();

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_index >= driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS) || in_index >= MAX_UNIFORM_SETS,
			"Attempting to bind a descriptor set (" + itos(in_index) + ") greater than what the hardware supports (" + itos(driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS)) + ").");
#endif

	RETURN_IF(!draw_list.active);

	const UniformSet *uniform_set = uniform_set_owner.get_or_null(in_uniform_set);
	RETURN_IF_NULL(uniform_set);

	if (in_index > draw_list.state.set_count) {
		draw_list.state.set_count = in_index;
	}

	draw_list.state.sets[in_index].uniform_set_driver_id = uniform_set->driver_id; // Update set pointer.
	draw_list.state.sets[in_index].bound = false; // Needs rebind.
	draw_list.state.sets[in_index].uniform_set_format = uniform_set->format;
	draw_list.state.sets[in_index].uniform_set = in_uniform_set;

#ifdef DEBUG_ENABLED
	{ // Validate that textures bound are not attached as framebuffer bindings.
		uint32_t attachable_count = uniform_set->attachable_textures.size();
		const UniformSet::AttachableTexture *attachable_ptr = uniform_set->attachable_textures.ptr();
		uint32_t bound_count = draw_list_bound_textures.size();
		const RID *bound_ptr = draw_list_bound_textures.ptr();
		for (uint32_t i = 0; i < attachable_count; i++) {
			for (uint32_t j = 0; j < bound_count; j++) {
				RETURN_IF_MSG(attachable_ptr[i].texture == bound_ptr[j],
						"Attempted to use the same texture in framebuffer attachment and a uniform (set: " + itos(in_index) + ", binding: " + itos(attachable_ptr[i].bind) + "), this is not allowed.");
			}
		}
	}
#endif
}

void RenderingDevice::draw_list_bind_vertex_array(DrawListID in_list_arg, RID in_vertex_array) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	VertexArray *vertex_array = vertex_array_owner.get_or_null(in_vertex_array);
	RETURN_IF_NULL(vertex_array);

	if (draw_list.state.vertex_array == in_vertex_array) {
		return; // Already set.
	}

	_check_transfer_worker_vertex_array(vertex_array);

	draw_list.state.vertex_array = in_vertex_array;

#ifdef DEBUG_ENABLED
	draw_list.validation.vertex_format = vertex_array->description;
	draw_list.validation.vertex_max_instances_allowed = vertex_array->max_instances_allowed;
#endif
	draw_list.validation.vertex_array_size = vertex_array->vertex_count;

	draw_graph.add_draw_list_bind_vertex_buffers(vertex_array->buffers, vertex_array->offsets);

	for (int i = 0; i < vertex_array->draw_trackers.size(); i++) {
		draw_graph.add_draw_list_usage(vertex_array->draw_trackers[i], RDG::RESOURCE_USAGE_VERTEX_BUFFER_READ);
	}
}

void RenderingDevice::draw_list_bind_vertex_buffers_format(DrawListID in_list_arg, VertexFormatID in_vertex_format, uint32_t in_vertex_count, const Span<RID> &in_vertex_buffers, const Span<uint64_t> &in_offsets) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	const VertexDescriptionCache *vertex_description;
	{
		_THREAD_SAFE_METHOD_
		vertex_description = vertex_formats.getptr(in_vertex_format);
	}
	RETURN_IF_NULL_MSG(vertex_description, "Supplied vertex format does not exist.");

	Span<uint64_t> offsets_span = in_offsets;
	FixedVector<uint64_t, 32> offsets;
	if (offsets_span.is_empty()) {
		offsets.resize_initialized(in_vertex_buffers.size());
		offsets_span = offsets;
	} else {
		RETURN_IF_MSG(offsets_span.size() != in_vertex_buffers.size(),
				"Number of vertex buffer offsets (" + itos(offsets_span.size()) + ") does not match number of vertex buffers (" + itos(in_vertex_buffers.size()) + ").");
	}

	FixedVector<RenderingDeviceDriver::BufferID, 32> driver_buffers;
	driver_buffers.resize_initialized(in_vertex_buffers.size());

	FixedVector<RDG::ResourceTracker *, 32> draw_trackers;

#if DEBUG_ENABLED
	uint32_t max_instances_allowed = 0xFFFFFFFF;
#endif

	for (uint32_t i = 0; i < in_vertex_buffers.size(); i++) {
		RID buffer_rid = in_vertex_buffers[i];
		if (buffer_rid.is_null()) {
			// The buffer array can be sparse.
			continue;
		}
		RETURN_IF_MSG(!vertex_buffer_owner.owns(buffer_rid), "Vertex buffer at index " + itos(i) + " is invalid.");

		Buffer *buffer = vertex_buffer_owner.get_or_null(buffer_rid);
		RETURN_IF_NULL(buffer);

		_check_transfer_worker_buffer(buffer);

#if DEBUG_ENABLED
		uint64_t binding_offset = offsets_span[i];
		RETURN_IF_MSG(binding_offset > buffer->size, "Vertex buffer offset for attachment (" + itos(i) + ") exceeds buffer size.");

		const VertexAttribute &attribute = vertex_description->vertex_formats[i];
		uint32_t element_size = get_format_vertex_size(attribute.format);
		RETURN_IF_MSG(element_size == 0, "Vertex attribute format for attachment (" + itos(i) + ") is invalid.");

		uint64_t attribute_offset = binding_offset + attribute.offset;
		RETURN_IF_MSG(attribute_offset > buffer->size, "Vertex attribute offset for attachment (" + itos(i) + ") exceeds buffer size.");
		RETURN_IF_MSG(attribute_offset + element_size > buffer->size,
				"Vertex buffer (" + itos(i) + ") will read past the end of the buffer.");

		if (attribute.frequency == VERTEX_FREQUENCY_VERTEX) {
			RETURN_IF_MSG(in_vertex_count == 0, "Vertex count must be greater than 0 when binding vertex buffers.");

			uint64_t required_size = attribute_offset + element_size;
			if (in_vertex_count > 1) {
				required_size += uint64_t(attribute.stride) * (uint64_t(in_vertex_count) - 1);
			}

			RETURN_IF_MSG(required_size > buffer->size,
					"Vertex buffer (" + itos(i) + ") will read past the end of the buffer.");
		} else {
			uint64_t available = buffer->size - attribute_offset;
			RETURN_IF_MSG(available < element_size,
					"Vertex buffer (" + itos(i) + ") uses instancing, but it's just too small.");

			uint32_t instances_allowed = attribute.stride == 0 ? 0 : uint32_t(buffer->size / attribute.stride);
			max_instances_allowed = MIN(instances_allowed, max_instances_allowed);
		}
#endif

		driver_buffers[i] = buffer->driver_id;

		if (buffer->draw_tracker != nullptr) {
			draw_trackers.push_back(buffer->draw_tracker);
		}
	}

	draw_list.state.vertex_array = RID();

	draw_graph.add_draw_list_bind_vertex_buffers(driver_buffers, offsets_span);

	for (RDG::ResourceTracker *tracker : draw_trackers) {
		draw_graph.add_draw_list_usage(tracker, RDG::RESOURCE_USAGE_VERTEX_BUFFER_READ);
	}

	draw_list.validation.vertex_array_size = in_vertex_count;

#ifdef DEBUG_ENABLED
	draw_list.validation.vertex_format = in_vertex_format;
	draw_list.validation.vertex_max_instances_allowed = max_instances_allowed;
#endif
}

void RenderingDevice::draw_list_bind_index_array(DrawListID in_list_arg, RID in_index_array) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	IndexArray *index_array = index_array_owner.get_or_null(in_index_array);
	RETURN_IF_NULL(index_array);

	if (draw_list.state.index_array == in_index_array) {
		return; // Already set.
	}

	_check_transfer_worker_index_array(index_array);

	draw_list.state.index_array = in_index_array;
#ifdef DEBUG_ENABLED
	draw_list.validation.index_array_max_index = index_array->max_index;
#endif
	draw_list.validation.index_array_count = index_array->indices;

	const uint64_t offset_bytes = index_array->offset * (index_array->format == INDEX_BUFFER_FORMAT_UINT16 ? sizeof(uint16_t) : sizeof(uint32_t));
	draw_graph.add_draw_list_bind_index_buffer(index_array->driver_id, index_array->format, offset_bytes);

	if (index_array->draw_tracker != nullptr) {
		draw_graph.add_draw_list_usage(index_array->draw_tracker, RDG::RESOURCE_USAGE_INDEX_BUFFER_READ);
	}
}

void RenderingDevice::draw_list_set_line_width(DrawListID in_list_arg, float in_width_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	draw_graph.add_draw_list_set_line_width(in_width_arg);
}

void RenderingDevice::draw_list_set_push_constant(DrawListID in_list_arg, const void *in_data_arg, uint32_t in_data_size) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_data_size != draw_list.validation.pipeline_push_constant_size,
			"This render pipeline requires (" + itos(draw_list.validation.pipeline_push_constant_size) + ") bytes of push constant data, supplied: (" + itos(in_data_size) + ")");
#endif

	draw_graph.add_draw_list_set_push_constant(draw_list.state.pipeline_shader_driver_id, in_data_arg, in_data_size);

#ifdef DEBUG_ENABLED
	draw_list.validation.pipeline_push_constant_supplied = true;
#endif
}

void RenderingDevice::draw_list_draw(DrawListID in_list_arg, bool in_use_indices, uint32_t in_instances, uint32_t in_procedural_vertices) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(!draw_list.validation.pipeline_active,
			"No render pipeline was set before attempting to draw.");
	if (draw_list.validation.pipeline_vertex_format != INVALID_ID) {
		// Pipeline uses vertices, validate format.
		RETURN_IF_MSG(draw_list.validation.vertex_format == INVALID_ID,
				"No vertex array was bound, and render pipeline expects vertices.");
		// Make sure format is right.
		RETURN_IF_MSG(draw_list.validation.pipeline_vertex_format != draw_list.validation.vertex_format,
				"The vertex format used to create the pipeline does not match the vertex format bound.");
		// Make sure number of instances is valid.
		RETURN_IF_MSG(in_instances > draw_list.validation.vertex_max_instances_allowed,
				"Number of instances requested (" + itos(in_instances) + " is larger than the maximum number supported by the bound vertex array (" + itos(draw_list.validation.vertex_max_instances_allowed) + ").");
	}

	if (draw_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!draw_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}

#endif

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < draw_list.state.set_count; i++) {
		if (draw_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (draw_list.state.sets[i].pipeline_expected_format != draw_list.state.sets[i].uniform_set_format) {
			if (draw_list.state.sets[i].uniform_set_format == 0) {
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms were never supplied for set (%d) at the time of drawing, which are required by the pipeline.", i));
			} else if (uniform_set_owner.owns(draw_list.state.sets[i].uniform_set)) {
				UniformSet *us = uniform_set_owner.get_or_null(draw_list.state.sets[i].uniform_set);
				const String us_info = us ? vformat("(%d):\n%s\n", i, _shader_uniform_debug(us->shader_id, us->shader_set)) : vformat("(%d, which was just freed) ", i);
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms supplied for set %sare not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n%s", us_info, _shader_uniform_debug(draw_list.state.pipeline_shader)));
			} else {
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms supplied for set (%d, which was just freed) are not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n%s", i, _shader_uniform_debug(draw_list.state.pipeline_shader)));
			}
		}
	}
#endif
	thread_local LocalVector<RenderingDeviceDriver::UniformSetID> valid_descriptor_ids;
	valid_descriptor_ids.clear();
	valid_descriptor_ids.resize(draw_list.state.set_count);
	uint32_t valid_set_count = 0;
	uint32_t first_set_index = 0;
	uint32_t last_set_index = 0;
	bool found_first_set = false;

	for (uint32_t i = 0; i < draw_list.state.set_count; i++) {
		if (draw_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}

		if (!draw_list.state.sets[i].bound && !found_first_set) {
			first_set_index = i;
			found_first_set = true;
		}
		// Prepare descriptor sets if the API doesn't use pipeline barriers.
		if (!driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS)) {
			draw_graph.add_draw_list_uniform_set_prepare_for_use(draw_list.state.pipeline_shader_driver_id, draw_list.state.sets[i].uniform_set_driver_id, i);
		}
	}

	// Bind descriptor sets.
	for (uint32_t i = first_set_index; i < draw_list.state.set_count; i++) {
		if (draw_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}

		if (!draw_list.state.sets[i].bound) {
			// Batch contiguous descriptor sets in a single call.
			if (descriptor_set_batching) {
				// All good, see if this requires re-binding.
				if (i - last_set_index > 1) {
					// If the descriptor sets are not contiguous, bind the previous ones and start a new batch.
					draw_graph.add_draw_list_bind_uniform_sets(draw_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);

					first_set_index = i;
					valid_set_count = 1;
					valid_descriptor_ids[0] = draw_list.state.sets[i].uniform_set_driver_id;
				} else {
					// Otherwise, keep storing in the current batch.
					valid_descriptor_ids[valid_set_count] = draw_list.state.sets[i].uniform_set_driver_id;
					valid_set_count++;
				}

				UniformSet *uniform_set = uniform_set_owner.get_or_null(draw_list.state.sets[i].uniform_set);
				RETURN_IF_NULL(uniform_set);
				_uniform_set_update_shared(uniform_set);
				_uniform_set_update_clears(uniform_set);

				draw_graph.add_draw_list_usages(uniform_set->draw_trackers, uniform_set->draw_trackers_usage);
				draw_list.state.sets[i].bound = true;

				last_set_index = i;
			} else {
				draw_graph.add_draw_list_bind_uniform_set(draw_list.state.pipeline_shader_driver_id, draw_list.state.sets[i].uniform_set_driver_id, i);
			}
		}
	}

	// Bind the remaining batch.
	if (descriptor_set_batching && valid_set_count > 0) {
		draw_graph.add_draw_list_bind_uniform_sets(draw_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);
	}

	if (in_use_indices) {
#ifdef DEBUG_ENABLED
		RETURN_IF_MSG(in_procedural_vertices > 0,
				"Procedural vertices can't be used together with indices.");

		RETURN_IF_MSG(!draw_list.validation.index_array_count,
				"Draw command requested indices, but no index buffer was set.");

		RETURN_IF_MSG(draw_list.validation.pipeline_uses_restart_indices != draw_list.validation.index_buffer_uses_restart_indices,
				"The usage of restart indices in index buffer does not match the render primitive in the pipeline.");
#endif
		uint32_t to_draw = draw_list.validation.index_array_count;

#ifdef DEBUG_ENABLED
		RETURN_IF_MSG(to_draw < draw_list.validation.pipeline_primitive_minimum,
				"Too few indices (" + itos(to_draw) + ") for the render primitive set in the render pipeline (" + itos(draw_list.validation.pipeline_primitive_minimum) + ").");

		RETURN_IF_MSG((to_draw % draw_list.validation.pipeline_primitive_divisor) != 0,
				"Index amount (" + itos(to_draw) + ") must be a multiple of the amount of indices required by the render primitive (" + itos(draw_list.validation.pipeline_primitive_divisor) + ").");
#endif

		draw_graph.add_draw_list_draw_indexed(to_draw, in_instances, 0);
	} else {
		uint32_t to_draw;

		if (in_procedural_vertices > 0) {
			to_draw = in_procedural_vertices;
		} else {
#ifdef DEBUG_ENABLED
			RETURN_IF_MSG(draw_list.validation.pipeline_vertex_format == INVALID_ID,
					"Draw command lacks indices, but pipeline format does not use vertices.");
#endif
			to_draw = draw_list.validation.vertex_array_size;
		}

#ifdef DEBUG_ENABLED
		RETURN_IF_MSG(to_draw < draw_list.validation.pipeline_primitive_minimum,
				"Too few vertices (" + itos(to_draw) + ") for the render primitive set in the render pipeline (" + itos(draw_list.validation.pipeline_primitive_minimum) + ").");

		RETURN_IF_MSG((to_draw % draw_list.validation.pipeline_primitive_divisor) != 0,
				"Vertex amount (" + itos(to_draw) + ") must be a multiple of the amount of vertices required by the render primitive (" + itos(draw_list.validation.pipeline_primitive_divisor) + ").");
#endif

		draw_graph.add_draw_list_draw(to_draw, in_instances);
	}

	draw_list.state.draw_count++;
}

void RenderingDevice::draw_list_draw_indirect(DrawListID in_list_arg, bool in_use_indices, RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	Buffer *buffer = storage_buffer_owner.get_or_null(in_buffer_arg);
	RETURN_IF_NULL(buffer);

	RETURN_IF_MSG(!buffer->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_INDIRECT_BIT), "Buffer provided was not created to do indirect dispatch.");

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(!draw_list.validation.pipeline_active,
			"No render pipeline was set before attempting to draw.");
	if (draw_list.validation.pipeline_vertex_format != INVALID_ID) {
		// Pipeline uses vertices, validate format.
		RETURN_IF_MSG(draw_list.validation.vertex_format == INVALID_ID,
				"No vertex array was bound, and render pipeline expects vertices.");
		// Make sure format is right.
		RETURN_IF_MSG(draw_list.validation.pipeline_vertex_format != draw_list.validation.vertex_format,
				"The vertex format used to create the pipeline does not match the vertex format bound.");
	}

	if (draw_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!draw_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}
#endif

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < draw_list.state.set_count; i++) {
		if (draw_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (draw_list.state.sets[i].pipeline_expected_format != draw_list.state.sets[i].uniform_set_format) {
			if (draw_list.state.sets[i].uniform_set_format == 0) {
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms were never supplied for set (%d) at the time of drawing, which are required by the pipeline.", i));
			} else if (uniform_set_owner.owns(draw_list.state.sets[i].uniform_set)) {
				UniformSet *us = uniform_set_owner.get_or_null(draw_list.state.sets[i].uniform_set);
				const String us_info = us ? vformat("(%d):\n%s\n", i, _shader_uniform_debug(us->shader_id, us->shader_set)) : vformat("(%d, which was just freed) ", i);
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms supplied for set %sare not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n%s", us_info, _shader_uniform_debug(draw_list.state.pipeline_shader)));
			} else {
				RETURN_AFTER_ERROR_MSG(vformat("Uniforms supplied for set (%d, which was just freed) are not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n%s", i, _shader_uniform_debug(draw_list.state.pipeline_shader)));
			}
		}
	}
#endif

	// Prepare descriptor sets if the API doesn't use pipeline barriers.
	if (!driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS)) {
		for (uint32_t i = 0; i < draw_list.state.set_count; i++) {
			if (draw_list.state.sets[i].pipeline_expected_format == 0) {
				// Nothing expected by this pipeline.
				continue;
			}

			draw_graph.add_draw_list_uniform_set_prepare_for_use(draw_list.state.pipeline_shader_driver_id, draw_list.state.sets[i].uniform_set_driver_id, i);
		}
	}

	// Bind descriptor sets.
	for (uint32_t i = 0; i < draw_list.state.set_count; i++) {
		if (draw_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}
		if (!draw_list.state.sets[i].bound) {
			// All good, see if this requires re-binding.
			draw_graph.add_draw_list_bind_uniform_set(draw_list.state.pipeline_shader_driver_id, draw_list.state.sets[i].uniform_set_driver_id, i);

			UniformSet *uniform_set = uniform_set_owner.get_or_null(draw_list.state.sets[i].uniform_set);
			RETURN_IF_NULL(uniform_set);
			_uniform_set_update_shared(uniform_set);
			_uniform_set_update_clears(uniform_set);

			draw_graph.add_draw_list_usages(uniform_set->draw_trackers, uniform_set->draw_trackers_usage);

			draw_list.state.sets[i].bound = true;
		}
	}

	if (in_use_indices) {
#ifdef DEBUG_ENABLED
		RETURN_IF_MSG(!draw_list.validation.index_array_count,
				"Draw command requested indices, but no index buffer was set.");

		RETURN_IF_MSG(draw_list.validation.pipeline_uses_restart_indices != draw_list.validation.index_buffer_uses_restart_indices,
				"The usage of restart indices in index buffer does not match the render primitive in the pipeline.");
#endif

		RETURN_IF_MSG(in_offset_arg + 20 > buffer->size, "Offset provided (+20) is past the end of buffer.");

		draw_graph.add_draw_list_draw_indexed_indirect(buffer->driver_id, in_offset_arg, in_draw_count, in_stride_arg);
	} else {
		RETURN_IF_MSG(in_offset_arg + 16 > buffer->size, "Offset provided (+16) is past the end of buffer.");

		draw_graph.add_draw_list_draw_indirect(buffer->driver_id, in_offset_arg, in_draw_count, in_stride_arg);
	}

	draw_list.state.draw_count++;

	if (buffer->draw_tracker != nullptr) {
		draw_graph.add_draw_list_usage(buffer->draw_tracker, RDG::RESOURCE_USAGE_INDIRECT_BUFFER_READ);
	}

	_check_transfer_worker_buffer(buffer);
}

void RenderingDevice::draw_list_set_viewport(DrawListID in_list_arg, const Rect2i &in_rect_arg) {
	RETURN_IF(!draw_list.active);

	if (in_rect_arg.get_area() == 0) {
		return;
	}

	draw_list.viewport = in_rect_arg;
	draw_graph.add_draw_list_set_viewport(in_rect_arg);
}

void RenderingDevice::draw_list_enable_scissor(DrawListID in_list_arg, const Rect2 &in_rect_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	Rect2i rect = in_rect_arg;
	rect.position += draw_list.viewport.position;

	rect = draw_list.viewport.intersection(rect);

	if (rect.get_area() == 0) {
		return;
	}

	draw_graph.add_draw_list_set_scissor(rect);
}

void RenderingDevice::draw_list_disable_scissor(DrawListID in_list_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!draw_list.active);

	draw_graph.add_draw_list_set_scissor(draw_list.viewport);
}

uint32_t RenderingDevice::draw_list_get_current_pass() {
	ERR_RENDER_THREAD_GUARD_V(0);

	return draw_list_current_subpass;
}

RenderingDevice::DrawListID RenderingDevice::draw_list_switch_to_next_pass() {
	ERR_RENDER_THREAD_GUARD_V(INVALID_ID);

	RETURN_VALUE_IF(!draw_list.active, INVALID_FORMAT_ID);
	RETURN_VALUE_IF(draw_list_current_subpass >= draw_list_subpass_count - 1, INVALID_FORMAT_ID);

	draw_list_current_subpass++;

	Rect2i viewport;
	_draw_list_end(&viewport);

	draw_graph.add_draw_list_next_subpass(RenderingDeviceDriver::COMMAND_BUFFER_TYPE_PRIMARY);

	_draw_list_start(viewport);

	return int64_t(ID_TYPE_DRAW_LIST) << ID_BASE_SHIFT;
}

void RenderingDevice::_draw_list_start(const Rect2i &in_viewport) {
	draw_list.viewport = in_viewport;
	draw_list.active = true;
}

void RenderingDevice::_draw_list_end(Rect2i *out_last_viewport) {
	if (out_last_viewport) {
		*out_last_viewport = draw_list.viewport;
	}

	draw_list = DrawList();
}

void RenderingDevice::draw_list_end() {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF_MSG(!draw_list.active, "Immediate draw list is already inactive.");

	draw_graph.add_draw_list_end();

	_draw_list_end();

	for (uint32_t i = 0; i < draw_list_bound_textures.size(); i++) {
		Texture *texture = texture_owner.get_or_null(draw_list_bound_textures[i]);
		CONTINUE_IF(!texture); // Wtf.
		if (texture->usage_flags & TEXTURE_USAGE_COLOR_ATTACHMENT_BIT) {
			texture->bound = false;
		}
		if (texture->usage_flags & TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) {
			texture->bound = false;
		}
		if (texture->usage_flags & TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT) {
			texture->bound = false;
		}
	}

	draw_list_bound_textures.clear();
}

/***************************/
/**** RAYTRACING LISTS ****/
/**************************/

RenderingDevice::RaytracingListID RenderingDevice::raytracing_list_begin() {
	ERR_RENDER_THREAD_GUARD_V(INVALID_ID);

	RETURN_VALUE_IF_MSG(!has_feature(SUPPORTS_RAYTRACING_PIPELINE), INVALID_ID, "The current rendering device has no raytracing pipeline support.");

	RETURN_VALUE_IF_MSG(draw_list.active, INVALID_ID, "Only one draw/raytracing list can be active at the same time.");
	RETURN_VALUE_IF_MSG(compute_list.active, INVALID_ID, "Only one compute/raytracing list can be active at the same time.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, INVALID_ID, "Only one raytracing list can be active at the same time.");

	raytracing_list.active = true;

	draw_graph.add_raytracing_list_begin();

	return ID_TYPE_RAYTRACING_LIST;
}

void RenderingDevice::raytracing_list_bind_raytracing_pipeline(RaytracingListID in_list_arg, RID in_raytracing_pipeline) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_RAYTRACING_LIST);
	RETURN_IF(!raytracing_list.active);

	RaytracingPipeline *pipeline = raytracing_pipeline_owner.get_or_null(in_raytracing_pipeline);
	RETURN_IF_NULL(pipeline);

	if (in_raytracing_pipeline == raytracing_list.state.pipeline) {
		return; // Redundant state, return.
	}

	_check_transfer_worker_buffer(&pipeline->sbt_buffer);

	raytracing_list.state.pipeline = in_raytracing_pipeline;
	raytracing_list.state.pipeline_driver_id = pipeline->driver_id;
	raytracing_list.state.sbt_buffer = pipeline->sbt_buffer.driver_id;
	raytracing_list.state.raygen_shader_count = pipeline->raygen_shader_count;
	raytracing_list.state.miss_shader_count = pipeline->miss_shader_count;

	draw_graph.add_raytracing_list_bind_pipeline(pipeline->driver_id);

	if (raytracing_list.state.layout_defining_shader != pipeline->layout_defining_shader) {
		// Shader changed, so descriptor sets may become incompatible.

		uint32_t pcount = pipeline->set_formats.size(); // Formats count in this pipeline.
		raytracing_list.state.set_count = MAX(raytracing_list.state.set_count, pcount);
		const uint32_t *pformats = pipeline->set_formats.ptr(); // Pipeline set formats.

		uint32_t first_invalid_set = UINT32_MAX; // All valid by default.
		switch (driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_CHANGE_INVALIDATION)) {
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_BOUND_UNIFORM_SETS: {
				first_invalid_set = 0;
			} break;
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_INCOMPATIBLE_SETS_PLUS_CASCADE: {
				for (uint32_t i = 0; i < pcount; i++) {
					if (raytracing_list.state.sets[i].pipeline_expected_format != pformats[i]) {
						first_invalid_set = i;
						break;
					}
				}
			} break;
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_OR_NONE_ACCORDING_TO_LAYOUT_HASH: {
				if (raytracing_list.state.layout_defining_shader_layout_hash != pipeline->layout_defining_shader_layout_hash) {
					first_invalid_set = 0;
				}
			} break;
		}

		for (uint32_t i = 0; i < pcount; i++) {
			raytracing_list.state.sets[i].bound = raytracing_list.state.sets[i].bound && i < first_invalid_set;
			raytracing_list.state.sets[i].pipeline_expected_format = pformats[i];
		}

		for (uint32_t i = pcount; i < raytracing_list.state.set_count; i++) {
			// Unbind the ones above (not used) if exist.
			raytracing_list.state.sets[i].bound = false;
		}

		raytracing_list.state.set_count = pcount; // Update set count.

		if (pipeline->push_constant_size) {
#ifdef DEBUG_ENABLED
			raytracing_list.validation.pipeline_push_constant_supplied = false;
#endif
		}

		raytracing_list.state.layout_defining_shader = pipeline->layout_defining_shader;
		raytracing_list.state.layout_defining_shader_driver_id = pipeline->layout_defining_shader_driver_id;
		raytracing_list.state.layout_defining_shader_layout_hash = pipeline->layout_defining_shader_layout_hash;
	}

#ifdef DEBUG_ENABLED
	// Update raytracing pass pipeline info.
	raytracing_list.validation.pipeline_active = true;
	raytracing_list.validation.pipeline_push_constant_size = pipeline->push_constant_size;
#endif
}

void RenderingDevice::raytracing_list_bind_uniform_set(RaytracingListID in_list_arg, RID in_uniform_set, uint32_t in_index) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_RAYTRACING_LIST);
	RETURN_IF(!raytracing_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_index >= driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS) || in_index >= MAX_UNIFORM_SETS,
			"Attempting to bind a descriptor set (" + itos(in_index) + ") greater than what the hardware supports (" + itos(driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS)) + ").");
#endif

	UniformSet *uniform_set = uniform_set_owner.get_or_null(in_uniform_set);
	RETURN_IF_NULL(uniform_set);

#ifdef DEBUG_ENABLED
	// Validate the acceleration structures.
	for (RID acceleration_structure_id : uniform_set->acceleration_structures) {
		AccelerationStructure *acceleration_structure = acceleration_structure_owner.get_or_null(acceleration_structure_id);
		RETURN_IF_NULL(acceleration_structure);
		RETURN_IF_MSG(acceleration_structure->invalidated, "Acceleration structure either has not been built yet, or has been invalidated by an operation and needs to be rebuilt.");
	}
#endif

	if (in_index > raytracing_list.state.set_count) {
		raytracing_list.state.set_count = in_index;
	}

	raytracing_list.state.sets[in_index].uniform_set_driver_id = uniform_set->driver_id; // Update set pointer.
	raytracing_list.state.sets[in_index].bound = false; // Needs rebind.
	raytracing_list.state.sets[in_index].uniform_set_format = uniform_set->format;
	raytracing_list.state.sets[in_index].uniform_set = in_uniform_set;
}

void RenderingDevice::raytracing_list_set_push_constant(RaytracingListID in_list_arg, const void *in_data_arg, uint32_t in_data_size) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_RAYTRACING_LIST);
	RETURN_IF(!raytracing_list.active);

	RETURN_IF_MSG(in_data_size > MAX_PUSH_CONSTANT_SIZE, "Push constants can't be bigger than 128 bytes to maintain compatibility.");

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_data_size != raytracing_list.validation.pipeline_push_constant_size,
			"This raytracing pipeline requires (" + itos(raytracing_list.validation.pipeline_push_constant_size) + ") bytes of push constant data, supplied: (" + itos(in_data_size) + ")");
#endif

	draw_graph.add_raytracing_list_set_push_constant(raytracing_list.state.layout_defining_shader_driver_id, in_data_arg, in_data_size);

	// Store it in the state in case we need to restart the raytracing list.
	memcpy(raytracing_list.state.push_constant_data, in_data_arg, in_data_size);
	raytracing_list.state.push_constant_size = in_data_size;

#ifdef DEBUG_ENABLED
	raytracing_list.validation.pipeline_push_constant_supplied = true;
#endif
}

void RenderingDevice::raytracing_list_trace_rays(RaytracingListID in_list_arg, uint32_t in_raygen_shader_index, RID in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_RAYTRACING_LIST);
	RETURN_IF(!raytracing_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_NULL_MSG(shader_owner.get_or_null(raytracing_list.state.layout_defining_shader), "No shader was set before attempting to trace rays.");
	RETURN_IF_NULL_MSG(raytracing_pipeline_owner.get_or_null(raytracing_list.state.pipeline), "No raytracing pipeline was set before attempting to trace rays.");
#endif

#ifdef DEBUG_ENABLED

	RETURN_IF_MSG(!raytracing_list.validation.pipeline_active, "No raytracing pipeline was set before attempting to draw.");

	if (raytracing_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!raytracing_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}

#endif

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < raytracing_list.state.set_count; i++) {
		if (raytracing_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (raytracing_list.state.sets[i].pipeline_expected_format != raytracing_list.state.sets[i].uniform_set_format) {
			if (raytracing_list.state.sets[i].uniform_set_format == 0) {
				RETURN_AFTER_ERROR_MSG("Uniforms were never supplied for set (" + itos(i) + ") at the time of drawing, which are required by the pipeline.");
			} else if (uniform_set_owner.owns(raytracing_list.state.sets[i].uniform_set)) {
				UniformSet *us = uniform_set_owner.get_or_null(raytracing_list.state.sets[i].uniform_set);
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + "):\n" + _shader_uniform_debug(us->shader_id, us->shader_set) + "\nare not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(raytracing_list.state.layout_defining_shader));
			} else {
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + ", which was just freed) are not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(raytracing_list.state.layout_defining_shader));
			}
		}
	}
#endif

	// Prepare descriptor sets if the API doesn't use pipeline barriers.
	if (!driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS)) {
		for (uint32_t i = 0; i < raytracing_list.state.set_count; i++) {
			if (raytracing_list.state.sets[i].pipeline_expected_format == 0) {
				// Nothing expected by this pipeline.
				continue;
			}

			draw_graph.add_raytracing_list_uniform_set_prepare_for_use(raytracing_list.state.layout_defining_shader_driver_id, raytracing_list.state.sets[i].uniform_set_driver_id, i);
		}
	}

	// Bind descriptor sets.
	for (uint32_t i = 0; i < raytracing_list.state.set_count; i++) {
		if (raytracing_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}
		if (!raytracing_list.state.sets[i].bound) {
			// All good, see if this requires re-binding.
			draw_graph.add_raytracing_list_bind_uniform_set(raytracing_list.state.layout_defining_shader_driver_id, raytracing_list.state.sets[i].uniform_set_driver_id, i);

			UniformSet *uniform_set = uniform_set_owner.get_or_null(raytracing_list.state.sets[i].uniform_set);
			_uniform_set_update_shared(uniform_set);

			draw_graph.add_raytracing_list_usages(uniform_set->draw_trackers, uniform_set->draw_trackers_usage);

			raytracing_list.state.sets[i].bound = true;
		}
	}

	uint32_t shader_group_handle_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_SIZE);
	uint32_t shader_group_handle_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_HANDLE_ALIGNMENT);
	uint32_t shader_group_base_alignment = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_GROUP_BASE_ALIGNMENT);

	uint32_t shader_group_stride = STEPIFY(shader_group_handle_size, shader_group_handle_alignment);
	uint32_t raygen_shader_group_stride = STEPIFY(shader_group_stride, shader_group_base_alignment);

	RETURN_IF(in_raygen_shader_index >= raytracing_list.state.raygen_shader_count);

	RenderingDeviceDriver::ShaderBindingTable raygen_sbt;
	raygen_sbt.buffer = raytracing_list.state.sbt_buffer;
	raygen_sbt.offset = in_raygen_shader_index * raygen_shader_group_stride;
	raygen_sbt.stride = raygen_shader_group_stride;
	raygen_sbt.size = raygen_shader_group_stride;

	RenderingDeviceDriver::ShaderBindingTable miss_sbt;
	miss_sbt.buffer = raytracing_list.state.sbt_buffer;
	miss_sbt.offset = STEPIFY(raytracing_list.state.raygen_shader_count * raygen_shader_group_stride, shader_group_base_alignment);
	miss_sbt.stride = shader_group_stride;
	miss_sbt.size = raytracing_list.state.miss_shader_count * shader_group_stride;

	HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_hit_sbt);
	RETURN_IF_NULL(hit_sbt);
	RETURN_IF(hit_sbt->raytracing_pipeline != raytracing_list.state.pipeline_driver_id);

	RenderingDeviceDriver::ShaderBindingTable rdd_hit_sbt;
	Error err = _hit_sbt_buffer_update(hit_sbt, in_hit_sbt, rdd_hit_sbt);
	RETURN_IF(err != OK);

	if (hit_sbt->draw_tracker != nullptr) {
		draw_graph.add_raytracing_list_usage(hit_sbt->draw_tracker, RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ);
	}

	draw_graph.add_raytracing_list_trace_rays(raygen_sbt, miss_sbt, rdd_hit_sbt, in_width_arg, in_height_arg, in_depth);
	raytracing_list.state.trace_count++;
}

void RenderingDevice::raytracing_list_end() {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!raytracing_list.active);

	draw_graph.add_raytracing_list_end();

	raytracing_list = RaytracingList();
}

/***********************/
/**** COMPUTE LISTS ****/
/***********************/

RenderingDevice::ComputeListID RenderingDevice::compute_list_begin() {
	ERR_RENDER_THREAD_GUARD_V(INVALID_ID);

	RETURN_VALUE_IF_MSG(compute_list.active, INVALID_ID, "Only one compute list can be active at the same time.");
	RETURN_VALUE_IF_MSG(raytracing_list.active, INVALID_ID, "Only one raytracing list can be active at the same time.");

	compute_list.active = true;

	draw_graph.add_compute_list_begin();

	return ID_TYPE_COMPUTE_LIST;
}

void RenderingDevice::compute_list_bind_compute_pipeline(ComputeListID in_list_arg, RID in_compute_pipeline) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);

	const ComputePipeline *pipeline = compute_pipeline_owner.get_or_null(in_compute_pipeline);
	RETURN_IF_NULL(pipeline);

	if (in_compute_pipeline == compute_list.state.pipeline) {
		return; // Redundant state, return.
	}

	compute_list.state.pipeline = in_compute_pipeline;

	draw_graph.add_compute_list_bind_pipeline(pipeline->driver_id);

	if (compute_list.state.pipeline_shader != pipeline->shader) {
		// Shader changed, so descriptor sets may become incompatible.

		uint32_t pcount = pipeline->set_formats.size(); // Formats count in this pipeline.
		compute_list.state.set_count = MAX(compute_list.state.set_count, pcount);
		const uint32_t *pformats = pipeline->set_formats.ptr(); // Pipeline set formats.

		uint32_t first_invalid_set = UINT32_MAX; // All valid by default.
		switch (driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_SHADER_CHANGE_INVALIDATION)) {
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_BOUND_UNIFORM_SETS: {
				first_invalid_set = 0;
			} break;
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_INCOMPATIBLE_SETS_PLUS_CASCADE: {
				for (uint32_t i = 0; i < pcount; i++) {
					if (compute_list.state.sets[i].pipeline_expected_format != pformats[i]) {
						first_invalid_set = i;
						break;
					}
				}
			} break;
			case RenderingDeviceDriver::SHADER_CHANGE_INVALIDATION_ALL_OR_NONE_ACCORDING_TO_LAYOUT_HASH: {
				if (compute_list.state.pipeline_shader_layout_hash != pipeline->shader_layout_hash) {
					first_invalid_set = 0;
				}
			} break;
		}

		if (pipeline->push_constant_size != compute_list.state.pipeline_push_constant_size) {
			// A different push constant range makes the pipeline layouts incompatible, so no bound set carries over.
			// The old constants belong to the old range, so a barrier must not replay them.
			compute_list.state.pipeline_push_constant_size = pipeline->push_constant_size;
			compute_list.state.push_constant_size = 0;
			first_invalid_set = 0;
		}

		for (uint32_t i = 0; i < pcount; i++) {
			compute_list.state.sets[i].bound = compute_list.state.sets[i].bound && i < first_invalid_set;
			compute_list.state.sets[i].pipeline_expected_format = pformats[i];
		}

		for (uint32_t i = pcount; i < compute_list.state.set_count; i++) {
			// Unbind the ones above (not used) if exist.
			compute_list.state.sets[i].bound = false;
		}

		compute_list.state.set_count = pcount; // Update set count.

		if (pipeline->push_constant_size) {
#ifdef DEBUG_ENABLED
			compute_list.validation.pipeline_push_constant_supplied = false;
#endif
		}

		compute_list.state.pipeline_shader = pipeline->shader;
		compute_list.state.pipeline_shader_driver_id = pipeline->shader_driver_id;
		compute_list.state.pipeline_shader_layout_hash = pipeline->shader_layout_hash;
		compute_list.state.local_group_size[0] = pipeline->local_group_size[0];
		compute_list.state.local_group_size[1] = pipeline->local_group_size[1];
		compute_list.state.local_group_size[2] = pipeline->local_group_size[2];
	}

#ifdef DEBUG_ENABLED
	// Update compute pass pipeline info.
	compute_list.validation.pipeline_active = true;
	compute_list.validation.pipeline_push_constant_size = pipeline->push_constant_size;
#endif
}

void RenderingDevice::compute_list_bind_uniform_set(ComputeListID in_list_arg, RID in_uniform_set, uint32_t in_index) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_index >= driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS) || in_index >= MAX_UNIFORM_SETS,
			"Attempting to bind a descriptor set (" + itos(in_index) + ") greater than what the hardware supports (" + itos(driver->limit_get(LIMIT_MAX_BOUND_UNIFORM_SETS)) + ").");
#endif

	UniformSet *uniform_set = uniform_set_owner.get_or_null(in_uniform_set);
	RETURN_IF_NULL(uniform_set);

	if (in_index > compute_list.state.set_count) {
		compute_list.state.set_count = in_index;
	}

	compute_list.state.sets[in_index].uniform_set_driver_id = uniform_set->driver_id; // Update set pointer.
	compute_list.state.sets[in_index].bound = false; // Needs rebind.
	compute_list.state.sets[in_index].uniform_set_format = uniform_set->format;
	compute_list.state.sets[in_index].uniform_set = in_uniform_set;

#if 0
	{ // Validate that textures bound are not attached as framebuffer bindings.
		uint32_t attachable_count = uniform_set->attachable_textures.size();
		const RID *attachable_ptr = uniform_set->attachable_textures.ptr();
		uint32_t bound_count = draw_list_bound_textures.size();
		const RID *bound_ptr = draw_list_bound_textures.ptr();
		for (uint32_t i = 0; i < attachable_count; i++) {
			for (uint32_t j = 0; j < bound_count; j++) {
				RETURN_IF_MSG(attachable_ptr[i] == bound_ptr[j],
						"Attempted to use the same texture in framebuffer attachment and a uniform set, this is not allowed.");
			}
		}
	}
#endif
}

void RenderingDevice::compute_list_set_push_constant(ComputeListID in_list_arg, const void *in_data_arg, uint32_t in_data_size) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);
	RETURN_IF_MSG(in_data_size > MAX_PUSH_CONSTANT_SIZE, "Push constants can't be bigger than 128 bytes to maintain compatibility.");

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_data_size != compute_list.validation.pipeline_push_constant_size,
			"This compute pipeline requires (" + itos(compute_list.validation.pipeline_push_constant_size) + ") bytes of push constant data, supplied: (" + itos(in_data_size) + ")");
#endif

	draw_graph.add_compute_list_set_push_constant(compute_list.state.pipeline_shader_driver_id, in_data_arg, in_data_size);

	// Store it in the state in case we need to restart the compute list.
	memcpy(compute_list.state.push_constant_data, in_data_arg, in_data_size);
	compute_list.state.push_constant_size = in_data_size;

#ifdef DEBUG_ENABLED
	compute_list.validation.pipeline_push_constant_supplied = true;
#endif
}

void RenderingDevice::compute_list_dispatch(ComputeListID in_list_arg, uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_x_groups == 0, "Dispatch amount of X compute groups (" + itos(in_x_groups) + ") is zero.");
	RETURN_IF_MSG(in_z_groups == 0, "Dispatch amount of Z compute groups (" + itos(in_z_groups) + ") is zero.");
	RETURN_IF_MSG(in_y_groups == 0, "Dispatch amount of Y compute groups (" + itos(in_y_groups) + ") is zero.");
	RETURN_IF_MSG(in_x_groups > driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_X),
			"Dispatch amount of X compute groups (" + itos(in_x_groups) + ") is larger than device limit (" + itos(driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_X)) + ")");
	RETURN_IF_MSG(in_y_groups > driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Y),
			"Dispatch amount of Y compute groups (" + itos(in_y_groups) + ") is larger than device limit (" + itos(driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Y)) + ")");
	RETURN_IF_MSG(in_z_groups > driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Z),
			"Dispatch amount of Z compute groups (" + itos(in_z_groups) + ") is larger than device limit (" + itos(driver->limit_get(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Z)) + ")");
#endif

#ifdef DEBUG_ENABLED

	RETURN_IF_MSG(!compute_list.validation.pipeline_active, "No compute pipeline was set before attempting to draw.");

	if (compute_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!compute_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}

#endif

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (compute_list.state.sets[i].pipeline_expected_format != compute_list.state.sets[i].uniform_set_format) {
			if (compute_list.state.sets[i].uniform_set_format == 0) {
				RETURN_AFTER_ERROR_MSG("Uniforms were never supplied for set (" + itos(i) + ") at the time of drawing, which are required by the pipeline.");
			} else if (uniform_set_owner.owns(compute_list.state.sets[i].uniform_set)) {
				UniformSet *us = uniform_set_owner.get_or_null(compute_list.state.sets[i].uniform_set);
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + "):\n" + _shader_uniform_debug(us->shader_id, us->shader_set) + "\nare not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(compute_list.state.pipeline_shader));
			} else {
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + ", which was just freed) are not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(compute_list.state.pipeline_shader));
			}
		}
	}
#endif
	thread_local LocalVector<RenderingDeviceDriver::UniformSetID> valid_descriptor_ids;
	valid_descriptor_ids.clear();
	valid_descriptor_ids.resize(compute_list.state.set_count);

	uint32_t valid_set_count = 0;
	uint32_t first_set_index = 0;
	uint32_t last_set_index = 0;
	bool found_first_set = false;

	for (uint32_t i = 0; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (!compute_list.state.sets[i].bound && !found_first_set) {
			first_set_index = i;
			found_first_set = true;
		}
		// Prepare descriptor sets if the API doesn't use pipeline barriers.
		if (!driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS)) {
			draw_graph.add_compute_list_uniform_set_prepare_for_use(compute_list.state.pipeline_shader_driver_id, compute_list.state.sets[i].uniform_set_driver_id, i);
		}
	}

	// Bind descriptor sets.
	for (uint32_t i = first_set_index; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}

		if (!compute_list.state.sets[i].bound) {
			// Descriptor set batching
			if (descriptor_set_batching) {
				// All good, see if this requires re-binding.
				if (i - last_set_index > 1) {
					// If the descriptor sets are not contiguous, bind the previous ones and start a new batch.
					draw_graph.add_compute_list_bind_uniform_sets(compute_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);

					first_set_index = i;
					valid_set_count = 1;
					valid_descriptor_ids[0] = compute_list.state.sets[i].uniform_set_driver_id;
				} else {
					// Otherwise, keep storing in the current batch.
					valid_descriptor_ids[valid_set_count] = compute_list.state.sets[i].uniform_set_driver_id;
					valid_set_count++;
				}

				last_set_index = i;
			} else {
				draw_graph.add_compute_list_bind_uniform_set(compute_list.state.pipeline_shader_driver_id, compute_list.state.sets[i].uniform_set_driver_id, i);
			}
			UniformSet *uniform_set = uniform_set_owner.get_or_null(compute_list.state.sets[i].uniform_set);
			_uniform_set_update_shared(uniform_set);
			_uniform_set_update_clears(uniform_set);

			draw_graph.add_compute_list_usages(uniform_set->draw_trackers, uniform_set->draw_trackers_usage);
			compute_list.state.sets[i].bound = true;
		}
	}

	// Bind the remaining batch.
	if (valid_set_count > 0) {
		draw_graph.add_compute_list_bind_uniform_sets(compute_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);
	}
	draw_graph.add_compute_list_dispatch(in_x_groups, in_y_groups, in_z_groups);
	compute_list.state.dispatch_count++;
}

void RenderingDevice::compute_list_dispatch_threads(ComputeListID in_list_arg, uint32_t in_x_threads, uint32_t in_y_threads, uint32_t in_z_threads) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(in_x_threads == 0, "Dispatch amount of X compute threads (" + itos(in_x_threads) + ") is zero.");
	RETURN_IF_MSG(in_y_threads == 0, "Dispatch amount of Y compute threads (" + itos(in_y_threads) + ") is zero.");
	RETURN_IF_MSG(in_z_threads == 0, "Dispatch amount of Z compute threads (" + itos(in_z_threads) + ") is zero.");
#endif

#ifdef DEBUG_ENABLED

	RETURN_IF_MSG(!compute_list.validation.pipeline_active, "No compute pipeline was set before attempting to draw.");

	if (compute_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!compute_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}

#endif

	compute_list_dispatch(in_list_arg, Math::division_round_up(in_x_threads, compute_list.state.local_group_size[0]), Math::division_round_up(in_y_threads, compute_list.state.local_group_size[1]), Math::division_round_up(in_z_threads, compute_list.state.local_group_size[2]));
}

void RenderingDevice::compute_list_dispatch_indirect(ComputeListID in_list_arg, RID in_buffer_arg, uint32_t in_offset_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(in_list_arg != ID_TYPE_COMPUTE_LIST);
	RETURN_IF(!compute_list.active);

	Buffer *buffer = storage_buffer_owner.get_or_null(in_buffer_arg);
	RETURN_IF_NULL(buffer);

	RETURN_IF_MSG(!buffer->usage.has_flag(RenderingDeviceDriver::BUFFER_USAGE_INDIRECT_BIT), "Buffer provided was not created to do indirect dispatch.");

	RETURN_IF_MSG(in_offset_arg + 12 > buffer->size, "Offset provided (+12) is past the end of buffer.");

#ifdef DEBUG_ENABLED

	RETURN_IF_MSG(!compute_list.validation.pipeline_active, "No compute pipeline was set before attempting to draw.");

	if (compute_list.validation.pipeline_push_constant_size > 0) {
		// Using push constants, check that they were supplied.
		RETURN_IF_MSG(!compute_list.validation.pipeline_push_constant_supplied,
				"The shader in this pipeline requires a push constant to be set before drawing, but it's not present.");
	}

#endif

#ifdef DEBUG_ENABLED
	for (uint32_t i = 0; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (compute_list.state.sets[i].pipeline_expected_format != compute_list.state.sets[i].uniform_set_format) {
			if (compute_list.state.sets[i].uniform_set_format == 0) {
				RETURN_AFTER_ERROR_MSG("Uniforms were never supplied for set (" + itos(i) + ") at the time of drawing, which are required by the pipeline.");
			} else if (uniform_set_owner.owns(compute_list.state.sets[i].uniform_set)) {
				UniformSet *us = uniform_set_owner.get_or_null(compute_list.state.sets[i].uniform_set);
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + "):\n" + _shader_uniform_debug(us->shader_id, us->shader_set) + "\nare not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(compute_list.state.pipeline_shader));
			} else {
				RETURN_AFTER_ERROR_MSG("Uniforms supplied for set (" + itos(i) + ", which was just freed) are not the same format as required by the pipeline shader. Pipeline shader requires the following bindings:\n" + _shader_uniform_debug(compute_list.state.pipeline_shader));
			}
		}
	}
#endif
	thread_local LocalVector<RenderingDeviceDriver::UniformSetID> valid_descriptor_ids;
	valid_descriptor_ids.clear();
	valid_descriptor_ids.resize(compute_list.state.set_count);

	uint32_t valid_set_count = 0;
	uint32_t first_set_index = 0;
	uint32_t last_set_index = 0;
	bool found_first_set = false;

	for (uint32_t i = 0; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			// Nothing expected by this pipeline.
			continue;
		}

		if (!compute_list.state.sets[i].bound && !found_first_set) {
			first_set_index = i;
			found_first_set = true;
		}

		// Prepare descriptor sets if the API doesn't use pipeline barriers.
		if (!driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_HONORS_PIPELINE_BARRIERS)) {
			draw_graph.add_compute_list_uniform_set_prepare_for_use(compute_list.state.pipeline_shader_driver_id, compute_list.state.sets[i].uniform_set_driver_id, i);
		}
	}

	// Bind descriptor sets.
	for (uint32_t i = first_set_index; i < compute_list.state.set_count; i++) {
		if (compute_list.state.sets[i].pipeline_expected_format == 0) {
			continue; // Nothing expected by this pipeline.
		}

		if (!compute_list.state.sets[i].bound) {
			// All good, see if this requires re-binding.
			if (i - last_set_index > 1) {
				// If the descriptor sets are not contiguous, bind the previous ones and start a new batch.
				draw_graph.add_compute_list_bind_uniform_sets(compute_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);

				first_set_index = i;
				valid_set_count = 1;
				valid_descriptor_ids[0] = compute_list.state.sets[i].uniform_set_driver_id;
			} else {
				// Otherwise, keep storing in the current batch.
				valid_descriptor_ids[valid_set_count] = compute_list.state.sets[i].uniform_set_driver_id;
				valid_set_count++;
			}

			last_set_index = i;

			UniformSet *uniform_set = uniform_set_owner.get_or_null(compute_list.state.sets[i].uniform_set);
			_uniform_set_update_shared(uniform_set);
			_uniform_set_update_clears(uniform_set);

			draw_graph.add_compute_list_usages(uniform_set->draw_trackers, uniform_set->draw_trackers_usage);
			compute_list.state.sets[i].bound = true;
		}
	}

	// Bind the remaining batch.
	if (valid_set_count > 0) {
		draw_graph.add_compute_list_bind_uniform_sets(compute_list.state.pipeline_shader_driver_id, valid_descriptor_ids, first_set_index, valid_set_count);
	}

	draw_graph.add_compute_list_dispatch_indirect(buffer->driver_id, in_offset_arg);
	compute_list.state.dispatch_count++;

	if (buffer->draw_tracker != nullptr) {
		draw_graph.add_compute_list_usage(buffer->draw_tracker, RDG::RESOURCE_USAGE_INDIRECT_BUFFER_READ);
	}

	_check_transfer_worker_buffer(buffer);
}

void RenderingDevice::compute_list_add_barrier(ComputeListID in_list_arg) {
	ERR_RENDER_THREAD_GUARD();

	compute_list_barrier_state = compute_list.state;
	compute_list_end();
	compute_list_begin();

	if (compute_list_barrier_state.pipeline.is_valid()) {
		compute_list_bind_compute_pipeline(in_list_arg, compute_list_barrier_state.pipeline);
	}

	for (uint32_t i = 0; i < compute_list_barrier_state.set_count; i++) {
		if (compute_list_barrier_state.sets[i].uniform_set.is_valid()) {
			compute_list_bind_uniform_set(in_list_arg, compute_list_barrier_state.sets[i].uniform_set, i);
		}
	}

	if (compute_list_barrier_state.push_constant_size > 0) {
		compute_list_set_push_constant(in_list_arg, compute_list_barrier_state.push_constant_data, compute_list_barrier_state.push_constant_size);
	}
}

void RenderingDevice::compute_list_end() {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF(!compute_list.active);

	draw_graph.add_compute_list_end();

	compute_list = ComputeList();
}

/*************************/
/**** TRANSFER WORKER ****/
/*************************/

static uint32_t _get_alignment_offset(uint32_t in_offset_arg, uint32_t in_required_align) {
	uint32_t alignment_offset = (in_required_align > 0) ? (in_offset_arg % in_required_align) : 0;
	if (alignment_offset != 0) {
		// If a particular alignment is required, add the offset as part of the required size.
		alignment_offset = in_required_align - alignment_offset;
	}

	return alignment_offset;
}

RenderingDevice::TransferWorker *RenderingDevice::_acquire_transfer_worker(uint32_t in_transfer_size, uint32_t in_required_align, uint32_t &out_staging_offset) {
	// Find the first worker that is not currently executing anything and has enough size for the transfer.
	// If no workers are available, we make a new one. If we're not allowed to make new ones, we wait until one of them is available.
	TransferWorker *transfer_worker = nullptr;
	uint32_t available_list_index = 0;
	bool transfer_worker_busy = true;
	bool transfer_worker_full = true;
	{
		MutexLock pool_lock(transfer_worker_pool_mutex);

		// If no workers are available and we've reached the max pool capacity, wait until one of them becomes available.
		bool transfer_worker_pool_full = transfer_worker_pool_size >= transfer_worker_pool_max_size;
		while (transfer_worker_pool_available_list.is_empty() && transfer_worker_pool_full) {
			transfer_worker_pool_condition.wait(pool_lock);
		}

		// Look at all available workers first.
		for (uint32_t i = 0; i < transfer_worker_pool_available_list.size(); i++) {
			uint32_t worker_index = transfer_worker_pool_available_list[i];
			TransferWorker *candidate_worker = transfer_worker_pool[worker_index];
			candidate_worker->thread_mutex.lock();

			// Figure out if the worker can fit the transfer.
			uint32_t alignment_offset = _get_alignment_offset(candidate_worker->staging_buffer_size_in_use, in_required_align);
			uint32_t required_size = candidate_worker->staging_buffer_size_in_use + in_transfer_size + alignment_offset;
			bool candidate_worker_busy = candidate_worker->submitted;
			bool candidate_worker_full = required_size > candidate_worker->staging_buffer_size_allocated;
			bool pick_candidate = false;
			if (!candidate_worker_busy && !candidate_worker_full) {
				// A worker that can fit the transfer and is not waiting for a previous execution is the best possible candidate.
				pick_candidate = true;
			} else if (!candidate_worker_busy) {
				// The worker can't fit the transfer but it's not currently doing anything.
				// We pick it as a possible candidate if the current one is busy.
				pick_candidate = transfer_worker_busy;
			} else if (!candidate_worker_full) {
				// The worker can fit the transfer but it's currently executing previous work.
				// We pick it as a possible candidate if the current one is both busy and full.
				pick_candidate = transfer_worker_busy && transfer_worker_full;
			} else if (transfer_worker == nullptr) {
				// The worker can't fit the transfer and it's currently executing work, so it's the worst candidate.
				// We only pick if no candidate has been picked yet.
				pick_candidate = true;
			}

			if (pick_candidate) {
				if (transfer_worker != nullptr) {
					// Release the lock for the worker that was picked previously.
					transfer_worker->thread_mutex.unlock();
				}

				// Keep the lock active for this worker.
				transfer_worker = candidate_worker;
				transfer_worker_busy = candidate_worker_busy;
				transfer_worker_full = candidate_worker_full;
				available_list_index = i;

				if (!transfer_worker_busy && !transfer_worker_full) {
					// Best possible candidate, stop searching early.
					break;
				}
			} else {
				// Release the lock for the candidate.
				candidate_worker->thread_mutex.unlock();
			}
		}

		if (transfer_worker != nullptr) {
			// A worker was picked, remove it from the available list.
			transfer_worker_pool_available_list.remove_at(available_list_index);
		} else {
			ASSERT_IN_DEV_BUILD(!transfer_worker_pool_full && "A transfer worker should never be created when the pool is full.");

			// No existing worker was picked, we create a new one.
			uint32_t transfer_worker_index = transfer_worker_pool_size;
			++transfer_worker_pool_size;

			transfer_worker = heap_new(TransferWorker);
			transfer_worker->command_fence = driver->fence_create();
			transfer_worker->command_pool = driver->command_pool_create(transfer_queue_family, RenderingDeviceDriver::COMMAND_BUFFER_TYPE_PRIMARY);
			transfer_worker->command_buffer = driver->command_buffer_create(transfer_worker->command_pool);
			transfer_worker->index = transfer_worker_index;
			transfer_worker_pool[transfer_worker_index] = transfer_worker;
			transfer_worker_operation_used_by_draw[transfer_worker_index] = 0;
			transfer_worker->thread_mutex.lock();
		}
	}

	if (transfer_worker->submitted) {
		// Wait for the worker if the command buffer was submitted but it hasn't finished processing yet.
		_wait_for_transfer_worker(transfer_worker);
	}

	uint32_t alignment_offset = _get_alignment_offset(transfer_worker->staging_buffer_size_in_use, in_required_align);
	transfer_worker->max_transfer_size = MAX(transfer_worker->max_transfer_size, in_transfer_size);

	uint32_t required_size = transfer_worker->staging_buffer_size_in_use + in_transfer_size + alignment_offset;
	if (required_size > transfer_worker->staging_buffer_size_allocated) {
		// If there's not enough bytes to use on the staging buffer, we submit everything pending from the worker and wait for the work to be finished.
		if (transfer_worker->recording) {
			_end_transfer_worker(transfer_worker);
			_submit_transfer_worker(transfer_worker);
		}

		if (transfer_worker->submitted) {
			_wait_for_transfer_worker(transfer_worker);
		}

		alignment_offset = 0;

		// If the staging buffer can't fit the transfer, we recreate the buffer.
		const uint32_t expected_buffer_size_minimum = 16 * 1024;
		uint32_t expected_buffer_size = MAX(transfer_worker->max_transfer_size, expected_buffer_size_minimum);
		if (expected_buffer_size > transfer_worker->staging_buffer_size_allocated) {
			if (transfer_worker->staging_buffer.id != 0) {
				driver->buffer_free(transfer_worker->staging_buffer);
			}

			uint32_t new_staging_buffer_size = Math::next_power_of_2(expected_buffer_size);
			transfer_worker->staging_buffer_size_allocated = new_staging_buffer_size;
			transfer_worker->staging_buffer = driver->buffer_create(new_staging_buffer_size, RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT, RenderingDeviceDriver::MEMORY_ALLOCATION_TYPE_CPU, frames_drawn);
		}
	}

	// Add the alignment before storing the offset that will be returned.
	transfer_worker->staging_buffer_size_in_use += alignment_offset;

	// Store the offset to return and increment the current size.
	out_staging_offset = transfer_worker->staging_buffer_size_in_use;
	transfer_worker->staging_buffer_size_in_use += in_transfer_size;

	if (!transfer_worker->recording) {
		// Begin the command buffer if the worker wasn't recording yet.
		driver->command_buffer_begin(transfer_worker->command_buffer);
		transfer_worker->recording = true;
	}

	return transfer_worker;
}

void RenderingDevice::_release_transfer_worker(TransferWorker *in_transfer_worker) {
	in_transfer_worker->thread_mutex.unlock();

	transfer_worker_pool_mutex.lock();
	transfer_worker_pool_available_list.push_back(in_transfer_worker->index);
	transfer_worker_pool_mutex.unlock();
	transfer_worker_pool_condition.notify_one();
}

void RenderingDevice::_end_transfer_worker(TransferWorker *in_transfer_worker) {
	driver->command_buffer_end(in_transfer_worker->command_buffer);
	in_transfer_worker->recording = false;
}

void RenderingDevice::_submit_transfer_worker(TransferWorker *in_transfer_worker, VectorView<RenderingDeviceDriver::SemaphoreID> in_signal_semaphores) {
	driver->command_queue_execute_and_present(transfer_queue, {}, in_transfer_worker->command_buffer, in_signal_semaphores, in_transfer_worker->command_fence, {});

	for (uint32_t i = 0; i < in_signal_semaphores.size(); i++) {
		// Indicate the frame should wait on these semaphores before executing the main command buffer.
		frames[frame].semaphores_to_wait_on.push_back(in_signal_semaphores[i]);
	}

	in_transfer_worker->submitted = true;

	{
		MutexLock lock(in_transfer_worker->operations_mutex);
		in_transfer_worker->operations_submitted = in_transfer_worker->operations_counter;
	}
}

void RenderingDevice::_wait_for_transfer_worker(TransferWorker *in_transfer_worker) {
	driver->fence_wait(in_transfer_worker->command_fence);
	driver->command_pool_reset(in_transfer_worker->command_pool);
	in_transfer_worker->staging_buffer_size_in_use = 0;
	in_transfer_worker->submitted = false;

	{
		MutexLock lock(in_transfer_worker->operations_mutex);
		in_transfer_worker->operations_processed = in_transfer_worker->operations_submitted;
	}

	_flush_barriers_for_transfer_worker(in_transfer_worker);
}

void RenderingDevice::_flush_barriers_for_transfer_worker(TransferWorker *in_transfer_worker) {
	// Caller must have already acquired the mutex for the worker.
	if (!in_transfer_worker->texture_barriers.is_empty()) {
		MutexLock transfer_worker_lock(transfer_worker_pool_texture_barriers_mutex);
		for (uint32_t i = 0; i < in_transfer_worker->texture_barriers.size(); i++) {
			transfer_worker_pool_texture_barriers.push_back(in_transfer_worker->texture_barriers[i]);
		}

		in_transfer_worker->texture_barriers.clear();
	}
}

void RenderingDevice::_check_transfer_worker_operation(uint32_t in_transfer_worker_index, uint64_t in_transfer_worker_operation) {
	TransferWorker *transfer_worker = transfer_worker_pool[in_transfer_worker_index];
	MutexLock lock(transfer_worker->operations_mutex);
	uint64_t &dst_operation = transfer_worker_operation_used_by_draw[transfer_worker->index];
	dst_operation = MAX(dst_operation, in_transfer_worker_operation);
}

void RenderingDevice::_check_transfer_worker_buffer(Buffer *in_buffer_arg) {
	if (in_buffer_arg->transfer_worker_index >= 0) {
		_check_transfer_worker_operation(in_buffer_arg->transfer_worker_index, in_buffer_arg->transfer_worker_operation);
		in_buffer_arg->transfer_worker_index = -1;
	}
}

void RenderingDevice::_check_transfer_worker_texture(Texture *in_texture) {
	if (in_texture->transfer_worker_index >= 0) {
		_check_transfer_worker_operation(in_texture->transfer_worker_index, in_texture->transfer_worker_operation);
		in_texture->transfer_worker_index = -1;
	}
}

void RenderingDevice::_check_transfer_worker_vertex_array(VertexArray *in_vertex_array) {
	if (!in_vertex_array->transfer_worker_indices.is_empty()) {
		for (int i = 0; i < in_vertex_array->transfer_worker_indices.size(); i++) {
			_check_transfer_worker_operation(in_vertex_array->transfer_worker_indices[i], in_vertex_array->transfer_worker_operations[i]);
		}

		in_vertex_array->transfer_worker_indices.clear();
		in_vertex_array->transfer_worker_operations.clear();
	}
}

void RenderingDevice::_check_transfer_worker_index_array(IndexArray *in_index_array) {
	if (in_index_array->transfer_worker_index >= 0) {
		_check_transfer_worker_operation(in_index_array->transfer_worker_index, in_index_array->transfer_worker_operation);
		in_index_array->transfer_worker_index = -1;
	}
}

void RenderingDevice::_submit_transfer_workers(RenderingDeviceDriver::CommandBufferID in_draw_command_buffer) {
	MutexLock transfer_worker_lock(transfer_worker_pool_mutex);
	for (uint32_t i = 0; i < transfer_worker_pool_size; i++) {
		TransferWorker *worker = transfer_worker_pool[i];
		if (in_draw_command_buffer) {
			MutexLock lock(worker->operations_mutex);
			if (worker->operations_processed >= transfer_worker_operation_used_by_draw[worker->index]) {
				// The operation used by the draw has already been processed, we don't need to wait on the worker.
				continue;
			}
		}

		{
			MutexLock lock(worker->thread_mutex);
			if (worker->recording) {
				VectorView<RenderingDeviceDriver::SemaphoreID> semaphores = in_draw_command_buffer ? frames[frame].transfer_worker_semaphores[i] : VectorView<RenderingDeviceDriver::SemaphoreID>();
				_end_transfer_worker(worker);
				_submit_transfer_worker(worker, semaphores);
			}

			if (in_draw_command_buffer) {
				_flush_barriers_for_transfer_worker(worker);
			}
		}
	}
}

void RenderingDevice::_submit_transfer_barriers(RenderingDeviceDriver::CommandBufferID in_draw_command_buffer) {
	MutexLock transfer_worker_lock(transfer_worker_pool_texture_barriers_mutex);
	if (!transfer_worker_pool_texture_barriers.is_empty()) {
		driver->command_pipeline_barrier(in_draw_command_buffer, RenderingDeviceDriver::PIPELINE_STAGE_COPY_BIT, RenderingDeviceDriver::PIPELINE_STAGE_ALL_COMMANDS_BIT, {}, {}, transfer_worker_pool_texture_barriers, {});
		transfer_worker_pool_texture_barriers.clear();
	}
}

void RenderingDevice::_wait_for_transfer_workers() {
	MutexLock transfer_worker_lock(transfer_worker_pool_mutex);
	for (uint32_t i = 0; i < transfer_worker_pool_size; i++) {
		TransferWorker *worker = transfer_worker_pool[i];
		MutexLock lock(worker->thread_mutex);
		if (worker->submitted) {
			_wait_for_transfer_worker(worker);
		}
	}
}

void RenderingDevice::_free_transfer_workers() {
	MutexLock transfer_worker_lock(transfer_worker_pool_mutex);
	for (uint32_t i = 0; i < transfer_worker_pool_size; i++) {
		TransferWorker *worker = transfer_worker_pool[i];
		driver->fence_free(worker->command_fence);
		driver->buffer_free(worker->staging_buffer);
		driver->command_pool_free(worker->command_pool);
		heap_delete(worker);
	}

	transfer_worker_pool_size = 0;
}

/***********************/
/**** COMMAND GRAPH ****/
/***********************/

bool RenderingDevice::_texture_make_mutable(Texture *in_texture, RID in_texture_id) {
	if (in_texture->draw_tracker != nullptr) {
		// Texture already has a tracker.
		return false;
	} else {
		if (in_texture->owner.is_valid()) {
			// Texture has an owner.
			Texture *owner_texture = texture_owner.get_or_null(in_texture->owner);
			RETURN_VALUE_IF_NULL(owner_texture, false);

			if (owner_texture->draw_tracker != nullptr) {
				// Create a tracker for this dependency in particular.
				if (in_texture->slice_type == TEXTURE_SLICE_MAX) {
					// Shared texture.
					in_texture->draw_tracker = owner_texture->draw_tracker;
					in_texture->draw_tracker->reference_count++;
				} else {
					// Slice texture.
					if (owner_texture->slice_trackers == nullptr) {
						owner_texture->slice_trackers = heap_new((HashMap<Rect2i, RDG::ResourceTracker *>));
					}
					HashMap<Rect2i, RDG::ResourceTracker *>::ConstIterator draw_tracker_iterator = owner_texture->slice_trackers->find(in_texture->slice_rect);
					RDG::ResourceTracker *draw_tracker = nullptr;
					if (draw_tracker_iterator != owner_texture->slice_trackers->end()) {
						// Reuse the tracker at the matching rectangle.
						draw_tracker = draw_tracker_iterator->value;
					} else {
						// Create a new tracker and store it on the map.
						draw_tracker = RDG::resource_tracker_create();
						draw_tracker->parent = owner_texture->draw_tracker;
						draw_tracker->texture_driver_id = in_texture->driver_id;
						draw_tracker->texture_size = Size2i(in_texture->width, in_texture->height);
						draw_tracker->texture_subresources = in_texture->barrier_range();
						draw_tracker->texture_usage = in_texture->usage_flags;
						draw_tracker->texture_slice_or_dirty_rect = in_texture->slice_rect;
						(*owner_texture->slice_trackers)[in_texture->slice_rect] = draw_tracker;
					}

					in_texture->draw_tracker = draw_tracker;
					in_texture->draw_tracker->reference_count++;
				}

				if (in_texture_id.is_valid()) {
					_dependencies_make_mutable(in_texture_id, in_texture->draw_tracker);
				}
			} else {
				// Delegate this to the owner instead, as it'll make all its dependencies mutable.
				_texture_make_mutable(owner_texture, in_texture->owner);
			}
		} else {
			// Regular texture.
			in_texture->draw_tracker = RDG::resource_tracker_create();
			in_texture->draw_tracker->texture_driver_id = in_texture->driver_id;
			in_texture->draw_tracker->texture_size = Size2i(in_texture->width, in_texture->height);
			in_texture->draw_tracker->texture_subresources = in_texture->barrier_range();
			in_texture->draw_tracker->texture_usage = in_texture->usage_flags;
			in_texture->draw_tracker->is_discardable = in_texture->is_discardable;
			in_texture->draw_tracker->reference_count = 1;

			if (in_texture_id.is_valid()) {
				if (in_texture->has_initial_data) {
					// If the texture was initialized with initial data but wasn't made mutable from the start, assume the texture sampling usage.
					in_texture->draw_tracker->usage = RDG::RESOURCE_USAGE_TEXTURE_SAMPLE;
				}

				_dependencies_make_mutable(in_texture_id, in_texture->draw_tracker);
			}
		}

		return true;
	}
}

bool RenderingDevice::_buffer_make_mutable(Buffer *in_buffer_arg, RID in_buffer_id) {
	if (in_buffer_arg->draw_tracker != nullptr) {
		// Buffer already has a tracker.
		return false;
	} else {
		// Create a tracker for the buffer and make all its dependencies mutable.
		in_buffer_arg->draw_tracker = RDG::resource_tracker_create();
		in_buffer_arg->draw_tracker->buffer_driver_id = in_buffer_arg->driver_id;
		if (in_buffer_id.is_valid()) {
			_dependencies_make_mutable(in_buffer_id, in_buffer_arg->draw_tracker);
		}

		return true;
	}
}

bool RenderingDevice::_vertex_array_make_mutable(VertexArray *in_vertex_array, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker) {
	if (!in_vertex_array->untracked_buffers.has(in_resource_id)) {
		// Vertex array thinks the buffer is already tracked or does not use it.
		return false;
	} else {
		// Vertex array is aware of the buffer but it isn't being tracked.
		in_vertex_array->draw_trackers.push_back(in_resource_tracker);
		in_vertex_array->untracked_buffers.erase(in_resource_id);
		return true;
	}
}

bool RenderingDevice::_index_array_make_mutable(IndexArray *in_index_array, RDG::ResourceTracker *in_resource_tracker) {
	if (in_index_array->draw_tracker != nullptr) {
		// Index array already has a tracker.
		return false;
	} else {
		// Index array should assign the tracker from the buffer.
		in_index_array->draw_tracker = in_resource_tracker;
		return true;
	}
}

bool RenderingDevice::_uniform_set_make_mutable(UniformSet *in_uniform_set, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker) {
	HashMap<RID, RDG::ResourceUsage>::Iterator E = in_uniform_set->untracked_usage.find(in_resource_id);
	if (!E) {
		// Uniform set thinks the resource is already tracked or does not use it.
		return false;
	} else {
		// Uniform set has seen the resource but hasn't added its tracker yet.
		in_uniform_set->draw_trackers.push_back(in_resource_tracker);
		in_uniform_set->draw_trackers_usage.push_back(E->value);
		in_uniform_set->untracked_usage.remove(E);
		return true;
	}
}

bool RenderingDevice::_acceleration_structure_make_mutable(AccelerationStructure *in_acceleration_structure, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker) {
	if (!in_acceleration_structure->untracked_buffers.has(in_resource_id)) {
		// Acceleration structure thinks the buffer is already tracked or does not use it.
		return false;
	} else {
		// Acceleration structure is aware of the buffer but it isn't being tracked.
		in_acceleration_structure->draw_trackers.push_back(in_resource_tracker);
		in_acceleration_structure->untracked_buffers.erase(in_resource_id);
		return true;
	}
}

bool RenderingDevice::_dependency_make_mutable(RID in_id_arg, RID in_resource_id, RDG::ResourceTracker *in_resource_tracker) {
	if (texture_owner.owns(in_id_arg)) {
		Texture *texture = texture_owner.get_or_null(in_id_arg);
		return _texture_make_mutable(texture, in_id_arg);
	} else if (vertex_array_owner.owns(in_id_arg)) {
		VertexArray *vertex_array = vertex_array_owner.get_or_null(in_id_arg);
		return _vertex_array_make_mutable(vertex_array, in_resource_id, in_resource_tracker);
	} else if (index_array_owner.owns(in_id_arg)) {
		IndexArray *index_array = index_array_owner.get_or_null(in_id_arg);
		return _index_array_make_mutable(index_array, in_resource_tracker);
	} else if (uniform_set_owner.owns(in_id_arg)) {
		UniformSet *uniform_set = uniform_set_owner.get_or_null(in_id_arg);
		return _uniform_set_make_mutable(uniform_set, in_resource_id, in_resource_tracker);
	} else if (acceleration_structure_owner.owns(in_id_arg)) {
		AccelerationStructure *acceleration_structure = acceleration_structure_owner.get_or_null(in_id_arg);
		return _acceleration_structure_make_mutable(acceleration_structure, in_resource_id, in_resource_tracker);
	} else {
		ASSERT_IN_DEV_BUILD(false && "Unknown resource type to make mutable.");
		return false;
	}
}

bool RenderingDevice::_dependencies_make_mutable_recursive(RID in_id_arg, RDG::ResourceTracker *in_resource_tracker) {
	bool made_mutable = false;
	HashMap<RID, HashSet<RID>>::Iterator E = dependency_map.find(in_id_arg);
	if (E) {
		for (RID rid : E->value) {
			made_mutable = _dependency_make_mutable(rid, in_id_arg, in_resource_tracker) || made_mutable;
		}
	}

	return made_mutable;
}

bool RenderingDevice::_dependencies_make_mutable(RID in_id_arg, RDG::ResourceTracker *in_resource_tracker) {
	_THREAD_SAFE_METHOD_
	return _dependencies_make_mutable_recursive(in_id_arg, in_resource_tracker);
}

/**************************/
/**** FRAME MANAGEMENT ****/
/**************************/

void RenderingDevice::free_rid(RID in_rid) {
	ERR_RENDER_THREAD_GUARD();

	_free_dependencies(in_rid); // Recursively erase dependencies first, to avoid potential API problems.
	_free_internal(in_rid);
}

void RenderingDevice::_free_internal(RID in_id_arg) {
#ifdef DEV_ENABLED
	String resource_name;
	if (resource_names.has(in_id_arg)) {
		resource_name = resource_names[in_id_arg];
		resource_names.erase(in_id_arg);
	}
#endif

	// Push everything so it's disposed of next time this frame index is processed (means, it's safe to do it).
	if (texture_owner.owns(in_id_arg)) {
		Texture *texture = texture_owner.get_or_null(in_id_arg);
		_check_transfer_worker_texture(texture);

		RDG::ResourceTracker *draw_tracker = texture->draw_tracker;
		if (draw_tracker != nullptr) {
			draw_tracker->reference_count--;
			if (draw_tracker->reference_count == 0) {
				RDG::resource_tracker_free(draw_tracker);

				if (texture->owner.is_valid() && (texture->slice_type != TEXTURE_SLICE_MAX)) {
					// If this was a texture slice, erase the tracker from the map.
					Texture *owner_texture = texture_owner.get_or_null(texture->owner);
					if (owner_texture != nullptr && owner_texture->slice_trackers != nullptr) {
						owner_texture->slice_trackers->erase(texture->slice_rect);

						if (owner_texture->slice_trackers->is_empty()) {
							heap_delete(owner_texture->slice_trackers);
							owner_texture->slice_trackers = nullptr;
						}
					}
				}
			}
		}

		frames[frame].textures_to_dispose_of.push_back(*texture);
		texture_owner.free(in_id_arg);
	} else if (framebuffer_owner.owns(in_id_arg)) {
		Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_id_arg);
		frames[frame].framebuffers_to_dispose_of.push_back(*framebuffer);

		if (framebuffer->invalidated_callback != nullptr) {
			framebuffer->invalidated_callback(framebuffer->invalidated_callback_userdata);
		}

		framebuffer_owner.free(in_id_arg);
	} else if (sampler_owner.owns(in_id_arg)) {
		RenderingDeviceDriver::SamplerID sampler_driver_id = *sampler_owner.get_or_null(in_id_arg);
		frames[frame].samplers_to_dispose_of.push_back(sampler_driver_id);
		sampler_owner.free(in_id_arg);
	} else if (vertex_buffer_owner.owns(in_id_arg)) {
		Buffer *vertex_buffer = vertex_buffer_owner.get_or_null(in_id_arg);
		_check_transfer_worker_buffer(vertex_buffer);

		RDG::resource_tracker_free(vertex_buffer->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*vertex_buffer);
		vertex_buffer_owner.free(in_id_arg);
	} else if (vertex_array_owner.owns(in_id_arg)) {
		vertex_array_owner.free(in_id_arg);
	} else if (index_buffer_owner.owns(in_id_arg)) {
		IndexBuffer *index_buffer = index_buffer_owner.get_or_null(in_id_arg);
		_check_transfer_worker_buffer(index_buffer);

		RDG::resource_tracker_free(index_buffer->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*index_buffer);
		index_buffer_owner.free(in_id_arg);
	} else if (index_array_owner.owns(in_id_arg)) {
		index_array_owner.free(in_id_arg);
	} else if (shader_owner.owns(in_id_arg)) {
		Shader *shader = shader_owner.get_or_null(in_id_arg);
		if (shader->driver_id) { // Not placeholder?
			frames[frame].shaders_to_dispose_of.push_back(*shader);
		}
		shader_owner.free(in_id_arg);
	} else if (uniform_buffer_owner.owns(in_id_arg)) {
		Buffer *uniform_buffer = uniform_buffer_owner.get_or_null(in_id_arg);
		_check_transfer_worker_buffer(uniform_buffer);

		RDG::resource_tracker_free(uniform_buffer->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*uniform_buffer);
		uniform_buffer_owner.free(in_id_arg);
	} else if (texture_buffer_owner.owns(in_id_arg)) {
		Buffer *texture_buffer = texture_buffer_owner.get_or_null(in_id_arg);
		_check_transfer_worker_buffer(texture_buffer);

		RDG::resource_tracker_free(texture_buffer->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*texture_buffer);
		texture_buffer_owner.free(in_id_arg);
	} else if (storage_buffer_owner.owns(in_id_arg)) {
		Buffer *storage_buffer = storage_buffer_owner.get_or_null(in_id_arg);
		_check_transfer_worker_buffer(storage_buffer);

		RDG::resource_tracker_free(storage_buffer->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*storage_buffer);
		storage_buffer_owner.free(in_id_arg);
	} else if (uniform_set_owner.owns(in_id_arg)) {
		UniformSet *uniform_set = uniform_set_owner.get_or_null(in_id_arg);
		frames[frame].uniform_sets_to_dispose_of.push_back(*uniform_set);
		uniform_set_owner.free(in_id_arg);

		if (uniform_set->invalidated_callback != nullptr) {
			uniform_set->invalidated_callback(uniform_set->invalidated_callback_userdata);
		}
	} else if (render_pipeline_owner.owns(in_id_arg)) {
		RenderPipeline *pipeline = render_pipeline_owner.get_or_null(in_id_arg);
		frames[frame].render_pipelines_to_dispose_of.push_back(*pipeline);
		render_pipeline_owner.free(in_id_arg);
	} else if (compute_pipeline_owner.owns(in_id_arg)) {
		ComputePipeline *pipeline = compute_pipeline_owner.get_or_null(in_id_arg);
		frames[frame].compute_pipelines_to_dispose_of.push_back(*pipeline);
		compute_pipeline_owner.free(in_id_arg);
	} else if (acceleration_structure_owner.owns(in_id_arg)) {
		AccelerationStructure *acceleration_structure = acceleration_structure_owner.get_or_null(in_id_arg);
		if (acceleration_structure->type == ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL) {
			_blas_remove_tlas_dependencies(acceleration_structure, in_id_arg);
		} else if (acceleration_structure->type == ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL) {
			_tlas_remove_blas_dependencies(acceleration_structure, in_id_arg);
		}
		RDG::resource_tracker_free(acceleration_structure->draw_tracker);
		frames[frame].acceleration_structures_to_dispose_of.push_back(*acceleration_structure);
		acceleration_structure_owner.free(in_id_arg);
	} else if (raytracing_pipeline_owner.owns(in_id_arg)) {
		RaytracingPipeline *pipeline = raytracing_pipeline_owner.get_or_null(in_id_arg);
		frames[frame].raytracing_pipelines_to_dispose_of.push_back(*pipeline);
		raytracing_pipeline_owner.free(in_id_arg);
	} else if (hit_sbt_owner.owns(in_id_arg)) {
		HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_id_arg);
		RDG::resource_tracker_free(hit_sbt->draw_tracker);
		frames[frame].buffers_to_dispose_of.push_back(*hit_sbt);
		hit_sbt_owner.free(in_id_arg);
	} else {
#ifdef DEV_ENABLED
		PRINT_ERROR("Attempted to free invalid ID: " + itos(in_id_arg.get_id()) + " " + resource_name);
#else
		PRINT_ERROR("Attempted to free invalid ID: " + itos(in_id_arg.get_id()));
#endif
	}

	frames_pending_resources_for_processing = uint32_t(frames.size());
}

void RenderingDevice::texture_replace_rid(RID in_old_texture, RID in_new_texture) {
	_THREAD_SAFE_METHOD_
	RETURN_IF(in_old_texture == in_new_texture);

	Texture *old_texture = texture_owner.get_or_null(in_old_texture);
	RETURN_IF_NULL(old_texture);
	Texture *new_texture = texture_owner.get_or_null(in_new_texture);
	RETURN_IF_NULL(new_texture);

	// We must snapshot the set because we'll be mutating the dependency map.
	LocalVector<RID> dependent_uniform_sets;
	{
		HashSet<RID> *deps = dependency_map.getptr(in_old_texture);
		if (deps) {
			for (const RID &dep : *deps) {
				if (uniform_set_owner.owns(dep)) {
					dependent_uniform_sets.push_back(dep);
				}
			}
		}
	}

	// For each dependent uniform set, re-create its driver-level descriptor set
	// with the new texture, then queue the old descriptor set for deferred deletion.
	for (const RID &us_rid : dependent_uniform_sets) {
		UniformSet *us = uniform_set_owner.get_or_null(us_rid);
		CONTINUE_IF(!us);

		if (us->bound_uniforms.is_empty()) {
			// This uniform set wasn't created with stored bindings so it can't be patched.
			free_rid(us_rid);
			continue;
		}

		Shader *shader = shader_owner.get_or_null(us->shader_id);
		if (!shader || !shader->driver_id) {
			// Shader is gone; the uniform set is orphaned. Free like normal.
			free_rid(us_rid);
			continue;
		}

		// Patch the bound uniforms.
		bool patched = false;
		for (uint32_t i = 0; i < us->bound_uniforms.size(); i++) {
			Uniform &u = us->bound_uniforms[i];
			uint32_t id_count = u.get_id_count();
			for (uint32_t j = 0; j < id_count; j++) {
				if (u.get_id(j) == in_old_texture) {
					u.set_id(j, in_new_texture);
					patched = true;
				}
			}
		}

		if (!patched) {
			// This set didn't actually reference the old texture. Skip.
			continue;
		}

		VectorView<Uniform> uniforms_view(us->bound_uniforms.ptr(), us->bound_uniforms.size());
		RID new_us_rid = uniform_set_create(uniforms_view, us->shader_id, us->shader_set, us->is_linear_pool);

		if (new_us_rid.is_null()) {
			PRINT_ERROR("Failed to re-create uniform set during texture replacement.");
			continue;
		}

		UniformSet *new_us = uniform_set_owner.get_or_null(new_us_rid);
		CONTINUE_IF(!new_us);

		// Create a temporary UniformSet with only the driver_id so it gets freed.
		UniformSet old_us_for_disposal;
		old_us_for_disposal.driver_id = us->driver_id;
		frames[frame].uniform_sets_to_dispose_of.push_back(old_us_for_disposal);

		// Copy new data in.
		us->driver_id = new_us->driver_id;
		us->format = new_us->format;
		us->attachable_textures = new_us->attachable_textures;
		us->draw_trackers = new_us->draw_trackers;
		us->draw_trackers_usage = new_us->draw_trackers_usage;
		us->untracked_usage = new_us->untracked_usage;
		us->shared_textures_to_update = new_us->shared_textures_to_update;
		us->pending_clear_textures = new_us->pending_clear_textures;
		us->bound_uniforms = new_us->bound_uniforms;

		// Replace old texture dependency with new.
		_replace_dependency(us_rid, in_old_texture, in_new_texture);

		// Update the UniformSetCacheRD entry if this set was created through the cache.
		UniformSetCacheRD *const uniform_set_cache = UniformSetCacheRD::get_singleton();
		if (uniform_set_cache->is_cache_invalidation_callback(us->invalidated_callback)) {
			uniform_set_cache->texture_replaced_in_uniform_set(us->invalidated_callback_userdata, in_old_texture, in_new_texture);
		}

		// Since the real driver id is used by the original set, clear the temporary set's driver id.
		new_us->driver_id = RenderingDeviceDriver::UniformSetID();

		// Remove its dependency entries and free the temporary RID.
		HashMap<RID, HashSet<RID>>::Iterator rev_it = reverse_dependency_map.find(new_us_rid);
		if (rev_it) {
			for (const RID &dep_on : rev_it->value) {
				HashSet<RID> *fwd = dependency_map.getptr(dep_on);
				if (fwd) {
					fwd->erase(new_us_rid);
				}
			}
			reverse_dependency_map.remove(rev_it);
		}
		HashMap<RID, HashSet<RID>>::Iterator fwd_it = dependency_map.find(new_us_rid);
		if (fwd_it) {
			dependency_map.remove(fwd_it);
		}

		uniform_set_owner.free(new_us_rid);
	}

	free_rid(in_old_texture);

	frames_pending_resources_for_processing = uint32_t(frames.size());
}

// The full list of resources that can be named is in the VkObjectType enum.
// We just expose the resources that are owned and can be accessed easily.
void RenderingDevice::set_resource_name(RID in_id_arg, const String &in_name_arg) {
	_THREAD_SAFE_METHOD_

	if (texture_owner.owns(in_id_arg)) {
		Texture *texture = texture_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_TEXTURE, texture->driver_id, in_name_arg);
	} else if (framebuffer_owner.owns(in_id_arg)) {
		//Framebuffer *framebuffer = framebuffer_owner.get_or_null(in_id_arg);
		// Not implemented for now as the relationship between Framebuffer and RenderPass is very complex.
	} else if (sampler_owner.owns(in_id_arg)) {
		RenderingDeviceDriver::SamplerID sampler_driver_id = *sampler_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_SAMPLER, sampler_driver_id, in_name_arg);
	} else if (vertex_buffer_owner.owns(in_id_arg)) {
		Buffer *vertex_buffer = vertex_buffer_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, vertex_buffer->driver_id, in_name_arg);
	} else if (index_buffer_owner.owns(in_id_arg)) {
		IndexBuffer *index_buffer = index_buffer_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, index_buffer->driver_id, in_name_arg);
	} else if (shader_owner.owns(in_id_arg)) {
		Shader *shader = shader_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_SHADER, shader->driver_id, in_name_arg);
	} else if (uniform_buffer_owner.owns(in_id_arg)) {
		Buffer *uniform_buffer = uniform_buffer_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, uniform_buffer->driver_id, in_name_arg);
	} else if (texture_buffer_owner.owns(in_id_arg)) {
		Buffer *texture_buffer = texture_buffer_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, texture_buffer->driver_id, in_name_arg);
	} else if (storage_buffer_owner.owns(in_id_arg)) {
		Buffer *storage_buffer = storage_buffer_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, storage_buffer->driver_id, in_name_arg);
	} else if (uniform_set_owner.owns(in_id_arg)) {
		UniformSet *uniform_set = uniform_set_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_UNIFORM_SET, uniform_set->driver_id, in_name_arg);
	} else if (render_pipeline_owner.owns(in_id_arg)) {
		RenderPipeline *pipeline = render_pipeline_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_PIPELINE, pipeline->driver_id, in_name_arg);
	} else if (compute_pipeline_owner.owns(in_id_arg)) {
		ComputePipeline *pipeline = compute_pipeline_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_PIPELINE, pipeline->driver_id, in_name_arg);
	} else if (acceleration_structure_owner.owns(in_id_arg)) {
		AccelerationStructure *acceleration_structure = acceleration_structure_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_ACCELERATION_STRUCTURE, acceleration_structure->driver_id, in_name_arg);
	} else if (raytracing_pipeline_owner.owns(in_id_arg)) {
		RaytracingPipeline *pipeline = raytracing_pipeline_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_RAYTRACING_PIPELINE, pipeline->driver_id, in_name_arg);
	} else if (hit_sbt_owner.owns(in_id_arg)) {
		HitShaderBindingTable *hit_sbt = hit_sbt_owner.get_or_null(in_id_arg);
		driver->set_object_name(RenderingDeviceDriver::OBJECT_TYPE_BUFFER, hit_sbt->driver_id, in_name_arg);
	} else {
		PRINT_ERROR("Attempted to name invalid ID: " + itos(in_id_arg.get_id()));
		return;
	}
#ifdef DEV_ENABLED
	resource_names[in_id_arg] = in_name_arg;
#endif
}

void RenderingDevice::_draw_command_begin_label(String in_label_name, const Color &in_color) {
	draw_command_begin_label(in_label_name.utf8().span(), in_color);
}

void RenderingDevice::draw_command_begin_label(const Span<char> in_label_name, const Color &in_color) {
	ERR_RENDER_THREAD_GUARD();

	if (!context->is_debug_utils_enabled()) {
		return;
	}

	draw_graph.begin_label(in_label_name, in_color);
}

void RenderingDevice::draw_command_end_label() {
	ERR_RENDER_THREAD_GUARD();

	draw_graph.end_label();
}

String RenderingDevice::get_device_vendor_name() const {
	return _get_device_vendor_name(device);
}

String RenderingDevice::get_device_name() const {
	return device.name;
}

RenderingDeviceEnums::DeviceType RenderingDevice::get_device_type() const {
	return RenderingDeviceEnums::DeviceType(device.type);
}

String RenderingDevice::get_device_api_name() const {
	return driver->get_api_name();
}

bool RenderingDevice::is_composite_alpha_supported() const {
	return driver->is_composite_alpha_supported(main_queue);
}

String RenderingDevice::get_device_api_version() const {
	return driver->get_api_version();
}

String RenderingDevice::get_device_pipeline_cache_uuid() const {
	return driver->get_pipeline_cache_uuid();
}

RenderingDevice::DriverWorkarounds RenderingDevice::get_driver_workarounds() const {
	return driver->get_driver_workarounds();
}

void RenderingDevice::swap_buffers(bool in_present) {
	ERR_RENDER_THREAD_GUARD();

	OrblitProfileZoneGroupedFirst(_profile_zone, "_end_frame");
	_end_frame();

	OrblitProfileZoneGrouped(_profile_zone, "_execute_frame");
	_execute_frame(in_present);

	// Advance to the next frame and begin recording again.
	frame = (frame + 1) % frames.size();

	OrblitProfileZoneGrouped(_profile_zone, "_begin_frame");
	_begin_frame(true);
}

void RenderingDevice::submit() {
	ERR_RENDER_THREAD_GUARD();
	RETURN_IF_MSG(is_main_instance, "Only local devices can submit and sync.");
	RETURN_IF_MSG(local_device_processing, "device already submitted, call sync to wait until done.");

	_end_frame();
	_execute_frame(false);
	local_device_processing = true;
}

void RenderingDevice::sync() {
	ERR_RENDER_THREAD_GUARD();
	RETURN_IF_MSG(is_main_instance, "Only local devices can submit and sync.");
	RETURN_IF_MSG(!local_device_processing, "sync can only be called after a submit");

	_begin_frame(true);
	local_device_processing = false;
}

void RenderingDevice::_free_pending_resources(int in_frame_arg) {
	// Free in dependency usage order, so nothing weird happens.
	// Pipelines.
	while (frames[in_frame_arg].render_pipelines_to_dispose_of.front()) {
		RenderPipeline *pipeline = &frames[in_frame_arg].render_pipelines_to_dispose_of.front()->get();

		driver->pipeline_free(pipeline->driver_id);

		frames[in_frame_arg].render_pipelines_to_dispose_of.pop_front();
	}

	while (frames[in_frame_arg].compute_pipelines_to_dispose_of.front()) {
		ComputePipeline *pipeline = &frames[in_frame_arg].compute_pipelines_to_dispose_of.front()->get();

		driver->pipeline_free(pipeline->driver_id);

		frames[in_frame_arg].compute_pipelines_to_dispose_of.pop_front();
	}

	while (frames[in_frame_arg].raytracing_pipelines_to_dispose_of.front()) {
		RaytracingPipeline *pipeline = &frames[in_frame_arg].raytracing_pipelines_to_dispose_of.front()->get();

		driver->buffer_free(pipeline->sbt_buffer.driver_id);
		buffer_memory.sub(pipeline->sbt_buffer.size);

		driver->raytracing_pipeline_free(pipeline->driver_id);

		frames[in_frame_arg].raytracing_pipelines_to_dispose_of.pop_front();
	}

	// Acceleration structures.
	while (frames[in_frame_arg].acceleration_structures_to_dispose_of.front()) {
		AccelerationStructure &acceleration_structure = frames[in_frame_arg].acceleration_structures_to_dispose_of.front()->get();

		driver->acceleration_structure_free(acceleration_structure.driver_id);

		if (acceleration_structure.scratch_buffer) {
			buffer_memory.sub(driver->buffer_get_allocation_size(acceleration_structure.scratch_buffer));
			driver->buffer_free(acceleration_structure.scratch_buffer);
		}

		if (!acceleration_structure.instance_buffers.is_empty()) {
			uint32_t instance_buffer_size = driver->api_trait_get(RenderingDeviceDriver::API_TRAIT_ACCELERATION_STRUCTURE_INSTANCE_SIZE) * acceleration_structure.max_instance_count;
			for (AccelerationStructure::InstanceBuffer &instance_buffer : acceleration_structure.instance_buffers) {
				driver->buffer_unmap(instance_buffer.driver_id);
				driver->buffer_free(instance_buffer.driver_id);
			}

			buffer_memory.sub(instance_buffer_size * acceleration_structure.instance_buffers.size());
		}

		frames[in_frame_arg].acceleration_structures_to_dispose_of.pop_front();
	}

	// Uniform sets.
	while (frames[in_frame_arg].uniform_sets_to_dispose_of.front()) {
		UniformSet *uniform_set = &frames[in_frame_arg].uniform_sets_to_dispose_of.front()->get();

		driver->uniform_set_free(uniform_set->driver_id);

		frames[in_frame_arg].uniform_sets_to_dispose_of.pop_front();
	}

	// Shaders.
	while (frames[in_frame_arg].shaders_to_dispose_of.front()) {
		Shader *shader = &frames[in_frame_arg].shaders_to_dispose_of.front()->get();

		driver->shader_free(shader->driver_id);

		frames[in_frame_arg].shaders_to_dispose_of.pop_front();
	}

	// Samplers.
	while (frames[in_frame_arg].samplers_to_dispose_of.front()) {
		RenderingDeviceDriver::SamplerID sampler = frames[in_frame_arg].samplers_to_dispose_of.front()->get();

		driver->sampler_free(sampler);

		frames[in_frame_arg].samplers_to_dispose_of.pop_front();
	}

	// Framebuffers.
	while (frames[in_frame_arg].framebuffers_to_dispose_of.front()) {
		Framebuffer *framebuffer = &frames[in_frame_arg].framebuffers_to_dispose_of.front()->get();
		draw_graph.framebuffer_cache_free(driver, framebuffer->framebuffer_cache);
		frames[in_frame_arg].framebuffers_to_dispose_of.pop_front();
	}

	// Textures.
	while (frames[in_frame_arg].textures_to_dispose_of.front()) {
		Texture *texture = &frames[in_frame_arg].textures_to_dispose_of.front()->get();
		if (texture->bound) {
			PRINT_WARNING("Deleted a texture while it was bound.");
		}

		_texture_free_shared_fallback(texture);

		texture_memory.sub(driver->texture_get_allocation_size(texture->driver_id));
		driver->texture_free(texture->driver_id);

		frames[in_frame_arg].textures_to_dispose_of.pop_front();
	}

	// Buffers.
	while (frames[in_frame_arg].buffers_to_dispose_of.front()) {
		Buffer &buffer = frames[in_frame_arg].buffers_to_dispose_of.front()->get();
		driver->buffer_free(buffer.driver_id);
		buffer_memory.sub(buffer.size);

		frames[in_frame_arg].buffers_to_dispose_of.pop_front();
	}

	if (frames_pending_resources_for_processing > 0u) {
		--frames_pending_resources_for_processing;
	}
}

uint32_t RenderingDevice::get_frame_delay() const {
	return frames.size();
}

uint64_t RenderingDevice::get_memory_usage(MemoryType in_type_arg) const {
	switch (in_type_arg) {
		case MEMORY_BUFFERS: {
			return buffer_memory.get();
		}
		case MEMORY_TEXTURES: {
			return texture_memory.get();
		}
		case MEMORY_TOTAL: {
			return driver->get_total_memory_used();
		}
		default: {
			ASSERT_IN_DEV_BUILD(false);
			return 0;
		}
	}
}

void RenderingDevice::_begin_frame(bool in_presented) {
	OrblitProfileZoneGroupedFirst(_profile_zone, "_stall_for_frame");
	// Before writing to this frame, wait for it to be finished.
	_stall_for_frame(frame);

	if (command_pool_reset_enabled) {
		OrblitProfileZoneGrouped(_profile_zone, "driver->command_pool_reset");
		bool reset = driver->command_pool_reset(frames[frame].command_pool);
		RETURN_IF(!reset);
	}

	if (in_presented) {
		OrblitProfileZoneGrouped(_profile_zone, "update_perf_report");
		update_perf_report();
		driver->linear_uniform_set_pools_reset(frame);
	}

	// Begin recording on the frame's command buffers.
	OrblitProfileZoneGrouped(_profile_zone, "driver->begin_segment");
	driver->begin_segment(frame, frames_drawn++);
	OrblitProfileZoneGrouped(_profile_zone, "driver->command_buffer_begin");
	driver->command_buffer_begin(frames[frame].command_buffer);

	// Reset the graph.
	OrblitProfileZoneGrouped(_profile_zone, "draw_graph.begin");
	draw_graph.begin();

	// Erase pending resources.
	OrblitProfileZoneGrouped(_profile_zone, "_free_pending_resources");
	_free_pending_resources(frame);

	// Advance staging buffers if used.
	if (upload_staging_buffers.used) {
		upload_staging_buffers.current = (upload_staging_buffers.current + 1) % upload_staging_buffers.blocks.size();
		upload_staging_buffers.used = false;
	}

	if (download_staging_buffers.used) {
		download_staging_buffers.current = (download_staging_buffers.current + 1) % download_staging_buffers.blocks.size();
		download_staging_buffers.used = false;
	}

	if (frames[frame].timestamp_count) {
		driver->timestamp_query_pool_get_results(frames[frame].timestamp_pool, frames[frame].timestamp_count, frames[frame].timestamp_result_values.ptr());
		driver->command_timestamp_query_pool_reset(frames[frame].command_buffer, frames[frame].timestamp_pool, frames[frame].timestamp_count);
		SWAP(frames[frame].timestamp_names, frames[frame].timestamp_result_names);
		SWAP(frames[frame].timestamp_cpu_values, frames[frame].timestamp_cpu_result_values);
	}

	frames[frame].timestamp_result_count = frames[frame].timestamp_count;
	frames[frame].timestamp_count = 0;
	frames[frame].index = Engine::get_singleton()->get_frames_drawn();
}

void RenderingDevice::_end_frame() {
	if (draw_list.active) {
		PRINT_ERROR("Found open draw list at the end of the frame, this should never happen (further drawing will likely not work).");
	}

	if (compute_list.active) {
		PRINT_ERROR("Found open compute list at the end of the frame, this should never happen (further compute will likely not work).");
	}

	if (raytracing_list.active) {
		PRINT_ERROR("Found open raytracing list at the end of the frame, this should never happen (further raytracing will likely not work).");
	}

	// The command buffer must be copied into a stack variable as the driver workarounds can change the command buffer in use.
	RenderingDeviceDriver::CommandBufferID command_buffer = frames[frame].command_buffer;
	OrblitProfileZoneGroupedFirst(_profile_zone, "_submit_transfer_workers");
	_submit_transfer_workers(command_buffer);
	OrblitProfileZoneGrouped(_profile_zone, "_submit_transfer_barriers");
	_submit_transfer_barriers(command_buffer);

#ifdef DEBUG_ENABLED
	bool reorder_commands = draw_graph_reorder_commands;
	bool full_barriers = draw_graph_full_barriers;
#else
	constexpr bool reorder_commands = (RENDER_GRAPH_REORDER == 1);
	constexpr bool full_barriers = (RENDER_GRAPH_FULL_BARRIERS == 1);
#endif

	OrblitProfileZoneGrouped(_profile_zone, "draw_graph.end");
	draw_graph.end(reorder_commands, full_barriers, command_buffer, frames[frame].command_buffer_pool);
	OrblitProfileZoneGrouped(_profile_zone, "driver->command_buffer_end");
	driver->command_buffer_end(command_buffer);
	OrblitProfileZoneGrouped(_profile_zone, "driver->end_segment");
	driver->end_segment();
}

void RenderingDevice::execute_chained_cmds(bool in_present_swap_chain, RenderingDeviceDriver::FenceID in_draw_fence,
		RenderingDeviceDriver::SemaphoreID in_dst_draw_semaphore_to_signal) {
	// Execute command buffers and use semaphores to wait on the execution of the previous one.
	// Normally there's only one command buffer, but driver workarounds can force situations where
	// there'll be more.
	uint32_t command_buffer_count = 1;
	RDG::CommandBufferPool &buffer_pool = frames[frame].command_buffer_pool;
	if (buffer_pool.buffers_used > 0) {
		command_buffer_count += buffer_pool.buffers_used;
		buffer_pool.buffers_used = 0;
	}

	thread_local LocalVector<RenderingDeviceDriver::SwapChainID> swap_chains;
	swap_chains.clear();

	// Instead of having just one command; we have potentially many (which had to be split due to an
	// Adreno workaround on mobile, only if the workaround is active). Thus we must execute all of them
	// and chain them together via semaphores as dependent executions.
	thread_local LocalVector<RenderingDeviceDriver::SemaphoreID> wait_semaphores;
	wait_semaphores = frames[frame].semaphores_to_wait_on;

	for (uint32_t i = 0; i < command_buffer_count; i++) {
		RenderingDeviceDriver::CommandBufferID command_buffer;
		RenderingDeviceDriver::SemaphoreID signal_semaphore;
		RenderingDeviceDriver::FenceID signal_fence;
		if (i > 0) {
			command_buffer = buffer_pool.buffers[i - 1];
		} else {
			command_buffer = frames[frame].command_buffer;
		}

		if (i == (command_buffer_count - 1)) {
			// This is the last command buffer, it should signal the semaphore & fence.
			signal_semaphore = in_dst_draw_semaphore_to_signal;
			signal_fence = in_draw_fence;

			if (in_present_swap_chain) {
				// Just present the swap chains as part of the last command execution.
				swap_chains = frames[frame].swap_chains_to_present;
			}
		} else {
			signal_semaphore = buffer_pool.semaphores[i];
			// Semaphores always need to be signaled if it's not the last command buffer.
		}

		driver->command_queue_execute_and_present(main_queue, wait_semaphores, command_buffer,
				signal_semaphore ? signal_semaphore : VectorView<RenderingDeviceDriver::SemaphoreID>(), signal_fence,
				swap_chains);

		// Make the next command buffer wait on the semaphore signaled by this one.
		wait_semaphores.resize(1);
		wait_semaphores[0] = signal_semaphore;
	}

	frames[frame].semaphores_to_wait_on.clear();
}

void RenderingDevice::_execute_frame(bool in_present) {
	// Check whether this frame should present the swap chains and in which queue.
	const bool frame_can_present = in_present && !frames[frame].swap_chains_to_present.is_empty();
	const bool separate_present_queue = main_queue != present_queue;

	// The semaphore is required if the frame can be presented and a separate present queue is used;
	// since the separate queue will wait for that semaphore before presenting.
	const RenderingDeviceDriver::SemaphoreID semaphore = (frame_can_present && separate_present_queue)
			? frames[frame].semaphore
			: RenderingDeviceDriver::SemaphoreID(nullptr);
	const bool present_swap_chain = frame_can_present && !separate_present_queue;

	execute_chained_cmds(present_swap_chain, frames[frame].fence, semaphore);
	// Indicate the fence has been signaled so the next time the frame's contents need to be
	// used, the CPU needs to wait on the work to be completed.
	frames[frame].fence_signaled = true;

	if (frame_can_present) {
		if (separate_present_queue) {
			// Issue the presentation separately if the presentation queue is different from the main queue.
			driver->command_queue_execute_and_present(present_queue, frames[frame].semaphore, {}, {}, {}, frames[frame].swap_chains_to_present);
		}

		frames[frame].swap_chains_to_present.clear();
	}
}

void RenderingDevice::_stall_for_frame(uint32_t in_frame_arg) {
	thread_local PackedByteArray packed_byte_array;

	if (frames[in_frame_arg].fence_signaled) {
		OrblitProfileZoneGroupedFirst(_profile_zone, "driver->fence_wait");
		driver->fence_wait(frames[in_frame_arg].fence);
		frames[in_frame_arg].fence_signaled = false;

		// Flush any pending requests for asynchronous buffer downloads.
		if (!frames[in_frame_arg].download_buffer_get_data_requests.is_empty()) {
			OrblitProfileZoneGrouped(_profile_zone, "flush asynchronous buffer downloads");
			for (uint32_t i = 0; i < frames[in_frame_arg].download_buffer_get_data_requests.size(); i++) {
				const BufferGetDataRequest &request = frames[in_frame_arg].download_buffer_get_data_requests[i];
				packed_byte_array.resize(request.size);

				uint32_t array_offset = 0;
				for (uint32_t j = 0; j < request.frame_local_count; j++) {
					uint32_t local_index = request.frame_local_index + j;
					const RenderingDeviceDriver::BufferCopyRegion &region = frames[in_frame_arg].download_buffer_copy_regions[local_index];
					uint8_t *buffer_data = driver->buffer_map(frames[in_frame_arg].download_buffer_staging_buffers[local_index]);
					memcpy(&packed_byte_array.write[array_offset], &buffer_data[region.dst_offset], region.size);
					driver->buffer_unmap(frames[in_frame_arg].download_buffer_staging_buffers[local_index]);
					array_offset += region.size;
				}

				request.callback.call(packed_byte_array);
			}

			frames[in_frame_arg].download_buffer_staging_buffers.clear();
			frames[in_frame_arg].download_buffer_copy_regions.clear();
			frames[in_frame_arg].download_buffer_get_data_requests.clear();
		}

		// Flush any pending requests for asynchronous texture downloads.
		if (!frames[in_frame_arg].download_texture_get_data_requests.is_empty()) {
			OrblitProfileZoneGrouped(_profile_zone, "flush asynchronous texture downloads");
			for (uint32_t i = 0; i < frames[in_frame_arg].download_texture_get_data_requests.size(); i++) {
				const TextureGetDataRequest &request = frames[in_frame_arg].download_texture_get_data_requests[i];
				uint32_t texture_size = get_image_format_required_size(request.format, request.width, request.height, request.depth, request.mipmaps);
				packed_byte_array.resize(texture_size);

				// Find the block size of the texture's format.
				uint32_t block_w = 0;
				uint32_t block_h = 0;
				get_compressed_image_format_block_dimensions(request.format, block_w, block_h);

				uint32_t block_size = get_compressed_image_format_block_byte_size(request.format);
				uint32_t pixel_size = get_image_format_pixel_size(request.format);
				uint32_t region_size = texture_download_region_size_px;

				for (uint32_t j = 0; j < request.frame_local_count; j++) {
					uint32_t local_index = request.frame_local_index + j;
					const RenderingDeviceDriver::BufferTextureCopyRegion &region = frames[in_frame_arg].download_buffer_texture_copy_regions[local_index];
					uint32_t w = STEPIFY(request.width >> region.texture_subresource.mipmap, block_w);
					uint32_t h = STEPIFY(request.height >> region.texture_subresource.mipmap, block_h);
					uint32_t region_w = MIN(region_size, w - region.texture_offset.x);
					uint32_t region_h = MIN(region_size, h - region.texture_offset.y);

					uint8_t *buffer_data = driver->buffer_map(frames[in_frame_arg].download_texture_staging_buffers[local_index]);
					const uint8_t *read_ptr = buffer_data + region.buffer_offset;
					uint8_t *write_ptr = packed_byte_array.ptrw() + frames[in_frame_arg].download_texture_mipmap_offsets[local_index];
					uint32_t unit_size = pixel_size;
					if (block_w != 1 || block_h != 1) {
						unit_size = block_size;
					}

					write_ptr += ((region.texture_offset.y / block_h) * (w / block_w) + (region.texture_offset.x / block_w)) * unit_size;
					for (uint32_t y = region_h / block_h; y > 0; y--) {
						memcpy(write_ptr, read_ptr, (region_w / block_w) * unit_size);
						write_ptr += (w / block_w) * unit_size;
						read_ptr += region.row_pitch;
					}

					driver->buffer_unmap(frames[in_frame_arg].download_texture_staging_buffers[local_index]);
				}

				request.callback.call(packed_byte_array);
			}

			OrblitProfileZoneGrouped(_profile_zone, "clear buffers");
			frames[in_frame_arg].download_texture_staging_buffers.clear();
			frames[in_frame_arg].download_buffer_texture_copy_regions.clear();
			frames[in_frame_arg].download_texture_mipmap_offsets.clear();
			frames[in_frame_arg].download_texture_get_data_requests.clear();
		}
	}
}

void RenderingDevice::_stall_for_previous_frames() {
	for (uint32_t i = 0; i < frames.size(); i++) {
		_stall_for_frame(i);
	}
}

void RenderingDevice::_flush_and_stall_for_all_frames(bool in_begin_frame) {
	_stall_for_previous_frames();
	_end_frame();
	_execute_frame(false);

	if (in_begin_frame) {
		_begin_frame();
	} else {
		_stall_for_frame(frame);
	}
}

Error RenderingDevice::initialize(RenderingContextDriver *in_context_arg, DisplaySystemEnums::WindowID in_main_window) {
	ERR_RENDER_THREAD_GUARD_V(ERR_UNAVAILABLE);

	Error err;
	RenderingContextDriver::SurfaceID main_surface = 0;
	is_main_instance = (singleton == this) && (in_main_window != DisplaySystemEnums::INVALID_WINDOW_ID);
	if (in_main_window != DisplaySystemEnums::INVALID_WINDOW_ID) {
		// Retrieve the surface from the main window if it was specified.
		main_surface = in_context_arg->surface_get_from_window(in_main_window);
		RETURN_VALUE_IF(main_surface == 0, FAILED);
	}

	context = in_context_arg;
	driver = context->driver_create();

	print_verbose("Devices:");
	int32_t device_index = Engine::get_singleton()->get_gpu_index();
	const uint32_t device_count = context->device_get_count();
	const bool device_index_out_of_range = (device_index >= int32_t(device_count));
	const bool detect_device = (device_index < 0) || device_index_out_of_range;

	if (device_index_out_of_range) {
		PRINT_WARNING(vformat("The specified GPU index %d is out of range on this system (0-%d). Falling back to automatic device selection.", device_index, device_count - 1));
	}

	uint32_t device_type_score = 0;
	for (uint32_t i = 0; i < device_count; i++) {
		RenderingContextDriver::Device device_option = context->device_get(i);
		String name = device_option.name;
		String vendor = _get_device_vendor_name(device_option);
		String type = _get_device_type_name(device_option);
		bool present_supported = main_surface != 0 ? context->device_supports_present(i, main_surface) : false;
		print_verbose("  #" + itos(i) + ": " + vendor + " " + name + " - " + (present_supported ? "Supported" : "Unsupported") + ", " + type);
		if (detect_device && (present_supported || main_surface == 0)) {
			// If a window was specified, present must be supported by the device to be available as an option.
			// Assign a score for each type of device and prefer the device with the higher score.
			uint32_t option_score = _get_device_type_score(device_option);
			if (option_score > device_type_score) {
				device_index = i;
				device_type_score = option_score;
			}
		}
	}

	RETURN_VALUE_IF_MSG((device_index < 0) || (device_index >= int32_t(device_count)), ERR_CANT_CREATE, "None of the devices supports both graphics and present queues.");

	uint32_t frame_count = 1;
	if (main_surface != 0) {
		frame_count = MAX(2U, uint32_t(GET_PROJECT_SETTING("rendering/rendering_device/vsync/frame_queue_size")));
	}

	frame = 0;
	max_timestamp_query_elements = GET_PROJECT_SETTING("debug/settings/profiler/max_timestamp_query_elements");

	device = context->device_get(device_index);
	err = driver->initialize(device_index, frame_count);
	RETURN_VALUE_IF_MSG(err != OK, FAILED, "Failed to initialize driver for device.");

	if (is_main_instance) {
		// Only the singleton instance with a display should print this information.
		String rendering_method;
		if (OS::get_singleton()->get_current_rendering_method() == "mobile") {
			rendering_method = "Forward Mobile";
		} else {
			rendering_method = "Forward+";
		}

		// Output our device version.
		Engine::get_singleton()->print_header(vformat("%s %s - %s - Using Device #%d: %s - %s", get_device_api_name(), get_device_api_version(), rendering_method, device_index, _get_device_vendor_name(device), device.name));
	}

	// Pick the main queue family. It is worth noting we explicitly do not request the transfer bit, as apparently the specification defines
	// that the existence of either the graphics or compute bit implies that the queue can also do transfer operations, but it is optional
	// to indicate whether it supports them or not with the dedicated transfer bit if either is set.
	BitField<RenderingDeviceDriver::CommandQueueFamilyBits> main_queue_bits = {};
	main_queue_bits.set_flag(RenderingDeviceDriver::COMMAND_QUEUE_FAMILY_GRAPHICS_BIT);
	main_queue_bits.set_flag(RenderingDeviceDriver::COMMAND_QUEUE_FAMILY_COMPUTE_BIT);

#if !FORCE_SEPARATE_PRESENT_QUEUE
	// Needing to use a separate queue for presentation is an edge case that remains to be seen what hardware triggers it at all.
	main_queue_family = driver->command_queue_family_get(main_queue_bits, main_surface);
	if (!main_queue_family && (main_surface != 0))
#endif
	{
		// If it was not possible to find a main queue that supports the surface, we attempt to get two different queues instead.
		main_queue_family = driver->command_queue_family_get(main_queue_bits);
		present_queue_family = driver->command_queue_family_get(BitField<RenderingDeviceDriver::CommandQueueFamilyBits>(), main_surface);
		RETURN_VALUE_IF(!present_queue_family, FAILED);
	}

	RETURN_VALUE_IF(!main_queue_family, FAILED);

	// Create the main queue.
	main_queue = driver->command_queue_create(main_queue_family, true);
	RETURN_VALUE_IF(!main_queue, FAILED);

	transfer_queue_family = driver->command_queue_family_get(RenderingDeviceDriver::COMMAND_QUEUE_FAMILY_TRANSFER_BIT);
	if (!transfer_queue_family) {
		// Use main queue family if transfer queue family is not supported.
		transfer_queue_family = main_queue_family;
	}

	// Create the transfer queue.
	transfer_queue = driver->command_queue_create(transfer_queue_family);
	RETURN_VALUE_IF(!transfer_queue, FAILED);

	if (present_queue_family) {
		// Create the present queue.
		present_queue = driver->command_queue_create(present_queue_family);
		RETURN_VALUE_IF(!present_queue, FAILED);
	} else {
		// Use main queue as the present queue.
		present_queue = main_queue;
		present_queue_family = main_queue_family;
	}

	// Use the processor count as the max amount of transfer workers that can be created.
	transfer_worker_pool_max_size = OS::get_singleton()->get_processor_count();

	// Pre-allocate to avoid locking a mutex when indexing into them.
	transfer_worker_pool.resize(transfer_worker_pool_max_size);
	transfer_worker_operation_used_by_draw.resize(transfer_worker_pool_max_size);

	frames.resize(frame_count);

	// Create data for all the frames.
	bool frame_failed = false;
	for (uint32_t i = 0; i < frames.size(); i++) {
		frames[i].index = 0;

		// Create command pool, command buffers, semaphores and fences.
		frames[i].command_pool = driver->command_pool_create(main_queue_family, RenderingDeviceDriver::COMMAND_BUFFER_TYPE_PRIMARY);
		if (!frames[i].command_pool) {
			frame_failed = true;
			break;
		}
		frames[i].command_buffer = driver->command_buffer_create(frames[i].command_pool);
		if (!frames[i].command_buffer) {
			frame_failed = true;
			break;
		}
		frames[i].semaphore = driver->semaphore_create();
		if (!frames[i].semaphore) {
			frame_failed = true;
			break;
		}
		frames[i].fence = driver->fence_create();
		if (!frames[i].fence) {
			frame_failed = true;
			break;
		}
		frames[i].fence_signaled = false;

		// Create query pool.
		frames[i].timestamp_pool = driver->timestamp_query_pool_create(max_timestamp_query_elements);
		frames[i].timestamp_names.resize(max_timestamp_query_elements);
		frames[i].timestamp_cpu_values.resize(max_timestamp_query_elements);
		frames[i].timestamp_count = 0;
		frames[i].timestamp_result_names.resize(max_timestamp_query_elements);
		frames[i].timestamp_cpu_result_values.resize(max_timestamp_query_elements);
		frames[i].timestamp_result_values.resize(max_timestamp_query_elements);
		frames[i].timestamp_result_count = 0;

		// Assign the main queue family and command pool to the command buffer pool.
		frames[i].command_buffer_pool.pool = frames[i].command_pool;

		// Create the semaphores for the transfer workers.
		frames[i].transfer_worker_semaphores.resize(transfer_worker_pool_max_size);
		for (uint32_t j = 0; j < transfer_worker_pool_max_size; j++) {
			frames[i].transfer_worker_semaphores[j] = driver->semaphore_create();
			if (!frames[i].transfer_worker_semaphores[j]) {
				frame_failed = true;
				break;
			}
		}
	}
	if (frame_failed) {
		// Clean up created data.
		for (uint32_t i = 0; i < frames.size(); i++) {
			if (frames[i].command_pool) {
				driver->command_pool_free(frames[i].command_pool);
			}
			if (frames[i].semaphore) {
				driver->semaphore_free(frames[i].semaphore);
			}
			if (frames[i].fence) {
				driver->fence_free(frames[i].fence);
			}
			if (frames[i].timestamp_pool) {
				driver->timestamp_query_pool_free(frames[i].timestamp_pool);
			}
			for (uint32_t j = 0; j < frames[i].transfer_worker_semaphores.size(); j++) {
				if (frames[i].transfer_worker_semaphores[j]) {
					driver->semaphore_free(frames[i].transfer_worker_semaphores[j]);
				}
			}
		}
		frames.clear();
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, "Failed to create frame data.");
	}

	// Start from frame count, so everything else is immediately old.
	frames_drawn = frames.size();

	// Initialize recording on the first frame.
	driver->begin_segment(frame, frames_drawn++);
	driver->command_buffer_begin(frames[0].command_buffer);

	// Create draw graph and start it initialized as well.

#ifdef DEBUG_ENABLED
	_configure_draw_graph_flags();
#endif

	draw_graph.initialize(driver, &_render_pass_create_from_graph, frames.size(), main_queue_family, SECONDARY_COMMAND_BUFFERS_PER_FRAME);
	draw_graph.begin();

	for (uint32_t i = 0; i < frames.size(); i++) {
		// Reset all queries in a query pool before doing any operations with them..
		driver->command_timestamp_query_pool_reset(frames[0].command_buffer, frames[i].timestamp_pool, max_timestamp_query_elements);
	}

	// Convert block size from KB.
	upload_staging_buffers.block_size = GET_PROJECT_SETTING("rendering/rendering_device/staging_buffer/block_size_kb");
	upload_staging_buffers.block_size = MAX(4u, upload_staging_buffers.block_size);
	upload_staging_buffers.block_size *= 1024;

	// Convert staging buffer size from MB.
	upload_staging_buffers.max_size = GET_PROJECT_SETTING("rendering/rendering_device/staging_buffer/max_size_mb");
	upload_staging_buffers.max_size = MAX(1u, upload_staging_buffers.max_size);
	upload_staging_buffers.max_size *= 1024 * 1024;
	upload_staging_buffers.max_size = MAX(upload_staging_buffers.max_size, upload_staging_buffers.block_size * 4);

	// Copy the sizes to the download staging buffers.
	download_staging_buffers.block_size = upload_staging_buffers.block_size;
	download_staging_buffers.max_size = upload_staging_buffers.max_size;

	texture_upload_region_size_px = GET_PROJECT_SETTING("rendering/rendering_device/staging_buffer/texture_upload_region_size_px");
	texture_upload_region_size_px = Math::nearest_power_of_2_templated(texture_upload_region_size_px);

	texture_download_region_size_px = GET_PROJECT_SETTING("rendering/rendering_device/staging_buffer/texture_download_region_size_px");
	texture_download_region_size_px = Math::nearest_power_of_2_templated(texture_download_region_size_px);

	// Ensure current staging block is valid and at least one per frame exists.
	upload_staging_buffers.current = 0;
	upload_staging_buffers.used = false;
	upload_staging_buffers.usage_bits = RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_FROM_BIT;

	download_staging_buffers.current = 0;
	download_staging_buffers.used = false;
	download_staging_buffers.usage_bits = RenderingDeviceDriver::BUFFER_USAGE_TRANSFER_TO_BIT;

	for (uint32_t i = 0; i < frames.size(); i++) {
		// Staging was never used, create the blocks.
		err = _insert_staging_block(upload_staging_buffers);
		RETURN_VALUE_IF(err, FAILED);

		err = _insert_staging_block(download_staging_buffers);
		RETURN_VALUE_IF(err, FAILED);
	}

	draw_list = DrawList();
	compute_list = ComputeList();
	raytracing_list = RaytracingList();

	bool project_pipeline_cache_enable = GET_PROJECT_SETTING("rendering/rendering_device/pipeline_cache/enable");
	if (is_main_instance && project_pipeline_cache_enable) {
		// Only the instance that is not a local device and is also the singleton is allowed to manage a pipeline cache.
		pipeline_cache_file_path = vformat("user://vulkan/pipelines.%s.%s",
				OS::get_singleton()->get_current_rendering_method(),
				device.name.validate_filename().replace_char(' ', '_').to_lower());
		if (Engine::get_singleton()->is_editor_hint()) {
			pipeline_cache_file_path += ".editor";
		}
		pipeline_cache_file_path += ".cache";

		Vector<uint8_t> cache_data = _load_pipeline_cache();
		pipeline_cache_enabled = driver->pipeline_cache_create(cache_data);
		if (pipeline_cache_enabled) {
			pipeline_cache_size = driver->pipeline_cache_query_size();
			print_verbose(vformat("Startup PSO cache (%.1f MiB)", pipeline_cache_size / (1024.0f * 1024.0f)));
		}
	}

	// Find the best method available for VRS on the current hardware.
	_vrs_detect_method();

	return OK;
}

Vector<uint8_t> RenderingDevice::_load_pipeline_cache() {
	DirAccess::make_dir_recursive_absolute(pipeline_cache_file_path.get_base_dir());

	if (FileAccess::exists(pipeline_cache_file_path)) {
		Error file_error;
		Vector<uint8_t> file_data = FileAccess::get_file_as_bytes(pipeline_cache_file_path, &file_error);
		return file_data;
	} else {
		return Vector<uint8_t>();
	}
}

void RenderingDevice::update_pipeline_cache(bool in_closing) {
	RETURN_IF(!pipeline_cache_enabled);

	_THREAD_SAFE_METHOD_

	{
		bool still_saving = pipeline_cache_save_task != WorkerThreadPool::INVALID_TASK_ID && !WorkerThreadPool::get_singleton()->is_task_completed(pipeline_cache_save_task);
		if (still_saving) {
			if (in_closing) {
				WorkerThreadPool::get_singleton()->wait_for_task_completion(pipeline_cache_save_task);
				pipeline_cache_save_task = WorkerThreadPool::INVALID_TASK_ID;
			} else {
				// We can't save until the currently running save is done. We'll retry next time; worst case, we'll save when exiting.
				return;
			}
		}
	}

	{
		size_t new_pipelines_cache_size = driver->pipeline_cache_query_size();
		RETURN_IF(!new_pipelines_cache_size);
		size_t difference = new_pipelines_cache_size - pipeline_cache_size;

		bool must_save = false;

		if (in_closing) {
			must_save = difference > 0;
		} else {
			float save_interval = GET_PROJECT_SETTING("rendering/rendering_device/pipeline_cache/save_chunk_size_mb");
			must_save = difference > 0 && difference / (1024.0f * 1024.0f) >= save_interval;
		}

		if (must_save) {
			pipeline_cache_size = new_pipelines_cache_size;
		} else {
			return;
		}
	}

	if (in_closing) {
		_save_pipeline_cache(this);
	} else {
		pipeline_cache_save_task = WorkerThreadPool::get_singleton()->add_native_task(&_save_pipeline_cache, this, false, "PipelineCacheSave");
	}
}

void RenderingDevice::_save_pipeline_cache(void *in_data_arg) {
	RenderingDevice *self = static_cast<RenderingDevice *>(in_data_arg);

	self->_thread_safe_.lock();
	Vector<uint8_t> cache_blob = self->driver->pipeline_cache_serialize();
	self->_thread_safe_.unlock();

	if (cache_blob.is_empty()) {
		return;
	}
	print_verbose(vformat("Updated PSO cache (%.1f MiB)", cache_blob.size() / (1024.0f * 1024.0f)));

	Ref<FileAccess> f = FileAccess::open(self->pipeline_cache_file_path, FileAccess::WRITE, nullptr);
	if (f.is_valid()) {
		f->store_buffer(cache_blob);
	}
}

template <typename T>
void RenderingDevice::_free_rids(T &in_owner, const char *in_type_arg) {
	LocalVector<RID> owned = in_owner.get_owned_list();
	if (owned.size()) {
		if (owned.size() == 1) {
			PRINT_WARNING(vformat("1 RID of type \"%s\" was leaked.", in_type_arg));
		} else {
			PRINT_WARNING(vformat("%d RIDs of type \"%s\" were leaked.", owned.size(), in_type_arg));
		}
		for (const RID &rid : owned) {
#ifdef DEV_ENABLED
			if (resource_names.has(rid)) {
				print_line(String(" - ") + resource_names[rid]);
			}
#endif
			free_rid(rid);
		}
	}
}

void RenderingDevice::capture_timestamp(const String &in_name_arg) {
	ERR_RENDER_THREAD_GUARD();

	RETURN_IF_MSG(draw_list.active && draw_list.state.draw_count > 0, "Capturing timestamps during draw list creation is not allowed. Offending timestamp was: " + in_name_arg);
	RETURN_IF_MSG(compute_list.active && compute_list.state.dispatch_count > 0, "Capturing timestamps during compute list creation is not allowed. Offending timestamp was: " + in_name_arg);
	RETURN_IF_MSG(raytracing_list.active && raytracing_list.state.trace_count > 0, "Capturing timestamps during raytracing list creation is not allowed. Offending timestamp was: " + in_name_arg);
	RETURN_IF_MSG(frames[frame].timestamp_count >= max_timestamp_query_elements, vformat("Tried capturing more timestamps than the configured maximum (%d). You can increase this limit in the project settings under 'Debug/Settings' called 'Max Timestamp Query Elements'.", max_timestamp_query_elements));

	draw_graph.add_capture_timestamp(frames[frame].timestamp_pool, frames[frame].timestamp_count);

	frames[frame].timestamp_names[frames[frame].timestamp_count] = in_name_arg;
	frames[frame].timestamp_cpu_values[frames[frame].timestamp_count] = OS::get_singleton()->get_ticks_usec();
	frames[frame].timestamp_count++;
}

uint64_t RenderingDevice::get_driver_resource(DriverResource in_resource, RID in_rid, uint64_t in_index) {
	ERR_RENDER_THREAD_GUARD_V(0);

	uint64_t driver_id = 0;
	switch (in_resource) {
		case DRIVER_RESOURCE_LOGICAL_DEVICE:
		case DRIVER_RESOURCE_PHYSICAL_DEVICE:
		case DRIVER_RESOURCE_TOPMOST_OBJECT:
			break;
		case DRIVER_RESOURCE_COMMAND_QUEUE:
			driver_id = main_queue.id;
			break;
		case DRIVER_RESOURCE_QUEUE_FAMILY:
			driver_id = main_queue_family.id;
			break;
		case DRIVER_RESOURCE_TEXTURE:
		case DRIVER_RESOURCE_TEXTURE_VIEW:
		case DRIVER_RESOURCE_TEXTURE_DATA_FORMAT: {
			Texture *tex = texture_owner.get_or_null(in_rid);
			RETURN_VALUE_IF_NULL(tex, 0);

			driver_id = tex->driver_id.id;
		} break;
		case DRIVER_RESOURCE_SAMPLER: {
			RenderingDeviceDriver::SamplerID *sampler_driver_id = sampler_owner.get_or_null(in_rid);
			RETURN_VALUE_IF_NULL(sampler_driver_id, 0);

			driver_id = (*sampler_driver_id).id;
		} break;
		case DRIVER_RESOURCE_UNIFORM_SET: {
			UniformSet *uniform_set = uniform_set_owner.get_or_null(in_rid);
			RETURN_VALUE_IF_NULL(uniform_set, 0);

			driver_id = uniform_set->driver_id.id;
		} break;
		case DRIVER_RESOURCE_BUFFER: {
			Buffer *buffer = nullptr;
			if (vertex_buffer_owner.owns(in_rid)) {
				buffer = vertex_buffer_owner.get_or_null(in_rid);
			} else if (index_buffer_owner.owns(in_rid)) {
				buffer = index_buffer_owner.get_or_null(in_rid);
			} else if (uniform_buffer_owner.owns(in_rid)) {
				buffer = uniform_buffer_owner.get_or_null(in_rid);
			} else if (texture_buffer_owner.owns(in_rid)) {
				buffer = texture_buffer_owner.get_or_null(in_rid);
			} else if (storage_buffer_owner.owns(in_rid)) {
				buffer = storage_buffer_owner.get_or_null(in_rid);
			}
			RETURN_VALUE_IF_NULL(buffer, 0);

			driver_id = buffer->driver_id.id;
		} break;
		case DRIVER_RESOURCE_COMPUTE_PIPELINE: {
			ComputePipeline *compute_pipeline = compute_pipeline_owner.get_or_null(in_rid);
			RETURN_VALUE_IF_NULL(compute_pipeline, 0);

			driver_id = compute_pipeline->driver_id.id;
		} break;
		case DRIVER_RESOURCE_RENDER_PIPELINE: {
			RenderPipeline *render_pipeline = render_pipeline_owner.get_or_null(in_rid);
			RETURN_VALUE_IF_NULL(render_pipeline, 0);

			driver_id = render_pipeline->driver_id.id;
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR(0);
		} break;
	}

	return driver->get_resource_native_handle(in_resource, driver_id);
}

String RenderingDevice::get_driver_and_device_memory_report() const {
	return context->get_driver_and_device_memory_report();
}

String RenderingDevice::get_tracked_object_name(uint32_t in_type_index) const {
	return context->get_tracked_object_name(in_type_index);
}

uint64_t RenderingDevice::get_tracked_object_type_count() const {
	return context->get_tracked_object_type_count();
}

uint64_t RenderingDevice::get_driver_total_memory() const {
	return context->get_driver_total_memory();
}

uint64_t RenderingDevice::get_driver_allocation_count() const {
	return context->get_driver_allocation_count();
}

uint64_t RenderingDevice::get_driver_memory_by_object_type(uint32_t in_type_arg) const {
	return context->get_driver_memory_by_object_type(in_type_arg);
}

uint64_t RenderingDevice::get_driver_allocs_by_object_type(uint32_t in_type_arg) const {
	return context->get_driver_allocs_by_object_type(in_type_arg);
}

uint64_t RenderingDevice::get_device_total_memory() const {
	return context->get_device_total_memory();
}

uint64_t RenderingDevice::get_device_allocation_count() const {
	return context->get_device_allocation_count();
}

uint64_t RenderingDevice::get_device_memory_by_object_type(uint32_t type) const {
	return context->get_device_memory_by_object_type(type);
}

uint64_t RenderingDevice::get_device_allocs_by_object_type(uint32_t type) const {
	return context->get_device_allocs_by_object_type(type);
}

uint32_t RenderingDevice::get_captured_timestamps_count() const {
	ERR_RENDER_THREAD_GUARD_V(0);
	return frames[frame].timestamp_result_count;
}

uint64_t RenderingDevice::get_captured_timestamps_frame() const {
	ERR_RENDER_THREAD_GUARD_V(0);
	return frames[frame].index;
}

uint64_t RenderingDevice::get_captured_timestamp_gpu_time(uint32_t in_index) const {
	ERR_RENDER_THREAD_GUARD_V(0);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, 0);
	return driver->timestamp_query_result_to_time(frames[frame].timestamp_result_values[in_index]);
}

uint64_t RenderingDevice::get_captured_timestamp_cpu_time(uint32_t in_index) const {
	ERR_RENDER_THREAD_GUARD_V(0);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, 0);
	return frames[frame].timestamp_cpu_result_values[in_index];
}

String RenderingDevice::get_captured_timestamp_name(uint32_t in_index) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_index, frames[frame].timestamp_result_count, String());
	return frames[frame].timestamp_result_names[in_index];
}

uint64_t RenderingDevice::limit_get(Limit in_limit) const {
	return driver->limit_get(in_limit);
}

void RenderingDevice::finalize() {
	ERR_RENDER_THREAD_GUARD();

	if (local_device_processing) {
		// Submitted work is still in flight and its frame has already been ended, so finish it before the stall below.
		sync();
	}

	if (!frames.is_empty()) {
		// Wait for all frames to have finished rendering.
		_flush_and_stall_for_all_frames(false);
	}

	// Wait for transfer workers to finish.
	_submit_transfer_workers();
	_wait_for_transfer_workers();

	// Delete everything the graph has created.
	draw_graph.finalize();

	// Free all resources.
	_free_rids(render_pipeline_owner, "Pipeline");
	_free_rids(compute_pipeline_owner, "Compute");
	_free_rids(raytracing_pipeline_owner, "RaytracingPipeline");
	_free_rids(acceleration_structure_owner, "AccelerationStructure");
	_free_rids(hit_sbt_owner, "HitShaderBindingTable");
	_free_rids(uniform_set_owner, "UniformSet");
	_free_rids(texture_buffer_owner, "TextureBuffer");
	_free_rids(storage_buffer_owner, "StorageBuffer");
	_free_rids(uniform_buffer_owner, "UniformBuffer");
	_free_rids(shader_owner, "Shader");
	_free_rids(index_array_owner, "IndexArray");
	_free_rids(index_buffer_owner, "IndexBuffer");
	_free_rids(vertex_array_owner, "VertexArray");
	_free_rids(vertex_buffer_owner, "VertexBuffer");
	_free_rids(framebuffer_owner, "Framebuffer");
	_free_rids(sampler_owner, "Sampler");
	{
		// For textures it's a bit more difficult because they may be shared.
		LocalVector<RID> owned = texture_owner.get_owned_list();
		if (owned.size()) {
			if (owned.size() == 1) {
				PRINT_WARNING("1 RID of type \"Texture\" was leaked.");
			} else {
				PRINT_WARNING(vformat("%d RIDs of type \"Texture\" were leaked.", owned.size()));
			}
			LocalVector<RID> owned_non_shared;
			// Free shared first.
			for (const RID &texture_rid : owned) {
				if (texture_is_shared(texture_rid)) {
#ifdef DEV_ENABLED
					if (resource_names.has(texture_rid)) {
						print_line(String(" - ") + resource_names[texture_rid]);
					}
#endif
					free_rid(texture_rid);
				} else {
					owned_non_shared.push_back(texture_rid);
				}
			}
			// Free non shared second, this will avoid an error trying to free unexisting textures due to dependencies.
			for (const RID &texture_rid : owned_non_shared) {
#ifdef DEV_ENABLED
				if (resource_names.has(texture_rid)) {
					print_line(String(" - ") + resource_names[texture_rid]);
				}
#endif
				free_rid(texture_rid);
			}
		}
	}

	// Erase the transfer workers after all resources have been freed.
	_free_transfer_workers();

	// Free everything pending.
	for (uint32_t i = 0; i < frames.size(); i++) {
		int f = (frame + i) % frames.size();
		_free_pending_resources(f);
		driver->command_pool_free(frames[i].command_pool);
		driver->timestamp_query_pool_free(frames[i].timestamp_pool);
		driver->semaphore_free(frames[i].semaphore);
		driver->fence_free(frames[i].fence);

		RDG::CommandBufferPool &buffer_pool = frames[i].command_buffer_pool;
		for (uint32_t j = 0; j < buffer_pool.buffers.size(); j++) {
			driver->semaphore_free(buffer_pool.semaphores[j]);
		}

		for (uint32_t j = 0; j < frames[i].transfer_worker_semaphores.size(); j++) {
			driver->semaphore_free(frames[i].transfer_worker_semaphores[j]);
		}
	}

	if (pipeline_cache_enabled) {
		update_pipeline_cache(true);
		driver->pipeline_cache_free();
	}

	frames.clear();

	for (int i = 0; i < upload_staging_buffers.blocks.size(); i++) {
		driver->buffer_unmap(upload_staging_buffers.blocks[i].driver_id);
		driver->buffer_free(upload_staging_buffers.blocks[i].driver_id);
	}

	for (int i = 0; i < download_staging_buffers.blocks.size(); i++) {
		driver->buffer_unmap(download_staging_buffers.blocks[i].driver_id);
		driver->buffer_free(download_staging_buffers.blocks[i].driver_id);
	}

	while (vertex_formats.size()) {
		HashMap<VertexFormatID, VertexDescriptionCache>::Iterator temp = vertex_formats.begin();
		driver->vertex_format_free(temp->value.driver_id);
		vertex_formats.remove(temp);
	}

	for (KeyValue<FramebufferFormatID, FramebufferFormat> &E : framebuffer_formats) {
		driver->render_pass_free(E.value.render_pass);
	}
	framebuffer_formats.clear();

	// Delete the swap chains created for the screens.
	for (const KeyValue<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID> &it : screen_swap_chains) {
		driver->swap_chain_free(it.value);
	}

	screen_swap_chains.clear();

	// Delete the command queues.
	if (present_queue) {
		if (main_queue != present_queue) {
			// Only delete the present queue if it's unique.
			driver->command_queue_free(present_queue);
		}

		present_queue = RenderingDeviceDriver::CommandQueueID();
	}

	if (transfer_queue) {
		if (main_queue != transfer_queue) {
			// Only delete the transfer queue if it's unique.
			driver->command_queue_free(transfer_queue);
		}

		transfer_queue = RenderingDeviceDriver::CommandQueueID();
	}

	if (main_queue) {
		driver->command_queue_free(main_queue);
		main_queue = RenderingDeviceDriver::CommandQueueID();
	}

	// Delete the driver once everything else has been deleted.
	if (driver != nullptr) {
		context->driver_free(driver);
		driver = nullptr;
	}

	// All these should be clear at this point.
	RETURN_IF(dependency_map.size());
	RETURN_IF(reverse_dependency_map.size());
}

void RenderingDevice::_set_max_fps(int in_max_fps) {
	for (const KeyValue<DisplaySystemEnums::WindowID, RenderingDeviceDriver::SwapChainID> &it : screen_swap_chains) {
		driver->swap_chain_set_max_fps(it.value, in_max_fps);
	}
}

RenderingDevice *RenderingDevice::create_local_device() {
	RenderingDevice *rd = heap_new(RenderingDevice);
	if (rd->initialize(context) != OK) {
		heap_delete(rd);
		return nullptr;
	}
	return rd;
}

bool RenderingDevice::has_feature(const Features in_feature) const {
	// Some features can be deduced from the capabilities without querying the driver and looking at the capabilities.
	switch (in_feature) {
		case SUPPORTS_MULTIVIEW: {
			const RenderingDeviceDriver::MultiviewCapabilities &multiview_capabilities = driver->get_multiview_capabilities();
			return multiview_capabilities.is_supported && multiview_capabilities.max_view_count > 1;
		}
		case SUPPORTS_ATTACHMENT_VRS: {
			const RenderingDeviceDriver::FragmentShadingRateCapabilities &fsr_capabilities = driver->get_fragment_shading_rate_capabilities();
			const RenderingDeviceDriver::FragmentDensityMapCapabilities &fdm_capabilities = driver->get_fragment_density_map_capabilities();
			// The VRS_METHOD_RASTERIZATION_RATE_MAP method is managed by the Metal rendering driver, so it doesn't
			// report the SUPPORTS_ATTACHMENT_VRS feature, to avoid VRS texture creation logic.
			return fsr_capabilities.attachment_supported || fdm_capabilities.attachment_supported;
		}
		default:
			return driver->has_feature(in_feature);
	}
}

void RenderingDevice::register_members() {
	ClassRegistry::bind_method(D_METHOD("texture_create", "format", "view", "data"), &RenderingDevice::_texture_create, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("texture_create_shared", "view", "with_texture"), &RenderingDevice::_texture_create_shared);
	ClassRegistry::bind_method(D_METHOD("texture_create_shared_from_slice", "view", "with_texture", "layer", "mipmap", "mipmaps", "slice_type", "layers"), &RenderingDevice::_texture_create_shared_from_slice, DEFVAL(1), DEFVAL(TEXTURE_SLICE_2D), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("texture_create_from_extension", "type", "format", "samples", "usage_flags", "image", "width", "height", "depth", "layers", "mipmaps"), &RenderingDevice::texture_create_from_extension, DEFVAL(1));

	ClassRegistry::bind_method(D_METHOD("texture_update", "texture", "layer", "data"), &RenderingDevice::texture_update);
	ClassRegistry::bind_method(D_METHOD("texture_get_data", "texture", "layer"), &RenderingDevice::texture_get_data);
	ClassRegistry::bind_method(D_METHOD("texture_get_data_async", "texture", "layer", "callback"), &RenderingDevice::texture_get_data_async);

	ClassRegistry::bind_method(D_METHOD("texture_is_format_supported_for_usage", "format", "usage_flags"), &RenderingDevice::texture_is_format_supported_for_usage);

	ClassRegistry::bind_method(D_METHOD("texture_is_shared", "texture"), &RenderingDevice::texture_is_shared);
	ClassRegistry::bind_method(D_METHOD("texture_is_valid", "texture"), &RenderingDevice::texture_is_valid);

	ClassRegistry::bind_method(D_METHOD("texture_set_discardable", "texture", "discardable"), &RenderingDevice::texture_set_discardable);
	ClassRegistry::bind_method(D_METHOD("texture_is_discardable", "texture"), &RenderingDevice::texture_is_discardable);

	ClassRegistry::bind_method(D_METHOD("texture_copy", "from_texture", "to_texture", "from_pos", "to_pos", "size", "src_mipmap", "dst_mipmap", "src_layer", "dst_layer"), &RenderingDevice::texture_copy);
	ClassRegistry::bind_method(D_METHOD("texture_clear", "texture", "color", "base_mipmap", "mipmap_count", "base_layer", "layer_count"), &RenderingDevice::texture_clear);
	ClassRegistry::bind_method(D_METHOD("texture_resolve_multisample", "from_texture", "to_texture"), &RenderingDevice::texture_resolve_multisample);

	ClassRegistry::bind_method(D_METHOD("texture_get_format", "texture"), &RenderingDevice::_texture_get_format);

	ClassRegistry::bind_method(D_METHOD("framebuffer_format_create", "attachments", "view_count"), &RenderingDevice::_framebuffer_format_create, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("framebuffer_format_create_multipass", "attachments", "passes", "view_count"), &RenderingDevice::_framebuffer_format_create_multipass, DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("framebuffer_format_create_empty", "samples"), &RenderingDevice::framebuffer_format_create_empty, DEFVAL(TEXTURE_SAMPLES_1));
	ClassRegistry::bind_method(D_METHOD("framebuffer_format_get_texture_samples", "format", "render_pass"), &RenderingDevice::framebuffer_format_get_texture_samples, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("framebuffer_create", "textures", "validate_with_format", "view_count"), &RenderingDevice::_framebuffer_create, DEFVAL(INVALID_FORMAT_ID), DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("framebuffer_create_multipass", "textures", "passes", "validate_with_format", "view_count"), &RenderingDevice::_framebuffer_create_multipass, DEFVAL(INVALID_FORMAT_ID), DEFVAL(1));
	ClassRegistry::bind_method(D_METHOD("framebuffer_create_empty", "size", "samples", "validate_with_format"), &RenderingDevice::framebuffer_create_empty, DEFVAL(TEXTURE_SAMPLES_1), DEFVAL(INVALID_FORMAT_ID));
	ClassRegistry::bind_method(D_METHOD("framebuffer_get_format", "framebuffer"), &RenderingDevice::framebuffer_get_format);
	ClassRegistry::bind_method(D_METHOD("framebuffer_is_valid", "framebuffer"), &RenderingDevice::framebuffer_is_valid);

	ClassRegistry::bind_method(D_METHOD("sampler_create", "state"), &RenderingDevice::_sampler_create);
	ClassRegistry::bind_method(D_METHOD("sampler_is_format_supported_for_filter", "format", "sampler_filter"), &RenderingDevice::sampler_is_format_supported_for_filter);

	ClassRegistry::bind_method(D_METHOD("vertex_buffer_create", "size_bytes", "data", "creation_bits"), &RenderingDevice::_vertex_buffer_create, DEFVAL(Vector<uint8_t>()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("vertex_format_create", "vertex_descriptions"), &RenderingDevice::_vertex_format_create);
	ClassRegistry::bind_method(D_METHOD("vertex_array_create", "vertex_count", "vertex_format", "src_buffers", "offsets"), &RenderingDevice::_vertex_array_create, DEFVAL(Vector<int64_t>()));

	ClassRegistry::bind_method(D_METHOD("index_buffer_create", "size_indices", "format", "data", "use_restart_indices", "creation_bits"), &RenderingDevice::_index_buffer_create, DEFVAL(Vector<uint8_t>()), DEFVAL(false), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("index_array_create", "index_buffer", "index_offset", "index_count"), &RenderingDevice::index_array_create);

	ClassRegistry::bind_method(D_METHOD("shader_compile_spirv_from_source", "shader_source", "allow_cache"), &RenderingDevice::_shader_compile_spirv_from_source, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("shader_compile_binary_from_spirv", "spirv_data", "name"), &RenderingDevice::_shader_compile_binary_from_spirv, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("shader_create_from_spirv", "spirv_data", "name"), &RenderingDevice::_shader_create_from_spirv, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("shader_create_from_bytecode", "binary_data", "placeholder_rid"), &RenderingDevice::shader_create_from_bytecode, DEFVAL(RID()));
	ClassRegistry::bind_method(D_METHOD("shader_create_placeholder"), &RenderingDevice::shader_create_placeholder);

	ClassRegistry::bind_method(D_METHOD("shader_get_vertex_input_attribute_mask", "shader"), &RenderingDevice::shader_get_vertex_input_attribute_mask);

	ClassRegistry::bind_method(D_METHOD("uniform_buffer_create", "size_bytes", "data", "creation_bits"), &RenderingDevice::_uniform_buffer_create, DEFVAL(Vector<uint8_t>()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("storage_buffer_create", "size_bytes", "data", "usage", "creation_bits"), &RenderingDevice::_storage_buffer_create, DEFVAL(Vector<uint8_t>()), DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("texture_buffer_create", "size_bytes", "format", "data"), &RenderingDevice::_texture_buffer_create, DEFVAL(Vector<uint8_t>()));

	ClassRegistry::bind_method(D_METHOD("uniform_set_create", "uniforms", "shader", "shader_set"), &RenderingDevice::_uniform_set_create);
	ClassRegistry::bind_method(D_METHOD("uniform_set_is_valid", "uniform_set"), &RenderingDevice::uniform_set_is_valid);

	ClassRegistry::bind_method(D_METHOD("buffer_copy", "src_buffer", "dst_buffer", "src_offset", "dst_offset", "size"), &RenderingDevice::buffer_copy);
	ClassRegistry::bind_method(D_METHOD("buffer_update", "buffer", "offset", "size_bytes", "data"), &RenderingDevice::_buffer_update_bind);
	ClassRegistry::bind_method(D_METHOD("buffer_clear", "buffer", "offset", "size_bytes"), &RenderingDevice::buffer_clear);
	ClassRegistry::bind_method(D_METHOD("buffer_get_data", "buffer", "offset_bytes", "size_bytes"), &RenderingDevice::buffer_get_data, DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("buffer_get_data_async", "buffer", "callback", "offset_bytes", "size_bytes"), &RenderingDevice::buffer_get_data_async, DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("buffer_get_device_address", "buffer"), &RenderingDevice::buffer_get_device_address);

	ClassRegistry::bind_method(D_METHOD("render_pipeline_create", "shader", "framebuffer_format", "vertex_format", "primitive", "rasterization_state", "multisample_state", "stencil_state", "color_blend_state", "dynamic_state_flags", "for_render_pass", "specialization_constants"), &RenderingDevice::_render_pipeline_create, DEFVAL(0), DEFVAL(0), DEFVAL(TypedArray<RDPipelineSpecializationConstant>()));
	ClassRegistry::bind_method(D_METHOD("render_pipeline_is_valid", "render_pipeline"), &RenderingDevice::render_pipeline_is_valid);

	ClassRegistry::bind_method(D_METHOD("compute_pipeline_create", "shader", "specialization_constants"), &RenderingDevice::_compute_pipeline_create, DEFVAL(TypedArray<RDPipelineSpecializationConstant>()));
	ClassRegistry::bind_method(D_METHOD("compute_pipeline_is_valid", "compute_pipeline"), &RenderingDevice::compute_pipeline_is_valid);

	ClassRegistry::bind_method(D_METHOD("raytracing_pipeline_create", "raygen_shaders", "miss_shaders", "hit_groups", "max_trace_recursion_depth"), &RenderingDevice::_raytracing_pipeline_create);
	ClassRegistry::bind_method(D_METHOD("raytracing_pipeline_is_valid", "raytracing_pipeline"), &RenderingDevice::raytracing_pipeline_is_valid);

	ClassRegistry::bind_method(D_METHOD("blas_create", "geometries", "flags"), &RenderingDevice::_blas_create);
	ClassRegistry::bind_method(D_METHOD("tlas_create", "max_instance_count", "flags"), &RenderingDevice::tlas_create);
	ClassRegistry::bind_method(D_METHOD("blas_build", "blas"), &RenderingDevice::blas_build);
	ClassRegistry::bind_method(D_METHOD("tlas_build", "tlas", "instances"), &RenderingDevice::_tlas_build);

	ClassRegistry::bind_method(D_METHOD("hit_sbt_create", "raytracing_pipeline", "initial_hit_group_capacity"), &RenderingDevice::hit_sbt_create);
	ClassRegistry::bind_method(D_METHOD("hit_sbt_set_pipeline", "hit_sbt", "raytracing_pipeline"), &RenderingDevice::hit_sbt_set_pipeline);

	ClassRegistry::bind_method(D_METHOD("hit_sbt_range_alloc", "hit_sbt", "hit_group_count"), &RenderingDevice::hit_sbt_range_alloc);
	ClassRegistry::bind_method(D_METHOD("hit_sbt_range_free", "hit_sbt", "range"), &RenderingDevice::hit_sbt_range_free);
	ClassRegistry::bind_method(D_METHOD("hit_sbt_range_update", "hit_sbt", "range", "offset", "hit_group_indices"), &RenderingDevice::_hit_sbt_range_update);

	ClassRegistry::bind_method(D_METHOD("screen_get_width", "screen"), &RenderingDevice::screen_get_width, DEFVAL(DisplaySystemEnums::MAIN_WINDOW_ID));
	ClassRegistry::bind_method(D_METHOD("screen_get_height", "screen"), &RenderingDevice::screen_get_height, DEFVAL(DisplaySystemEnums::MAIN_WINDOW_ID));
	ClassRegistry::bind_method(D_METHOD("screen_get_framebuffer_format", "screen"), &RenderingDevice::screen_get_framebuffer_format, DEFVAL(DisplaySystemEnums::MAIN_WINDOW_ID));

	ClassRegistry::bind_method(D_METHOD("draw_list_begin_for_screen", "screen", "clear_color"), &RenderingDevice::draw_list_begin_for_screen, DEFVAL(DisplaySystemEnums::MAIN_WINDOW_ID), DEFVAL(Color()));

	ClassRegistry::bind_method(D_METHOD("draw_list_begin", "framebuffer", "draw_flags", "clear_color_values", "clear_depth_value", "clear_stencil_value", "region", "breadcrumb"), &RenderingDevice::_draw_list_begin_bind, DEFVAL(DRAW_DEFAULT_ALL), DEFVAL(Vector<Color>()), DEFVAL(1.0), DEFVAL(0), DEFVAL(Rect2()), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("draw_list_set_blend_constants", "draw_list", "color"), &RenderingDevice::draw_list_set_blend_constants);
	ClassRegistry::bind_method(D_METHOD("draw_list_bind_render_pipeline", "draw_list", "render_pipeline"), &RenderingDevice::draw_list_bind_render_pipeline);
	ClassRegistry::bind_method(D_METHOD("draw_list_bind_uniform_set", "draw_list", "uniform_set", "set_index"), &RenderingDevice::draw_list_bind_uniform_set);
	ClassRegistry::bind_method(D_METHOD("draw_list_bind_vertex_array", "draw_list", "vertex_array"), &RenderingDevice::draw_list_bind_vertex_array);
	ClassRegistry::bind_method(D_METHOD("draw_list_bind_vertex_buffers_format", "draw_list", "vertex_format", "vertex_count", "vertex_buffers", "offsets"), &RenderingDevice::_draw_list_bind_vertex_buffers_format, DEFVAL(Vector<int64_t>()));
	ClassRegistry::bind_method(D_METHOD("draw_list_bind_index_array", "draw_list", "index_array"), &RenderingDevice::draw_list_bind_index_array);
	ClassRegistry::bind_method(D_METHOD("draw_list_set_push_constant", "draw_list", "buffer", "size_bytes"), &RenderingDevice::_draw_list_set_push_constant);

	ClassRegistry::bind_method(D_METHOD("draw_list_draw", "draw_list", "use_indices", "instances", "procedural_vertex_count"), &RenderingDevice::draw_list_draw, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("draw_list_draw_indirect", "draw_list", "use_indices", "buffer", "offset", "draw_count", "stride"), &RenderingDevice::draw_list_draw_indirect, DEFVAL(0), DEFVAL(1), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("draw_list_enable_scissor", "draw_list", "rect"), &RenderingDevice::draw_list_enable_scissor, DEFVAL(Rect2()));
	ClassRegistry::bind_method(D_METHOD("draw_list_disable_scissor", "draw_list"), &RenderingDevice::draw_list_disable_scissor);

	ClassRegistry::bind_method(D_METHOD("draw_list_switch_to_next_pass"), &RenderingDevice::draw_list_switch_to_next_pass);

	ClassRegistry::bind_method(D_METHOD("draw_list_end"), &RenderingDevice::draw_list_end);

	ClassRegistry::bind_method(D_METHOD("compute_list_begin"), &RenderingDevice::compute_list_begin);
	ClassRegistry::bind_method(D_METHOD("compute_list_bind_compute_pipeline", "compute_list", "compute_pipeline"), &RenderingDevice::compute_list_bind_compute_pipeline);
	ClassRegistry::bind_method(D_METHOD("compute_list_set_push_constant", "compute_list", "buffer", "size_bytes"), &RenderingDevice::_compute_list_set_push_constant);
	ClassRegistry::bind_method(D_METHOD("compute_list_bind_uniform_set", "compute_list", "uniform_set", "set_index"), &RenderingDevice::compute_list_bind_uniform_set);
	ClassRegistry::bind_method(D_METHOD("compute_list_dispatch", "compute_list", "x_groups", "y_groups", "z_groups"), &RenderingDevice::compute_list_dispatch);
	ClassRegistry::bind_method(D_METHOD("compute_list_dispatch_indirect", "compute_list", "buffer", "offset"), &RenderingDevice::compute_list_dispatch_indirect);
	ClassRegistry::bind_method(D_METHOD("compute_list_add_barrier", "compute_list"), &RenderingDevice::compute_list_add_barrier);
	ClassRegistry::bind_method(D_METHOD("compute_list_end"), &RenderingDevice::compute_list_end);

	ClassRegistry::bind_method(D_METHOD("raytracing_list_begin"), &RenderingDevice::raytracing_list_begin);
	ClassRegistry::bind_method(D_METHOD("raytracing_list_bind_raytracing_pipeline", "raytracing_list", "raytracing_pipeline"), &RenderingDevice::raytracing_list_bind_raytracing_pipeline);
	ClassRegistry::bind_method(D_METHOD("raytracing_list_set_push_constant", "raytracing_list", "buffer", "size_bytes"), &RenderingDevice::_raytracing_list_set_push_constant);
	ClassRegistry::bind_method(D_METHOD("raytracing_list_bind_uniform_set", "raytracing_list", "uniform_set", "set_index"), &RenderingDevice::raytracing_list_bind_uniform_set);
	ClassRegistry::bind_method(D_METHOD("raytracing_list_trace_rays", "raytracing_list", "raygen_shader_index", "hit_sbt", "width", "height", "depth"), &RenderingDevice::raytracing_list_trace_rays);
	ClassRegistry::bind_method(D_METHOD("raytracing_list_end"), &RenderingDevice::raytracing_list_end);

	ClassRegistry::bind_method(D_METHOD("free_rid", "rid"), &RenderingDevice::free_rid);

	ClassRegistry::bind_method(D_METHOD("capture_timestamp", "name"), &RenderingDevice::capture_timestamp);
	ClassRegistry::bind_method(D_METHOD("get_captured_timestamps_count"), &RenderingDevice::get_captured_timestamps_count);
	ClassRegistry::bind_method(D_METHOD("get_captured_timestamps_frame"), &RenderingDevice::get_captured_timestamps_frame);
	ClassRegistry::bind_method(D_METHOD("get_captured_timestamp_gpu_time", "index"), &RenderingDevice::get_captured_timestamp_gpu_time);
	ClassRegistry::bind_method(D_METHOD("get_captured_timestamp_cpu_time", "index"), &RenderingDevice::get_captured_timestamp_cpu_time);
	ClassRegistry::bind_method(D_METHOD("get_captured_timestamp_name", "index"), &RenderingDevice::get_captured_timestamp_name);

	ClassRegistry::bind_method(D_METHOD("has_feature", "feature"), &RenderingDevice::has_feature);
	ClassRegistry::bind_method(D_METHOD("limit_get", "limit"), &RenderingDevice::limit_get);
	ClassRegistry::bind_method(D_METHOD("get_frame_delay"), &RenderingDevice::get_frame_delay);
	ClassRegistry::bind_method(D_METHOD("submit"), &RenderingDevice::submit);
	ClassRegistry::bind_method(D_METHOD("sync"), &RenderingDevice::sync);

	ClassRegistry::bind_method(D_METHOD("create_local_device"), &RenderingDevice::create_local_device);

	ClassRegistry::bind_method(D_METHOD("set_resource_name", "id", "name"), &RenderingDevice::set_resource_name);

	ClassRegistry::bind_method(D_METHOD("draw_command_begin_label", "name", "color"), &RenderingDevice::_draw_command_begin_label);
	ClassRegistry::bind_method(D_METHOD("draw_command_end_label"), &RenderingDevice::draw_command_end_label);

	ClassRegistry::bind_method(D_METHOD("get_device_vendor_name"), &RenderingDevice::get_device_vendor_name);
	ClassRegistry::bind_method(D_METHOD("get_device_name"), &RenderingDevice::get_device_name);
	ClassRegistry::bind_method(D_METHOD("get_device_pipeline_cache_uuid"), &RenderingDevice::get_device_pipeline_cache_uuid);

	ClassRegistry::bind_method(D_METHOD("get_memory_usage", "type"), &RenderingDevice::get_memory_usage);

	ClassRegistry::bind_method(D_METHOD("get_driver_resource", "resource", "rid", "index"), &RenderingDevice::get_driver_resource);

	ClassRegistry::bind_method(D_METHOD("get_perf_report"), &RenderingDevice::get_perf_report);

	ClassRegistry::bind_method(D_METHOD("get_driver_and_device_memory_report"), &RenderingDevice::get_driver_and_device_memory_report);
	ClassRegistry::bind_method(D_METHOD("get_tracked_object_name", "type_index"), &RenderingDevice::get_tracked_object_name);
	ClassRegistry::bind_method(D_METHOD("get_tracked_object_type_count"), &RenderingDevice::get_tracked_object_type_count);
	ClassRegistry::bind_method(D_METHOD("get_driver_total_memory"), &RenderingDevice::get_driver_total_memory);
	ClassRegistry::bind_method(D_METHOD("get_driver_allocation_count"), &RenderingDevice::get_driver_allocation_count);
	ClassRegistry::bind_method(D_METHOD("get_driver_memory_by_object_type", "type"), &RenderingDevice::get_driver_memory_by_object_type);
	ClassRegistry::bind_method(D_METHOD("get_driver_allocs_by_object_type", "type"), &RenderingDevice::get_driver_allocs_by_object_type);
	ClassRegistry::bind_method(D_METHOD("get_device_total_memory"), &RenderingDevice::get_device_total_memory);
	ClassRegistry::bind_method(D_METHOD("get_device_allocation_count"), &RenderingDevice::get_device_allocation_count);
	ClassRegistry::bind_method(D_METHOD("get_device_memory_by_object_type", "type"), &RenderingDevice::get_device_memory_by_object_type);
	ClassRegistry::bind_method(D_METHOD("get_device_allocs_by_object_type", "type"), &RenderingDevice::get_device_allocs_by_object_type);

	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_OTHER);
	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU);
	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU);
	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_VIRTUAL_GPU);
	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_CPU);
	BIND_ENUM_VALUE(RenderingDeviceEnums::DEVICE_TYPE_MAX);

	BIND_ENUM_VALUE(DRIVER_RESOURCE_LOGICAL_DEVICE);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_PHYSICAL_DEVICE);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_TOPMOST_OBJECT);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_COMMAND_QUEUE);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_QUEUE_FAMILY);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_TEXTURE);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_TEXTURE_VIEW);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_TEXTURE_DATA_FORMAT);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_SAMPLER);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_UNIFORM_SET);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_BUFFER);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_COMPUTE_PIPELINE);
	BIND_ENUM_VALUE(DRIVER_RESOURCE_RENDER_PIPELINE);

	BIND_ENUM_VALUE(DATA_FORMAT_R4G4_UNORM_PACK8);
	BIND_ENUM_VALUE(DATA_FORMAT_R4G4B4A4_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_B4G4R4A4_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R5G6B5_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_B5G6R5_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R5G5B5A1_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_B5G5R5A1_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_A1R5G5B5_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R8G8B8A8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8A8_SRGB);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_UNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_SNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_USCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_SSCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_UINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_SINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A8B8G8R8_SRGB_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_UNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_SNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_USCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_SSCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_UINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2R10G10B10_SINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_UNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_SNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_USCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_SSCALED_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_UINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_A2B10G10R10_SINT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_SNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_USCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_SSCALED);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R16G16B16A16_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32A32_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32A32_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R32G32B32A32_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64A64_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64A64_SINT);
	BIND_ENUM_VALUE(DATA_FORMAT_R64G64B64A64_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_B10G11R11_UFLOAT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_E5B9G9R9_UFLOAT_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_D16_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_X8_D24_UNORM_PACK32);
	BIND_ENUM_VALUE(DATA_FORMAT_D32_SFLOAT);
	BIND_ENUM_VALUE(DATA_FORMAT_S8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_D16_UNORM_S8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_D24_UNORM_S8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_D32_SFLOAT_S8_UINT);
	BIND_ENUM_VALUE(DATA_FORMAT_BC1_RGB_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC1_RGB_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC1_RGBA_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC1_RGBA_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC2_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC2_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC3_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC3_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC4_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC4_SNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC5_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC5_SNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC6H_UFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC6H_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC7_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_BC7_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_EAC_R11_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_EAC_R11_SNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_EAC_R11G11_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_EAC_R11G11_SNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_4x4_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_4x4_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x4_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x4_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x5_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x5_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x5_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x5_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x6_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x6_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x5_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x5_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x6_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x6_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x8_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x8_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x5_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x5_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x6_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x6_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x8_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x8_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x10_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x10_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x10_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x10_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x12_UNORM_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x12_SRGB_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_G8B8G8R8_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B8G8R8G8_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G8_B8_R8_3PLANE_420_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G8_B8R8_2PLANE_420_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G8_B8_R8_3PLANE_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G8_B8R8_2PLANE_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G8_B8_R8_3PLANE_444_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_R10X6_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R10X6G10X6_UNORM_2PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R10X6G10X6B10X6A10X6_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6B10X6G10X6R10X6_422_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_B10X6G10X6R10X6G10X6_422_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6_B10X6_R10X6_3PLANE_420_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6_B10X6R10X6_2PLANE_420_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6_B10X6_R10X6_3PLANE_422_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6_B10X6R10X6_2PLANE_422_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G10X6_B10X6_R10X6_3PLANE_444_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R12X4_UNORM_PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R12X4G12X4_UNORM_2PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_R12X4G12X4B12X4A12X4_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4B12X4G12X4R12X4_422_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_B12X4G12X4R12X4G12X4_422_UNORM_4PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4_B12X4_R12X4_3PLANE_420_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4_B12X4R12X4_2PLANE_420_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4_B12X4_R12X4_3PLANE_422_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4_B12X4R12X4_2PLANE_422_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G12X4_B12X4_R12X4_3PLANE_444_UNORM_3PACK16);
	BIND_ENUM_VALUE(DATA_FORMAT_G16B16G16R16_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_B16G16R16G16_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G16_B16_R16_3PLANE_420_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G16_B16R16_2PLANE_420_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G16_B16_R16_3PLANE_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G16_B16R16_2PLANE_422_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_G16_B16_R16_3PLANE_444_UNORM);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_4x4_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x4_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_5x5_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x5_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_6x6_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x5_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x6_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_8x8_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x5_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x6_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x8_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_10x10_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x10_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_ASTC_12x12_SFLOAT_BLOCK);
	BIND_ENUM_VALUE(DATA_FORMAT_MAX);

	BIND_ENUM_VALUE(TEXTURE_TYPE_1D);
	BIND_ENUM_VALUE(TEXTURE_TYPE_2D);
	BIND_ENUM_VALUE(TEXTURE_TYPE_3D);
	BIND_ENUM_VALUE(TEXTURE_TYPE_CUBE);
	BIND_ENUM_VALUE(TEXTURE_TYPE_1D_ARRAY);
	BIND_ENUM_VALUE(TEXTURE_TYPE_2D_ARRAY);
	BIND_ENUM_VALUE(TEXTURE_TYPE_CUBE_ARRAY);
	BIND_ENUM_VALUE(TEXTURE_TYPE_MAX);

	BIND_ENUM_VALUE(TEXTURE_SAMPLES_1);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_2);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_4);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_8);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_16);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_32);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_64);
	BIND_ENUM_VALUE(TEXTURE_SAMPLES_MAX);

	BIND_FLAG_VALUE(TEXTURE_USAGE_SAMPLING_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_COLOR_ATTACHMENT_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_DEPTH_RESOLVE_ATTACHMENT_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_STORAGE_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_STORAGE_ATOMIC_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_CPU_READ_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_CAN_UPDATE_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_CAN_COPY_FROM_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_CAN_COPY_TO_BIT);
	BIND_FLAG_VALUE(TEXTURE_USAGE_INPUT_ATTACHMENT_BIT);

	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_IDENTITY);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_ZERO);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_ONE);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_R);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_G);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_B);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_A);
	BIND_ENUM_VALUE(TEXTURE_SWIZZLE_MAX);

	BIND_ENUM_VALUE(TEXTURE_SLICE_2D);
	BIND_ENUM_VALUE(TEXTURE_SLICE_CUBEMAP);
	BIND_ENUM_VALUE(TEXTURE_SLICE_3D);
	BIND_ENUM_VALUE(TEXTURE_SLICE_2D_ARRAY);

	BIND_ENUM_VALUE(SAMPLER_FILTER_NEAREST);
	BIND_ENUM_VALUE(SAMPLER_FILTER_LINEAR);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_REPEAT);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_MIRRORED_REPEAT);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_CLAMP_TO_BORDER);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_MIRROR_CLAMP_TO_EDGE);
	BIND_ENUM_VALUE(SAMPLER_REPEAT_MODE_MAX);

	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_INT_TRANSPARENT_BLACK);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_FLOAT_OPAQUE_BLACK);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_INT_OPAQUE_BLACK);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_FLOAT_OPAQUE_WHITE);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_INT_OPAQUE_WHITE);
	BIND_ENUM_VALUE(SAMPLER_BORDER_COLOR_MAX);

	BIND_ENUM_VALUE(VERTEX_FREQUENCY_VERTEX);
	BIND_ENUM_VALUE(VERTEX_FREQUENCY_INSTANCE);

	BIND_ENUM_VALUE(INDEX_BUFFER_FORMAT_UINT16);
	BIND_ENUM_VALUE(INDEX_BUFFER_FORMAT_UINT32);

	BIND_FLAG_VALUE(STORAGE_BUFFER_USAGE_DISPATCH_INDIRECT);

	BIND_FLAG_VALUE(BUFFER_CREATION_DEVICE_ADDRESS_BIT);
	BIND_FLAG_VALUE(BUFFER_CREATION_AS_STORAGE_BIT);
	// Not exposed on purpose. This flag is too dangerous to be exposed to regular script users.
	//BIND_FLAG_VALUE(BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT);
	BIND_FLAG_VALUE(BUFFER_CREATION_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT);

	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_LOW_MEMORY_BIT);

	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_GEOMETRY_OPAQUE_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_GEOMETRY_NO_DUPLICATE_ANY_HIT_INVOCATION_BIT);

	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_INSTANCE_TRIANGLE_FLIP_FACING_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_INSTANCE_FORCE_OPAQUE_BIT);
	BIND_FLAG_VALUE(ACCELERATION_STRUCTURE_INSTANCE_FORCE_NO_OPAQUE_BIT);

	BIND_ENUM_VALUE(UNIFORM_TYPE_SAMPLER); //for sampling only (sampler GLSL type)
	BIND_ENUM_VALUE(UNIFORM_TYPE_SAMPLER_WITH_TEXTURE); // for sampling only); but includes a texture); (samplerXX GLSL type)); first a sampler then a texture
	BIND_ENUM_VALUE(UNIFORM_TYPE_TEXTURE); //only texture); (textureXX GLSL type)
	BIND_ENUM_VALUE(UNIFORM_TYPE_IMAGE); // storage image (imageXX GLSL type)); for compute mostly
	BIND_ENUM_VALUE(UNIFORM_TYPE_TEXTURE_BUFFER); // buffer texture (or TBO); textureBuffer type)
	BIND_ENUM_VALUE(UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER); // buffer texture with a sampler(or TBO); samplerBuffer type)
	BIND_ENUM_VALUE(UNIFORM_TYPE_IMAGE_BUFFER); //texel buffer); (imageBuffer type)); for compute mostly
	BIND_ENUM_VALUE(UNIFORM_TYPE_UNIFORM_BUFFER); //regular uniform buffer (or UBO).
	BIND_ENUM_VALUE(UNIFORM_TYPE_STORAGE_BUFFER); //storage buffer ("buffer" qualifier) like UBO); but supports storage); for compute mostly
	BIND_ENUM_VALUE(UNIFORM_TYPE_INPUT_ATTACHMENT); //used for sub-pass read/write); for mobile mostly
	BIND_ENUM_VALUE(UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC); // Exposed in case a BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT buffer created by C++ makes it into script users.
	BIND_ENUM_VALUE(UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC); // Exposed in case a BUFFER_CREATION_DYNAMIC_PERSISTENT_BIT buffer created by C++ makes it into script users.
	BIND_ENUM_VALUE(UNIFORM_TYPE_ACCELERATION_STRUCTURE); //acceleration structure (TLAS)); for raytracing
	BIND_ENUM_VALUE(UNIFORM_TYPE_MAX);

	BIND_ENUM_VALUE(RENDER_PRIMITIVE_POINTS);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_LINES);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_LINES_WITH_ADJACENCY);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_LINESTRIPS);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_LINESTRIPS_WITH_ADJACENCY);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TRIANGLES);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TRIANGLES_WITH_ADJACENCY);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TRIANGLE_STRIPS);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_AJACENCY);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TRIANGLE_STRIPS_WITH_RESTART_INDEX);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_TESSELATION_PATCH);
	BIND_ENUM_VALUE(RENDER_PRIMITIVE_MAX);

	BIND_ENUM_VALUE(POLYGON_CULL_DISABLED);
	BIND_ENUM_VALUE(POLYGON_CULL_FRONT);
	BIND_ENUM_VALUE(POLYGON_CULL_BACK);

	BIND_ENUM_VALUE(POLYGON_FRONT_FACE_CLOCKWISE);
	BIND_ENUM_VALUE(POLYGON_FRONT_FACE_COUNTER_CLOCKWISE);

	BIND_ENUM_VALUE(STENCIL_OP_KEEP);
	BIND_ENUM_VALUE(STENCIL_OP_ZERO);
	BIND_ENUM_VALUE(STENCIL_OP_REPLACE);
	BIND_ENUM_VALUE(STENCIL_OP_INCREMENT_AND_CLAMP);
	BIND_ENUM_VALUE(STENCIL_OP_DECREMENT_AND_CLAMP);
	BIND_ENUM_VALUE(STENCIL_OP_INVERT);
	BIND_ENUM_VALUE(STENCIL_OP_INCREMENT_AND_WRAP);
	BIND_ENUM_VALUE(STENCIL_OP_DECREMENT_AND_WRAP);
	BIND_ENUM_VALUE(STENCIL_OP_MAX); //not an actual operator); just the amount of operators :D

	BIND_ENUM_VALUE(COMPARE_OP_NEVER);
	BIND_ENUM_VALUE(COMPARE_OP_LESS);
	BIND_ENUM_VALUE(COMPARE_OP_EQUAL);
	BIND_ENUM_VALUE(COMPARE_OP_LESS_OR_EQUAL);
	BIND_ENUM_VALUE(COMPARE_OP_GREATER);
	BIND_ENUM_VALUE(COMPARE_OP_NOT_EQUAL);
	BIND_ENUM_VALUE(COMPARE_OP_GREATER_OR_EQUAL);
	BIND_ENUM_VALUE(COMPARE_OP_ALWAYS);
	BIND_ENUM_VALUE(COMPARE_OP_MAX);

	BIND_ENUM_VALUE(LOGIC_OP_CLEAR);
	BIND_ENUM_VALUE(LOGIC_OP_AND);
	BIND_ENUM_VALUE(LOGIC_OP_AND_REVERSE);
	BIND_ENUM_VALUE(LOGIC_OP_COPY);
	BIND_ENUM_VALUE(LOGIC_OP_AND_INVERTED);
	BIND_ENUM_VALUE(LOGIC_OP_NO_OP);
	BIND_ENUM_VALUE(LOGIC_OP_XOR);
	BIND_ENUM_VALUE(LOGIC_OP_OR);
	BIND_ENUM_VALUE(LOGIC_OP_NOR);
	BIND_ENUM_VALUE(LOGIC_OP_EQUIVALENT);
	BIND_ENUM_VALUE(LOGIC_OP_INVERT);
	BIND_ENUM_VALUE(LOGIC_OP_OR_REVERSE);
	BIND_ENUM_VALUE(LOGIC_OP_COPY_INVERTED);
	BIND_ENUM_VALUE(LOGIC_OP_OR_INVERTED);
	BIND_ENUM_VALUE(LOGIC_OP_NAND);
	BIND_ENUM_VALUE(LOGIC_OP_SET);
	BIND_ENUM_VALUE(LOGIC_OP_MAX); //not an actual operator); just the amount of operators :D

	BIND_ENUM_VALUE(BLEND_FACTOR_ZERO);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE);
	BIND_ENUM_VALUE(BLEND_FACTOR_SRC_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_SRC_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_DST_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_DST_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_SRC_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_DST_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_DST_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_CONSTANT_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_CONSTANT_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_SRC_ALPHA_SATURATE);
	BIND_ENUM_VALUE(BLEND_FACTOR_SRC1_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_SRC1_COLOR);
	BIND_ENUM_VALUE(BLEND_FACTOR_SRC1_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA);
	BIND_ENUM_VALUE(BLEND_FACTOR_MAX);

	BIND_ENUM_VALUE(BLEND_OP_ADD);
	BIND_ENUM_VALUE(BLEND_OP_SUBTRACT);
	BIND_ENUM_VALUE(BLEND_OP_REVERSE_SUBTRACT);
	BIND_ENUM_VALUE(BLEND_OP_MINIMUM);
	BIND_ENUM_VALUE(BLEND_OP_MAXIMUM);
	BIND_ENUM_VALUE(BLEND_OP_MAX);

	BIND_FLAG_VALUE(DYNAMIC_STATE_LINE_WIDTH);
	BIND_FLAG_VALUE(DYNAMIC_STATE_DEPTH_BIAS);
	BIND_FLAG_VALUE(DYNAMIC_STATE_BLEND_CONSTANTS);
	BIND_FLAG_VALUE(DYNAMIC_STATE_DEPTH_BOUNDS);
	BIND_FLAG_VALUE(DYNAMIC_STATE_STENCIL_COMPARE_MASK);
	BIND_FLAG_VALUE(DYNAMIC_STATE_STENCIL_WRITE_MASK);
	BIND_FLAG_VALUE(DYNAMIC_STATE_STENCIL_REFERENCE);

	BIND_ENUM_VALUE(SHADER_STAGE_VERTEX);
	BIND_ENUM_VALUE(SHADER_STAGE_FRAGMENT);
	BIND_ENUM_VALUE(SHADER_STAGE_TESSELATION_CONTROL);
	BIND_ENUM_VALUE(SHADER_STAGE_TESSELATION_EVALUATION);
	BIND_ENUM_VALUE(SHADER_STAGE_COMPUTE);
	BIND_ENUM_VALUE(SHADER_STAGE_RAYGEN);
	BIND_ENUM_VALUE(SHADER_STAGE_ANY_HIT);
	BIND_ENUM_VALUE(SHADER_STAGE_CLOSEST_HIT);
	BIND_ENUM_VALUE(SHADER_STAGE_MISS);
	BIND_ENUM_VALUE(SHADER_STAGE_INTERSECTION);
	BIND_ENUM_VALUE(SHADER_STAGE_MAX);
	BIND_ENUM_VALUE(SHADER_STAGE_VERTEX_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_FRAGMENT_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_TESSELATION_CONTROL_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_TESSELATION_EVALUATION_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_COMPUTE_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_RAYGEN_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_ANY_HIT_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_CLOSEST_HIT_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_MISS_BIT);
	BIND_ENUM_VALUE(SHADER_STAGE_INTERSECTION_BIT);

	BIND_ENUM_VALUE(SHADER_LANGUAGE_GLSL);
	BIND_ENUM_VALUE(SHADER_LANGUAGE_HLSL);

	BIND_ENUM_VALUE(PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL);
	BIND_ENUM_VALUE(PIPELINE_SPECIALIZATION_CONSTANT_TYPE_INT);
	BIND_ENUM_VALUE(PIPELINE_SPECIALIZATION_CONSTANT_TYPE_FLOAT);

	BIND_ENUM_VALUE(SUPPORTS_METALFX_SPATIAL);
	BIND_ENUM_VALUE(SUPPORTS_METALFX_TEMPORAL);
	BIND_ENUM_VALUE(SUPPORTS_BUFFER_DEVICE_ADDRESS);
	BIND_ENUM_VALUE(SUPPORTS_IMAGE_ATOMIC_32_BIT);
	BIND_ENUM_VALUE(SUPPORTS_RAY_QUERY);
	BIND_ENUM_VALUE(SUPPORTS_RAYTRACING_PIPELINE);
	BIND_ENUM_VALUE(SUPPORTS_HDR_OUTPUT);
	BIND_ENUM_VALUE(SUPPORTS_RASTERIZATION_RATE_MAP);

	BIND_ENUM_VALUE(LIMIT_MAX_BOUND_UNIFORM_SETS);
	BIND_ENUM_VALUE(LIMIT_MAX_FRAMEBUFFER_COLOR_ATTACHMENTS);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURES_PER_UNIFORM_SET);
	BIND_ENUM_VALUE(LIMIT_MAX_SAMPLERS_PER_UNIFORM_SET);
	BIND_ENUM_VALUE(LIMIT_MAX_STORAGE_BUFFERS_PER_UNIFORM_SET);
	BIND_ENUM_VALUE(LIMIT_MAX_STORAGE_IMAGES_PER_UNIFORM_SET);
	BIND_ENUM_VALUE(LIMIT_MAX_UNIFORM_BUFFERS_PER_UNIFORM_SET);
	BIND_ENUM_VALUE(LIMIT_MAX_DRAW_INDEXED_INDEX);
	BIND_ENUM_VALUE(LIMIT_MAX_FRAMEBUFFER_HEIGHT);
	BIND_ENUM_VALUE(LIMIT_MAX_FRAMEBUFFER_WIDTH);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURE_ARRAY_LAYERS);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURE_SIZE_1D);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURE_SIZE_2D);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURE_SIZE_3D);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURE_SIZE_CUBE);
	BIND_ENUM_VALUE(LIMIT_MAX_TEXTURES_PER_SHADER_STAGE);
	BIND_ENUM_VALUE(LIMIT_MAX_SAMPLERS_PER_SHADER_STAGE);
	BIND_ENUM_VALUE(LIMIT_MAX_STORAGE_BUFFERS_PER_SHADER_STAGE);
	BIND_ENUM_VALUE(LIMIT_MAX_STORAGE_IMAGES_PER_SHADER_STAGE);
	BIND_ENUM_VALUE(LIMIT_MAX_UNIFORM_BUFFERS_PER_SHADER_STAGE);
	BIND_ENUM_VALUE(LIMIT_MAX_PUSH_CONSTANT_SIZE);
	BIND_ENUM_VALUE(LIMIT_MAX_UNIFORM_BUFFER_SIZE);
	BIND_ENUM_VALUE(LIMIT_MAX_VERTEX_INPUT_ATTRIBUTE_OFFSET);
	BIND_ENUM_VALUE(LIMIT_MAX_VERTEX_INPUT_ATTRIBUTES);
	BIND_ENUM_VALUE(LIMIT_MAX_VERTEX_INPUT_BINDINGS);
	BIND_ENUM_VALUE(LIMIT_MAX_VERTEX_INPUT_BINDING_STRIDE);
	BIND_ENUM_VALUE(LIMIT_MIN_UNIFORM_BUFFER_OFFSET_ALIGNMENT);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_SHARED_MEMORY_SIZE);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_X);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Y);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_COUNT_Z);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_INVOCATIONS);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_X);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Y);
	BIND_ENUM_VALUE(LIMIT_MAX_COMPUTE_WORKGROUP_SIZE_Z);
	BIND_ENUM_VALUE(LIMIT_MAX_VIEWPORT_DIMENSIONS_X);
	BIND_ENUM_VALUE(LIMIT_MAX_VIEWPORT_DIMENSIONS_Y);
	BIND_ENUM_VALUE(LIMIT_METALFX_TEMPORAL_SCALER_MIN_SCALE);
	BIND_ENUM_VALUE(LIMIT_METALFX_TEMPORAL_SCALER_MAX_SCALE);

	BIND_ENUM_VALUE(MEMORY_TEXTURES);
	BIND_ENUM_VALUE(MEMORY_BUFFERS);
	BIND_ENUM_VALUE(MEMORY_TOTAL);

	BIND_CONSTANT(INVALID_ID);
	BIND_CONSTANT(INVALID_FORMAT_ID);

	BIND_ENUM_VALUE(NONE);
	BIND_ENUM_VALUE(REFLECTION_PROBES);
	BIND_ENUM_VALUE(SKY_PASS);
	BIND_ENUM_VALUE(LIGHTMAPPER_PASS);
	BIND_ENUM_VALUE(SHADOW_PASS_DIRECTIONAL);
	BIND_ENUM_VALUE(SHADOW_PASS_CUBE);
	BIND_ENUM_VALUE(OPAQUE_PASS);
	BIND_ENUM_VALUE(ALPHA_PASS);
	BIND_ENUM_VALUE(TRANSPARENT_PASS);
	BIND_ENUM_VALUE(POST_PROCESSING_PASS);
	BIND_ENUM_VALUE(BLIT_PASS);
	BIND_ENUM_VALUE(UI_PASS);
	BIND_ENUM_VALUE(DEBUG_PASS);

	BIND_FLAG_VALUE(DRAW_DEFAULT_ALL);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_0);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_1);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_2);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_3);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_4);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_5);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_6);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_7);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_MASK);
	BIND_FLAG_VALUE(DRAW_CLEAR_COLOR_ALL);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_0);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_1);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_2);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_3);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_4);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_5);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_6);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_7);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_MASK);
	BIND_FLAG_VALUE(DRAW_IGNORE_COLOR_ALL);
	BIND_FLAG_VALUE(DRAW_CLEAR_DEPTH);
	BIND_FLAG_VALUE(DRAW_IGNORE_DEPTH);
	BIND_FLAG_VALUE(DRAW_CLEAR_STENCIL);
	BIND_FLAG_VALUE(DRAW_IGNORE_STENCIL);
	BIND_FLAG_VALUE(DRAW_CLEAR_ALL);
	BIND_FLAG_VALUE(DRAW_IGNORE_ALL);
}

void RenderingDevice::make_current() {
	render_thread_id = Thread::get_caller_id();
}

RenderingDevice::~RenderingDevice() {
	finalize();

	if (singleton == this) {
		singleton = nullptr;
	}
}

RenderingDevice::RenderingDevice() {
	if (singleton == nullptr) {
		singleton = this;
	}

	render_thread_id = Thread::get_caller_id();
}

/*****************/
/**** BINDERS ****/
/*****************/

RID RenderingDevice::_texture_create(const Ref<RDTextureFormat> &in_format_arg, const Ref<RDTextureView> &in_view, const TypedArray<PackedByteArray> &in_data_arg) {
	RETURN_VALUE_IF(in_format_arg.is_null(), RID());
	RETURN_VALUE_IF(in_view.is_null(), RID());
	Vector<Vector<uint8_t>> data;
	for (int i = 0; i < in_data_arg.size(); i++) {
		Vector<uint8_t> byte_slice = in_data_arg[i];
		RETURN_VALUE_IF(byte_slice.is_empty(), RID());
		data.push_back(byte_slice);
	}
	return texture_create(in_format_arg->base, in_view->base, data);
}

RID RenderingDevice::_texture_create_shared(const Ref<RDTextureView> &in_view, RID in_with_texture) {
	RETURN_VALUE_IF(in_view.is_null(), RID());

	return texture_create_shared(in_view->base, in_with_texture);
}

RID RenderingDevice::_texture_create_shared_from_slice(const Ref<RDTextureView> &in_view, RID in_with_texture, uint32_t in_layer, uint32_t in_mipmap, uint32_t in_mipmaps, TextureSliceType in_slice_type, uint32_t in_layers) {
	RETURN_VALUE_IF(in_view.is_null(), RID());

	return texture_create_shared_from_slice(in_view->base, in_with_texture, in_layer, in_mipmap, in_mipmaps, in_slice_type, in_layers);
}

Ref<RDTextureFormat> RenderingDevice::_texture_get_format(RID in_rd_texture) {
	Ref<RDTextureFormat> rtf;
	rtf.instantiate();
	rtf->base = texture_get_format(in_rd_texture);

	return rtf;
}

RenderingDevice::FramebufferFormatID RenderingDevice::_framebuffer_format_create(const TypedArray<RDAttachmentFormat> &in_attachments, uint32_t in_view_count) {
	Vector<AttachmentFormat> attachments;
	attachments.resize(in_attachments.size());

	for (int i = 0; i < in_attachments.size(); i++) {
		Ref<RDAttachmentFormat> af = in_attachments[i];
		RETURN_VALUE_IF(af.is_null(), INVALID_FORMAT_ID);
		attachments.write[i] = af->base;
	}
	return framebuffer_format_create(attachments, in_view_count);
}

RenderingDevice::FramebufferFormatID RenderingDevice::_framebuffer_format_create_multipass(const TypedArray<RDAttachmentFormat> &in_attachments, const TypedArray<RDFramebufferPass> &in_passes, uint32_t in_view_count) {
	Vector<AttachmentFormat> attachments;
	attachments.resize(in_attachments.size());

	for (int i = 0; i < in_attachments.size(); i++) {
		Ref<RDAttachmentFormat> af = in_attachments[i];
		RETURN_VALUE_IF(af.is_null(), INVALID_FORMAT_ID);
		attachments.write[i] = af->base;
	}

	Vector<FramebufferPass> passes;
	for (int i = 0; i < in_passes.size(); i++) {
		Ref<RDFramebufferPass> pass = in_passes[i];
		CONTINUE_IF(pass.is_null());
		passes.push_back(pass->base);
	}

	return framebuffer_format_create_multipass(attachments, passes, in_view_count);
}

RID RenderingDevice::_framebuffer_create(const TypedArray<RID> &in_textures, FramebufferFormatID in_format_check, uint32_t in_view_count) {
	Vector<RID> textures = Variant(in_textures);
	return framebuffer_create(textures, in_format_check, in_view_count);
}

RID RenderingDevice::_framebuffer_create_multipass(const TypedArray<RID> &in_textures, const TypedArray<RDFramebufferPass> &in_passes, FramebufferFormatID in_format_check, uint32_t in_view_count) {
	Vector<RID> textures = Variant(in_textures);
	Vector<FramebufferPass> passes;
	for (int i = 0; i < in_passes.size(); i++) {
		Ref<RDFramebufferPass> pass = in_passes[i];
		CONTINUE_IF(pass.is_null());
		passes.push_back(pass->base);
	}
	return framebuffer_create_multipass(textures, passes, in_format_check, in_view_count);
}

RID RenderingDevice::_sampler_create(const Ref<RDSamplerState> &in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), RID());

	return sampler_create(in_state_arg->base);
}

RenderingDevice::VertexFormatID RenderingDevice::_vertex_format_create(const TypedArray<RDVertexAttribute> &in_vertex_formats) {
	Vector<VertexAttribute> descriptions;
	descriptions.resize(in_vertex_formats.size());

	for (int i = 0; i < in_vertex_formats.size(); i++) {
		Ref<RDVertexAttribute> af = in_vertex_formats[i];
		RETURN_VALUE_IF(af.is_null(), INVALID_FORMAT_ID);
		descriptions.write[i] = af->base;
	}
	return vertex_format_create(descriptions);
}

RID RenderingDevice::_vertex_array_create(uint32_t in_vertex_count, VertexFormatID in_vertex_format, const TypedArray<RID> &in_src_buffers, const Vector<int64_t> &in_offsets) {
	Vector<RID> buffers = Variant(in_src_buffers);

	Vector<uint64_t> offsets;
	offsets.resize(in_offsets.size());
	for (int i = 0; i < in_offsets.size(); i++) {
		offsets.write[i] = in_offsets[i];
	}

	return vertex_array_create(in_vertex_count, in_vertex_format, buffers, offsets);
}

void RenderingDevice::_draw_list_bind_vertex_buffers_format(DrawListID in_list_arg, VertexFormatID in_vertex_format, uint32_t in_vertex_count, const TypedArray<RID> &in_vertex_buffers, const Vector<int64_t> &in_offsets) {
	Vector<RID> buffers = Variant(in_vertex_buffers);

	Vector<uint64_t> offsets;
	offsets.resize(in_offsets.size());
	for (int i = 0; i < in_offsets.size(); i++) {
		offsets.write[i] = in_offsets[i];
	}

	draw_list_bind_vertex_buffers_format(in_list_arg, in_vertex_format, in_vertex_count, buffers, offsets);
}

Ref<RDShaderSPIRV> RenderingDevice::_shader_compile_spirv_from_source(const Ref<RDShaderSource> &in_source, bool in_allow_cache) {
	RETURN_VALUE_IF(in_source.is_null(), Ref<RDShaderSPIRV>());

	Ref<RDShaderSPIRV> bytecode;
	bytecode.instantiate();
	for (int i = 0; i < RenderingDevice::SHADER_STAGE_MAX; i++) {
		String error;

		ShaderStage stage = ShaderStage(i);
		String source = in_source->get_stage_source(stage);

		if (!source.is_empty()) {
			Vector<uint8_t> spirv = shader_compile_spirv_from_source(stage, source, in_source->get_language(), &error, in_allow_cache);
			bytecode->set_stage_bytecode(stage, spirv);
			bytecode->set_stage_compile_error(stage, error);
		}
	}
	return bytecode;
}

Vector<uint8_t> RenderingDevice::_shader_compile_binary_from_spirv(const Ref<RDShaderSPIRV> &in_spirv, const String &in_shader_name) {
	RETURN_VALUE_IF(in_spirv.is_null(), Vector<uint8_t>());

	Vector<ShaderStageSPIRVData> stage_data;
	for (int i = 0; i < RenderingDevice::SHADER_STAGE_MAX; i++) {
		ShaderStage stage = ShaderStage(i);
		ShaderStageSPIRVData sd;
		sd.shader_stage = stage;
		String error = in_spirv->get_stage_compile_error(stage);
		RETURN_VALUE_IF_MSG(!error.is_empty(), Vector<uint8_t>(), "Can't create a shader from an errored bytecode. Check errors in source bytecode.");
		sd.spirv = in_spirv->get_stage_bytecode(stage);
		if (sd.spirv.is_empty()) {
			continue;
		}
		stage_data.push_back(sd);
	}

	return shader_compile_binary_from_spirv(stage_data, in_shader_name);
}

RID RenderingDevice::_shader_create_from_spirv(const Ref<RDShaderSPIRV> &in_spirv, const String &in_shader_name) {
	RETURN_VALUE_IF(in_spirv.is_null(), RID());

	Vector<ShaderStageSPIRVData> stage_data;
	for (int i = 0; i < RenderingDevice::SHADER_STAGE_MAX; i++) {
		ShaderStage stage = ShaderStage(i);
		ShaderStageSPIRVData sd;
		sd.shader_stage = stage;
		String error = in_spirv->get_stage_compile_error(stage);
		RETURN_VALUE_IF_MSG(!error.is_empty(), RID(), "Can't create a shader from an errored bytecode. Check errors in source bytecode.");
		sd.spirv = in_spirv->get_stage_bytecode(stage);
		if (sd.spirv.is_empty()) {
			continue;
		}
		stage_data.push_back(sd);
	}
	return shader_create_from_spirv(stage_data, in_shader_name);
}

RID RenderingDevice::_uniform_set_create(const TypedArray<RDUniform> &in_uniforms, RID in_shader, uint32_t in_shader_set) {
	LocalVector<Uniform> uniforms;
	uniforms.resize(in_uniforms.size());
	for (int i = 0; i < in_uniforms.size(); i++) {
		Ref<RDUniform> uniform = in_uniforms[i];
		RETURN_VALUE_IF(uniform.is_null(), RID());
		uniforms[i] = uniform->base;
	}
	return uniform_set_create(uniforms, in_shader, in_shader_set);
}

Error RenderingDevice::_buffer_update_bind(RID in_buffer_arg, uint32_t in_offset_arg, uint32_t in_size_arg, const Vector<uint8_t> &in_data_arg) {
	return buffer_update(in_buffer_arg, in_offset_arg, in_size_arg, in_data_arg.ptr());
}

RID RenderingDevice::_blas_create(const TypedArray<RDAccelerationStructureGeometry> &in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	thread_local LocalVector<AccelerationStructureGeometry> geometries;
	geometries.resize(in_geometries.size());

	for (int i = 0; i < in_geometries.size(); i++) {
		Ref<RDAccelerationStructureGeometry> geometry = in_geometries[i];
		RETURN_VALUE_IF(geometry.is_null(), RID());
		geometries[i] = geometry->base;
	}

	return blas_create(geometries, in_flags_arg);
}

Error RenderingDevice::_tlas_build(RID in_tlas, const TypedArray<RDAccelerationStructureInstance> &in_instances) {
	thread_local LocalVector<AccelerationStructureInstance> instances;
	instances.resize(in_instances.size());

	for (int i = 0; i < in_instances.size(); i++) {
		Ref<RDAccelerationStructureInstance> instance = in_instances[i];
		RETURN_VALUE_IF(instance.is_null(), ERR_INVALID_PARAMETER);
		instances[i] = instance->base;
	}

	return tlas_build(in_tlas, instances);
}

Error RenderingDevice::_hit_sbt_range_update(RID in_hit_sbt, HitShaderBindingTableRange in_range_arg, uint32_t in_offset_arg, const Vector<int32_t> &in_hit_group_indices) {
	return hit_sbt_range_update(in_hit_sbt, in_range_arg, in_offset_arg, Span<int32_t>(in_hit_group_indices).reinterpret<uint32_t>());
}

static Vector<RenderingDevice::PipelineSpecializationConstant> _get_spec_constants(const TypedArray<RDPipelineSpecializationConstant> &in_constants) {
	Vector<RenderingDevice::PipelineSpecializationConstant> ret;
	ret.resize(in_constants.size());
	for (int i = 0; i < in_constants.size(); i++) {
		Ref<RDPipelineSpecializationConstant> c = in_constants[i];
		CONTINUE_IF(c.is_null());
		RenderingDevice::PipelineSpecializationConstant &sc = ret.write[i];
		Variant value = c->get_value();
		switch (value.get_type()) {
			case Variant::BOOL: {
				sc.type = RenderingDevice::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_BOOL;
				sc.bool_value = value;
			} break;
			case Variant::INT: {
				sc.type = RenderingDevice::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_INT;
				sc.int_value = value;
			} break;
			case Variant::FLOAT: {
				sc.type = RenderingDevice::PIPELINE_SPECIALIZATION_CONSTANT_TYPE_FLOAT;
				sc.float_value = value;
			} break;
			default: {
			}
		}

		sc.constant_id = c->get_constant_id();
	}
	return ret;
}

RID RenderingDevice::_render_pipeline_create(RID in_shader, FramebufferFormatID in_framebuffer_format, VertexFormatID in_vertex_format, RenderPrimitive in_render_primitive, const Ref<RDPipelineRasterizationState> &in_rasterization_state, const Ref<RDPipelineMultisampleState> &in_multisample_state, const Ref<RDPipelineDepthStencilState> &in_depth_stencil_state, const Ref<RDPipelineColorBlendState> &in_blend_state, BitField<PipelineDynamicStateFlags> in_dynamic_state_flags, uint32_t in_for_render_pass, const TypedArray<RDPipelineSpecializationConstant> &in_specialization_constants) {
	PipelineRasterizationState rasterization_state;
	if (in_rasterization_state.is_valid()) {
		rasterization_state = in_rasterization_state->base;
	}

	PipelineMultisampleState multisample_state;
	if (in_multisample_state.is_valid()) {
		multisample_state = in_multisample_state->base;
		for (int i = 0; i < in_multisample_state->sample_masks.size(); i++) {
			int64_t mask = in_multisample_state->sample_masks[i];
			multisample_state.sample_mask.push_back(mask);
		}
	}

	PipelineDepthStencilState depth_stencil_state;
	if (in_depth_stencil_state.is_valid()) {
		depth_stencil_state = in_depth_stencil_state->base;
	}

	PipelineColorBlendState color_blend_state;
	if (in_blend_state.is_valid()) {
		color_blend_state = in_blend_state->base;
		for (int i = 0; i < in_blend_state->attachments.size(); i++) {
			Ref<RDPipelineColorBlendStateAttachment> attachment = in_blend_state->attachments[i];
			if (attachment.is_valid()) {
				color_blend_state.attachments.push_back(attachment->base);
			}
		}
	}

	return render_pipeline_create(in_shader, in_framebuffer_format, in_vertex_format, in_render_primitive, rasterization_state, multisample_state, depth_stencil_state, color_blend_state, in_dynamic_state_flags, in_for_render_pass, _get_spec_constants(in_specialization_constants));
}

RID RenderingDevice::_compute_pipeline_create(RID in_shader, const TypedArray<RDPipelineSpecializationConstant> &in_specialization_constants = TypedArray<RDPipelineSpecializationConstant>()) {
	return compute_pipeline_create(in_shader, _get_spec_constants(in_specialization_constants));
}

RID RenderingDevice::_raytracing_pipeline_create(const TypedArray<RDPipelineShader> &in_raygen_shaders, const TypedArray<RDPipelineShader> &in_miss_shaders, const TypedArray<RDHitGroup> &in_hit_groups, uint32_t in_max_trace_recursion_depth) {
	thread_local LocalVector<PipelineShader> raygen_and_miss_shaders;
	thread_local LocalVector<HitGroup> hit_groups;
	raygen_and_miss_shaders.clear();
	hit_groups.clear();

	auto _get_shader = [&](const RDPipelineShader *in_shader) -> PipelineShader {
		PipelineShader shader = in_shader->base;
		shader.specialization_constants = _get_spec_constants(in_shader->specialization_constants);
		return shader;
	};

	for (int i = 0; i < in_raygen_shaders.size(); i++) {
		Ref<RDPipelineShader> raygen_shader = in_raygen_shaders[i];
		RETURN_VALUE_IF(raygen_shader.is_null(), RID());

		raygen_and_miss_shaders.push_back(_get_shader(*raygen_shader));
	}

	for (int i = 0; i < in_miss_shaders.size(); i++) {
		Ref<RDPipelineShader> miss_shader = in_miss_shaders[i];
		RETURN_VALUE_IF(miss_shader.is_null(), RID());

		raygen_and_miss_shaders.push_back(_get_shader(*miss_shader));
	}

	for (int i = 0; i < in_hit_groups.size(); i++) {
		Ref<RDHitGroup> rd_hit_group = in_hit_groups[i];
		RETURN_VALUE_IF(rd_hit_group.is_null(), RID());

		HitGroup hit_group;
		if (rd_hit_group->closest_hit_shader.is_valid()) {
			hit_group.closest_hit_shader = _get_shader(*rd_hit_group->closest_hit_shader);
		}
		if (rd_hit_group->any_hit_shader.is_valid()) {
			hit_group.any_hit_shader = _get_shader(*rd_hit_group->any_hit_shader);
		}
		if (rd_hit_group->intersection_shader.is_valid()) {
			hit_group.intersection_shader = _get_shader(*rd_hit_group->intersection_shader);
		}

		hit_groups.push_back(hit_group);
	}

	return raytracing_pipeline_create(
			Span<PipelineShader>(raygen_and_miss_shaders.ptr(), in_raygen_shaders.size()),
			Span<PipelineShader>(raygen_and_miss_shaders.ptr() + in_raygen_shaders.size(), in_miss_shaders.size()),
			hit_groups,
			in_max_trace_recursion_depth);
}

void RenderingDevice::_draw_list_set_push_constant(DrawListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size) {
	RETURN_IF(in_data_size > (uint32_t)in_data_arg.size());
	draw_list_set_push_constant(in_list_arg, in_data_arg.ptr(), in_data_size);
}

void RenderingDevice::_compute_list_set_push_constant(ComputeListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size) {
	RETURN_IF(in_data_size > (uint32_t)in_data_arg.size());
	compute_list_set_push_constant(in_list_arg, in_data_arg.ptr(), in_data_size);
}

void RenderingDevice::_raytracing_list_set_push_constant(RaytracingListID in_list_arg, const Vector<uint8_t> &in_data_arg, uint32_t in_data_size) {
	RETURN_IF(in_data_size > (uint32_t)in_data_arg.size());
	raytracing_list_set_push_constant(in_list_arg, in_data_arg.ptr(), in_data_size);
}

static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_NONE, RDG::RESOURCE_USAGE_NONE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_COPY_FROM, RDG::RESOURCE_USAGE_COPY_FROM));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_COPY_TO, RDG::RESOURCE_USAGE_COPY_TO));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_RESOLVE_FROM, RDG::RESOURCE_USAGE_RESOLVE_FROM));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_RESOLVE_TO, RDG::RESOURCE_USAGE_RESOLVE_TO));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_UNIFORM_BUFFER_READ, RDG::RESOURCE_USAGE_UNIFORM_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_INDIRECT_BUFFER_READ, RDG::RESOURCE_USAGE_INDIRECT_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_BUFFER_READ, RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_BUFFER_READ_WRITE, RDG::RESOURCE_USAGE_TEXTURE_BUFFER_READ_WRITE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_BUFFER_READ, RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_BUFFER_READ_WRITE, RDG::RESOURCE_USAGE_STORAGE_BUFFER_READ_WRITE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_VERTEX_BUFFER_READ, RDG::RESOURCE_USAGE_VERTEX_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_INDEX_BUFFER_READ, RDG::RESOURCE_USAGE_INDEX_BUFFER_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE, RDG::RESOURCE_USAGE_TEXTURE_SAMPLE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ, RDG::RESOURCE_USAGE_STORAGE_IMAGE_READ));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE, RDG::RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_ATTACHMENT_COLOR_READ_WRITE, RDG::RESOURCE_USAGE_ATTACHMENT_COLOR_READ_WRITE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE, RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_GENERAL, RDG::RESOURCE_USAGE_GENERAL));
static_assert(ENUM_MEMBERS_EQUAL(RenderingDevice::CALLBACK_RESOURCE_USAGE_MAX, RDG::RESOURCE_USAGE_MAX));
