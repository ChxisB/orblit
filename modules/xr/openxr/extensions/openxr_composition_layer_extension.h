/**************************************************************************/
/*  openxr_composition_layer_extension.h                                  */

#pragma once

#include "../openxr_api.h"
#include "openxr_extension_wrapper.h"

#ifdef ANDROID_ENABLED
#include <jni.h>

// Copied here from openxr_platform.h, in order to avoid including that whole header,
// which can cause compilation issues on some platforms.
typedef XrResult(XRAPI_PTR *PFN_xrCreateSwapchainAndroidSurfaceKHR)(XrSession session, const XrSwapchainCreateInfo *info, XrSwapchain *swapchain, jobject *surface);
#endif

class JavaObject;

// OpenXRCompositionLayerExtension enables the extensions related to this functionality
class OpenXRCompositionLayerExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRCompositionLayerExtension, OpenXRExtensionWrapper);

protected:
	static void register_members() {}

public:
	// Must be identical to Filter enum definition in OpenXRCompositionLayer.
	enum Filter {
		FILTER_NEAREST,
		FILTER_LINEAR,
		FILTER_CUBIC,
	};

	// Must be identical to MipmapMode enum definition in OpenXRCompositionLayer.
	enum MipmapMode {
		MIPMAP_MODE_DISABLED,
		MIPMAP_MODE_NEAREST,
		MIPMAP_MODE_LINEAR,
	};

	// Must be identical to Wrap enum definition in OpenXRCompositionLayer.
	enum Wrap {
		WRAP_CLAMP_TO_BORDER,
		WRAP_CLAMP_TO_EDGE,
		WRAP_REPEAT,
		WRAP_MIRRORED_REPEAT,
		WRAP_MIRROR_CLAMP_TO_EDGE,
	};

	// Must be identical to Swizzle enum definition in OpenXRCompositionLayer.
	enum Swizzle {
		SWIZZLE_RED,
		SWIZZLE_GREEN,
		SWIZZLE_BLUE,
		SWIZZLE_ALPHA,
		SWIZZLE_ZERO,
		SWIZZLE_ONE,
	};

	// Must be identical to EyeVisibility enum definition in OpenXRCompositionLayer.
	enum EyeVisibility {
		EYE_VISIBILITY_BOTH,
		EYE_VISIBILITY_LEFT,
		EYE_VISIBILITY_RIGHT,
	};

	enum PoseSpace {
		POSE_WORLD_LOCKED,
		POSE_HEAD_LOCKED,
	};

	struct SwapchainState {
		Filter min_filter = Filter::FILTER_LINEAR;
		Filter mag_filter = Filter::FILTER_LINEAR;
		MipmapMode mipmap_mode = MipmapMode::MIPMAP_MODE_LINEAR;
		Wrap horizontal_wrap = Wrap::WRAP_CLAMP_TO_BORDER;
		Wrap vertical_wrap = Wrap::WRAP_CLAMP_TO_BORDER;
		Swizzle red_swizzle = Swizzle::SWIZZLE_RED;
		Swizzle green_swizzle = Swizzle::SWIZZLE_GREEN;
		Swizzle blue_swizzle = Swizzle::SWIZZLE_BLUE;
		Swizzle alpha_swizzle = Swizzle::SWIZZLE_ALPHA;
		float max_anisotropy = 1.0;
		Color border_color = { 0.0, 0.0, 0.0, 0.0 };
	};

	static OpenXRCompositionLayerExtension *get_singleton();

	OpenXRCompositionLayerExtension();
	virtual ~OpenXRCompositionLayerExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;
	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void on_session_created(const XrSession in_session_arg) override;
	virtual void on_session_destroyed() override;
	virtual void on_pre_render() override;

	virtual int get_composition_layer_count() override;
	virtual XrCompositionLayerBaseHeader *get_composition_layer(int in_index) override;
	virtual int get_composition_layer_order(int in_index) override;

	// The data on in_openxr_layer will be copied - there is no need to keep it valid after this call.
	RID composition_layer_create(XrCompositionLayerBaseHeader *in_openxr_layer);
	void composition_layer_free(RID in_layer);

	void composition_layer_register(RID in_layer);
	void composition_layer_unregister(RID in_layer);

	// This extension provides access to composition layers for displaying 2D content through the XR compositor.
	// Declarations are made here, and implementations in the .cpp, to avoid having to include RenderingSystem in a header.

#define OPENXR_LAYER_FUNC1_DECL(m_name, m_arg1) \
	void _composition_layer_##m_name##_rt(RID in_layer, m_arg1 p1); \
	void composition_layer_##m_name(RID in_layer, m_arg1 p1);

#define OPENXR_LAYER_FUNC2_DECL(m_name, m_arg1, m_arg2) \
	void _composition_layer_##m_name##_rt(RID in_layer, m_arg1 p1, m_arg2 p2); \
	void composition_layer_##m_name(RID in_layer, m_arg1 p1, m_arg2 p2);

	OPENXR_LAYER_FUNC2_DECL(set_viewport, RID, const Size2i &);
	OPENXR_LAYER_FUNC2_DECL(set_use_android_surface, bool, const Size2i &);
	OPENXR_LAYER_FUNC1_DECL(set_sort_order, int);
	OPENXR_LAYER_FUNC1_DECL(set_alpha_blend, bool);
	OPENXR_LAYER_FUNC1_DECL(set_transform, const Transform3D &);
	OPENXR_LAYER_FUNC1_DECL(set_protected_content, bool);
	OPENXR_LAYER_FUNC1_DECL(set_extension_property_values, Dictionary);

	OPENXR_LAYER_FUNC1_DECL(set_min_filter, Filter);
	OPENXR_LAYER_FUNC1_DECL(set_mag_filter, Filter);
	OPENXR_LAYER_FUNC1_DECL(set_mipmap_mode, MipmapMode);
	OPENXR_LAYER_FUNC1_DECL(set_horizontal_wrap, Wrap);
	OPENXR_LAYER_FUNC1_DECL(set_vertical_wrap, Wrap);
	OPENXR_LAYER_FUNC1_DECL(set_red_swizzle, Swizzle);
	OPENXR_LAYER_FUNC1_DECL(set_blue_swizzle, Swizzle);
	OPENXR_LAYER_FUNC1_DECL(set_green_swizzle, Swizzle);
	OPENXR_LAYER_FUNC1_DECL(set_alpha_swizzle, Swizzle);
	OPENXR_LAYER_FUNC1_DECL(set_max_anisotropy, float);
	OPENXR_LAYER_FUNC1_DECL(set_border_color, const Color &);
	OPENXR_LAYER_FUNC1_DECL(set_pose_space, PoseSpace);
	OPENXR_LAYER_FUNC1_DECL(set_eye_visibility, EyeVisibility);

	OPENXR_LAYER_FUNC1_DECL(set_quad_size, const Size2 &);

	OPENXR_LAYER_FUNC1_DECL(set_cylinder_radius, float);
	OPENXR_LAYER_FUNC1_DECL(set_cylinder_aspect_ratio, float);
	OPENXR_LAYER_FUNC1_DECL(set_cylinder_central_angle, float);

	OPENXR_LAYER_FUNC1_DECL(set_equirect_radius, float);
	OPENXR_LAYER_FUNC1_DECL(set_equirect_central_horizontal_angle, float);
	OPENXR_LAYER_FUNC1_DECL(set_equirect_upper_vertical_angle, float);
	OPENXR_LAYER_FUNC1_DECL(set_equirect_lower_vertical_angle, float);

#undef OPENXR_LAYER_FUNC1_DECL
#undef OPENXR_LAYER_FUNC2_DECL

	Ref<JavaObject> composition_layer_get_android_surface(RID in_layer);

	bool is_available(XrStructureType in_which);
	bool is_android_surface_swapchain_available() { return android_surface_ext_available; }

private:
	static OpenXRCompositionLayerExtension *singleton;

	bool cylinder_ext_available = false;
	bool equirect_ext_available = false;
	bool android_surface_ext_available = false;

	void _composition_layer_free_rt(RID in_layer);
	void _composition_layer_register_rt(RID in_layer);
	void _composition_layer_unregister_rt(RID in_layer);

#ifdef ANDROID_ENABLED
	bool create_android_surface_swapchain(XrSwapchainCreateInfo *in_info, XrSwapchain *out_swapchain, jobject *out_surface);

	EXT_PROTO_XRRESULT_FUNC1(xrDestroySwapchain, (XrSwapchain), swapchain)
	EXT_PROTO_XRRESULT_FUNC4(xrCreateSwapchainAndroidSurfaceKHR, (XrSession), session, (const XrSwapchainCreateInfo *), info, (XrSwapchain *), swapchain, (jobject *), surface)
#endif

	struct CompositionLayer {
		union {
			XrCompositionLayerBaseHeader composition_layer;
			XrCompositionLayerQuad composition_layer_quad;
			XrCompositionLayerCylinderKHR composition_layer_cylinder;
			XrCompositionLayerEquirect2KHR composition_layer_equirect;
		};

		int sort_order = 1;
		bool alpha_blend = false;
		Dictionary extension_property_values;
		bool extension_property_values_changed = true;

		struct {
			RID viewport;
			Size2i viewport_size;
			OpenXRAPI::OpenXRSwapChainInfo swapchain_info;
			bool static_image = false;
			bool swapchain_protected_content = false;
		} subviewport;

#ifdef ANDROID_ENABLED
		struct {
			XrSwapchain swapchain = XR_NULL_HANDLE;
			Ref<JavaObject> surface;
		} android_surface;
#endif

		PoseSpace pose_space = POSE_WORLD_LOCKED;
		XrSpace layer_reference_space = XR_NULL_HANDLE;

		bool use_android_surface = false;
		bool protected_content = false;
		Size2i swapchain_size;

		SwapchainState swapchain_state;
		bool swapchain_state_is_dirty = false;

		void set_viewport(RID in_viewport, const Size2i &in_size_arg);
		void set_use_android_surface(bool in_use_android_surface, const Size2i &in_size_arg);

		void set_sort_order(int in_sort_order) { sort_order = in_sort_order; }
		void set_alpha_blend(bool in_alpha_blend);
		void set_protected_content(bool in_protected_content) { protected_content = in_protected_content; }
		void set_transform(const Transform3D &in_transform);
		void set_extension_property_values(const Dictionary &in_extension_property_values);

		void set_min_filter(Filter in_mode);
		void set_mag_filter(Filter in_mode);
		void set_mipmap_mode(MipmapMode in_mode);
		void set_horizontal_wrap(Wrap in_mode);
		void set_vertical_wrap(Wrap in_mode);
		void set_red_swizzle(Swizzle in_mode);
		void set_green_swizzle(Swizzle in_mode);
		void set_blue_swizzle(Swizzle in_mode);
		void set_alpha_swizzle(Swizzle in_mode);
		void set_max_anisotropy(float in_value);
		void set_border_color(const Color &in_color);
		void set_pose_space(PoseSpace in_pose_space);
		void set_eye_visibility(EyeVisibility in_eye_visibility);

		void set_quad_size(const Size2 &in_size_arg);

		void set_cylinder_radius(float in_radius);
		void set_cylinder_aspect_ratio(float in_aspect_ratio);
		void set_cylinder_central_angle(float in_central_angle);

		void set_equirect_radius(float in_radius);
		void set_equirect_central_horizontal_angle(float in_angle);
		void set_equirect_upper_vertical_angle(float in_angle);
		void set_equirect_lower_vertical_angle(float in_angle);

		Ref<JavaObject> get_android_surface();
		void on_pre_render();
		XrCompositionLayerBaseHeader *get_composition_layer();
		void free();

	private:
		void update_swapchain_state();
		void update_swapchain_sub_image(XrSwapchainSubImage &out_subimage);
		bool update_and_acquire_swapchain(bool in_static_image);
		RID get_current_swapchain_texture();
		void free_swapchain();

#ifdef ANDROID_ENABLED
		void create_android_surface();
#endif
	};

	Mutex composition_layer_mutex;
	RID_Owner<CompositionLayer, true> composition_layer_owner;
	LocalVector<CompositionLayer *> registered_composition_layers;
};

DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::Filter);
DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::MipmapMode);
DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::Wrap);
DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::Swizzle);
DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::PoseSpace);
DECLARE_VARIANT_ENUM(OpenXRCompositionLayerExtension::EyeVisibility);
