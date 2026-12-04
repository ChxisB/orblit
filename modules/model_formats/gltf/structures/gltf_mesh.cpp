/**************************************************************************/
/*  gltf_mesh.cpp                                                         */

#include "gltf_mesh.h"

#include "core/object/class_registry.h"
#include "scene/resources/spatial/importer_mesh.h"

void GLTFMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_original_name"), &GLTFMesh::get_original_name);
	ClassRegistry::bind_method(D_METHOD("set_original_name", "original_name"), &GLTFMesh::set_original_name);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &GLTFMesh::get_mesh);
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &GLTFMesh::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_blend_weights"), &GLTFMesh::get_blend_weights);
	ClassRegistry::bind_method(D_METHOD("set_blend_weights", "blend_weights"), &GLTFMesh::set_blend_weights);
	ClassRegistry::bind_method(D_METHOD("get_instance_materials"), &GLTFMesh::get_instance_materials);
	ClassRegistry::bind_method(D_METHOD("set_instance_materials", "instance_materials"), &GLTFMesh::set_instance_materials);
	ClassRegistry::bind_method(D_METHOD("get_additional_data", "extension_name"), &GLTFMesh::get_additional_data);
	ClassRegistry::bind_method(D_METHOD("set_additional_data", "extension_name", "additional_data"), &GLTFMesh::set_additional_data);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "original_name"), "set_original_name", "get_original_name");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh"), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "blend_weights"), "set_blend_weights", "get_blend_weights"); // Vector<float>
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "instance_materials"), "set_instance_materials", "get_instance_materials");
}

String GLTFMesh::get_original_name() {
	return original_name;
}

void GLTFMesh::set_original_name(const String &in_name_arg) {
	original_name = in_name_arg;
}

Ref<ImporterMesh> GLTFMesh::get_mesh() {
	return mesh;
}

void GLTFMesh::set_mesh(const Ref<ImporterMesh> &in_mesh) {
	mesh = in_mesh;
}

TypedArray<Material> GLTFMesh::get_instance_materials() {
	return TypedArray<Material>(instance_materials);
}

void GLTFMesh::set_instance_materials(const TypedArray<Material> &in_instance_materials) {
	instance_materials = TypedArray<Material>(in_instance_materials);
}

Vector<float> GLTFMesh::get_blend_weights() {
	return Vector<float>(blend_weights);
}

void GLTFMesh::set_blend_weights(const Vector<float> &in_blend_weights) {
	blend_weights = Vector<float>(in_blend_weights);
}

Variant GLTFMesh::get_additional_data(const StringName &in_extension_name) {
	return additional_data.get(in_extension_name, Variant());
}

void GLTFMesh::set_additional_data(const StringName &in_extension_name, Variant in_additional_data) {
	additional_data[in_extension_name] = in_additional_data;
}
