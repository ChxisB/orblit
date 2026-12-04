/**************************************************************************/
/*  renderer_fog.h                                                        */

#pragma once

#include "systems/rendering/rendering_system_enums.h"

class RID;
struct AABB;
struct Vector3;

class RendererFog {
public:
	virtual ~RendererFog() {}

	/* FOG VOLUMES */

	virtual RID fog_volume_allocate() = 0;
	virtual void fog_volume_initialize(RID in_rid) = 0;
	virtual void fog_volume_free(RID in_rid) = 0;

	virtual void fog_volume_set_shape(RID in_fog_volume, RenderingSystemEnums::FogVolumeShape in_shape) = 0;
	virtual void fog_volume_set_size(RID in_fog_volume, const Vector3 &in_size_arg) = 0;
	virtual void fog_volume_set_material(RID in_fog_volume, RID in_material) = 0;
	virtual AABB fog_volume_get_aabb(RID in_fog_volume) const = 0;
	virtual RenderingSystemEnums::FogVolumeShape fog_volume_get_shape(RID in_fog_volume) const = 0;
};
