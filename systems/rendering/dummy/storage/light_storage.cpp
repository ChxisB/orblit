/**************************************************************************/
/*  light_storage.cpp                                                     */

#include "light_storage.h"

using namespace RendererDummy;

LightStorage *LightStorage::singleton = nullptr;

LightStorage *LightStorage::get_singleton() {
	return singleton;
}

LightStorage::LightStorage() {
	singleton = this;
}

LightStorage::~LightStorage() {
	singleton = nullptr;
}

bool LightStorage::free(RID in_rid) {
	if (owns_lightmap(in_rid)) {
		lightmap_free(in_rid);
		return true;
	} else if (owns_lightmap_instance(in_rid)) {
		lightmap_instance_free(in_rid);
		return true;
	}

	return false;
}

/* LIGHTMAP API */

RID LightStorage::lightmap_allocate() {
	return lightmap_owner.allocate_rid();
}

void LightStorage::lightmap_initialize(RID in_lightmap) {
	lightmap_owner.initialize_rid(in_lightmap, Lightmap());
}

void LightStorage::lightmap_free(RID in_rid) {
	lightmap_set_textures(in_rid, RID(), false);
	lightmap_owner.free(in_rid);
}

/* LIGHTMAP INSTANCE */

RID LightStorage::lightmap_instance_create(RID in_lightmap) {
	LightmapInstance li;
	li.lightmap = in_lightmap;
	return lightmap_instance_owner.make_rid(li);
}

void LightStorage::lightmap_instance_free(RID in_lightmap) {
	lightmap_instance_owner.free(in_lightmap);
}
