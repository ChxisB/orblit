/**************************************************************************/
/*  openxr_opengl_extension.h                                             */

#pragma once

#ifdef GLES3_ENABLED

#include "../../util.h"
#include "../openxr_extension_wrapper.h"

#include "core/containers/vector.h"

// Always include this as late as possible.
#include "../../openxr_platform_inc.h" // IWYU pragma: keep.

class OpenXROpenGLExtension : public OpenXRGraphicsExtensionWrapper {
public:
	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void *set_session_create_and_get_next_pointer(void *in_next_pointer) override;

	virtual void get_usable_swapchain_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual void get_usable_depth_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual String get_swapchain_format_name(int64_t in_swapchain_format) const override;
	virtual bool get_swapchain_image_data(XrSwapchain in_swapchain, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size, void **out_swapchain_graphics_data) override;
	virtual void cleanup_swapchain_graphics_data(void **in_swapchain_graphics_data) override;
	virtual bool create_projection_fov(const XrFovf in_fov, double in_z_near, double in_z_far, Projection &out_camera_matrix) override;
	virtual RID get_texture(void *in_swapchain_graphics_data, int in_image_index) override;
	virtual RID get_density_map(void *in_swapchain_graphics_data, int in_image_index) override { return RID(); }

private:
	static OpenXROpenGLExtension *singleton;

#ifdef WIN32
	static XrGraphicsBindingOpenGLWin32KHR graphics_binding_gl;
#elif defined(ANDROID_ENABLED)
	static XrGraphicsBindingOpenGLESAndroidKHR graphics_binding_gl;
#elif defined(LINUXBSD_ENABLED)
#ifdef X11_ENABLED
	static XrGraphicsBindingOpenGLXlibKHR graphics_binding_gl;
#endif
#if defined(EGL_ENABLED) && defined(WAYLAND_ENABLED)
	static XrGraphicsBindingEGLMNDX graphics_binding_egl;

	bool egl_extension_enabled = false;
#endif
#else
#error "OpenXR with OpenGL isn't supported on this platform"
#endif

	struct SwapchainGraphicsData {
		bool is_multiview;
		Vector<RID> texture_rids;
	};

	bool check_graphics_api_support(XrVersion in_desired_version);

#ifdef XR_USE_GRAPHICS_API_OPENGL_ES
	EXT_PROTO_XRRESULT_FUNC3(xrGetOpenGLESGraphicsRequirementsKHR, (XrInstance), in_instance, (XrSystemId), in_system_id, (XrGraphicsRequirementsOpenGLESKHR *), in_graphics_requirements)
#else
	EXT_PROTO_XRRESULT_FUNC3(xrGetOpenGLGraphicsRequirementsKHR, (XrInstance), in_instance, (XrSystemId), in_system_id, (XrGraphicsRequirementsOpenGLKHR *), in_graphics_requirements)
#endif
	EXT_PROTO_XRRESULT_FUNC4(xrEnumerateSwapchainImages, (XrSwapchain), in_swapchain, (uint32_t), in_image_capacity_input, (uint32_t *), in_image_count_output, (XrSwapchainImageBaseHeader *), in_images)
};

#endif // GLES3_ENABLED
