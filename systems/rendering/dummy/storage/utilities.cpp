/**************************************************************************/
/*  utilities.cpp                                                         */

#include "utilities.h"

#include "systems/rendering/dummy/storage/light_storage.h"
#include "systems/rendering/dummy/storage/material_storage.h"
#include "systems/rendering/dummy/storage/mesh_storage.h"
#include "systems/rendering/dummy/storage/texture_storage.h"

using namespace RendererDummy;

Utilities *Utilities::singleton = nullptr;

RenderingSystemEnums::InstanceType Utilities::get_base_type(RID in_rid) const {
	if (RendererDummy::MeshStorage::get_singleton()->owns_mesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MESH;
	} else if (RendererDummy::MeshStorage::get_singleton()->owns_multimesh(in_rid)) {
		return RenderingSystemEnums::INSTANCE_MULTIMESH;
	} else if (RendererDummy::LightStorage::get_singleton()->owns_lightmap(in_rid)) {
		return RenderingSystemEnums::INSTANCE_LIGHTMAP;
	}
	return RenderingSystemEnums::INSTANCE_NONE;
}

bool Utilities::free(RID in_rid) {
	if (RendererDummy::LightStorage::get_singleton()->free(in_rid)) {
		return true;
	} else if (RendererDummy::TextureStorage::get_singleton()->owns_texture(in_rid)) {
		RendererDummy::TextureStorage::get_singleton()->texture_free(in_rid);
		return true;
	} else if (RendererDummy::MeshStorage::get_singleton()->owns_mesh(in_rid)) {
		RendererDummy::MeshStorage::get_singleton()->mesh_free(in_rid);
		return true;
	} else if (RendererDummy::MeshStorage::get_singleton()->owns_multimesh(in_rid)) {
		RendererDummy::MeshStorage::get_singleton()->multimesh_free(in_rid);
		return true;
	} else if (RendererDummy::MaterialStorage::get_singleton()->owns_shader(in_rid)) {
		RendererDummy::MaterialStorage::get_singleton()->shader_free(in_rid);
		return true;
	} else if (RendererDummy::MaterialStorage::get_singleton()->owns_material(in_rid)) {
		RendererDummy::MaterialStorage::get_singleton()->material_free(in_rid);
		return true;
	}
	return false;
}

void Utilities::base_update_dependency(RID in_base, DependencyTracker *in_instance) {
	if (RendererDummy::MeshStorage::get_singleton()->owns_mesh(in_base)) {
		DummyMesh *mesh = RendererDummy::MeshStorage::get_singleton()->get_mesh(in_base);
		in_instance->update_dependency(&mesh->dependency);
	}
}

Utilities::Utilities() {
	singleton = this;
}

Utilities::~Utilities() {
	singleton = nullptr;
}
