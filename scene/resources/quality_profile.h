/**************************************************************************/
/*  quality_profile.h                                                     */
/**************************************************************************/

#pragma once

#include "core/io/resource.h"
#include "systems/rendering/rendering_device_enums.h"

class Viewport;

// Every rendering cost a game can turn down for a weaker machine.
class QualityProfile final : public Resource {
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
		TARGET_FPS,
		MIN_RENDER_SCALE,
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
		CLOUD_QUALITY,
		SETTING_MAX,
	};

	// What a machine reports about itself, for picking a tier.
	struct Machine {
		bool web = false;
		bool mobile = false;
		RenderingDeviceEnums::DeviceType device_type = RenderingDeviceEnums::DEVICE_TYPE_OTHER;
		String adapter_name;
		uint64_t memory_bytes = 0;
	};

private:
	Variant values[SETTING_MAX];

	void _apply_to_viewport(Viewport *out_viewport) const;
	void _apply_to_renderer() const;

protected:
	static void register_members();

public:
	[[nodiscard]] static Tier pick_tier(const Machine &in_machine);
	[[nodiscard]] static Tier detect_tier();
	[[nodiscard]] static Ref<QualityProfile> for_tier(Tier in_tier);
	// The "rendering/quality/tier" value: off, automatic, then each tier.
	[[nodiscard]] static Ref<QualityProfile> from_project_setting(int in_value);

	void set_value(Setting in_setting, const Variant &in_value);
	[[nodiscard]] Variant get_value(Setting in_setting) const;

	// Sets the 3D settings of the viewport and the renderer-wide ones.
	void apply(Viewport *out_viewport) const;

	QualityProfile();
};

DECLARE_VARIANT_ENUM(QualityProfile::Tier);
DECLARE_VARIANT_ENUM(QualityProfile::Setting);
