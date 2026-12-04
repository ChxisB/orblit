/**************************************************************************/
/*  fog.h                                                                 */

#pragma once

#include "core/containers/rid.h"
#include "core/math/aabb.h"
#include "systems/rendering/environment/renderer_fog.h"

namespace RendererDummy {

class Fog : public RendererFog {
public:
	/* FOG VOLUMES */

	virtual RID fog_volume_allocate() override { return RID(); }
	virtual void fog_volume_initialize(RID in_rid) override {}
	virtual void fog_volume_free(RID in_rid) override {}

	virtual void fog_volume_set_shape(RID in_fog_volume, RenderingSystemEnums::FogVolumeShape in_shape) override {}
	virtual void fog_volume_set_size(RID in_fog_volume, const Vector3 &in_size_arg) override {}
	virtual void fog_volume_set_material(RID in_fog_volume, RID in_material) override {}
	virtual AABB fog_volume_get_aabb(RID in_fog_volume) const override { return AABB(); }
	virtual RenderingSystemEnums::FogVolumeShape fog_volume_get_shape(RID in_fog_volume) const override { return RenderingSystemEnums::FOG_VOLUME_SHAPE_BOX; }
};

} // namespace RendererDummy
