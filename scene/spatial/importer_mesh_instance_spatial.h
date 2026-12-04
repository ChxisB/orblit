/**************************************************************************/
/*  importer_mesh_instance_spatial.h                                           */

#pragma once

#include "scene/resources/spatial/skin.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"

class ImporterMesh;

class ImporterMeshInstance3D : public Entity3D {
	ORBLIT_CLASS(ImporterMeshInstance3D, Entity3D)

	Ref<ImporterMesh> mesh;
	Ref<Skin> skin;
	EntityPath skeleton_path;
	Vector<Ref<Material>> surface_materials;
	uint32_t layer_mask = 1;
	GeometryInstance3D::ShadowCastingSetting shadow_casting_setting = GeometryInstance3D::SHADOW_CASTING_SETTING_ON;
	float visibility_range_begin = 0.0;
	float visibility_range_end = 0.0;
	float visibility_range_begin_margin = 0.0;
	float visibility_range_end_margin = 0.0;
	GeometryInstance3D::VisibilityRangeFadeMode visibility_range_fade_mode = GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED;

protected:
	static void register_members();

public:
	void set_mesh(const Ref<ImporterMesh> &in_mesh);
	Ref<ImporterMesh> get_mesh() const;

	void set_skin(const Ref<Skin> &in_skin);
	Ref<Skin> get_skin() const;

	void set_surface_material(int in_idx_arg, const Ref<Material> &in_material);
	Ref<Material> get_surface_material(int in_idx_arg) const;

	void set_skeleton_path(const EntityPath &in_path);
	EntityPath get_skeleton_path() const;

	void set_layer_mask(const uint32_t in_layer_mask);
	uint32_t get_layer_mask() const;

	void set_cast_shadows_setting(GeometryInstance3D::ShadowCastingSetting in_shadow_casting_setting);
	GeometryInstance3D::ShadowCastingSetting get_cast_shadows_setting() const;

	void set_visibility_range_begin(float in_dist);
	float get_visibility_range_begin() const;

	void set_visibility_range_end(float in_dist);
	float get_visibility_range_end() const;

	void set_visibility_range_begin_margin(float in_dist);
	float get_visibility_range_begin_margin() const;

	void set_visibility_range_end_margin(float in_dist);
	float get_visibility_range_end_margin() const;

	void set_visibility_range_fade_mode(GeometryInstance3D::VisibilityRangeFadeMode in_mode);
	GeometryInstance3D::VisibilityRangeFadeMode get_visibility_range_fade_mode() const;
};
