/**************************************************************************/
/*  importer_mesh_instance_spatial.cpp                                         */

#include "importer_mesh_instance_spatial.h"

#include "core/object/class_registry.h"
#include "scene/resources/spatial/importer_mesh.h"

void ImporterMeshInstance3D::set_mesh(const Ref<ImporterMesh> &in_mesh) {
	mesh = in_mesh;
}
Ref<ImporterMesh> ImporterMeshInstance3D::get_mesh() const {
	return mesh;
}

void ImporterMeshInstance3D::set_skin(const Ref<Skin> &in_skin) {
	skin = in_skin;
}
Ref<Skin> ImporterMeshInstance3D::get_skin() const {
	return skin;
}

void ImporterMeshInstance3D::set_surface_material(int in_idx_arg, const Ref<Material> &in_material) {
	RETURN_IF(in_idx_arg < 0);
	if (in_idx_arg >= surface_materials.size()) {
		surface_materials.resize(in_idx_arg + 1);
	}

	surface_materials.write[in_idx_arg] = in_material;
}
Ref<Material> ImporterMeshInstance3D::get_surface_material(int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Ref<Material>());
	if (in_idx_arg >= surface_materials.size()) {
		return Ref<Material>();
	}
	return surface_materials[in_idx_arg];
}

void ImporterMeshInstance3D::set_skeleton_path(const EntityPath &in_path) {
	skeleton_path = in_path;
}
EntityPath ImporterMeshInstance3D::get_skeleton_path() const {
	return skeleton_path;
}

uint32_t ImporterMeshInstance3D::get_layer_mask() const {
	return layer_mask;
}

void ImporterMeshInstance3D::set_layer_mask(const uint32_t in_layer_mask) {
	layer_mask = in_layer_mask;
}

void ImporterMeshInstance3D::set_cast_shadows_setting(GeometryInstance3D::ShadowCastingSetting in_shadow_casting_setting) {
	shadow_casting_setting = in_shadow_casting_setting;
}

GeometryInstance3D::ShadowCastingSetting ImporterMeshInstance3D::get_cast_shadows_setting() const {
	return shadow_casting_setting;
}

void ImporterMeshInstance3D::set_visibility_range_begin(float in_dist) {
	visibility_range_begin = in_dist;
	update_configuration_warnings();
}

float ImporterMeshInstance3D::get_visibility_range_begin() const {
	return visibility_range_begin;
}

void ImporterMeshInstance3D::set_visibility_range_end(float in_dist) {
	visibility_range_end = in_dist;
	update_configuration_warnings();
}

float ImporterMeshInstance3D::get_visibility_range_end() const {
	return visibility_range_end;
}

void ImporterMeshInstance3D::set_visibility_range_begin_margin(float in_dist) {
	visibility_range_begin_margin = in_dist;
	update_configuration_warnings();
}

float ImporterMeshInstance3D::get_visibility_range_begin_margin() const {
	return visibility_range_begin_margin;
}

void ImporterMeshInstance3D::set_visibility_range_end_margin(float in_dist) {
	visibility_range_end_margin = in_dist;
	update_configuration_warnings();
}

float ImporterMeshInstance3D::get_visibility_range_end_margin() const {
	return visibility_range_end_margin;
}

void ImporterMeshInstance3D::set_visibility_range_fade_mode(GeometryInstance3D::VisibilityRangeFadeMode in_mode) {
	visibility_range_fade_mode = in_mode;
	update_configuration_warnings();
}

GeometryInstance3D::VisibilityRangeFadeMode ImporterMeshInstance3D::get_visibility_range_fade_mode() const {
	return visibility_range_fade_mode;
}

void ImporterMeshInstance3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &ImporterMeshInstance3D::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &ImporterMeshInstance3D::get_mesh);

	ClassRegistry::bind_method(D_METHOD("set_skin", "skin"), &ImporterMeshInstance3D::set_skin);
	ClassRegistry::bind_method(D_METHOD("get_skin"), &ImporterMeshInstance3D::get_skin);

	ClassRegistry::bind_method(D_METHOD("set_skeleton_path", "skeleton_path"), &ImporterMeshInstance3D::set_skeleton_path);
	ClassRegistry::bind_method(D_METHOD("get_skeleton_path"), &ImporterMeshInstance3D::get_skeleton_path);

	ClassRegistry::bind_method(D_METHOD("set_layer_mask", "layer_mask"), &ImporterMeshInstance3D::set_layer_mask);
	ClassRegistry::bind_method(D_METHOD("get_layer_mask"), &ImporterMeshInstance3D::get_layer_mask);

	ClassRegistry::bind_method(D_METHOD("set_cast_shadows_setting", "shadow_casting_setting"), &ImporterMeshInstance3D::set_cast_shadows_setting);
	ClassRegistry::bind_method(D_METHOD("get_cast_shadows_setting"), &ImporterMeshInstance3D::get_cast_shadows_setting);

	ClassRegistry::bind_method(D_METHOD("set_visibility_range_end_margin", "distance"), &ImporterMeshInstance3D::set_visibility_range_end_margin);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range_end_margin"), &ImporterMeshInstance3D::get_visibility_range_end_margin);

	ClassRegistry::bind_method(D_METHOD("set_visibility_range_end", "distance"), &ImporterMeshInstance3D::set_visibility_range_end);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range_end"), &ImporterMeshInstance3D::get_visibility_range_end);

	ClassRegistry::bind_method(D_METHOD("set_visibility_range_begin_margin", "distance"), &ImporterMeshInstance3D::set_visibility_range_begin_margin);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range_begin_margin"), &ImporterMeshInstance3D::get_visibility_range_begin_margin);

	ClassRegistry::bind_method(D_METHOD("set_visibility_range_begin", "distance"), &ImporterMeshInstance3D::set_visibility_range_begin);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range_begin"), &ImporterMeshInstance3D::get_visibility_range_begin);

	ClassRegistry::bind_method(D_METHOD("set_visibility_range_fade_mode", "mode"), &ImporterMeshInstance3D::set_visibility_range_fade_mode);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range_fade_mode"), &ImporterMeshInstance3D::get_visibility_range_fade_mode);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, ImporterMesh::get_static_class_name()), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "skin", PROPERTY_HINT_RESOURCE_TYPE, Skin::get_static_class_name()), "set_skin", "get_skin");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "skeleton_path", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Skeleton"), "set_skeleton_path", "get_skeleton_path");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_layer_mask", "get_layer_mask");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "cast_shadow", PROPERTY_HINT_ENUM, "Off,On,Double-Sided,Shadows Only"), "set_cast_shadows_setting", "get_cast_shadows_setting");

	ADD_GROUP("Visibility Range", "visibility_range_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visibility_range_begin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), "set_visibility_range_begin", "get_visibility_range_begin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visibility_range_begin_margin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), "set_visibility_range_begin_margin", "get_visibility_range_begin_margin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visibility_range_end", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), "set_visibility_range_end", "get_visibility_range_end");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visibility_range_end_margin", PROPERTY_HINT_RANGE, "0.0,4096.0,0.01,or_greater,suffix:m"), "set_visibility_range_end_margin", "get_visibility_range_end_margin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visibility_range_fade_mode", PROPERTY_HINT_ENUM, "Disabled,Self,Dependencies"), "set_visibility_range_fade_mode", "get_visibility_range_fade_mode");
}
