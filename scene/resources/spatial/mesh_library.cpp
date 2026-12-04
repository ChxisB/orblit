/**************************************************************************/
/*  mesh_library.cpp                                                      */

#include "mesh_library.h"

#include "core/object/class_registry.h"
#include "scene/resources/texture.h"
#include "systems/rendering/rendering_system.h" // IWYU pragma: keep // Needed to bind RenderingSystemEnums enums.

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/box_shape_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

bool MeshLibrary::_validate_index(int in_idx_arg) {
	if (unlikely(!item_map.has(in_idx_arg))) {
		if (!init_property) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Requested for nonexistent MeshLibrary item '%d'.", in_idx_arg));
		}
		create_item(in_idx_arg);
	}

	return true;
}

bool MeshLibrary::_set(const StringName &in_name_arg, const Variant &in_value) {
	init_property = true;
	if (property_helper.property_set_value(in_name_arg, in_value)) {
		return true;
	}
	init_property = false;

	return false;
}

bool MeshLibrary::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (property_helper.property_get_value(in_name_arg, out_ret)) {
		return true;
	}

	return false;
}

void MeshLibrary::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<int, Item> &E : item_map) {
		property_helper.add_properties_for_index(E.key, in_list_arg);
	}
}

void MeshLibrary::create_item(int in_item) {
	RETURN_IF(in_item < 0);
	RETURN_IF(item_map.has(in_item));
	item_map[in_item] = Item();
	emit_changed();
	notify_property_list_changed();
}

void MeshLibrary::set_item_name(int in_item, const String &in_name_arg) {
	if (_validate_index(in_item)) {
		item_map[in_item].name = in_name_arg;
		emit_changed();
	}
}

void MeshLibrary::set_item_category(int in_item, const StringName &in_category) {
	if (_validate_index(in_item)) {
		item_map[in_item].category = in_category;
		emit_changed();
	}
}

void MeshLibrary::set_item_mesh(int in_item, const Ref<Mesh> &in_mesh) {
	if (_validate_index(in_item)) {
		item_map[in_item].mesh = in_mesh;
		emit_changed();
	}
}

void MeshLibrary::set_item_mesh_transform(int in_item, const Transform3D &in_transform) {
	if (_validate_index(in_item)) {
		item_map[in_item].mesh_transform = in_transform;
		emit_changed();
	}
}

void MeshLibrary::set_item_mesh_cast_shadow(int in_item, RenderingSystemEnums::ShadowCastingSetting in_shadow_casting_setting) {
	if (_validate_index(in_item)) {
		item_map[in_item].mesh_cast_shadow = in_shadow_casting_setting;
		emit_changed();
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
void MeshLibrary::set_item_shapes(int in_item, const Vector<ShapeData> &in_shapes) {
	if (_validate_index(in_item)) {
		item_map[in_item].shapes = in_shapes;
		emit_changed();
		notify_property_list_changed();
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
void MeshLibrary::set_item_navigation_mesh(int in_item, const Ref<NavigationMesh> &in_navigation_mesh) {
	if (_validate_index(in_item)) {
		item_map[in_item].navigation_mesh = in_navigation_mesh;
		emit_changed();
	}
}

void MeshLibrary::set_item_navigation_mesh_transform(int in_item, const Transform3D &in_transform) {
	if (_validate_index(in_item)) {
		item_map[in_item].navigation_mesh_transform = in_transform;
		emit_changed();
	}
}

void MeshLibrary::set_item_navigation_layers(int in_item, uint32_t in_navigation_layers) {
	if (_validate_index(in_item)) {
		item_map[in_item].navigation_layers = in_navigation_layers;
		emit_changed();
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

void MeshLibrary::set_item_preview(int in_item, const Ref<Texture2D> &in_preview) {
	if (_validate_index(in_item)) {
		item_map[in_item].preview = in_preview;
		emit_changed();
	}
}

String MeshLibrary::get_item_name(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), "", "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].name;
}

StringName MeshLibrary::get_item_category(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), StringName(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].category;
}

Ref<Mesh> MeshLibrary::get_item_mesh(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Ref<Mesh>(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].mesh;
}

Transform3D MeshLibrary::get_item_mesh_transform(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Transform3D(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].mesh_transform;
}

RenderingSystemEnums::ShadowCastingSetting MeshLibrary::get_item_mesh_cast_shadow(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), RenderingSystemEnums::ShadowCastingSetting::SHADOW_CASTING_SETTING_ON, "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].mesh_cast_shadow;
}

#ifndef PHYSICS_SPATIAL_DISABLED
Vector<MeshLibrary::ShapeData> MeshLibrary::get_item_shapes(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Vector<ShapeData>(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].shapes;
}
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
Ref<NavigationMesh> MeshLibrary::get_item_navigation_mesh(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Ref<NavigationMesh>(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].navigation_mesh;
}

Transform3D MeshLibrary::get_item_navigation_mesh_transform(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Transform3D(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].navigation_mesh_transform;
}

uint32_t MeshLibrary::get_item_navigation_layers(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), 0, "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].navigation_layers;
}
#endif // NAVIGATION_SPATIAL_DISABLED

Ref<Texture2D> MeshLibrary::get_item_preview(int in_item) const {
	RETURN_VALUE_IF_MSG(!item_map.has(in_item), Ref<Texture2D>(), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	return item_map[in_item].preview;
}

bool MeshLibrary::has_item(int in_item) const {
	return item_map.has(in_item);
}

void MeshLibrary::remove_item(int in_item) {
	RETURN_IF_MSG(!item_map.has(in_item), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
	item_map.erase(in_item);
	notify_property_list_changed();
	emit_changed();
}

void MeshLibrary::clear() {
	item_map.clear();
	notify_property_list_changed();
	emit_changed();
}

Vector<int> MeshLibrary::get_item_list() const {
	Vector<int> ret;
	ret.resize(item_map.size());
	int idx = 0;
	for (const KeyValue<int, Item> &E : item_map) {
		ret.write[idx++] = E.key;
	}

	return ret;
}

int MeshLibrary::find_item_by_name(const String &in_name_arg) const {
	for (const KeyValue<int, Item> &E : item_map) {
		if (E.value.name == in_name_arg) {
			return E.key;
		}
	}
	return -1;
}

int MeshLibrary::get_last_unused_item_id() const {
	if (!item_map.size()) {
		return 0;
	} else {
		return item_map.back()->key() + 1;
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
void MeshLibrary::_set_item_shapes(int in_item, const Array &in_shapes) {
	Array arr_shapes = in_shapes;
	int size = in_shapes.size();
	if (size & 1) {
		RETURN_IF_MSG(!item_map.has(in_item), "Requested for nonexistent MeshLibrary item '" + itos(in_item) + "'.");
		int prev_size = item_map[in_item].shapes.size() * 2;

		if (prev_size < size) {
			// Check if last element is a shape.
			Ref<Shape3D> shape = arr_shapes[size - 1];
			if (shape.is_null()) {
				Ref<BoxShape3D> box_shape;
				box_shape.instantiate();
				arr_shapes[size - 1] = box_shape;
			}

			// Make sure the added element is a Transform3D.
			arr_shapes.push_back(Transform3D());
			size++;
		} else {
			size--;
			arr_shapes.resize(size);
		}
	}

	Vector<ShapeData> shapes;
	for (int i = 0; i < size; i += 2) {
		ShapeData sd;
		sd.shape = arr_shapes[i + 0];
		sd.local_transform = arr_shapes[i + 1];

		if (sd.shape.is_valid()) {
			shapes.push_back(sd);
		}
	}

	set_item_shapes(in_item, shapes);
}

Array MeshLibrary::_get_item_shapes(int in_item) const {
	Vector<ShapeData> shapes = get_item_shapes(in_item);
	Array ret;
	for (int i = 0; i < shapes.size(); i++) {
		ret.push_back(shapes[i].shape);
		ret.push_back(shapes[i].local_transform);
	}

	return ret;
}
#endif // PHYSICS_SPATIAL_DISABLED

void MeshLibrary::reset_state() {
	clear();
}

void MeshLibrary::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_item", "id"), &MeshLibrary::create_item);
	ClassRegistry::bind_method(D_METHOD("set_item_name", "id", "name"), &MeshLibrary::set_item_name);
	ClassRegistry::bind_method(D_METHOD("set_item_category", "id", "category"), &MeshLibrary::set_item_category);
	ClassRegistry::bind_method(D_METHOD("set_item_mesh", "id", "mesh"), &MeshLibrary::set_item_mesh);
	ClassRegistry::bind_method(D_METHOD("set_item_mesh_transform", "id", "mesh_transform"), &MeshLibrary::set_item_mesh_transform);
	ClassRegistry::bind_method(D_METHOD("set_item_mesh_cast_shadow", "id", "shadow_casting_setting"), &MeshLibrary::set_item_mesh_cast_shadow);

#ifndef NAVIGATION_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_item_navigation_mesh", "id", "navigation_mesh"), &MeshLibrary::set_item_navigation_mesh);
	ClassRegistry::bind_method(D_METHOD("set_item_navigation_mesh_transform", "id", "navigation_mesh"), &MeshLibrary::set_item_navigation_mesh_transform);
	ClassRegistry::bind_method(D_METHOD("set_item_navigation_layers", "id", "navigation_layers"), &MeshLibrary::set_item_navigation_layers);
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_item_shapes", "id", "shapes"), &MeshLibrary::_set_item_shapes);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_item_preview", "id", "texture"), &MeshLibrary::set_item_preview);
	ClassRegistry::bind_method(D_METHOD("get_item_name", "id"), &MeshLibrary::get_item_name);
	ClassRegistry::bind_method(D_METHOD("get_item_category", "id"), &MeshLibrary::get_item_category);
	ClassRegistry::bind_method(D_METHOD("get_item_mesh", "id"), &MeshLibrary::get_item_mesh);
	ClassRegistry::bind_method(D_METHOD("get_item_mesh_transform", "id"), &MeshLibrary::get_item_mesh_transform);
	ClassRegistry::bind_method(D_METHOD("get_item_mesh_cast_shadow", "id"), &MeshLibrary::get_item_mesh_cast_shadow);

#ifndef NAVIGATION_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("get_item_navigation_mesh", "id"), &MeshLibrary::get_item_navigation_mesh);
	ClassRegistry::bind_method(D_METHOD("get_item_navigation_mesh_transform", "id"), &MeshLibrary::get_item_navigation_mesh_transform);
	ClassRegistry::bind_method(D_METHOD("get_item_navigation_layers", "id"), &MeshLibrary::get_item_navigation_layers);
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("get_item_shapes", "id"), &MeshLibrary::_get_item_shapes);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("get_item_preview", "id"), &MeshLibrary::get_item_preview);
	ClassRegistry::bind_method(D_METHOD("remove_item", "id"), &MeshLibrary::remove_item);
	ClassRegistry::bind_method(D_METHOD("find_item_by_name", "name"), &MeshLibrary::find_item_by_name);

	ClassRegistry::bind_method(D_METHOD("clear"), &MeshLibrary::clear);
	ClassRegistry::bind_method(D_METHOD("get_item_list"), &MeshLibrary::get_item_list);
	ClassRegistry::bind_method(D_METHOD("get_item_count"), &MeshLibrary::get_item_count);
	ClassRegistry::bind_method(D_METHOD("get_last_unused_item_id"), &MeshLibrary::get_last_unused_item_id);

	Item defaults;

	base_property_helper.set_prefix("item/");
	base_property_helper.set_array_length_getter(&MeshLibrary::get_item_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, PNAME("name"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), defaults.name, &MeshLibrary::set_item_name, &MeshLibrary::get_item_name);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, PNAME("category"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), defaults.category, &MeshLibrary::set_item_category, &MeshLibrary::get_item_category);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, PNAME("mesh"), PROPERTY_HINT_RESOURCE_TYPE, Mesh::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), defaults.mesh, &MeshLibrary::set_item_mesh, &MeshLibrary::get_item_mesh);
	base_property_helper.register_property(PropertyInfo(Variant::TRANSFORM3D, PNAME("mesh_transform"), PROPERTY_HINT_NONE, "suffix:m", PROPERTY_USAGE_NO_EDITOR), defaults.mesh_transform, &MeshLibrary::set_item_mesh_transform, &MeshLibrary::get_item_mesh_transform);
	base_property_helper.register_property(PropertyInfo(Variant::INT, PNAME("mesh_cast_shadow"), PROPERTY_HINT_ENUM, "Off,On,Double-Sided,Shadows Only", PROPERTY_USAGE_NO_EDITOR), defaults.mesh_cast_shadow, &MeshLibrary::set_item_mesh_cast_shadow, &MeshLibrary::get_item_mesh_cast_shadow);

#ifndef PHYSICS_SPATIAL_DISABLED
	base_property_helper.register_property(PropertyInfo(Variant::ARRAY, PNAME("shapes"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), Array(), &MeshLibrary::_set_item_shapes, &MeshLibrary::_get_item_shapes);
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, PNAME("navigation_mesh"), PROPERTY_HINT_RESOURCE_TYPE, NavigationMesh::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), defaults.navigation_mesh, &MeshLibrary::set_item_navigation_mesh, &MeshLibrary::get_item_navigation_mesh);
	base_property_helper.register_property(PropertyInfo(Variant::TRANSFORM3D, PNAME("navigation_mesh_transform"), PROPERTY_HINT_NONE, "suffix:m", PROPERTY_USAGE_NO_EDITOR), defaults.navigation_mesh_transform, &MeshLibrary::set_item_mesh_transform, &MeshLibrary::get_item_mesh_transform);
	base_property_helper.register_property(PropertyInfo(Variant::INT, PNAME("navigation_layers"), PROPERTY_HINT_LAYERS_3D_NAVIGATION, "", PROPERTY_USAGE_NO_EDITOR), defaults.navigation_layers, &MeshLibrary::set_item_navigation_layers, &MeshLibrary::get_item_navigation_layers);
#endif // NAVIGATION_SPATIAL_DISABLED

	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, PNAME("preview"), PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), defaults.preview, &MeshLibrary::set_item_preview, &MeshLibrary::get_item_preview);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

MeshLibrary::MeshLibrary() {
	property_helper.setup_for_instance(base_property_helper, this);
	property_helper.enable_out_of_bounds_assign();
}
