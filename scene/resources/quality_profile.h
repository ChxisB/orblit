/**************************************************************************/
/*  quality_profile.h                                                     */
/**************************************************************************/

#pragma once

#include "core/io/resource.h"

class Viewport;

// Every rendering cost a game can turn down for a weaker machine.
class QualityProfile : public Resource {
	ORBLIT_CLASS(QualityProfile, Resource);

public:
	enum Tier {
		TIER_POTATO,
		TIER_LOW,
		TIER_MEDIUM,
		TIER_HIGH,
		TIER_ULTRA,
		TIER_MAX,
	};

	enum Setting {
		RENDER_SCALE,
		UPSCALER,
		MSAA_3D,
		SCREEN_SPACE_AA,
		MESH_LOD_PIXELS,
		ANISOTROPY,
		SHADOW_ATLAS_SIZE,
		SUN_SHADOW_SIZE,
		SHADOW_FILTER,
		SSAO_QUALITY,
		SSIL_QUALITY,
		SSR_HALF_SIZE,
		SDFGI_RAYS,
		VOXEL_GI_QUALITY,
		FOG_VOLUME_SIZE,
		FOG_VOLUME_DEPTH,
		FOG_FILTER,
		SSS_QUALITY,
		DOF_QUALITY,
		GLOW_BICUBIC,
		LIGHTMAP_BICUBIC,
		SETTING_MAX,
	};

private:
	Variant values[SETTING_MAX];

	void _apply_to_viewport(Viewport *out_viewport) const;
	void _apply_to_renderer() const;

protected:
	static void register_members();

public:
	static Ref<QualityProfile> for_tier(Tier in_tier);

	void set_value(Setting in_setting, const Variant &in_value);
	Variant get_value(Setting in_setting) const;

	// Sets the 3D settings of the viewport and the renderer-wide ones.
	void apply(Viewport *out_viewport) const;

	QualityProfile();
};

DECLARE_VARIANT_ENUM(QualityProfile::Tier);
DECLARE_VARIANT_ENUM(QualityProfile::Setting);
