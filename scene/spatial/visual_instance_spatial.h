/**************************************************************************/
/*  visual_instance_spatial.h                                                  */

#pragma once

#include "scene/spatial/entity_spatial.h"
#include "systems/rendering/rendering_system_enums.h"

class Material;
class TriangleMesh;

class VisualInstance3D : public Entity3D {
	ORBLIT_CLASS(VisualInstance3D, Entity3D);

	RID base;
	RID instance;
	uint32_t layers = 1;
	float sorting_offset = 0.0;
	bool sorting_use_aabb_center = true;

protected:
	void _update_visibility();

	void set_instance_use_identity_transform(bool in_enable);
	virtual void fti_update_systems_xform() override;

	void _notification(int in_what);
	static void register_members();

	ORBLIT_VIRTUAL0RC(AABB, _get_aabb)
public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::VISUAL_INSTANCE_3D;

	enum GetFacesFlags {
		FACES_SOLID = 1, // solid geometry
		FACES_ENCLOSING = 2,
		FACES_DYNAMIC = 4 // dynamic object geometry

	};

	RID get_instance() const;
	virtual AABB get_aabb() const;

	void set_base(const RID &in_base);
	RID get_base() const;

	void set_layer_mask(uint32_t in_mask_arg);
	uint32_t get_layer_mask() const;

	void set_layer_mask_value(int in_layer_number, bool in_enable);
	bool get_layer_mask_value(int in_layer_number) const;

	void set_sorting_offset(float in_offset_arg);
	float get_sorting_offset() const;

	void set_sorting_use_aabb_center(bool in_enabled);
	bool is_sorting_use_aabb_center() const;

	VisualInstance3D();
	~VisualInstance3D();
};

class GeometryInstance3D : public VisualInstance3D {
	ORBLIT_CLASS(GeometryInstance3D, VisualInstance3D);

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::GEOMETRY_INSTANCE_3D;

	enum ShadowCastingSetting {
		SHADOW_CASTING_SETTING_OFF = RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF,
		SHADOW_CASTING_SETTING_ON = RenderingSystemEnums::SHADOW_CASTING_SETTING_ON,
		SHADOW_CASTING_SETTING_DOUBLE_SIDED = RenderingSystemEnums::SHADOW_CASTING_SETTING_DOUBLE_SIDED,
		SHADOW_CASTING_SETTING_SHADOWS_ONLY = RenderingSystemEnums::SHADOW_CASTING_SETTING_SHADOWS_ONLY,
	};

	enum GIMode {
		GI_MODE_DISABLED,
		GI_MODE_STATIC,
		GI_MODE_DYNAMIC
	};

	enum VisibilityRangeFadeMode {
		VISIBILITY_RANGE_FADE_DISABLED = RenderingSystemEnums::VISIBILITY_RANGE_FADE_DISABLED,
		VISIBILITY_RANGE_FADE_SELF = RenderingSystemEnums::VISIBILITY_RANGE_FADE_SELF,
		VISIBILITY_RANGE_FADE_DEPENDENCIES = RenderingSystemEnums::VISIBILITY_RANGE_FADE_DEPENDENCIES,
	};

private:
	ShadowCastingSetting shadow_casting_setting = SHADOW_CASTING_SETTING_ON;
	Ref<Material> material_override;
	Ref<Material> material_overlay;

	float visibility_range_begin = 0.0;
	float visibility_range_end = 0.0;
	float visibility_range_begin_margin = 0.0;
	float visibility_range_end_margin = 0.0;
	VisibilityRangeFadeMode visibility_range_fade_mode = VISIBILITY_RANGE_FADE_DISABLED;

	float transparency = 0.0f;

	float lod_bias = 1.0;

	mutable HashMap<StringName, Variant> instance_shader_parameters;
	mutable HashMap<StringName, StringName> instance_shader_parameter_property_remap;

	float extra_cull_margin = 0.0;
	AABB custom_aabb;
	float lightmap_texel_scale = 1.0f;
	GIMode gi_mode = GI_MODE_STATIC;
	bool ignore_occlusion_culling = false;

	const StringName *_instance_uniform_get_remap(const StringName &in_name_arg) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const;
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;
	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();

public:
	void set_cast_shadows_setting(ShadowCastingSetting in_shadow_casting_setting);
	ShadowCastingSetting get_cast_shadows_setting() const;

	void set_transparency(float in_transparency);
	float get_transparency() const;

	void set_visibility_range_begin(float in_dist);
	float get_visibility_range_begin() const;

	void set_visibility_range_end(float in_dist);
	float get_visibility_range_end() const;

	void set_visibility_range_begin_margin(float in_dist);
	float get_visibility_range_begin_margin() const;

	void set_visibility_range_end_margin(float in_dist);
	float get_visibility_range_end_margin() const;

	void set_visibility_range_fade_mode(VisibilityRangeFadeMode in_mode);
	VisibilityRangeFadeMode get_visibility_range_fade_mode() const;

	void set_material_override(const Ref<Material> &in_material);
	Ref<Material> get_material_override() const;

	void set_material_overlay(const Ref<Material> &in_material);
	Ref<Material> get_material_overlay() const;

	void set_extra_cull_margin(float in_margin);
	float get_extra_cull_margin() const;

	void set_lod_bias(float in_bias);
	float get_lod_bias() const;

	void set_gi_mode(GIMode in_mode);
	GIMode get_gi_mode() const;

	void set_lightmap_texel_scale(float in_scale);
	float get_lightmap_texel_scale() const;

	void set_instance_shader_parameter(const StringName &in_name_arg, const Variant &in_value);
	Variant get_instance_shader_parameter(const StringName &in_name_arg) const;

	void set_custom_aabb(AABB in_aabb_arg);
	AABB get_custom_aabb() const;

	void set_ignore_occlusion_culling(bool in_enabled);
	bool is_ignoring_occlusion_culling();

	virtual Ref<TriangleMesh> generate_triangle_mesh() const;

	PackedStringArray get_configuration_warnings() const override;
	GeometryInstance3D();
	virtual ~GeometryInstance3D();
};

DECLARE_VARIANT_ENUM(GeometryInstance3D::ShadowCastingSetting);
DECLARE_VARIANT_ENUM(GeometryInstance3D::GIMode);
DECLARE_VARIANT_ENUM(GeometryInstance3D::VisibilityRangeFadeMode);
