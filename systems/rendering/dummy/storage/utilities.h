/**************************************************************************/
/*  utilities.h                                                           */

#pragma once

#include "systems/rendering/storage/utilities.h"

namespace RendererDummy {

class Utilities : public RendererUtilities {
private:
	static Utilities *singleton;

public:
	static Utilities *get_singleton() { return singleton; }

	Utilities();
	~Utilities();

	/* INSTANCES */

	virtual RenderingSystemEnums::InstanceType get_base_type(RID in_rid) const override;
	virtual bool free(RID in_rid) override;

	/* DEPENDENCIES */

	virtual void base_update_dependency(RID in_base, DependencyTracker *in_instance) override;

	/* VISIBILITY NOTIFIER */

	virtual RID visibility_notifier_allocate() override { return RID(); }
	virtual void visibility_notifier_initialize(RID in_notifier) override {}
	virtual void visibility_notifier_free(RID in_notifier) override {}

	virtual void visibility_notifier_set_aabb(RID in_notifier, const AABB &in_aabb_arg) override {}
	virtual void visibility_notifier_set_callbacks(RID in_notifier, const Callable &in_enter_callbable, const Callable &in_exit_callable) override {}

	virtual AABB visibility_notifier_get_aabb(RID in_notifier) const override { return AABB(); }
	virtual void visibility_notifier_call(RID in_notifier, bool in_enter, bool in_deferred) override {}

	/* TIMING */

	virtual void capture_timestamps_begin() override {}
	virtual void capture_timestamp(const String &in_name_arg) override {}
	virtual uint32_t get_captured_timestamps_count() const override { return 0; }
	virtual uint64_t get_captured_timestamps_frame() const override { return 0; }
	virtual uint64_t get_captured_timestamp_gpu_time(uint32_t in_index) const override { return 0; }
	virtual uint64_t get_captured_timestamp_cpu_time(uint32_t in_index) const override { return 0; }
	virtual String get_captured_timestamp_name(uint32_t in_index) const override { return String(); }

	/* MISC */

	virtual void update_dirty_resources() override {}
	virtual void set_debug_generate_wireframes(bool in_generate) override {}

	virtual bool has_os_feature(const String &in_feature) const override {
		return in_feature == "rgtc" || in_feature == "bptc" || in_feature == "s3tc" || in_feature == "etc2";
	}

	virtual void update_memory_info() override {}

	virtual uint64_t get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) override { return 0; }
	virtual String get_video_adapter_name() const override { return String(); }
	virtual String get_video_adapter_vendor() const override { return String(); }
#ifdef RD_ENABLED
	virtual RenderingDeviceEnums::DeviceType get_video_adapter_type() const override { return RenderingDeviceEnums::DeviceType::DEVICE_TYPE_OTHER; }
#endif // RD_ENABLED
	virtual String get_video_adapter_api_version() const override { return String(); }

	virtual Size2i get_maximum_viewport_size() const override { return Size2i(); }
	virtual uint32_t get_maximum_shader_varyings() const override { return 31; } // Fair assumption for everything except old OpenGL-only phones.
	virtual uint64_t get_maximum_uniform_buffer_size() const override { return 65536; } // Fair assumption for all devices.
};

} // namespace RendererDummy
