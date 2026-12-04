/**************************************************************************/
/*  utilities.h                                                           */

#pragma once

#ifdef GLES3_ENABLED

#include "core/containers/rid_owner.h"
#include "systems/rendering/storage/utilities.h"

#include <platform_gl.h>

namespace GLES3 {

/* VISIBILITY NOTIFIER */

struct VisibilityNotifier {
	AABB aabb;
	Callable enter_callback;
	Callable exit_callback;
	Dependency dependency;
};

class Utilities : public RendererUtilities {
private:
	static Utilities *singleton;

	/* VISIBILITY NOTIFIER */

	mutable RID_Owner<VisibilityNotifier> visibility_notifier_owner;

	/* MISC */

	struct ResourceAllocation {
#ifdef DEV_ENABLED
		String name;
#endif
		uint32_t size = 0;
	};
	HashMap<GLuint, ResourceAllocation> buffer_allocs_cache;
	HashMap<GLuint, ResourceAllocation> render_buffer_allocs_cache;
	HashMap<GLuint, ResourceAllocation> texture_allocs_cache;

	uint64_t buffer_mem_cache = 0;
	uint64_t render_buffer_mem_cache = 0;
	uint64_t texture_mem_cache = 0;

public:
	static Utilities *get_singleton() { return singleton; }

	Utilities();
	~Utilities();

	// Buffer size is specified in bytes
	static Vector<uint8_t> buffer_get_data(GLenum in_target, GLuint in_buffer_arg, uint32_t in_buffer_size);

	// Allocate memory with glBufferData. Does not handle resizing.
	_FORCE_INLINE_ void buffer_allocate_data(GLenum in_target, GLuint in_id_arg, uint32_t in_size_arg, const void *in_data_arg, GLenum in_usage, String in_name_arg = "") {
		glBufferData(in_target, in_size_arg, in_data_arg, in_usage);
		buffer_mem_cache += in_size_arg;

#ifdef DEV_ENABLED
		RETURN_IF_MSG(buffer_allocs_cache.has(in_id_arg), "trying to allocate buffer with name " + in_name_arg + " but ID already used by " + buffer_allocs_cache[in_id_arg].name);
#endif

		ResourceAllocation resource_allocation;
		resource_allocation.size = in_size_arg;
#ifdef DEV_ENABLED
		resource_allocation.name = in_name_arg + ": " + itos((uint64_t)in_id_arg);
#endif
		buffer_allocs_cache[in_id_arg] = resource_allocation;
	}

	_FORCE_INLINE_ void buffer_free_data(GLuint in_id_arg) {
		RETURN_IF(!buffer_allocs_cache.has(in_id_arg));
		glDeleteBuffers(1, &in_id_arg);
		buffer_mem_cache -= buffer_allocs_cache[in_id_arg].size;
		buffer_allocs_cache.erase(in_id_arg);
	}

	_FORCE_INLINE_ void render_buffer_allocated_data(GLuint in_id_arg, uint32_t in_size_arg, String in_name_arg = "") {
		render_buffer_mem_cache += in_size_arg;
#ifdef DEV_ENABLED
		RETURN_IF_MSG(render_buffer_allocs_cache.has(in_id_arg), "trying to allocate render buffer with name " + in_name_arg + " but ID already used by " + render_buffer_allocs_cache[in_id_arg].name);
#endif
		ResourceAllocation resource_allocation;
		resource_allocation.size = in_size_arg;
#ifdef DEV_ENABLED
		resource_allocation.name = in_name_arg + ": " + itos((uint64_t)in_id_arg);
#endif
		render_buffer_allocs_cache[in_id_arg] = resource_allocation;
	}

	_FORCE_INLINE_ void render_buffer_free_data(GLuint in_id_arg) {
		RETURN_IF(!render_buffer_allocs_cache.has(in_id_arg));
		glDeleteRenderbuffers(1, &in_id_arg);
		render_buffer_mem_cache -= render_buffer_allocs_cache[in_id_arg].size;
		render_buffer_allocs_cache.erase(in_id_arg);
	}

	// Records that data was allocated for state tracking purposes.
	// Size is measured in bytes.
	_FORCE_INLINE_ void texture_allocated_data(GLuint in_id_arg, uint32_t in_size_arg, String in_name_arg = "") {
		texture_mem_cache += in_size_arg;
#ifdef DEV_ENABLED
		RETURN_IF_MSG(texture_allocs_cache.has(in_id_arg), "trying to allocate texture with name " + in_name_arg + " but ID already used by " + texture_allocs_cache[in_id_arg].name);
#endif
		ResourceAllocation resource_allocation;
		resource_allocation.size = in_size_arg;
#ifdef DEV_ENABLED
		resource_allocation.name = in_name_arg + ": " + itos((uint64_t)in_id_arg);
#endif
		texture_allocs_cache[in_id_arg] = resource_allocation;
	}

	_FORCE_INLINE_ void texture_free_data(GLuint in_id_arg) {
		RETURN_IF(!texture_allocs_cache.has(in_id_arg));
		glDeleteTextures(1, &in_id_arg);
		texture_mem_cache -= texture_allocs_cache[in_id_arg].size;
		texture_allocs_cache.erase(in_id_arg);
	}

	_FORCE_INLINE_ void texture_resize_data(GLuint in_id_arg, uint32_t in_size_arg) {
		RETURN_IF(!texture_allocs_cache.has(in_id_arg));
		texture_mem_cache -= texture_allocs_cache[in_id_arg].size;
		texture_mem_cache += in_size_arg;
		texture_allocs_cache[in_id_arg].size = in_size_arg;
	}

	/* INSTANCES */

	virtual RenderingSystemEnums::InstanceType get_base_type(RID in_rid) const override;
	virtual bool free(RID in_rid) override;

	/* DEPENDENCIES */

	virtual void base_update_dependency(RID in_base, DependencyTracker *in_instance) override;

	/* VISIBILITY NOTIFIER */

	VisibilityNotifier *get_visibility_notifier(RID in_rid) { return visibility_notifier_owner.get_or_null(in_rid); }
	bool owns_visibility_notifier(RID in_rid) const { return visibility_notifier_owner.owns(in_rid); }

	virtual RID visibility_notifier_allocate() override;
	virtual void visibility_notifier_initialize(RID in_notifier) override;
	virtual void visibility_notifier_free(RID in_notifier) override;

	virtual void visibility_notifier_set_aabb(RID in_notifier, const AABB &in_aabb_arg) override;
	virtual void visibility_notifier_set_callbacks(RID in_notifier, const Callable &in_enter_callbable, const Callable &in_exit_callable) override;

	virtual AABB visibility_notifier_get_aabb(RID in_notifier) const override;
	virtual void visibility_notifier_call(RID in_notifier, bool in_enter, bool in_deferred) override;

	/* TIMING */

#define MAX_QUERIES 256
#define FRAME_COUNT 3

	struct Frame {
		GLuint queries[MAX_QUERIES];
		TightLocalVector<String> timestamp_names;
		TightLocalVector<uint64_t> timestamp_cpu_values;
		uint32_t timestamp_count = 0;
		TightLocalVector<String> timestamp_result_names;
		TightLocalVector<uint64_t> timestamp_cpu_result_values;
		TightLocalVector<uint64_t> timestamp_result_values;
		uint32_t timestamp_result_count = 0;
		uint64_t index = 0;
	};

	const uint32_t max_timestamp_query_elements = MAX_QUERIES;

	Frame frames[FRAME_COUNT]; // Frames for capturing timestamps. We use 3 so we don't need to wait for commands to complete
	uint32_t frame = 0;

	virtual void capture_timestamps_begin() override;
	virtual void capture_timestamp(const String &in_name_arg) override;
	virtual uint32_t get_captured_timestamps_count() const override;
	virtual uint64_t get_captured_timestamps_frame() const override;
	virtual uint64_t get_captured_timestamp_gpu_time(uint32_t in_index) const override;
	virtual uint64_t get_captured_timestamp_cpu_time(uint32_t in_index) const override;
	virtual String get_captured_timestamp_name(uint32_t in_index) const override;
	void _capture_timestamps_begin();
	void capture_timestamps_end();

	/* MISC */

	virtual void update_dirty_resources() override;
	virtual void set_debug_generate_wireframes(bool in_generate) override;

	virtual bool has_os_feature(const String &in_feature) const override;

	virtual void update_memory_info() override;

	virtual uint64_t get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) override;
	virtual String get_video_adapter_name() const override;
	virtual String get_video_adapter_vendor() const override;
#ifdef RD_ENABLED
	virtual RenderingDeviceEnums::DeviceType get_video_adapter_type() const override { return RenderingDeviceEnums::DeviceType::DEVICE_TYPE_OTHER; }
#endif // RD_ENABLED
	virtual String get_video_adapter_api_version() const override;

	virtual Size2i get_maximum_viewport_size() const override;
	virtual uint32_t get_maximum_shader_varyings() const override;
	virtual uint64_t get_maximum_uniform_buffer_size() const override;
};

} // namespace GLES3

#endif // GLES3_ENABLED
