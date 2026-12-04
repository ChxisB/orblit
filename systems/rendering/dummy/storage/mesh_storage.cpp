/**************************************************************************/
/*  mesh_storage.cpp                                                      */

#include "mesh_storage.h"

using namespace RendererDummy;

MeshStorage *MeshStorage::singleton = nullptr;

MeshStorage::MeshStorage() {
	singleton = this;
}

MeshStorage::~MeshStorage() {
	singleton = nullptr;
}

RID MeshStorage::mesh_allocate() {
	return mesh_owner.allocate_rid();
}

void MeshStorage::mesh_initialize(RID in_rid) {
	mesh_owner.initialize_rid(in_rid, DummyMesh());
}

void MeshStorage::mesh_free(RID in_rid) {
	DummyMesh *mesh = mesh_owner.get_or_null(in_rid);
	RETURN_IF_NULL(mesh);
	mesh->dependency.deleted_notify(in_rid);
	mesh_owner.free(in_rid);
}

void MeshStorage::mesh_surface_remove(RID in_mesh, int in_surface) {
	DummyMesh *m = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(m);
	m->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_MESH);
	m->surfaces.remove_at(in_surface);
}

void MeshStorage::mesh_clear(RID in_mesh) {
	DummyMesh *m = mesh_owner.get_or_null(in_mesh);
	RETURN_IF_NULL(m);

	m->surfaces.clear();
}

RID MeshStorage::_multimesh_allocate() {
	return multimesh_owner.allocate_rid();
}

void MeshStorage::_multimesh_initialize(RID in_rid) {
	multimesh_owner.initialize_rid(in_rid, DummyMultiMesh());
}

void MeshStorage::_multimesh_free(RID in_rid) {
	DummyMultiMesh *multimesh = multimesh_owner.get_or_null(in_rid);
	RETURN_IF_NULL(multimesh);

	multimesh_owner.free(in_rid);
}

void MeshStorage::_multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) {
	DummyMultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_IF_NULL(multimesh);
	multimesh->buffer.resize(in_buffer_arg.size());
	float *cache_data = multimesh->buffer.ptrw();
	memcpy(cache_data, in_buffer_arg.ptr(), in_buffer_arg.size() * sizeof(float));
}

Vector<float> MeshStorage::_multimesh_get_buffer(RID in_multimesh) const {
	DummyMultiMesh *multimesh = multimesh_owner.get_or_null(in_multimesh);
	RETURN_VALUE_IF_NULL(multimesh, Vector<float>());

	return multimesh->buffer;
}
