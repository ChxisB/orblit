/**************************************************************************/
/*  utilities.h                                                           */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/containers/pair.h"
#include "core/containers/rid.h"
#include "core/math/aabb.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "core/variant/callable.h"
#include "systems/rendering/rendering_device_enums.h"
#include "systems/rendering/rendering_system_enums.h"

class DependencyTracker;

class Dependency {
public:
	enum DependencyChangedNotification {
		DEPENDENCY_CHANGED_AABB,
		DEPENDENCY_CHANGED_MATERIAL,
		DEPENDENCY_CHANGED_MESH,
		DEPENDENCY_CHANGED_MULTIMESH,
		DEPENDENCY_CHANGED_MULTIMESH_VISIBLE_INSTANCES,
		DEPENDENCY_CHANGED_PARTICLES,
		DEPENDENCY_CHANGED_PARTICLES_INSTANCES,
		DEPENDENCY_CHANGED_DECAL,
		DEPENDENCY_CHANGED_SKELETON_DATA,
		DEPENDENCY_CHANGED_SKELETON_BONES,
		DEPENDENCY_CHANGED_LIGHT,
		DEPENDENCY_CHANGED_LIGHT_SOFT_SHADOW_AND_PROJECTOR,
		DEPENDENCY_CHANGED_REFLECTION_PROBE,
		DEPENDENCY_CHANGED_CULL_MASK,
	};

	void changed_notify(DependencyChangedNotification in_notification);
	void deleted_notify(const RID &in_rid);

	~Dependency();

private:
	friend class DependencyTracker;
	HashMap<DependencyTracker *, uint32_t> instances;
};

class DependencyTracker {
public:
	void *userdata = nullptr;
	typedef void (*ChangedCallback)(Dependency::DependencyChangedNotification, DependencyTracker *);
	typedef void (*DeletedCallback)(const RID &, DependencyTracker *);

	ChangedCallback changed_callback = nullptr;
	DeletedCallback deleted_callback = nullptr;

	void update_begin() { // call before updating dependencies
		instance_version++;
	}

	void update_dependency(Dependency *in_dependency) { //called internally, can't be used directly, use update functions in Storage
		dependencies.insert(in_dependency);
		in_dependency->instances[this] = instance_version;
	}

	void update_end() { //call after updating dependencies
		List<Pair<Dependency *, DependencyTracker *>> to_clean_up;

		for (Dependency *E : dependencies) {
			Dependency *dep = E;
			HashMap<DependencyTracker *, uint32_t>::Iterator F = dep->instances.find(this);
			CONTINUE_IF(!F);
			if (F->value != instance_version) {
				Pair<Dependency *, DependencyTracker *> p;
				p.first = dep;
				p.second = F->key;
				to_clean_up.push_back(p);
			}
		}

		while (to_clean_up.size()) {
			to_clean_up.front()->get().first->instances.erase(to_clean_up.front()->get().second);
			dependencies.erase(to_clean_up.front()->get().first);
			to_clean_up.pop_front();
		}
	}

	void clear() { // clear all dependencies
		for (Dependency *E : dependencies) {
			Dependency *dep = E;
			dep->instances.erase(this);
		}
		dependencies.clear();
	}

	~DependencyTracker() { clear(); }

private:
	friend class Dependency;
	uint32_t instance_version = 0;
	HashSet<Dependency *> dependencies;
};

class RendererUtilities {
public:
	virtual ~RendererUtilities() {}

	/* INSTANCES */

	virtual RenderingSystemEnums::InstanceType get_base_type(RID in_rid) const = 0;
	virtual bool free(RID in_rid) = 0;

	/* DEPENDENCIES */

	virtual void base_update_dependency(RID in_base, DependencyTracker *in_instance) = 0;

	/* VISIBILITY NOTIFIER */

	virtual RID visibility_notifier_allocate() = 0;
	virtual void visibility_notifier_initialize(RID in_notifier) = 0;
	virtual void visibility_notifier_free(RID in_notifier) = 0;

	virtual void visibility_notifier_set_aabb(RID in_notifier, const AABB &in_aabb_arg) = 0;
	virtual void visibility_notifier_set_callbacks(RID in_notifier, const Callable &in_enter_callbable, const Callable &in_exit_callable) = 0;

	virtual AABB visibility_notifier_get_aabb(RID in_notifier) const = 0;
	virtual void visibility_notifier_call(RID in_notifier, bool in_enter, bool in_deferred) = 0;

	/* TIMING */

	bool capturing_timestamps = false;

#define TIMESTAMP_BEGIN() \
	{ \
		if (RSG::utilities->capturing_timestamps) \
			RSG::utilities->capture_timestamps_begin(); \
	}

#define RENDER_TIMESTAMP(m_text) \
	{ \
		if (RSG::utilities->capturing_timestamps) \
			RSG::utilities->capture_timestamp(m_text); \
	}

	virtual void capture_timestamps_begin() = 0;
	virtual void capture_timestamp(const String &in_name_arg) = 0;
	virtual uint32_t get_captured_timestamps_count() const = 0;
	virtual uint64_t get_captured_timestamps_frame() const = 0;
	virtual uint64_t get_captured_timestamp_gpu_time(uint32_t in_index) const = 0;
	virtual uint64_t get_captured_timestamp_cpu_time(uint32_t in_index) const = 0;
	virtual String get_captured_timestamp_name(uint32_t in_index) const = 0;

	/* MISC */

	virtual void update_dirty_resources() = 0;
	virtual void set_debug_generate_wireframes(bool in_generate) = 0;

	virtual bool has_os_feature(const String &in_feature) const = 0;

	virtual void update_memory_info() = 0;

	virtual uint64_t get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) = 0;
	virtual String get_video_adapter_name() const = 0;
	virtual String get_video_adapter_vendor() const = 0;
#ifdef RD_ENABLED
	virtual RenderingDeviceEnums::DeviceType get_video_adapter_type() const = 0;
#endif // RD_ENABLED
	virtual String get_video_adapter_api_version() const = 0;

	virtual Size2i get_maximum_viewport_size() const = 0;
	virtual uint32_t get_maximum_shader_varyings() const = 0;
	virtual uint64_t get_maximum_uniform_buffer_size() const = 0;
};
