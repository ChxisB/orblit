/**************************************************************************/
/*  fog.cpp                                                               */

#include "fog.h"

#ifdef GLES3_ENABLED

#include "core/containers/rid.h"
#include "core/math/aabb.h"

using namespace GLES3;

/* FOG */

RID Fog::fog_volume_allocate() {
	return RID();
}

void Fog::fog_volume_initialize(RID in_rid) {
}

void Fog::fog_volume_free(RID in_rid) {
}

void Fog::fog_volume_set_shape(RID in_fog_volume, RenderingSystemEnums::FogVolumeShape in_shape) {
}

void Fog::fog_volume_set_size(RID in_fog_volume, const Vector3 &in_size_arg) {
}

void Fog::fog_volume_set_material(RID in_fog_volume, RID in_material) {
}

AABB Fog::fog_volume_get_aabb(RID in_fog_volume) const {
	return AABB();
}

RenderingSystemEnums::FogVolumeShape Fog::fog_volume_get_shape(RID in_fog_volume) const {
	return RenderingSystemEnums::FOG_VOLUME_SHAPE_BOX;
}

#endif // GLES3_ENABLED
