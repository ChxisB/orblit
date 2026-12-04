/**************************************************************************/
/*  openxr_composition_layer.h                                            */

#pragma once

#include "scene/spatial/entity_spatial.h"

#include <openxr/openxr.h>

class JavaObject;
class MeshInstance3D;
class Mesh;
class OpenXRAPI;
class OpenXRCompositionLayerExtension;
class SubViewport;
class XRCamera3D;

class OpenXRCompositionLayer : public Entity3D {
	ORBLIT_CLASS(OpenXRCompositionLayer, Entity3D);

public:
	// Must be identical to Filter enum definition in OpenXRCompositionLayerExtension.
	enum Filter {
		FILTER_NEAREST,
		FILTER_LINEAR,
		FILTER_CUBIC,
	};

	// Must be identical to MipmapMode enum definition in OpenXRCompositionLayerExtension.
	enum MipmapMode {
		MIPMAP_MODE_DISABLED,
		MIPMAP_MODE_NEAREST,
		MIPMAP_MODE_LINEAR,
	};

	// Must be identical to Wrap enum definition in OpenXRCompositionLayerExtension.
	enum Wrap {
		WRAP_CLAMP_TO_BORDER,
		WRAP_CLAMP_TO_EDGE,
		WRAP_REPEAT,
		WRAP_MIRRORED_REPEAT,
		WRAP_MIRROR_CLAMP_TO_EDGE,
	};

	// Must be identical to Swizzle enum definition in OpenXRCompositionLayerExtension.
	enum Swizzle {
		SWIZZLE_RED,
		SWIZZLE_GREEN,
		SWIZZLE_BLUE,
		SWIZZLE_ALPHA,
		SWIZZLE_ZERO,
		SWIZZLE_ONE,
	};

	// Must be identical to EyeVisibility enum definition in OpenXRCompositionLayerExtension.
	enum EyeVisibility {
		EYE_VISIBILITY_BOTH,
		EYE_VISIBILITY_LEFT,
		EYE_VISIBILITY_RIGHT,
	};

protected:
	RID composition_layer;

private:
	SubViewport *layer_viewport = nullptr;
	bool use_android_surface = false;
	Size2i android_surface_size = Size2i(1024, 1024);
	bool enable_hole_punch = false;
	bool alpha_blend = false;
	int sort_order = 1;
	bool protected_content = false;
	MeshInstance3D *fallback = nullptr;
	bool should_update_fallback_mesh = false;
	bool openxr_session_running = false;
	bool registered = false;
	Dictionary extension_property_values;

	Filter min_filter = FILTER_LINEAR;
	Filter mag_filter = FILTER_LINEAR;
	MipmapMode mipmap_mode = MIPMAP_MODE_LINEAR;
	Wrap horizontal_wrap = WRAP_CLAMP_TO_BORDER;
	Wrap vertical_wrap = WRAP_CLAMP_TO_BORDER;
	Swizzle red_swizzle = SWIZZLE_RED;
	Swizzle green_swizzle = SWIZZLE_GREEN;
	Swizzle blue_swizzle = SWIZZLE_BLUE;
	Swizzle alpha_swizzle = SWIZZLE_ALPHA;
	float max_anisotropy = 1.0;
	Color border_color = { 0.0, 0.0, 0.0, 0.0 };
	EyeVisibility eye_visibility = EYE_VISIBILITY_BOTH;

	bool _should_use_fallback_node();
	void _create_fallback_node();
	void _reset_fallback_material();
	void _remove_fallback_node();

	void _setup_composition_layer();
	void _clear_composition_layer();

	void _viewport_size_changed();

	XRCamera3D *_get_xrcamera3d_ancestor() const;

protected:
	OpenXRAPI *openxr_api = nullptr;
	OpenXRCompositionLayerExtension *composition_layer_extension = nullptr;

	static void register_members();

	void _notification(int in_what);
	void _get_property_list(List<PropertyInfo> *in_property_list) const;
	bool _get(const StringName &in_property, Variant &out_value_arg) const;
	bool _set(const StringName &in_property, const Variant &in_value);
	void _validate_property(PropertyInfo &in_property) const;

	virtual void _on_openxr_session_begun();
	virtual void _on_openxr_session_stopping();

	bool _should_register();

	virtual Ref<Mesh> _create_fallback_mesh() = 0;
	virtual XrStructureType _get_openxr_type() const = 0;

	void update_transform();
	void update_fallback_mesh();

	static Vector<OpenXRCompositionLayer *> composition_layer_nodes;
	bool is_viewport_in_use(SubViewport *in_viewport);

	OpenXRCompositionLayer();

public:
	void set_layer_viewport(SubViewport *in_viewport);
	SubViewport *get_layer_viewport() const;

	void set_use_android_surface(bool in_use_android_surface);
	bool get_use_android_surface() const;

	void set_android_surface_size(Size2i in_size_arg);
	Size2i get_android_surface_size() const;

	void set_enable_hole_punch(bool in_enable);
	bool get_enable_hole_punch() const;

	void set_sort_order(int in_order_arg);
	int get_sort_order() const;

	void set_alpha_blend(bool in_alpha_blend);
	bool get_alpha_blend() const;

	Ref<JavaObject> get_android_surface();
	bool is_natively_supported() const;

	void set_protected_content(bool in_protected_content);
	bool is_protected_content() const;

	void set_min_filter(Filter in_mode);
	Filter get_min_filter() const;

	void set_mag_filter(Filter in_mode);
	Filter get_mag_filter() const;

	void set_mipmap_mode(MipmapMode in_mode);
	MipmapMode get_mipmap_mode() const;

	void set_horizontal_wrap(Wrap in_mode);
	Wrap get_horizontal_wrap() const;

	void set_vertical_wrap(Wrap in_mode);
	Wrap get_vertical_wrap() const;

	void set_red_swizzle(Swizzle in_mode);
	Swizzle get_red_swizzle() const;

	void set_green_swizzle(Swizzle in_mode);
	Swizzle get_green_swizzle() const;

	void set_blue_swizzle(Swizzle in_mode);
	Swizzle get_blue_swizzle() const;

	void set_alpha_swizzle(Swizzle in_mode);
	Swizzle get_alpha_swizzle() const;

	void set_max_anisotropy(float in_value);
	float get_max_anisotropy() const;

	void set_border_color(const Color &in_color);
	Color get_border_color() const;

	void set_eye_visibility(EyeVisibility in_eye_visibility);
	EyeVisibility get_eye_visibility() const;

	virtual PackedStringArray get_configuration_warnings() const override;

	virtual Vector2 intersects_ray(const Vector3 &in_origin, const Vector3 &in_direction) const;

	~OpenXRCompositionLayer();
};

DECLARE_VARIANT_ENUM(OpenXRCompositionLayer::Filter)
DECLARE_VARIANT_ENUM(OpenXRCompositionLayer::MipmapMode)
DECLARE_VARIANT_ENUM(OpenXRCompositionLayer::Wrap)
DECLARE_VARIANT_ENUM(OpenXRCompositionLayer::Swizzle)
DECLARE_VARIANT_ENUM(OpenXRCompositionLayer::EyeVisibility)
