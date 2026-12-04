/**************************************************************************/
/*  mesh_library.h                                                        */

#pragma once

#include "core/containers/rb_map.h"
#include "core/io/resource.h"
#include "scene/property_list_helper.h"
#include "scene/resources/mesh.h"
#include "scene/resources/navigation_mesh.h"
#include "systems/rendering/rendering_system_enums.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/shape_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

class MeshLibrary : public Resource {
	ORBLIT_CLASS(MeshLibrary, Resource);
	RES_BASE_EXTENSION("meshlib");

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;
	bool init_property = false;

	bool _validate_index(int in_idx_arg);

public:
#ifndef PHYSICS_SPATIAL_DISABLED
	struct ShapeData {
		Ref<Shape3D> shape;
		Transform3D local_transform;
	};
#endif // PHYSICS_SPATIAL_DISABLED

	struct Item {
		String name;
		StringName category;
		Ref<Mesh> mesh;
		Transform3D mesh_transform;
		RenderingSystemEnums::ShadowCastingSetting mesh_cast_shadow = RenderingSystemEnums::SHADOW_CASTING_SETTING_ON;
#ifndef PHYSICS_SPATIAL_DISABLED
		Vector<ShapeData> shapes;
#endif // PHYSICS_SPATIAL_DISABLED
		Ref<Texture2D> preview;
		Ref<NavigationMesh> navigation_mesh;
		Transform3D navigation_mesh_transform;
		uint32_t navigation_layers = 1;
	};

// Version used by scripts.
#ifndef PHYSICS_SPATIAL_DISABLED
	void _set_item_shapes(int in_item, const Array &in_shapes);
	Array _get_item_shapes(int in_item) const;
#endif // PHYSICS_SPATIAL_DISABLED

private:
	RBMap<int, Item> item_map;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }

	virtual void reset_state() override;
	static void register_members();

public:
	void create_item(int in_item);
	void set_item_name(int in_item, const String &in_name_arg);
	void set_item_category(int in_item, const StringName &in_category);
	void set_item_mesh(int in_item, const Ref<Mesh> &in_mesh);
	void set_item_mesh_transform(int in_item, const Transform3D &in_transform);
	void set_item_mesh_cast_shadow(int in_item, RenderingSystemEnums::ShadowCastingSetting in_shadow_casting_setting);
#ifndef NAVIGATION_SPATIAL_DISABLED
	void set_item_navigation_mesh(int in_item, const Ref<NavigationMesh> &in_navigation_mesh);
	void set_item_navigation_mesh_transform(int in_item, const Transform3D &in_transform);
	void set_item_navigation_layers(int in_item, uint32_t in_navigation_layers);
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
	void set_item_shapes(int in_item, const Vector<ShapeData> &in_shapes);
#endif // PHYSICS_SPATIAL_DISABLED
	void set_item_preview(int in_item, const Ref<Texture2D> &in_preview);

	String get_item_name(int in_item) const;
	StringName get_item_category(int in_item) const;
	Ref<Mesh> get_item_mesh(int in_item) const;
	Transform3D get_item_mesh_transform(int in_item) const;
	RenderingSystemEnums::ShadowCastingSetting get_item_mesh_cast_shadow(int in_item) const;
	Ref<NavigationMesh> get_item_navigation_mesh(int in_item) const;
	Transform3D get_item_navigation_mesh_transform(int in_item) const;
	uint32_t get_item_navigation_layers(int in_item) const;
#ifndef PHYSICS_SPATIAL_DISABLED
	Vector<ShapeData> get_item_shapes(int in_item) const;
#endif // PHYSICS_SPATIAL_DISABLED
	Ref<Texture2D> get_item_preview(int in_item) const;

	void remove_item(int in_item);
	bool has_item(int in_item) const;

	void clear();

	int find_item_by_name(const String &in_name_arg) const;

	Vector<int> get_item_list() const;
	int get_item_count() const { return item_map.size(); }
	int get_last_unused_item_id() const;

	MeshLibrary();
};
