/**************************************************************************/
/*  lightmap_gi.cpp                                                       */

#include "lightmap_gi.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/delaunay_spatial.h"
#include "core/math/geometry_spatial.h"
#include "core/object/class_registry.h"
#include "core/object/object.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/sky.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/lightmap_probe.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "systems/rendering/rendering_system.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For lightmapper_rendering_device.

#ifdef MODULE_LIGHTMAPPER_RENDERING_DEVICE_ENABLED
#include "systems/display/display_system.h"
#endif

#if defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
#include "core/os/os.h"
#endif

void LightmapGIData::add_user(const EntityPath &in_path, const Rect2 &in_uv_scale, int in_slice_index, int32_t in_sub_instance) {
	User user;
	user.path = in_path;
	user.uv_scale = in_uv_scale;
	user.slice_index = in_slice_index;
	user.sub_instance = in_sub_instance;
	users.push_back(user);
}

int LightmapGIData::get_user_count() const {
	return users.size();
}

EntityPath LightmapGIData::get_user_path(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), EntityPath());
	return users[in_user].path;
}

int32_t LightmapGIData::get_user_sub_instance(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), -1);
	return users[in_user].sub_instance;
}

Rect2 LightmapGIData::get_user_lightmap_uv_scale(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), Rect2());
	return users[in_user].uv_scale;
}

int LightmapGIData::get_user_lightmap_slice_index(int in_user) const {
	RETURN_VALUE_IF_BAD_INDEX(in_user, users.size(), -1);
	return users[in_user].slice_index;
}

void LightmapGIData::clear_users() {
	users.clear();
}

void LightmapGIData::_set_user_data(const Array &in_data_arg) {
	RETURN_IF((in_data_arg.size() % 4) != 0);
	users.clear();
	for (int i = 0; i < in_data_arg.size(); i += 4) {
		add_user(in_data_arg[i + 0], in_data_arg[i + 1], in_data_arg[i + 2], in_data_arg[i + 3]);
	}
}

Array LightmapGIData::_get_user_data() const {
	Array ret;
	for (int i = 0; i < users.size(); i++) {
		ret.push_back(users[i].path);
		ret.push_back(users[i].uv_scale);
		ret.push_back(users[i].slice_index);
		ret.push_back(users[i].sub_instance);
	}
	return ret;
}

void LightmapGIData::set_lightmap_textures(const TypedArray<TextureLayered> &in_data_arg) {
	storage_light_textures = in_data_arg;
	if (in_data_arg.is_empty()) {
		combined_light_texture = Ref<TextureLayered>();
		_reset_lightmap_textures();
		return;
	}

	if (in_data_arg.size() == 1) {
		combined_light_texture = in_data_arg[0];
	} else {
		Vector<Ref<Image>> images;
		for (int i = 0; i < in_data_arg.size(); i++) {
			Ref<TextureLayered> texture = in_data_arg[i];
			RETURN_IF_MSG(texture.is_null(), vformat("Invalid TextureLayered at index %d.", i));
			for (int j = 0; j < texture->get_layers(); j++) {
				images.push_back(texture->get_layer_data(j));
			}
		}

		Ref<Texture2DArray> combined_texture;
		combined_texture.instantiate();

		combined_texture->create_from_images(images);
		combined_light_texture = combined_texture;
	}
	_reset_lightmap_textures();
}

TypedArray<TextureLayered> LightmapGIData::get_lightmap_textures() const {
	return storage_light_textures;
}

void LightmapGIData::set_shadowmask_textures(const TypedArray<TextureLayered> &in_data_arg) {
	storage_shadowmask_textures = in_data_arg;

	if (in_data_arg.is_empty()) {
		combined_shadowmask_texture = Ref<TextureLayered>();
		_reset_shadowmask_textures();
		return;
	}

	if (in_data_arg.size() == 1) {
		combined_shadowmask_texture = in_data_arg[0];

	} else {
		Vector<Ref<Image>> images;
		for (int i = 0; i < in_data_arg.size(); i++) {
			Ref<TextureLayered> texture = in_data_arg[i];
			RETURN_IF_MSG(texture.is_null(), vformat("Invalid TextureLayered at index %d.", i));
			for (int j = 0; j < texture->get_layers(); j++) {
				images.push_back(texture->get_layer_data(j));
			}
		}

		Ref<Texture2DArray> combined_texture;
		combined_texture.instantiate();

		combined_texture->create_from_images(images);
		combined_shadowmask_texture = combined_texture;
	}

	_reset_shadowmask_textures();
}

TypedArray<TextureLayered> LightmapGIData::get_shadowmask_textures() const {
	return storage_shadowmask_textures;
}

void LightmapGIData::clear_shadowmask_textures() {
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, RID());
	storage_shadowmask_textures.clear();
	combined_shadowmask_texture.unref();
}

bool LightmapGIData::has_shadowmask_textures() {
	return !storage_shadowmask_textures.is_empty() && combined_shadowmask_texture.is_valid();
}

RID LightmapGIData::get_rid() const {
	return lightmap;
}

void LightmapGIData::clear() {
	users.clear();
}

void LightmapGIData::_reset_lightmap_textures() {
	RS::get_singleton()->lightmap_set_textures(lightmap, combined_light_texture.is_valid() ? combined_light_texture->get_rid() : RID(), uses_spherical_harmonics);
}

void LightmapGIData::_reset_shadowmask_textures() {
	RS::get_singleton()->lightmap_set_shadowmask_textures(lightmap, combined_shadowmask_texture.is_valid() ? combined_shadowmask_texture->get_rid() : RID());
}

void LightmapGIData::set_uses_spherical_harmonics(bool in_enable) {
	uses_spherical_harmonics = in_enable;
	_reset_lightmap_textures();
}

bool LightmapGIData::is_using_spherical_harmonics() const {
	return uses_spherical_harmonics;
}

void LightmapGIData::_set_uses_packed_directional(bool in_enable) {
	_uses_packed_directional = in_enable;
}

bool LightmapGIData::_is_using_packed_directional() const {
	return _uses_packed_directional;
}

void LightmapGIData::update_shadowmask_mode(ShadowmaskMode in_mode) {
	RS::get_singleton()->lightmap_set_shadowmask_mode(lightmap, (RenderingSystemEnums::ShadowmaskMode)in_mode);
}

LightmapGIData::ShadowmaskMode LightmapGIData::get_shadowmask_mode() const {
	return (ShadowmaskMode)RS::get_singleton()->lightmap_get_shadowmask_mode(lightmap);
}

void LightmapGIData::update_specular_intensity(float in_intensity) {
	RS::get_singleton()->lightmap_set_specular_intensity(lightmap, in_intensity);
}

void LightmapGIData::set_capture_data(const AABB &in_bounds_arg, bool in_interior, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree, float in_baked_exposure, uint32_t in_lightprobe_hash) {
	if (in_points_arg.size()) {
		int pc = in_points_arg.size();
		RETURN_IF(pc * 9 != in_point_sh.size());
		RETURN_IF((in_tetrahedra.size() % 4) != 0);
		RETURN_IF((in_bsp_tree.size() % 6) != 0);
		RS::get_singleton()->lightmap_set_probe_capture_data(lightmap, in_points_arg, in_point_sh, in_tetrahedra, in_bsp_tree);
		RS::get_singleton()->lightmap_set_probe_bounds(lightmap, in_bounds_arg);
		RS::get_singleton()->lightmap_set_probe_interior(lightmap, in_interior);
	} else {
		RS::get_singleton()->lightmap_set_probe_capture_data(lightmap, PackedVector3Array(), PackedColorArray(), PackedInt32Array(), PackedInt32Array());
		RS::get_singleton()->lightmap_set_probe_bounds(lightmap, AABB());
		RS::get_singleton()->lightmap_set_probe_interior(lightmap, false);
	}
	RS::get_singleton()->lightmap_set_baked_exposure_normalization(lightmap, in_baked_exposure);
	baked_exposure = in_baked_exposure;
	lightprobe_hash = in_lightprobe_hash;
	interior = in_interior;
	bounds = in_bounds_arg;
}

PackedVector3Array LightmapGIData::get_capture_points() const {
	return RS::get_singleton()->lightmap_get_probe_capture_points(lightmap);
}

PackedColorArray LightmapGIData::get_capture_sh() const {
	return RS::get_singleton()->lightmap_get_probe_capture_sh(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_tetrahedra() const {
	return RS::get_singleton()->lightmap_get_probe_capture_tetrahedra(lightmap);
}

PackedInt32Array LightmapGIData::get_capture_bsp_tree() const {
	return RS::get_singleton()->lightmap_get_probe_capture_bsp_tree(lightmap);
}

uint32_t LightmapGIData::get_lightprobe_hash() const {
	return lightprobe_hash;
}

AABB LightmapGIData::get_capture_bounds() const {
	return bounds;
}

bool LightmapGIData::is_interior() const {
	return interior;
}

float LightmapGIData::get_baked_exposure() const {
	return baked_exposure;
}

void LightmapGIData::_set_probe_data(const Dictionary &in_data_arg) {
	RETURN_IF(!in_data_arg.has("bounds"));
	RETURN_IF(!in_data_arg.has("points"));
	RETURN_IF(!in_data_arg.has("tetrahedra"));
	RETURN_IF(!in_data_arg.has("bsp"));
	RETURN_IF(!in_data_arg.has("sh"));
	RETURN_IF(!in_data_arg.has("interior"));
	RETURN_IF(!in_data_arg.has("baked_exposure"));

	uint32_t phash = 0;
	if (in_data_arg.has("lightprobe_hash")) { // Older versions will not have it.
		phash = in_data_arg["lightprobe_hash"];
	}
	set_capture_data(in_data_arg["bounds"], in_data_arg["interior"], in_data_arg["points"], in_data_arg["sh"], in_data_arg["tetrahedra"], in_data_arg["bsp"], in_data_arg["baked_exposure"], phash);
}

Dictionary LightmapGIData::_get_probe_data() const {
	Dictionary d;
	d["bounds"] = get_capture_bounds();
	d["points"] = get_capture_points();
	d["tetrahedra"] = get_capture_tetrahedra();
	d["bsp"] = get_capture_bsp_tree();
	d["sh"] = get_capture_sh();
	d["interior"] = is_interior();
	d["baked_exposure"] = get_baked_exposure();
	d["lightprobe_hash"] = lightprobe_hash;
	return d;
}

void LightmapGIData::register_members() {
	ClassRegistry::bind_method(D_METHOD("_set_user_data", "data"), &LightmapGIData::_set_user_data);
	ClassRegistry::bind_method(D_METHOD("_get_user_data"), &LightmapGIData::_get_user_data);

	ClassRegistry::bind_method(D_METHOD("set_lightmap_textures", "light_textures"), &LightmapGIData::set_lightmap_textures);
	ClassRegistry::bind_method(D_METHOD("get_lightmap_textures"), &LightmapGIData::get_lightmap_textures);

	ClassRegistry::bind_method(D_METHOD("set_shadowmask_textures", "shadowmask_textures"), &LightmapGIData::set_shadowmask_textures);
	ClassRegistry::bind_method(D_METHOD("get_shadowmask_textures"), &LightmapGIData::get_shadowmask_textures);

	ClassRegistry::bind_method(D_METHOD("set_uses_spherical_harmonics", "uses_spherical_harmonics"), &LightmapGIData::set_uses_spherical_harmonics);
	ClassRegistry::bind_method(D_METHOD("is_using_spherical_harmonics"), &LightmapGIData::is_using_spherical_harmonics);

	ClassRegistry::bind_method(D_METHOD("_set_uses_packed_directional", "_uses_packed_directional"), &LightmapGIData::_set_uses_packed_directional);
	ClassRegistry::bind_method(D_METHOD("_is_using_packed_directional"), &LightmapGIData::_is_using_packed_directional);

	ClassRegistry::bind_method(D_METHOD("add_user", "path", "uv_scale", "slice_index", "sub_instance"), &LightmapGIData::add_user);
	ClassRegistry::bind_method(D_METHOD("get_user_count"), &LightmapGIData::get_user_count);
	ClassRegistry::bind_method(D_METHOD("get_user_path", "user_idx"), &LightmapGIData::get_user_path);
	ClassRegistry::bind_method(D_METHOD("clear_users"), &LightmapGIData::clear_users);

	ClassRegistry::bind_method(D_METHOD("_set_probe_data", "data"), &LightmapGIData::_set_probe_data);
	ClassRegistry::bind_method(D_METHOD("_get_probe_data"), &LightmapGIData::_get_probe_data);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "lightmap_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "set_lightmap_textures", "get_lightmap_textures");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "shadowmask_textures", PROPERTY_HINT_ARRAY_TYPE, "TextureLayered", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY), "set_shadowmask_textures", "get_shadowmask_textures");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uses_spherical_harmonics", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_uses_spherical_harmonics", "is_using_spherical_harmonics");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "user_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_user_data", "_get_user_data");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "probe_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_probe_data", "_get_probe_data");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "_uses_packed_directional", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_uses_packed_directional", "_is_using_packed_directional");

	BIND_ENUM_VALUE(SHADOWMASK_MODE_NONE);
	BIND_ENUM_VALUE(SHADOWMASK_MODE_REPLACE);
	BIND_ENUM_VALUE(SHADOWMASK_MODE_OVERLAY);
}

LightmapGIData::LightmapGIData() {
	lightmap = RS::get_singleton()->lightmap_create();
}

LightmapGIData::~LightmapGIData() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(lightmap);
}

///////////////////////////

void LightmapGI::_find_meshes_and_lights(Entity *in_at_node, Vector<MeshesFound> &meshes, Vector<LightsFound> &lights, Vector<Vector3> &probes) {
	MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(in_at_node);
	if (mi && mi->get_gi_mode() == GeometryInstance3D::GI_MODE_STATIC && mi->is_visible_in_stage()) {
		Ref<Mesh> mesh = mi->get_mesh();
		if (mesh.is_valid()) {
			bool all_have_uv2_and_normal = true;
			bool surfaces_found = false;
			for (int i = 0; i < mesh->get_surface_count(); i++) {
				if (mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
					continue;
				}
				if (!(mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_TEX_UV2)) {
					all_have_uv2_and_normal = false;
					break;
				}
				if (!(mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_NORMAL)) {
					all_have_uv2_and_normal = false;
					break;
				}
				surfaces_found = true;
			}

			if (surfaces_found && all_have_uv2_and_normal) {
				//READY TO BAKE! size hint could be computed if not found, actually..

				MeshesFound mf;
				mf.xform = get_global_transform().affine_inverse() * mi->get_global_transform();
				mf.node_path = get_path_to(mi);
				mf.subindex = -1;
				mf.mesh = mesh;
				mf.lightmap_scale = mi->get_lightmap_texel_scale();

				Ref<Material> all_override = mi->get_material_override();
				for (int i = 0; i < mesh->get_surface_count(); i++) {
					if (all_override.is_valid()) {
						mf.overrides.push_back(all_override);
					} else {
						mf.overrides.push_back(mi->get_surface_override_material(i));
					}
				}

				meshes.push_back(mf);
			}
		}
	}

	Entity3D *s = Object::cast_to<Entity3D>(in_at_node);

	if (!mi && s) {
		Array bmeshes = in_at_node->call("get_bake_meshes");
		if (bmeshes.size() && (bmeshes.size() & 1) == 0) {
			Transform3D xf = get_global_transform().affine_inverse() * s->get_global_transform();
			for (int i = 0; i < bmeshes.size(); i += 2) {
				Ref<Mesh> mesh = bmeshes[i];
				if (mesh.is_null()) {
					continue;
				}

				MeshesFound mf;

				Transform3D mesh_xf = bmeshes[i + 1];
				mf.xform = xf * mesh_xf;
				mf.node_path = get_path_to(s);
				mf.subindex = i / 2;
				mf.lightmap_scale = 1.0;
				mf.mesh = mesh;

				meshes.push_back(mf);
			}
		}
	}

	Light3D *light = Object::cast_to<Light3D>(in_at_node);

	if (light && light->get_bake_mode() != Light3D::BAKE_DISABLED) {
		LightsFound lf;
		lf.xform = get_global_transform().affine_inverse() * light->get_global_transform();
		lf.light = light;
		lights.push_back(lf);
	}

	LightmapProbe *probe = Object::cast_to<LightmapProbe>(in_at_node);

	if (probe) {
		Transform3D xf = get_global_transform().affine_inverse() * probe->get_global_transform();
		probes.push_back(xf.origin);
	}

	for (int i = 0; i < in_at_node->get_child_count(); i++) {
		Entity *child = in_at_node->get_child(i);
		if (!child->get_owner()) {
			continue; //maybe a helper
		}

		_find_meshes_and_lights(child, meshes, lights, probes);
	}
}

int LightmapGI::_bsp_get_simplex_side(const LocalVector<Vector3> &in_points_arg, const LocalVector<BSPSimplex> &in_simplices, const Plane &in_plane, uint32_t in_simplex) const {
	int over = 0;
	int under = 0;
	const BSPSimplex &s = in_simplices[in_simplex];
	for (int i = 0; i < 4; i++) {
		const Vector3 v = in_points_arg[s.vertices[i]];
		// The tolerance used here comes from experiments on scenes up to
		// 1000x1000x100 meters. If it's any smaller, some simplices will
		// appear to self-intersect due to a lack of precision in Plane.
		if (in_plane.has_point(v, 1.0 / (1 << 13))) {
			// Coplanar.
		} else if (in_plane.is_point_over(v)) {
			over++;
		} else {
			under++;
		}
	}

	RETURN_VALUE_IF(under == 0 && over == 0, -2); //should never happen, we discarded flat simplices before, but in any case drop it from the bsp tree and throw an error
	if (under == 0) {
		return 1; // all over
	} else if (over == 0) {
		return -1; // all under
	} else {
		return 0; // crossing
	}
}

//#define DEBUG_BSP

int32_t LightmapGI::_compute_bsp_tree(const LocalVector<Vector3> &in_points_arg, const LocalVector<Plane> &in_planes, LocalVector<int32_t> &planes_tested, const LocalVector<BSPSimplex> &in_simplices, const LocalVector<int32_t> &in_simplex_indices, LocalVector<BSPNode> &bsp_nodes) {
	RETURN_VALUE_IF(in_simplex_indices.size() < 2, -1);

	int32_t node_index = (int32_t)bsp_nodes.size();
	bsp_nodes.push_back(BSPNode());

	//test with all the simplex planes
	Plane best_plane;
	float best_plane_score = -1.0;

	for (const int idx : in_simplex_indices) {
		const BSPSimplex &s = in_simplices[idx];
		for (int j = 0; j < 4; j++) {
			uint32_t plane_index = s.planes[j];
			if (planes_tested[plane_index] == node_index) {
				continue; //tested this plane already
			}

			planes_tested[plane_index] = node_index;

			static const int face_order[4][3] = {
				{ 0, 1, 2 },
				{ 0, 2, 3 },
				{ 0, 1, 3 },
				{ 1, 2, 3 }
			};

			// despite getting rid of plane duplicates, we should still use here the actual plane to avoid numerical error
			// from thinking this same simplex is intersecting rather than on a side
			Vector3 v0 = in_points_arg[s.vertices[face_order[j][0]]];
			Vector3 v1 = in_points_arg[s.vertices[face_order[j][1]]];
			Vector3 v2 = in_points_arg[s.vertices[face_order[j][2]]];

			Plane plane(v0, v1, v2);

			//test with all the simplices
			int over_count = 0;
			int under_count = 0;

			for (const int &index : in_simplex_indices) {
				int side = _bsp_get_simplex_side(in_points_arg, in_simplices, plane, index);
				if (side == -2) {
					continue; //this simplex is invalid, skip for now
				} else if (side < 0) {
					under_count++;
				} else if (side > 0) {
					over_count++;
				}
			}

			if (under_count == 0 && over_count == 0) {
				continue; //most likely precision issue with a flat simplex, do not try this plane
			}

			if (under_count > over_count) { //make sure under is always less than over, so we can compute the same ratio
				SWAP(under_count, over_count);
			}

			float score = 0; //by default, score is 0 (worst)
			if (over_count > 0) {
				// Simplices that are intersected by the plane are moved into both the over
				// and under subtrees which makes the entire tree deeper, so the best plane
				// will have the least intersections while separating the simplices evenly.
				float balance = float(under_count) / over_count;
				float separation = float(over_count + under_count) / in_simplex_indices.size();
				score = balance * separation * separation;
			}

			if (score > best_plane_score) {
				best_plane = plane;
				best_plane_score = score;
			}
		}
	}

	// We often end up with two (or on rare occasions, three) simplices that are
	// either disjoint or share one vertex and don't have a separating plane
	// among their faces. The fallback is to loop through new planes created
	// with one vertex of the first simplex and two vertices of the second until
	// we find a winner.
	if (best_plane_score == 0) {
		const BSPSimplex &simplex0 = in_simplices[in_simplex_indices[0]];
		const BSPSimplex &simplex1 = in_simplices[in_simplex_indices[1]];

		for (uint32_t i = 0; i < 4 && !best_plane_score; i++) {
			Vector3 v0 = in_points_arg[simplex0.vertices[i]];
			for (uint32_t j = 0; j < 3 && !best_plane_score; j++) {
				if (simplex0.vertices[i] == simplex1.vertices[j]) {
					break;
				}
				Vector3 v1 = in_points_arg[simplex1.vertices[j]];
				for (uint32_t k = j + 1; k < 4; k++) {
					if (simplex0.vertices[i] == simplex1.vertices[k]) {
						break;
					}
					Vector3 v2 = in_points_arg[simplex1.vertices[k]];

					Plane plane = Plane(v0, v1, v2);
					if (plane == Plane()) { // When v0, v1, and v2 are collinear, they can't form a plane.
						continue;
					}
					int32_t side0 = _bsp_get_simplex_side(in_points_arg, in_simplices, plane, in_simplex_indices[0]);
					int32_t side1 = _bsp_get_simplex_side(in_points_arg, in_simplices, plane, in_simplex_indices[1]);
					if ((side0 == 1 && side1 == -1) || (side0 == -1 && side1 == 1)) {
						best_plane = plane;
						best_plane_score = 1.0;
						break;
					}
				}
			}
		}
	}

	LocalVector<int32_t> indices_over;
	LocalVector<int32_t> indices_under;

	//split again, but add to list
	for (const uint32_t index : in_simplex_indices) {
		int side = _bsp_get_simplex_side(in_points_arg, in_simplices, best_plane, index);

		if (side == -2) {
			continue; //simplex sits on the plane, does not make sense to use it
		}
		if (side <= 0) {
			indices_under.push_back(index);
		}

		if (side >= 0) {
			indices_over.push_back(index);
		}
	}

#ifdef DEBUG_BSP
	print_line("node " + itos(node_index) + " found plane: " + best_plane + " score:" + rtos(best_plane_score) + " - over " + itos(indices_over.size()) + " under " + itos(indices_under.size()) + " intersecting " + itos(intersecting));
#endif

	if (best_plane_score < 0.0 || indices_over.size() == in_simplex_indices.size() || indices_under.size() == in_simplex_indices.size()) {
		// Failed to separate the tetrahedrons using planes
		// this means Delaunay broke at some point.
		// Luckily, because we are using tetrahedrons, we can resort to
		// less precise but still working ways to generate the separating plane
		// this will most likely look bad when interpolating, but at least it will not crash.
		// and the artifact will most likely also be very small, so too difficult to notice.

		//find the longest axis

		PRINT_WARNING("Inconsistency found in triangulation while building BSP, probe interpolation quality may degrade a bit.");

		LocalVector<Vector3> centers;
		AABB bounds_all;
		for (uint32_t i = 0; i < in_simplex_indices.size(); i++) {
			AABB bounds;
			for (uint32_t j = 0; j < 4; j++) {
				Vector3 p = in_points_arg[in_simplices[in_simplex_indices[i]].vertices[j]];
				if (j == 0) {
					bounds.position = p;
				} else {
					bounds.expand_to(p);
				}
			}
			if (i == 0) {
				centers.push_back(bounds.get_center());
			} else {
				bounds_all.merge_with(bounds);
			}
		}
		Vector3::Axis longest_axis = Vector3::Axis(bounds_all.get_longest_axis_index());

		//find the simplex that will go under
		uint32_t min_d_idx = 0xFFFFFFFF;
		float min_d_dist = 1e20;

		for (uint32_t i = 0; i < centers.size(); i++) {
			if (centers[i][longest_axis] < min_d_dist) {
				min_d_idx = i;
				min_d_dist = centers[i][longest_axis];
			}
		}
		//rebuild best_plane and over/under arrays
		best_plane = Plane();
		best_plane.normal[longest_axis] = 1.0;
		best_plane.d = min_d_dist;

		indices_under.clear();
		indices_under.push_back(min_d_idx);

		indices_over.clear();

		for (uint32_t i = 0; i < in_simplex_indices.size(); i++) {
			if (i == min_d_idx) {
				continue;
			}
			indices_over.push_back(in_simplex_indices[i]);
		}
	}

	BSPNode node;
	node.plane = best_plane;

	if (indices_under.is_empty()) {
		//nothing to do here
		node.under = BSPNode::EMPTY_LEAF;
	} else if (indices_under.size() == 1) {
		node.under = -(indices_under[0] + 1);
	} else {
		node.under = _compute_bsp_tree(in_points_arg, in_planes, planes_tested, in_simplices, indices_under, bsp_nodes);
	}

	if (indices_over.is_empty()) {
		//nothing to do here
		node.over = BSPNode::EMPTY_LEAF;
	} else if (indices_over.size() == 1) {
		node.over = -(indices_over[0] + 1);
	} else {
		node.over = _compute_bsp_tree(in_points_arg, in_planes, planes_tested, in_simplices, indices_over, bsp_nodes);
	}

	bsp_nodes[node_index] = node;

	return node_index;
}

bool LightmapGI::_lightmap_bake_step_function(float in_completion, const String &in_text, void *ud, bool in_refresh) {
	BakeStepUD *bsud = (BakeStepUD *)ud;
	bool ret = false;
	if (bsud->func) {
		ret = bsud->func(bsud->from_percent + in_completion * (bsud->to_percent - bsud->from_percent), in_text, bsud->ud, in_refresh);
	}
	return ret;
}

void LightmapGI::_plot_triangle_into_octree(GenProbesOctree *in_cell, float in_cell_size, const Vector3 *in_triangle) {
	for (int i = 0; i < 8; i++) {
		Vector3i pos = in_cell->offset;
		uint32_t half_size = in_cell->size / 2;
		if (i & 1) {
			pos.x += half_size;
		}
		if (i & 2) {
			pos.y += half_size;
		}
		if (i & 4) {
			pos.z += half_size;
		}

		AABB subcell;
		subcell.position = Vector3(pos) * in_cell_size;
		subcell.size = Vector3(half_size, half_size, half_size) * in_cell_size;

		if (!Geometry3D::triangle_box_overlap(subcell.get_center(), subcell.size * 0.5, in_triangle)) {
			continue;
		}

		if (in_cell->children[i] == nullptr) {
			GenProbesOctree *child = heap_new(GenProbesOctree);
			child->offset = pos;
			child->size = half_size;
			in_cell->children[i] = child;
		}

		if (half_size > 1) {
			//still levels missing
			_plot_triangle_into_octree(in_cell->children[i], in_cell_size, in_triangle);
		}
	}
}

void LightmapGI::_gen_new_positions_from_octree(const GenProbesOctree *in_cell, float in_cell_size, const Vector<Vector3> &probe_positions, LocalVector<Vector3> &new_probe_positions, HashMap<Vector3i, bool> &positions_used, const AABB &in_bounds_arg) {
	for (int i = 0; i < 8; i++) {
		Vector3i pos = in_cell->offset;
		if (i & 1) {
			pos.x += in_cell->size;
		}
		if (i & 2) {
			pos.y += in_cell->size;
		}
		if (i & 4) {
			pos.z += in_cell->size;
		}

		if (in_cell->size == 1 && !positions_used.has(pos)) {
			//new position to insert!
			Vector3 real_pos = in_bounds_arg.position + Vector3(pos) * in_cell_size;
			//see if a user submitted probe is too close
			int ppcount = probe_positions.size();
			const Vector3 *pp = probe_positions.ptr();
			bool exists = false;
			for (int j = 0; j < ppcount; j++) {
				if (pp[j].distance_to(real_pos) < (in_cell_size * 0.5f)) {
					exists = true;
					break;
				}
			}

			if (!exists) {
				new_probe_positions.push_back(real_pos);
			}

			positions_used[pos] = true;
		}

		if (in_cell->children[i] != nullptr) {
			_gen_new_positions_from_octree(in_cell->children[i], in_cell_size, probe_positions, new_probe_positions, positions_used, in_bounds_arg);
		}
	}
}

LightmapGI::BakeError LightmapGI::_save_and_reimport_atlas_textures(const Ref<Lightmapper> in_lightmapper, const String &in_base_name, TypedArray<TextureLayered> &out_textures, bool in_is_shadowmask) const {
	Vector<Ref<Image>> images;
	images.resize(in_is_shadowmask ? in_lightmapper->get_shadowmask_texture_count() : in_lightmapper->get_bake_texture_count());

	for (int i = 0; i < images.size(); i++) {
		images.set(i, in_is_shadowmask ? in_lightmapper->get_shadowmask_texture(i) : in_lightmapper->get_bake_texture(i));
	}

	const int slice_count = images.size();
	const int slice_width = images[0]->get_width();
	const int slice_height = images[0]->get_height();
	const int slice_pixels = slice_width * slice_height;

	const int slices_per_texture = Image::MAX_PIXELS / slice_pixels;
	const int texture_count = Math::ceil(slice_count / (float)slices_per_texture);
	const int last_count = slice_count % slices_per_texture;

	out_textures.resize(texture_count);

	for (int i = 0; i < texture_count; i++) {
		const int texture_slice_count = (i == texture_count - 1 && last_count != 0) ? last_count : slices_per_texture;

		Ref<Image> texture_image = Image::create_empty(slice_width, slice_height * texture_slice_count, false, images[0]->get_format());

		for (int j = 0; j < texture_slice_count; j++) {
			texture_image->blit_rect(images[i * slices_per_texture + j], Rect2i(0, 0, slice_width, slice_height), Point2i(0, slice_height * j));
		}

		const String atlas_path = (texture_count > 1 ? in_base_name + "_" + itos(i) : in_base_name) + (in_is_shadowmask ? ".png" : ".exr");
		const String config_path = atlas_path + ".import";

		Ref<ConfigFile> config;
		config.instantiate();

		// Load an import configuration if present.
		if (FileAccess::exists(config_path)) {
			config->load(config_path);
		}

		config->set_value("remap", "importer", "2d_array_texture");
		config->set_value("remap", "type", "CompressedTexture2DArray");
		if (!config->has_section_key("params", "compress/mode")) {
			// Do not override an existing compression mode.
			config->set_value("params", "compress/mode", 2);
		}
		config->set_value("params", "compress/channel_pack", 1);
		config->set_value("params", "mipmaps/generate", false);
		config->set_value("params", "slices/horizontal", 1);
		config->set_value("params", "slices/vertical", texture_slice_count);

		config->save(config_path);

		if (supersampling_enabled) {
			texture_image->resize(texture_image->get_width() / supersampling_factor, texture_image->get_height() / supersampling_factor, Image::INTERPOLATE_TRILINEAR);
		}

		// Save the file.
		Error save_err;
		if (in_is_shadowmask) {
			save_err = texture_image->save_png(atlas_path);
		} else {
			save_err = texture_image->save_exr(atlas_path, false);
		}

		RETURN_VALUE_IF(save_err, LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);

		// Reimport the file.
		ResourceLoader::import(atlas_path);
		Ref<TextureLayered> t = ResourceLoader::load(atlas_path); // If already loaded, it will be updated on refocus?
		RETURN_VALUE_IF(t.is_null(), LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE);

		// Store the atlas in the array.
		out_textures[i] = t;
	}

	return LightmapGI::BAKE_ERROR_OK;
}

void LightmapGI::_build_area_light_texture_atlas(const Vector<LightmapGI::LightsFound> &lights_found, HashMap<Ref<Texture2D>, AreaLightAtlasTexture> &out_textures, Size2i &out_atlas_size, int &out_mipmaps) const {
	if (RenderingSystem::get_singleton()->get_current_rendering_method() != "gl_compatibility") { // area light textures unsupported in compat
		out_mipmaps = 8;
		out_atlas_size = Size2i(pow(2, out_mipmaps), pow(2, out_mipmaps));

		for (int i = 0; i < lights_found.size(); i++) {
			Light3D *light = lights_found[i].light;
			if (Object::cast_to<AreaLight3D>(light)) {
				AreaLight3D *l = Object::cast_to<AreaLight3D>(light);
				if (l->get_area_texture().is_valid() && !out_textures.has(l->get_area_texture())) {
					out_textures[l->get_area_texture()] = AreaLightAtlasTexture();
				}
			}
		}
	}

	if (out_textures.size() == 0) {
		out_mipmaps = 1;
		out_atlas_size = Size2i(1, 1);
		return;
	}

	struct SortItem {
		Ref<Texture2D> texture;
		Size2i pixel_size;
		Size2i size;
		Point2i pos;

		bool operator<(const SortItem &in_item) const {
			//sort larger to smaller
			if (size.height == in_item.size.height) {
				return size.width > in_item.size.width;
			} else {
				return size.height > in_item.size.height;
			}
		}
	};

	//generate atlas
	Vector<SortItem> itemsv;
	itemsv.resize(out_textures.size());
	uint32_t base_size = 1;

	int idx = 0;
	int border = 1 << (out_mipmaps - 1);

	for (const KeyValue<Ref<Texture2D>, AreaLightAtlasTexture> &E : out_textures) {
		Ref<Texture2D> tex = E.key;
		Size2i tex_size = Size2i(tex->get_width(), tex->get_height());

		SortItem &si = itemsv.write[idx];

		Vector2i b_size = Vector2i(Math::ceil(float(tex_size.width) / border), Math::ceil(float(tex_size.height) / border));
		si.size.width = b_size.width + 1;
		si.size.height = b_size.height + 1;
		si.pixel_size = b_size * border; // components are either small powers of 2 or N * border
		if (tex_size.width < border) {
			si.pixel_size.width = Math::nearest_power_of_2_templated(tex_size.width);
		}
		if (tex_size.height < border) {
			si.pixel_size.height = Math::nearest_power_of_2_templated(tex_size.height);
		}

		if (base_size < (uint32_t)si.size.width) {
			base_size = Math::nearest_power_of_2_templated(si.size.width);
		}

		si.texture = tex;
		idx++;
	}

	//sort items by size
	itemsv.sort();

	//attempt to create atlas
	int item_count = itemsv.size();
	SortItem *items = itemsv.ptrw();

	int atlas_height = 0;

	while (true) {
		Vector<int> v_offsetsv;
		v_offsetsv.resize(base_size);

		int *v_offsets = v_offsetsv.ptrw();
		memset(v_offsets, 0, sizeof(int) * base_size);

		int max_height = 0;

		for (int i = 0; i < item_count; i++) {
			//best fit
			SortItem &si = items[i];
			int best_idx = -1;
			int best_height = 0x7FFFFFFF;
			for (uint32_t j = 0; j <= base_size - si.size.width; j++) {
				int height = 0;
				for (int k = 0; k < si.size.width; k++) {
					int h = v_offsets[k + j];
					if (h > height) {
						height = h;
						if (height > best_height) {
							break; //already bad
						}
					}
				}

				if (height < best_height) {
					best_height = height;
					best_idx = j;
				}
			}

			//update
			for (int k = 0; k < si.size.width; k++) {
				v_offsets[k + best_idx] = best_height + si.size.height;
			}

			si.pos.x = best_idx;
			si.pos.y = best_height;

			if (si.pos.y + si.size.height > max_height) {
				max_height = si.pos.y + si.size.height;
			}
		}

		if ((uint32_t)max_height <= base_size * 2) {
			atlas_height = max_height;
			break; //good ratio, break;
		}

		base_size *= 2;
	}

	out_atlas_size.width = base_size * border;
	out_atlas_size.height = Math::nearest_power_of_2_templated(atlas_height * border);

	for (int i = 0; i < item_count; i++) {
		Rect2 uv_rect;
		uv_rect.position = items[i].pos * border;
		uv_rect.size = items[i].pixel_size;

		uv_rect.position /= Size2(out_atlas_size);
		uv_rect.size /= Size2(out_atlas_size);
		out_textures[items[i].texture].texture_rect = uv_rect;
		float max_mipmap = MIN(Math::floor(Math::log2(MAX(MIN(items[i].pixel_size.x, items[i].pixel_size.y), 1.0f))), out_mipmaps) - 1.0f;
		out_textures[items[i].texture].max_mipmap = max_mipmap;
	}
}

LightmapGI::BakeError LightmapGI::bake(Entity *in_from_node, String in_image_data_path, Lightmapper::BakeStepFunc in_bake_step, void *in_bake_userdata) {
	if (in_image_data_path.is_empty()) {
		if (get_light_data().is_null()) {
			return BAKE_ERROR_NO_SAVE_PATH;
		}

		in_image_data_path = get_light_data()->get_path();
		if (!in_image_data_path.is_resource_file()) {
			return BAKE_ERROR_NO_SAVE_PATH;
		}
	}

	Ref<Lightmapper> lightmapper = Lightmapper::create();
	RETURN_VALUE_IF(lightmapper.is_null(), BAKE_ERROR_NO_LIGHTMAPPER);

	BakeStepUD bsud;
	bsud.func = in_bake_step;
	bsud.ud = in_bake_userdata;
	bsud.from_percent = 0.2;
	bsud.to_percent = 0.8;

	if (in_bake_step) {
		in_bake_step(0.0, RTR("Finding meshes, lights and probes"), in_bake_userdata, true);
	}
	/* STEP 1, FIND MESHES, LIGHTS AND PROBES */
	Vector<Lightmapper::MeshData> mesh_data;
	Vector<LightsFound> lights_found;
	Vector<Vector3> probes_found;
	AABB bounds;
	{
		Vector<MeshesFound> meshes_found;
		_find_meshes_and_lights(in_from_node ? in_from_node : get_parent(), meshes_found, lights_found, probes_found);

		if (meshes_found.is_empty()) {
			return BAKE_ERROR_NO_MESHES;
		}
		// create mesh data for insert

		//get the base material textures, help compute atlas size and bounds
		for (int m_i = 0; m_i < meshes_found.size(); m_i++) {
			if (in_bake_step) {
				float p = (float)(m_i) / meshes_found.size();
				in_bake_step(p * 0.1, vformat(RTR("Preparing geometry %d/%d"), m_i, meshes_found.size()), in_bake_userdata, false);
			}

			MeshesFound &mf = meshes_found.write[m_i];

			Size2i mesh_lightmap_size = mf.mesh->get_lightmap_size_hint();
			if (mesh_lightmap_size == Size2i(0, 0)) {
				// TODO we should compute a size if no lightmap hint is set, as we did in 3.x.
				// For now set to basic size to avoid crash.
				mesh_lightmap_size = Size2i(64, 64);
			}
			// Double lightmap texel density if downsampling is enabled, as the final texture size will be halved before saving lightmaps.
			Size2i lightmap_size = Size2i(Size2(mesh_lightmap_size) * mf.lightmap_scale * texel_scale) * (supersampling_enabled ? supersampling_factor : 1.0);
			RETURN_VALUE_IF(lightmap_size.x == 0 || lightmap_size.y == 0, BAKE_ERROR_LIGHTMAP_TOO_SMALL);

			TypedArray<RID> overrides;
			overrides.resize(mf.overrides.size());
			for (int i = 0; i < mf.overrides.size(); i++) {
				if (mf.overrides[i].is_valid()) {
					overrides[i] = mf.overrides[i]->get_rid();
				}
			}
			TypedArray<Image> images = RS::get_singleton()->bake_render_uv2(mf.mesh->get_rid(), overrides, lightmap_size);

			RETURN_VALUE_IF(images.is_empty(), BAKE_ERROR_CANT_CREATE_IMAGE);

			Ref<Image> albedo = images[RenderingSystemEnums::BAKE_CHANNEL_ALBEDO_ALPHA];
			Ref<Image> orm = images[RenderingSystemEnums::BAKE_CHANNEL_ORM];

			//multiply albedo by metal

			Lightmapper::MeshData md;

			{
				Dictionary d;
				d["path"] = mf.node_path;
				if (mf.subindex >= 0) {
					d["subindex"] = mf.subindex;
				}
				md.userdata = d;
			}

			{
				if (albedo->get_format() != Image::FORMAT_RGBA8) {
					albedo->convert(Image::FORMAT_RGBA8);
				}
				if (orm->get_format() != Image::FORMAT_RGBA8) {
					orm->convert(Image::FORMAT_RGBA8);
				}
				Vector<uint8_t> albedo_alpha = albedo->get_data();
				Vector<uint8_t> orm_data = orm->get_data();

				Vector<uint8_t> albedom;
				uint32_t len = albedo_alpha.size();
				albedom.resize(len);
				const uint8_t *out_aa = albedo_alpha.ptr();
				const uint8_t *out_orm = orm_data.ptr();
				uint8_t *w_albedo = albedom.ptrw();

				for (uint32_t i = 0; i < len; i += 4) {
					w_albedo[i + 0] = uint8_t(CLAMP(float(out_aa[i + 0]) * (1.0 - float(out_orm[i + 2] / 255.0)), 0, 255));
					w_albedo[i + 1] = uint8_t(CLAMP(float(out_aa[i + 1]) * (1.0 - float(out_orm[i + 2] / 255.0)), 0, 255));
					w_albedo[i + 2] = uint8_t(CLAMP(float(out_aa[i + 2]) * (1.0 - float(out_orm[i + 2] / 255.0)), 0, 255));
					w_albedo[i + 3] = out_aa[i + 3];
				}

				md.albedo_on_uv2.instantiate();
				md.albedo_on_uv2->set_data(lightmap_size.width, lightmap_size.height, false, Image::FORMAT_RGBA8, albedom);
			}

			md.emission_on_uv2 = images[RenderingSystemEnums::BAKE_CHANNEL_EMISSION];
			if (md.emission_on_uv2->get_format() != Image::FORMAT_RGBAH) {
				md.emission_on_uv2->convert(Image::FORMAT_RGBAH);
			}

			//get geometry

			Basis normal_xform = mf.xform.basis.inverse().transposed();

			for (int i = 0; i < mf.mesh->get_surface_count(); i++) {
				if (mf.mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
					continue;
				}
				Array a = mf.mesh->surface_get_arrays(i);
				Ref<Material> mat = mf.mesh->surface_get_material(i);
				RID mat_rid;
				if (mat.is_valid()) {
					mat_rid = mat->get_rid();
				}

				Vector<Vector3> vertices = a[Mesh::ARRAY_VERTEX];
				const Vector3 *vr = vertices.ptr();
				Vector<Vector2> uv = a[Mesh::ARRAY_TEX_UV2];
				const Vector2 *uvr = nullptr;
				Vector<Vector3> normals = a[Mesh::ARRAY_NORMAL];
				const Vector3 *nr = nullptr;
				Vector<int> index = a[Mesh::ARRAY_INDEX];

				CONTINUE_IF(uv.is_empty());
				CONTINUE_IF(normals.is_empty());

				uvr = uv.ptr();
				nr = normals.ptr();

				int facecount;
				const int *ir = nullptr;

				if (index.size()) {
					facecount = index.size() / 3;
					ir = index.ptr();
				} else {
					facecount = vertices.size() / 3;
				}

				for (int j = 0; j < facecount; j++) {
					uint32_t vidx[3];

					if (ir) {
						for (int k = 0; k < 3; k++) {
							vidx[k] = ir[j * 3 + k];
						}
					} else {
						for (int k = 0; k < 3; k++) {
							vidx[k] = j * 3 + k;
						}
					}

					for (int k = 0; k < 3; k++) {
						Vector3 v = mf.xform.xform(vr[vidx[k]]);
						if (bounds == AABB()) {
							bounds.position = v;
						} else {
							bounds.expand_to(v);
						}
						md.points.push_back(v);

						md.uv2.push_back(uvr[vidx[k]]);
						md.normal.push_back(normal_xform.xform(nr[vidx[k]]).normalized());
						md.material.push_back(mat_rid);
					}
				}
			}

			mesh_data.push_back(md);
		}
	}

	/* STEP 2, CREATE PROBES */

	if (in_bake_step) {
		in_bake_step(0.3, RTR("Creating probes"), in_bake_userdata, true);
	}

	//bounds need to include the user probes
	for (int i = 0; i < probes_found.size(); i++) {
		bounds.expand_to(probes_found[i]);
	}

	bounds.grow_by(bounds.size.length() * 0.001);

	if (gen_probes == GENERATE_PROBES_DISABLED) {
		// generate 8 probes on bound endpoints
		for (int i = 0; i < 8; i++) {
			probes_found.push_back(bounds.get_endpoint(i));
		}
	} else {
		// detect probes from geometry
		static const int subdiv_values[6] = { 0, 4, 8, 16, 32 };
		int subdiv = subdiv_values[gen_probes];

		float subdiv_cell_size;
		Vector3i bound_limit;
		{
			int longest_axis = bounds.get_longest_axis_index();
			subdiv_cell_size = bounds.size[longest_axis] / subdiv;
			int axis_n1 = (longest_axis + 1) % 3;
			int axis_n2 = (longest_axis + 2) % 3;

			bound_limit[longest_axis] = subdiv;
			bound_limit[axis_n1] = int(Math::ceil(bounds.size[axis_n1] / subdiv_cell_size));
			bound_limit[axis_n2] = int(Math::ceil(bounds.size[axis_n2] / subdiv_cell_size));
			//compensate bounds
			bounds.size[axis_n1] = bound_limit[axis_n1] * subdiv_cell_size;
			bounds.size[axis_n2] = bound_limit[axis_n2] * subdiv_cell_size;
		}

		GenProbesOctree octree;
		octree.size = subdiv;

		const int mesh_data_size = mesh_data.size();
		for (int i = 0; i < mesh_data_size; i++) {
			if (in_bake_step) {
				float p = (float)(i) / mesh_data_size;
				in_bake_step(0.3 + p * 0.1, vformat(RTR("Creating probes from mesh %d/%d"), i, mesh_data_size), in_bake_userdata, false);
			}

			for (int j = 0; j < mesh_data[i].points.size(); j += 3) {
				Vector3 points[3] = { mesh_data[i].points[j + 0] - bounds.position, mesh_data[i].points[j + 1] - bounds.position, mesh_data[i].points[j + 2] - bounds.position };
				_plot_triangle_into_octree(&octree, subdiv_cell_size, points);
			}
		}

		LocalVector<Vector3> new_probe_positions;
		HashMap<Vector3i, bool> positions_used;
		for (uint32_t i = 0; i < 8; i++) { //insert bounding endpoints
			Vector3i pos;
			if (i & 1) {
				pos.x += bound_limit.x;
			}
			if (i & 2) {
				pos.y += bound_limit.y;
			}
			if (i & 4) {
				pos.z += bound_limit.z;
			}

			positions_used[pos] = true;
			Vector3 real_pos = bounds.position + Vector3(pos) * subdiv_cell_size; //use same formula for numerical stability
			new_probe_positions.push_back(real_pos);
		}
		//skip first level, since probes are always added at bounds endpoints anyway (code above this)
		for (int i = 0; i < 8; i++) {
			if (octree.children[i]) {
				_gen_new_positions_from_octree(octree.children[i], subdiv_cell_size, probes_found, new_probe_positions, positions_used, bounds);
			}
		}

		for (const Vector3 &position : new_probe_positions) {
			probes_found.push_back(position);
		}
	}

	// Add everything to lightmapper
	const bool use_physical_light_units = GET_PROJECT_SETTING("rendering/lights_and_shadows/use_physical_light_units");
	if (in_bake_step) {
		in_bake_step(0.4, RTR("Preparing Lightmapper"), in_bake_userdata, true);
	}

	{
		Size2i area_light_atlas_size;
		int area_light_atlas_mipmaps = 1;
		HashMap<Ref<Texture2D>, AreaLightAtlasTexture> area_light_atlas_textures;
		PackedByteArray area_light_atlas_data;
		_build_area_light_texture_atlas(lights_found, area_light_atlas_textures, area_light_atlas_size, area_light_atlas_mipmaps);
		if (area_light_atlas_textures.size() > 0) {
			TypedArray<RID> area_light_textures;
			TypedArray<Rect2> area_light_texture_rects;
			for (const KeyValue<Ref<Texture2D>, AreaLightAtlasTexture> &E : area_light_atlas_textures) {
				area_light_textures.push_back(E.key->get_rid());
				area_light_texture_rects.push_back(E.value.texture_rect);
			}
			area_light_atlas_data = RS::get_singleton()->bake_render_area_light_atlas(area_light_textures, area_light_texture_rects, area_light_atlas_size, area_light_atlas_mipmaps);
		} else {
			area_light_atlas_data.resize_initialized(4); // 1 pixel
		}
		lightmapper->add_area_light_atlas(area_light_atlas_size, area_light_atlas_mipmaps, area_light_atlas_data);

		for (int i = 0; i < mesh_data.size(); i++) {
			lightmapper->add_mesh(mesh_data[i]);
		}
		for (int i = 0; i < lights_found.size(); i++) {
			Light3D *light = lights_found[i].light;
			if (light->is_editor_only()) {
				// Don't include editor-only lights in the lightmap bake,
				// as this results in inconsistent visuals when running the project.
				continue;
			}

			Transform3D xf = lights_found[i].xform;

			// For the lightmapper, the indirect energy represents the multiplier for the indirect bounces caused by the light, so the value is not converted when using physical units.
			float indirect_energy = light->get_param(Light3D::PARAM_INDIRECT_ENERGY);
			Color linear_color = light->get_color().srgb_to_linear();
			float energy = light->get_param(Light3D::PARAM_ENERGY);
			if (use_physical_light_units) {
				energy *= light->get_param(Light3D::PARAM_INTENSITY);
				linear_color *= light->get_correlated_color().srgb_to_linear();
				energy *= 1.0 / Math::PI;
			}

			if (Object::cast_to<DirectionalLight3D>(light)) {
				DirectionalLight3D *l = Object::cast_to<DirectionalLight3D>(light);
				if (l->get_sky_mode() != DirectionalLight3D::SKY_MODE_SKY_ONLY) {
					lightmapper->add_directional_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
				}
			} else if (Object::cast_to<OmniLight3D>(light)) {
				OmniLight3D *l = Object::cast_to<OmniLight3D>(light);
				if (use_physical_light_units) {
					energy *= (1.0 / (Math::PI * 4.0));
				}
				lightmapper->add_omni_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
			} else if (Object::cast_to<SpotLight3D>(light)) {
				SpotLight3D *l = Object::cast_to<SpotLight3D>(light);
				if (use_physical_light_units) {
					energy *= (1.0 / Math::PI);
				}
				lightmapper->add_spot_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), l->get_param(Light3D::PARAM_SPOT_ANGLE), l->get_param(Light3D::PARAM_SPOT_ATTENUATION), l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR));
			} else if (Object::cast_to<AreaLight3D>(light)) {
				AreaLight3D *l = Object::cast_to<AreaLight3D>(light);
				if (use_physical_light_units) {
					energy *= (1.0 / Math::PI * 2.0);
				}
				Vector3 area_vec_x = xf.basis.get_column(Vector3::AXIS_X).normalized() * l->get_area_size().x;
				Vector3 area_vec_y = xf.basis.get_column(Vector3::AXIS_Y).normalized() * l->get_area_size().y;
				if (l->is_area_normalizing_energy()) {
					float surface_area = l->get_area_size().x * l->get_area_size().y;
					energy /= surface_area;
				}
				AreaLightAtlasTexture tex;
				if (l->get_area_texture().is_valid()) {
					tex = area_light_atlas_textures[l->get_area_texture()];
				}
				lightmapper->add_area_light(light->get_name(), light->get_bake_mode() == Light3D::BAKE_STATIC, xf.origin, -xf.basis.get_column(Vector3::AXIS_Z).normalized(), linear_color, energy, indirect_energy, l->get_param(Light3D::PARAM_RANGE), l->get_param(Light3D::PARAM_ATTENUATION), area_vec_x, area_vec_y, l->get_param(Light3D::PARAM_SIZE), l->get_param(Light3D::PARAM_SHADOW_BLUR), tex.texture_rect, tex.max_mipmap);
			}
		}
		for (int i = 0; i < probes_found.size(); i++) {
			lightmapper->add_probe(probes_found[i]);
		}
	}

	Ref<Image> environment_image;
	Basis environment_transform;

	// Add everything to lightmapper
	if (environment_mode != ENVIRONMENT_MODE_DISABLED) {
		if (in_bake_step) {
			in_bake_step(4.1, RTR("Preparing Environment"), in_bake_userdata, true);
		}

		environment_transform = get_global_transform().basis;

		switch (environment_mode) {
			case ENVIRONMENT_MODE_DISABLED: {
				//nothing
			} break;
			case ENVIRONMENT_MODE_SCENE: {
				Ref<World3D> world = get_world_3d();
				if (world.is_valid()) {
					Ref<Environment> env = world->get_environment();
					if (env.is_null()) {
						env = world->get_fallback_environment();
					}

					if (env.is_valid()) {
						environment_image = RS::get_singleton()->environment_bake_panorama(env->get_rid(), true, Size2i(128, 64));
						environment_transform = Basis::from_euler(env->get_sky_rotation()).inverse();
					}
				}
			} break;
			case ENVIRONMENT_MODE_CUSTOM_SKY: {
				if (environment_custom_sky.is_valid()) {
					environment_image = RS::get_singleton()->sky_bake_panorama(environment_custom_sky->get_rid(), environment_custom_energy, true, Size2i(128, 64));
				}

			} break;
			case ENVIRONMENT_MODE_CUSTOM_COLOR: {
				environment_image.instantiate();
				environment_image->initialize_data(128, 64, false, Image::FORMAT_RGBAF);
				Color c = environment_custom_color;
				c.r *= environment_custom_energy;
				c.g *= environment_custom_energy;
				c.b *= environment_custom_energy;
				environment_image->fill(c);

			} break;
		}
	}

	float exposure_normalization = 1.0;
	if (camera_attributes.is_valid()) {
		exposure_normalization = camera_attributes->get_exposure_multiplier();
		if (use_physical_light_units) {
			exposure_normalization = camera_attributes->calculate_exposure_normalization();
		}
	}

	Lightmapper::BakeError bake_err = lightmapper->bake(Lightmapper::BakeQuality(bake_quality), use_denoiser, denoiser_strength, denoiser_range, bounces,
			bounce_indirect_energy, bias, max_texture_size, directional, shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE, use_texture_for_bounces,
			Lightmapper::GenerateProbes(gen_probes), environment_image, environment_transform, _lightmap_bake_step_function, &bsud, exposure_normalization, (supersampling_enabled ? supersampling_factor : 1));

	if (bake_err == Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_MAX_SIZE) {
		return BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL;
	} else if (bake_err == Lightmapper::BAKE_ERROR_LIGHTMAP_CANT_PRE_BAKE_MESHES) {
		return BAKE_ERROR_MESHES_INVALID;
	} else if (bake_err == Lightmapper::BAKE_ERROR_ATLAS_TOO_SMALL) {
		return BAKE_ERROR_ATLAS_TOO_SMALL;
	} else if (bake_err == Lightmapper::BAKE_ERROR_USER_ABORTED) {
		return BAKE_ERROR_USER_ABORTED;
	} else if (bake_err == Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT) {
		return BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT;
	}

	// POSTBAKE: Save Textures.
	TypedArray<TextureLayered> lightmap_textures;
	TypedArray<TextureLayered> shadowmask_textures;

	const String texture_filename = in_image_data_path.get_basename();
	const int shadowmask_texture_count = lightmapper->get_shadowmask_texture_count();
	const bool save_shadowmask = shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && shadowmask_texture_count > 0;

	// Save the lightmap atlases.
	BakeError save_err = _save_and_reimport_atlas_textures(lightmapper, texture_filename, lightmap_textures, false);
	RETURN_VALUE_IF(save_err != BAKE_ERROR_OK, save_err);

	if (save_shadowmask) {
		// Save the shadowmask atlases.
		save_err = _save_and_reimport_atlas_textures(lightmapper, texture_filename + "_shadow", shadowmask_textures, true);
		RETURN_VALUE_IF(save_err != BAKE_ERROR_OK, save_err);
	}

	// POSTBAKE: Save Light Data.
	Ref<LightmapGIData> gi_data;

	if (get_light_data().is_valid()) {
		gi_data = get_light_data();
		set_light_data(Ref<LightmapGIData>()); // Clear.
		gi_data->clear();

	} else {
		gi_data.instantiate();
	}

	gi_data->set_lightmap_textures(lightmap_textures);

	if (save_shadowmask) {
		gi_data->set_shadowmask_textures(shadowmask_textures);
	} else {
		gi_data->clear_shadowmask_textures();
	}

	gi_data->set_uses_spherical_harmonics(directional);
	gi_data->_set_uses_packed_directional(directional); // New SH lightmaps are packed automatically.

	for (int i = 0; i < lightmapper->get_bake_mesh_count(); i++) {
		Dictionary d = lightmapper->get_bake_mesh_userdata(i);
		EntityPath np = d["path"];
		int32_t subindex = -1;
		if (d.has("subindex")) {
			subindex = d["subindex"];
		}

		Rect2 uv_scale = lightmapper->get_bake_mesh_uv_scale(i);
		int slice_index = lightmapper->get_bake_mesh_texture_slice(i);
		gi_data->add_user(np, uv_scale, slice_index, subindex);
	}

	int probe_count = lightmapper->get_bake_probe_count();

	// Probe SH may change between bakes.
	LocalVector<Color> probe_sh;
	LocalVector<Vector3> probe_points;
	probe_sh.resize(probe_count * 9);
	probe_points.resize(probe_count);

	uint32_t bake_probe_hash = HASH_MURMUR3_SEED;
	for (int i = 0; i < probe_count; i++) {
		// Calculate the hash from probe positions.
		Vector3 point = lightmapper->get_bake_probe_point(i);
		bake_probe_hash = hash_murmur3_one_double(point.x, bake_probe_hash);
		bake_probe_hash = hash_murmur3_one_double(point.y, bake_probe_hash);
		bake_probe_hash = hash_murmur3_one_double(point.z, bake_probe_hash);

		probe_points[i] = point;
		Vector<Color> colors = lightmapper->get_bake_probe_sh(i);
		CONTINUE_IF(colors.size() != 9);
		for (int j = 0; j < 9; j++) {
			probe_sh[i * 9 + j] = colors[j];
		}
	}

	// If the probe hash doesn't match, build the BSP tree from scratch.
	if (bake_probe_hash != gi_data->get_lightprobe_hash()) {
		// Obtain solved simplices.
		if (in_bake_step) {
			in_bake_step(0.8, RTR("Generating Probe Volumes"), in_bake_userdata, true);
		}

		Vector<Delaunay3D::OutputSimplex> solved_simplices = Delaunay3D::tetrahedralize(Vector<Vector3>(probe_points));
		int64_t simplex_count = solved_simplices.size();

		LocalVector<BSPSimplex> bsp_simplices;
		LocalVector<Plane> bsp_planes;
		LocalVector<int32_t> bsp_simplex_indices;
		PackedInt32Array tetrahedrons;

		for (int i = 0; i < simplex_count; i++) {
			//Prepare a special representation of the simplex, which uses a BSP Tree
			BSPSimplex bsp_simplex;
			for (int j = 0; j < 4; j++) {
				bsp_simplex.vertices[j] = solved_simplices[i].points[j];
			}
			for (int j = 0; j < 4; j++) {
				static const int face_order[4][3] = {
					{ 0, 1, 2 },
					{ 0, 2, 3 },
					{ 0, 1, 3 },
					{ 1, 2, 3 }
				};
				Vector3 a = probe_points[solved_simplices[i].points[face_order[j][0]]];
				Vector3 b = probe_points[solved_simplices[i].points[face_order[j][1]]];
				Vector3 c = probe_points[solved_simplices[i].points[face_order[j][2]]];

				//store planes in an array, but ensure they are reused, to speed up processing

				Plane p(a, b, c);
				int plane_index = -1;
				for (uint32_t k = 0; k < bsp_planes.size(); k++) {
					if (bsp_planes[k].is_equal_approx_any_side(p)) {
						plane_index = k;
						break;
					}
				}

				if (plane_index == -1) {
					plane_index = bsp_planes.size();
					bsp_planes.push_back(p);
				}

				bsp_simplex.planes[j] = plane_index;

				//also fill simplex array
				tetrahedrons.push_back(solved_simplices[i].points[j]);
			}

			bsp_simplex_indices.push_back(bsp_simplices.size());
			bsp_simplices.push_back(bsp_simplex);
		}

//#define DEBUG_SIMPLICES_AS_OBJ_FILE
#ifdef DEBUG_SIMPLICES_AS_OBJ_FILE
		{
			Ref<FileAccess> f = FileAccess::open("res://bsp.obj", FileAccess::WRITE);
			for (uint32_t i = 0; i < bsp_simplices.size(); i++) {
				f->store_line("o Simplex" + itos(i));
				for (int j = 0; j < 4; j++) {
					f->store_line(vformat("v %f %f %f", probe_points[bsp_simplices[i].vertices[j]].x, probe_points[bsp_simplices[i].vertices[j]].y, probe_points[bsp_simplices[i].vertices[j]].z));
				}
				static const int face_order[4][3] = {
					{ 1, 2, 3 },
					{ 1, 3, 4 },
					{ 1, 2, 4 },
					{ 2, 3, 4 }
				};

				for (int j = 0; j < 4; j++) {
					f->store_line(vformat("f %d %d %d", 4 * i + face_order[j][0], 4 * i + face_order[j][1], 4 * i + face_order[j][2]));
				}
			}
		}
#endif

		LocalVector<BSPNode> bsp_nodes;
		LocalVector<int32_t> planes_tested;
		planes_tested.resize(bsp_planes.size());
		for (int &index : planes_tested) {
			index = 0x7FFFFFFF;
		}

		if (in_bake_step) {
			in_bake_step(0.9, RTR("Generating Probe Acceleration Structures"), in_bake_userdata, true);
		}

		// Compute a BSP tree of the simplices, so it's easy to find the exact one.
		_compute_bsp_tree(probe_points, bsp_planes, planes_tested, bsp_simplices, bsp_simplex_indices, bsp_nodes);

		PackedInt32Array bsp_array;
		bsp_array.resize(bsp_nodes.size() * 6); // six 32 bits values used for each BSP node
		{
			float *fptr = (float *)bsp_array.ptrw();
			int32_t *iptr = (int32_t *)bsp_array.ptrw();
			for (uint32_t i = 0; i < bsp_nodes.size(); i++) {
				fptr[i * 6 + 0] = bsp_nodes[i].plane.normal.x;
				fptr[i * 6 + 1] = bsp_nodes[i].plane.normal.y;
				fptr[i * 6 + 2] = bsp_nodes[i].plane.normal.z;
				fptr[i * 6 + 3] = bsp_nodes[i].plane.d;
				iptr[i * 6 + 4] = bsp_nodes[i].over;
				iptr[i * 6 + 5] = bsp_nodes[i].under;
			}
//#define DEBUG_BSP_TREE
#ifdef DEBUG_BSP_TREE
			Ref<FileAccess> f = FileAccess::open("res://bsp.txt", FileAccess::WRITE);
			for (uint32_t i = 0; i < bsp_nodes.size(); i++) {
				f->store_line(itos(i) + " - plane: " + bsp_nodes[i].plane + " over: " + itos(bsp_nodes[i].over) + " under: " + itos(bsp_nodes[i].under));
			}
#endif
		}

		gi_data->set_capture_data(bounds, interior, Vector<Vector3>(probe_points), Vector<Color>(probe_sh), tetrahedrons, bsp_array, exposure_normalization, bake_probe_hash);
	} else {
		gi_data->set_capture_data(bounds, interior, Vector<Vector3>(probe_points), Vector<Color>(probe_sh), gi_data->get_capture_tetrahedra(), gi_data->get_capture_bsp_tree(), exposure_normalization, bake_probe_hash);
	}

	gi_data->set_path(in_image_data_path, true);
	Error err = ResourceSaver::save(gi_data);

	if (err != OK) {
		return BAKE_ERROR_CANT_CREATE_IMAGE;
	}

	set_light_data(gi_data);
	update_configuration_warnings();

	return BAKE_ERROR_OK;
}

void LightmapGI::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POST_ENTER_STAGE: {
			if (light_data.is_valid()) {
				RETURN_IF_MSG(
						light_data->is_using_spherical_harmonics() && !light_data->_is_using_packed_directional(),
						vformat(
								"%s (%s): The directional lightmap textures are stored in a format that isn't supported anymore. Please bake lightmaps again to make lightmaps display from this node again.",
								get_light_data()->get_path(), get_name()));

				if (last_owner && last_owner != get_owner()) {
					light_data->clear_users();
				}

				_assign_lightmaps();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			last_owner = get_owner();

			if (light_data.is_valid()) {
				_clear_lightmaps();
			}
		} break;
	}
}

void LightmapGI::_assign_lightmaps() {
	RETURN_IF(light_data.is_null());

	Vector<String> missing_node_paths;

	for (int i = 0; i < light_data->get_user_count(); i++) {
		EntityPath user_path = light_data->get_user_path(i);
		Entity *node = get_entity_or_null(user_path);
		if (!node) {
			missing_node_paths.push_back(String(user_path));
			continue;
		}
		int instance_idx = light_data->get_user_sub_instance(i);
		if (instance_idx >= 0) {
			RID instance_id = node->call("get_bake_mesh_instance", instance_idx);
			if (instance_id.is_valid()) {
				RS::get_singleton()->instance_geometry_set_lightmap(instance_id, get_instance(), light_data->get_user_lightmap_uv_scale(i), light_data->get_user_lightmap_slice_index(i));
			}
		} else {
			VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(node);
			CONTINUE_IF(!vi);
			RS::get_singleton()->instance_geometry_set_lightmap(vi->get_instance(), get_instance(), light_data->get_user_lightmap_uv_scale(i), light_data->get_user_lightmap_slice_index(i));
		}
	}

	if (!missing_node_paths.is_empty()) {
		String missing_paths_text;
		if (missing_node_paths.size() <= 3) {
			missing_paths_text = String(", ").join(missing_node_paths);
		} else {
			missing_paths_text = vformat("%s and %d more", String(", ").join(missing_node_paths.slice(0, 3)), missing_node_paths.size() - 3);
		}
		PRINT_WARNING(vformat("%s couldn't find previously baked nodes and needs a rebake (missing nodes: %s).", get_name(), missing_paths_text));
	}
}

void LightmapGI::_clear_lightmaps() {
	RETURN_IF(light_data.is_null());
	for (int i = 0; i < light_data->get_user_count(); i++) {
		Entity *node = get_entity_or_null(light_data->get_user_path(i));
		if (!node) {
			continue;
		}
		int instance_idx = light_data->get_user_sub_instance(i);
		if (instance_idx >= 0) {
			RID instance_id = node->call("get_bake_mesh_instance", instance_idx);
			if (instance_id.is_valid()) {
				RS::get_singleton()->instance_geometry_set_lightmap(instance_id, RID(), Rect2(), 0);
			}
		} else {
			VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(node);
			CONTINUE_IF(!vi);
			RS::get_singleton()->instance_geometry_set_lightmap(vi->get_instance(), RID(), Rect2(), 0);
		}
	}
}

void LightmapGI::set_light_data(const Ref<LightmapGIData> &in_data_arg) {
	if (light_data.is_valid()) {
		if (is_inside_stage()) {
			_clear_lightmaps();
		}
		set_base(RID());
	}
	light_data = in_data_arg;

	if (light_data.is_valid()) {
		set_base(light_data->get_rid());
		if (is_inside_stage()) {
			_assign_lightmaps();
		}
		light_data->update_shadowmask_mode(shadowmask_mode);
		light_data->update_specular_intensity(specular_intensity);
	}

	update_gizmos();
}

Ref<LightmapGIData> LightmapGI::get_light_data() const {
	return light_data;
}

void LightmapGI::set_bake_quality(BakeQuality in_quality) {
	bake_quality = in_quality;
}

LightmapGI::BakeQuality LightmapGI::get_bake_quality() const {
	return bake_quality;
}

AABB LightmapGI::get_aabb() const {
	return AABB();
}

void LightmapGI::set_use_denoiser(bool in_enable) {
	use_denoiser = in_enable;
	notify_property_list_changed();
}

bool LightmapGI::is_using_denoiser() const {
	return use_denoiser;
}

void LightmapGI::set_denoiser_strength(float in_denoiser_strength) {
	denoiser_strength = in_denoiser_strength;
}

float LightmapGI::get_denoiser_strength() const {
	return denoiser_strength;
}

void LightmapGI::set_denoiser_range(int in_denoiser_range) {
	denoiser_range = in_denoiser_range;
}

int LightmapGI::get_denoiser_range() const {
	return denoiser_range;
}

void LightmapGI::set_directional(bool in_enable) {
	directional = in_enable;

	notify_property_list_changed();
}

bool LightmapGI::is_directional() const {
	return directional;
}

void LightmapGI::set_shadowmask_mode(LightmapGIData::ShadowmaskMode in_mode) {
	shadowmask_mode = in_mode;
	if (light_data.is_valid()) {
		light_data->update_shadowmask_mode(in_mode);
	}

	update_configuration_warnings();
}

LightmapGIData::ShadowmaskMode LightmapGI::get_shadowmask_mode() const {
	return shadowmask_mode;
}

void LightmapGI::set_use_texture_for_bounces(bool in_enable) {
	use_texture_for_bounces = in_enable;
}

bool LightmapGI::is_using_texture_for_bounces() const {
	return use_texture_for_bounces;
}

void LightmapGI::set_interior(bool in_enable) {
	interior = in_enable;
}

bool LightmapGI::is_interior() const {
	return interior;
}

void LightmapGI::set_environment_mode(EnvironmentMode in_mode) {
	environment_mode = in_mode;
	notify_property_list_changed();
}

LightmapGI::EnvironmentMode LightmapGI::get_environment_mode() const {
	return environment_mode;
}

void LightmapGI::set_environment_custom_sky(const Ref<Sky> &in_sky) {
	environment_custom_sky = in_sky;
}

Ref<Sky> LightmapGI::get_environment_custom_sky() const {
	return environment_custom_sky;
}

void LightmapGI::set_environment_custom_color(const Color &in_color) {
	environment_custom_color = in_color;
}

Color LightmapGI::get_environment_custom_color() const {
	return environment_custom_color;
}

void LightmapGI::set_environment_custom_energy(float in_energy) {
	environment_custom_energy = in_energy;
}

float LightmapGI::get_environment_custom_energy() const {
	return environment_custom_energy;
}

void LightmapGI::set_bounces(int in_bounces) {
	RETURN_IF(in_bounces < 0 || in_bounces > 16);
	bounces = in_bounces;
}

int LightmapGI::get_bounces() const {
	return bounces;
}

void LightmapGI::set_bounce_indirect_energy(float in_indirect_energy) {
	RETURN_IF(in_indirect_energy < 0.0);
	bounce_indirect_energy = in_indirect_energy;
}

float LightmapGI::get_bounce_indirect_energy() const {
	return bounce_indirect_energy;
}

void LightmapGI::set_bias(float in_bias) {
	RETURN_IF(in_bias < 0.00001);
	bias = in_bias;
}

float LightmapGI::get_bias() const {
	return bias;
}

void LightmapGI::set_texel_scale(float in_multiplier) {
	RETURN_IF(in_multiplier < (0.01 - CMP_EPSILON));
	texel_scale = in_multiplier;
}

float LightmapGI::get_texel_scale() const {
	return texel_scale;
}

void LightmapGI::set_max_texture_size(int in_size_arg) {
	RETURN_IF_MSG(in_size_arg < 2048, vformat("The LightmapGI maximum texture size supplied (%d) is too small. The minimum allowed value is 2048.", in_size_arg));
	RETURN_IF_MSG(in_size_arg > 16384, vformat("The LightmapGI maximum texture size supplied (%d) is too large. The maximum allowed value is 16384.", in_size_arg));
	max_texture_size = in_size_arg;
}

int LightmapGI::get_max_texture_size() const {
	return max_texture_size;
}

void LightmapGI::set_supersampling_enabled(bool in_enable) {
	supersampling_enabled = in_enable;

	notify_property_list_changed();
}

bool LightmapGI::is_supersampling_enabled() const {
	return supersampling_enabled;
}

void LightmapGI::set_supersampling_factor(float in_factor) {
	RETURN_IF(in_factor < 1);

	supersampling_factor = in_factor;
}

float LightmapGI::get_supersampling_factor() const {
	return supersampling_factor;
}

void LightmapGI::set_generate_probes(GenerateProbes in_generate_probes) {
	gen_probes = in_generate_probes;
}

LightmapGI::GenerateProbes LightmapGI::get_generate_probes() const {
	return gen_probes;
}

void LightmapGI::set_camera_attributes(const Ref<CameraAttributes> &in_camera_attributes) {
	camera_attributes = in_camera_attributes;
}

Ref<CameraAttributes> LightmapGI::get_camera_attributes() const {
	return camera_attributes;
}

float LightmapGI::get_specular_intensity() const {
	return specular_intensity;
}

void LightmapGI::set_specular_intensity(float in_strength) {
	specular_intensity = in_strength;

	if (light_data.is_valid()) {
		light_data->update_specular_intensity(in_strength);
	}
}

PackedStringArray LightmapGI::get_configuration_warnings() const {
	PackedStringArray warnings = VisualInstance3D::get_configuration_warnings();

#ifdef MODULE_LIGHTMAPPER_RENDERING_DEVICE_ENABLED
	if (!DisplaySystem::get_singleton()->can_create_rendering_device()) {
		warnings.push_back(vformat(RTR("Lightmaps can only be baked from a GPU that supports the RenderingDevice backends.\nYour GPU (%s) does not support RenderingDevice, as it does not support Vulkan, Direct3D 12, or Metal.\nLightmap baking will not be available on this device, although rendering existing baked lightmaps will work."), RenderingSystem::get_singleton()->get_video_adapter_name()));
		return warnings;
	}

	if (shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && light_data.is_valid() && !light_data->has_shadowmask_textures()) {
		warnings.push_back(RTR("The lightmap has no baked shadowmask textures. Please rebake with the Shadowmask Mode set to anything other than None."));
	}

#elif defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	warnings.push_back(vformat(RTR("Lightmaps cannot be baked on %s. Rendering existing baked lightmaps will still work."), OS::get_singleton()->get_name()));
#else
	warnings.push_back(RTR("Lightmaps cannot be baked, as the `lightmapper_rendering_device` module was disabled at compile-time. Rendering existing baked lightmaps will still work."));
#endif

	return warnings;
}

void LightmapGI::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "supersampling_factor") {
		if (!supersampling_enabled) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "environment_custom_sky") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_SKY) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "environment_custom_color") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_COLOR) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "environment_custom_energy") {
		if (environment_mode != ENVIRONMENT_MODE_CUSTOM_COLOR && environment_mode != ENVIRONMENT_MODE_CUSTOM_SKY) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "denoiser_strength") {
		if (!use_denoiser) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "denoiser_range") {
		if (!use_denoiser) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
	if (in_property.name == "specular_intensity") {
		if (!directional) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void LightmapGI::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_light_data", "data"), &LightmapGI::set_light_data);
	ClassRegistry::bind_method(D_METHOD("get_light_data"), &LightmapGI::get_light_data);

	ClassRegistry::bind_method(D_METHOD("set_bake_quality", "bake_quality"), &LightmapGI::set_bake_quality);
	ClassRegistry::bind_method(D_METHOD("get_bake_quality"), &LightmapGI::get_bake_quality);

	ClassRegistry::bind_method(D_METHOD("set_bounces", "bounces"), &LightmapGI::set_bounces);
	ClassRegistry::bind_method(D_METHOD("get_bounces"), &LightmapGI::get_bounces);

	ClassRegistry::bind_method(D_METHOD("set_bounce_indirect_energy", "bounce_indirect_energy"), &LightmapGI::set_bounce_indirect_energy);
	ClassRegistry::bind_method(D_METHOD("get_bounce_indirect_energy"), &LightmapGI::get_bounce_indirect_energy);

	ClassRegistry::bind_method(D_METHOD("set_generate_probes", "subdivision"), &LightmapGI::set_generate_probes);
	ClassRegistry::bind_method(D_METHOD("get_generate_probes"), &LightmapGI::get_generate_probes);

	ClassRegistry::bind_method(D_METHOD("set_bias", "bias"), &LightmapGI::set_bias);
	ClassRegistry::bind_method(D_METHOD("get_bias"), &LightmapGI::get_bias);

	ClassRegistry::bind_method(D_METHOD("set_environment_mode", "mode"), &LightmapGI::set_environment_mode);
	ClassRegistry::bind_method(D_METHOD("get_environment_mode"), &LightmapGI::get_environment_mode);

	ClassRegistry::bind_method(D_METHOD("set_environment_custom_sky", "sky"), &LightmapGI::set_environment_custom_sky);
	ClassRegistry::bind_method(D_METHOD("get_environment_custom_sky"), &LightmapGI::get_environment_custom_sky);

	ClassRegistry::bind_method(D_METHOD("set_environment_custom_color", "color"), &LightmapGI::set_environment_custom_color);
	ClassRegistry::bind_method(D_METHOD("get_environment_custom_color"), &LightmapGI::get_environment_custom_color);

	ClassRegistry::bind_method(D_METHOD("set_environment_custom_energy", "energy"), &LightmapGI::set_environment_custom_energy);
	ClassRegistry::bind_method(D_METHOD("get_environment_custom_energy"), &LightmapGI::get_environment_custom_energy);

	ClassRegistry::bind_method(D_METHOD("set_texel_scale", "texel_scale"), &LightmapGI::set_texel_scale);
	ClassRegistry::bind_method(D_METHOD("get_texel_scale"), &LightmapGI::get_texel_scale);

	ClassRegistry::bind_method(D_METHOD("set_max_texture_size", "max_texture_size"), &LightmapGI::set_max_texture_size);
	ClassRegistry::bind_method(D_METHOD("get_max_texture_size"), &LightmapGI::get_max_texture_size);

	ClassRegistry::bind_method(D_METHOD("set_supersampling_enabled", "enable"), &LightmapGI::set_supersampling_enabled);
	ClassRegistry::bind_method(D_METHOD("is_supersampling_enabled"), &LightmapGI::is_supersampling_enabled);

	ClassRegistry::bind_method(D_METHOD("set_supersampling_factor", "factor"), &LightmapGI::set_supersampling_factor);
	ClassRegistry::bind_method(D_METHOD("get_supersampling_factor"), &LightmapGI::get_supersampling_factor);

	ClassRegistry::bind_method(D_METHOD("set_use_denoiser", "use_denoiser"), &LightmapGI::set_use_denoiser);
	ClassRegistry::bind_method(D_METHOD("is_using_denoiser"), &LightmapGI::is_using_denoiser);

	ClassRegistry::bind_method(D_METHOD("set_denoiser_strength", "denoiser_strength"), &LightmapGI::set_denoiser_strength);
	ClassRegistry::bind_method(D_METHOD("get_denoiser_strength"), &LightmapGI::get_denoiser_strength);

	ClassRegistry::bind_method(D_METHOD("set_denoiser_range", "denoiser_range"), &LightmapGI::set_denoiser_range);
	ClassRegistry::bind_method(D_METHOD("get_denoiser_range"), &LightmapGI::get_denoiser_range);

	ClassRegistry::bind_method(D_METHOD("set_interior", "enable"), &LightmapGI::set_interior);
	ClassRegistry::bind_method(D_METHOD("is_interior"), &LightmapGI::is_interior);

	ClassRegistry::bind_method(D_METHOD("set_directional", "directional"), &LightmapGI::set_directional);
	ClassRegistry::bind_method(D_METHOD("is_directional"), &LightmapGI::is_directional);

	ClassRegistry::bind_method(D_METHOD("set_shadowmask_mode", "mode"), &LightmapGI::set_shadowmask_mode);
	ClassRegistry::bind_method(D_METHOD("get_shadowmask_mode"), &LightmapGI::get_shadowmask_mode);

	ClassRegistry::bind_method(D_METHOD("set_use_texture_for_bounces", "use_texture_for_bounces"), &LightmapGI::set_use_texture_for_bounces);
	ClassRegistry::bind_method(D_METHOD("is_using_texture_for_bounces"), &LightmapGI::is_using_texture_for_bounces);

	ClassRegistry::bind_method(D_METHOD("set_camera_attributes", "camera_attributes"), &LightmapGI::set_camera_attributes);
	ClassRegistry::bind_method(D_METHOD("get_camera_attributes"), &LightmapGI::get_camera_attributes);

	ClassRegistry::bind_method(D_METHOD("set_specular_intensity", "specular_intensity"), &LightmapGI::set_specular_intensity);
	ClassRegistry::bind_method(D_METHOD("get_specular_intensity"), &LightmapGI::get_specular_intensity);

	//	ClassRegistry::bind_method(D_METHOD("bake", "from_node"), &LightmapGI::bake, DEFVAL(Variant()));

	ADD_GROUP("Tweaks", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "quality", PROPERTY_HINT_ENUM, "Low,Medium,High,Ultra"), "set_bake_quality", "get_bake_quality");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "supersampling"), "set_supersampling_enabled", "is_supersampling_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "supersampling_factor", PROPERTY_HINT_RANGE, "1,8,1"), "set_supersampling_factor", "get_supersampling_factor");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bounces", PROPERTY_HINT_RANGE, "0,6,1,or_greater"), "set_bounces", "get_bounces");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bounce_indirect_energy", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_bounce_indirect_energy", "get_bounce_indirect_energy");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "directional"), "set_directional", "is_directional");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "specular_intensity", PROPERTY_HINT_RANGE, "0,10,0.01"), "set_specular_intensity", "get_specular_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadowmask_mode", PROPERTY_HINT_ENUM, "None,Replace,Overlay"), "set_shadowmask_mode", "get_shadowmask_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_texture_for_bounces"), "set_use_texture_for_bounces", "is_using_texture_for_bounces");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "interior"), "set_interior", "is_interior");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_denoiser"), "set_use_denoiser", "is_using_denoiser");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "denoiser_strength", PROPERTY_HINT_RANGE, "0.001,0.2,0.001,or_greater"), "set_denoiser_strength", "get_denoiser_strength");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "denoiser_range", PROPERTY_HINT_RANGE, "1,20"), "set_denoiser_range", "get_denoiser_range");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bias", PROPERTY_HINT_RANGE, "0.00001,0.1,0.00001,or_greater"), "set_bias", "get_bias");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "texel_scale", PROPERTY_HINT_RANGE, "0.01,100.0,0.01"), "set_texel_scale", "get_texel_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_texture_size", PROPERTY_HINT_RANGE, "2048,16384,1"), "set_max_texture_size", "get_max_texture_size");
	ADD_GROUP("Environment", "environment_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "environment_mode", PROPERTY_HINT_ENUM, "Disabled,Scene,Custom Sky,Custom Color"), "set_environment_mode", "get_environment_mode");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "environment_custom_sky", PROPERTY_HINT_RESOURCE_TYPE, Sky::get_static_class_name()), "set_environment_custom_sky", "get_environment_custom_sky");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "environment_custom_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_environment_custom_color", "get_environment_custom_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "environment_custom_energy", PROPERTY_HINT_RANGE, "0,64,0.01"), "set_environment_custom_energy", "get_environment_custom_energy");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "camera_attributes", PROPERTY_HINT_RESOURCE_TYPE, "CameraAttributesPractical,CameraAttributesPhysical"), "set_camera_attributes", "get_camera_attributes");

	ADD_GROUP("Gen Probes", "generate_probes_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "generate_probes_subdiv", PROPERTY_HINT_ENUM, "Disabled,4,8,16,32"), "set_generate_probes", "get_generate_probes");
	ADD_GROUP("Data", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "light_data", PROPERTY_HINT_RESOURCE_TYPE, LightmapGIData::get_static_class_name()), "set_light_data", "get_light_data");

	BIND_ENUM_VALUE(BAKE_QUALITY_LOW);
	BIND_ENUM_VALUE(BAKE_QUALITY_MEDIUM);
	BIND_ENUM_VALUE(BAKE_QUALITY_HIGH);
	BIND_ENUM_VALUE(BAKE_QUALITY_ULTRA);

	BIND_ENUM_VALUE(GENERATE_PROBES_DISABLED);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_4);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_8);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_16);
	BIND_ENUM_VALUE(GENERATE_PROBES_SUBDIV_32);

	BIND_ENUM_VALUE(BAKE_ERROR_OK);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_SCENE_ROOT);
	BIND_ENUM_VALUE(BAKE_ERROR_FOREIGN_DATA);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_LIGHTMAPPER);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_SAVE_PATH);
	BIND_ENUM_VALUE(BAKE_ERROR_NO_MESHES);
	BIND_ENUM_VALUE(BAKE_ERROR_MESHES_INVALID);
	BIND_ENUM_VALUE(BAKE_ERROR_CANT_CREATE_IMAGE);
	BIND_ENUM_VALUE(BAKE_ERROR_USER_ABORTED);
	BIND_ENUM_VALUE(BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_LIGHTMAP_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_ATLAS_TOO_SMALL);
	BIND_ENUM_VALUE(BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT);

	BIND_ENUM_VALUE(ENVIRONMENT_MODE_DISABLED);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_SCENE);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_CUSTOM_SKY);
	BIND_ENUM_VALUE(ENVIRONMENT_MODE_CUSTOM_COLOR);
}

LightmapGI::LightmapGI() {
}
