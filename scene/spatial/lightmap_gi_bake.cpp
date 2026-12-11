/**************************************************************************/
/*  lightmap_gi_bake.cpp                                                  */

#include "core/config/project_settings.h"
#include "core/io/resource_saver.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/environment.h"
#include "scene/resources/sky.h"
#include "scene/resources/spatial/world_spatial.h"
#include "scene/spatial/lightmap_area_atlas.h"
#include "scene/spatial/lightmap_atlas_export.h"
#include "scene/spatial/lightmap_bake_geometry.h"
#include "scene/spatial/lightmap_bake_job.h"
#include "scene/spatial/lightmap_bake_lights.h"
#include "scene/spatial/lightmap_gi.h"
#include "scene/spatial/lightmap_probe_grid.h"
#include "scene/spatial/lightmap_probe_volume.h"
#include "systems/rendering/rendering_system.h"

struct LightmapBakedTextures {
	TypedArray<TextureLayered> lightmaps;
	TypedArray<TextureLayered> shadowmasks;
	bool has_shadowmasks = false;
};

// Fills in the probes to bake, on top of the ones placed by hand.
static void lightmap_add_grid_probes(LightmapBakeJob &r_job, int in_divisions) {
	LightmapProbeGrid grid(r_job.bounds, in_divisions);
	r_job.bounds = grid.get_bounds();

	const int mesh_data_size = r_job.mesh_data.size();
	for (int i = 0; i < mesh_data_size; i++) {
		const float p = (float)(i) / mesh_data_size;
		r_job.progress.report(0.3 + p * 0.1, vformat(RTR("Creating probes from mesh %d/%d"), i, mesh_data_size), false);
		grid.add_triangles(r_job.mesh_data[i].points);
	}
	grid.append_probes(r_job.scene.probes);
}

// The order matters to the lightmapper: atlas, meshes, lights, then probes.
static void lightmap_feed(const LightmapBakeJob &in_job) {
	Lightmapper &lightmapper = **in_job.lightmapper;
	const LightmapAreaAtlas atlas(in_job.scene.lights);
	lightmapper.add_area_light_atlas(atlas.get_size(), atlas.get_mipmaps(), atlas.render());

	for (const Lightmapper::MeshData &mesh : in_job.mesh_data) {
		lightmapper.add_mesh(mesh);
	}
	LightmapLightFeed feed(lightmapper, atlas, in_job.use_physical_light_units);
	for (const LightmapBakeLight &light : in_job.scene.lights) {
		feed.add(light);
	}
	for (const Vector3 &probe : in_job.scene.probes) {
		lightmapper.add_probe(probe);
	}
}

static LightmapGI::BakeError lightmap_bake_result(Lightmapper::BakeError in_error) {
	switch (in_error) {
		case Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_MAX_SIZE:
			return LightmapGI::BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL;
		case Lightmapper::BAKE_ERROR_LIGHTMAP_CANT_PRE_BAKE_MESHES:
			return LightmapGI::BAKE_ERROR_MESHES_INVALID;
		case Lightmapper::BAKE_ERROR_ATLAS_TOO_SMALL:
			return LightmapGI::BAKE_ERROR_ATLAS_TOO_SMALL;
		case Lightmapper::BAKE_ERROR_USER_ABORTED:
			return LightmapGI::BAKE_ERROR_USER_ABORTED;
		case Lightmapper::BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT:
			return LightmapGI::BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT;
		default:
			return LightmapGI::BAKE_ERROR_OK;
	}
}

static void lightmap_store_textures(LightmapGIData &r_data, const LightmapBakedTextures &in_textures, bool in_directional) {
	r_data.set_lightmap_textures(in_textures.lightmaps);
	if (in_textures.has_shadowmasks) {
		r_data.set_shadowmask_textures(in_textures.shadowmasks);
	} else {
		r_data.clear_shadowmask_textures();
	}
	r_data.set_uses_spherical_harmonics(in_directional);
	// New SH lightmaps are packed automatically.
	r_data._set_uses_packed_directional(in_directional);
}

static void lightmap_store_users(LightmapGIData &r_data, const Lightmapper &in_lightmapper) {
	for (int i = 0; i < in_lightmapper.get_bake_mesh_count(); i++) {
		const Dictionary owner = in_lightmapper.get_bake_mesh_userdata(i);
		const EntityPath path = owner["path"];
		int32_t subindex = -1;
		if (owner.has("subindex")) {
			subindex = owner["subindex"];
		}
		r_data.add_user(path, in_lightmapper.get_bake_mesh_uv_scale(i), in_lightmapper.get_bake_mesh_texture_slice(i), subindex);
	}
}

// Takes the baked probes. Returns a hash of their positions.
static uint32_t lightmap_read_probes(const Lightmapper &in_lightmapper, LocalVector<Vector3> &r_points, LocalVector<Color> &r_sh) {
	const int probe_count = in_lightmapper.get_bake_probe_count();
	r_sh.resize(probe_count * 9);
	r_points.resize(probe_count);

	uint32_t hash = HASH_MURMUR3_SEED;
	for (int i = 0; i < probe_count; i++) {
		const Vector3 point = in_lightmapper.get_bake_probe_point(i);
		hash = hash_murmur3_one_double(point.x, hash);
		hash = hash_murmur3_one_double(point.y, hash);
		hash = hash_murmur3_one_double(point.z, hash);
		r_points[i] = point;

		const Vector<Color> colors = in_lightmapper.get_bake_probe_sh(i);
		CONTINUE_IF(colors.size() != 9);
		for (int j = 0; j < 9; j++) {
			r_sh[i * 9 + j] = colors[j];
		}
	}
	return hash;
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

	LightmapBakeJob job;
	job.lightmapper = lightmapper;
	job.progress = { in_bake_step, in_bake_userdata };
	job.progress.report(0.0, RTR("Finding meshes, lights and probes"), true);
	lightmap_scan_scene(*this, in_from_node ? in_from_node : get_parent(), job.scene);
	if (job.scene.meshes.is_empty()) {
		return BAKE_ERROR_NO_MESHES;
	}

	BakeError result = _prepare_meshes(job);
	if (result != BAKE_ERROR_OK) {
		return result;
	}
	_place_probes(job);
	result = _run_bake(job);
	if (result != BAKE_ERROR_OK) {
		return result;
	}
	return _store_bake(job, in_image_data_path);
}

LightmapGI::BakeError LightmapGI::_prepare_meshes(LightmapBakeJob &r_job) const {
	const int mesh_count = r_job.scene.meshes.size();
	for (int m_i = 0; m_i < mesh_count; m_i++) {
		const float p = (float)(m_i) / mesh_count;
		r_job.progress.report(p * 0.1, vformat(RTR("Preparing geometry %d/%d"), m_i, mesh_count), false);

		const LightmapBakeMesh &mesh = r_job.scene.meshes[m_i];
		const Size2i lightmap_size = lightmap_bake_size(mesh.mesh->get_lightmap_size_hint(), mesh.lightmap_scale, texel_scale, supersampling.enabled ? supersampling.factor : 1.0);
		RETURN_VALUE_IF(lightmap_size.x == 0 || lightmap_size.y == 0, BAKE_ERROR_LIGHTMAP_TOO_SMALL);

		const TypedArray<Image> images = lightmap_render_uv2(mesh, lightmap_size);
		RETURN_VALUE_IF(images.is_empty(), BAKE_ERROR_CANT_CREATE_IMAGE);
		r_job.mesh_data.push_back(lightmap_mesh_data(mesh, images, lightmap_size, r_job.bounds));
	}
	return BAKE_ERROR_OK;
}

void LightmapGI::_place_probes(LightmapBakeJob &r_job) const {
	r_job.progress.report(0.3, RTR("Creating probes"), true);

	// The bounds have to hold the hand placed probes too.
	AABB &bounds = r_job.bounds;
	for (const Vector3 &probe : r_job.scene.probes) {
		bounds.expand_to(probe);
	}
	bounds.grow_by(bounds.size.length() * 0.001);

	if (gen_probes == GENERATE_PROBES_DISABLED) {
		for (int i = 0; i < 8; i++) {
			r_job.scene.probes.push_back(bounds.get_endpoint(i));
		}
		return;
	}
	static const int divisions[] = { 0, 4, 8, 16, 32 };
	lightmap_add_grid_probes(r_job, divisions[gen_probes]);
}

// The panorama that lights the scene from outside, in this node's orientation.
Ref<Image> LightmapGI::_render_environment(Basis &r_transform) const {
	const Size2i panorama_size(128, 64);
	Ref<Image> panorama;
	r_transform = get_global_transform().basis;

	if (environment.mode == ENVIRONMENT_MODE_SCENE) {
		const Ref<World3D> world = get_world_3d();
		if (world.is_null()) {
			return panorama;
		}
		Ref<Environment> scene_environment = world->get_environment();
		if (scene_environment.is_null()) {
			scene_environment = world->get_fallback_environment();
		}
		if (scene_environment.is_valid()) {
			panorama = RS::get_singleton()->environment_bake_panorama(scene_environment->get_rid(), true, panorama_size);
			r_transform = Basis::from_euler(scene_environment->get_sky_rotation()).inverse();
		}
	} else if (environment.mode == ENVIRONMENT_MODE_CUSTOM_SKY) {
		if (environment.sky.is_valid()) {
			panorama = RS::get_singleton()->sky_bake_panorama(environment.sky->get_rid(), environment.energy, true, panorama_size);
		}
	} else {
		Color color = environment.color;
		color.r *= environment.energy;
		color.g *= environment.energy;
		color.b *= environment.energy;
		panorama.instantiate();
		panorama->initialize_data(panorama_size.x, panorama_size.y, false, Image::FORMAT_RGBAF);
		panorama->fill(color);
	}
	return panorama;
}

LightmapGI::BakeError LightmapGI::_run_bake(LightmapBakeJob &r_job) const {
	r_job.use_physical_light_units = GET_PROJECT_SETTING("rendering/lights_and_shadows/use_physical_light_units");
	r_job.progress.report(0.4, RTR("Preparing Lightmapper"), true);
	lightmap_feed(r_job);

	Ref<Image> panorama;
	Basis panorama_transform;
	if (environment.mode != ENVIRONMENT_MODE_DISABLED) {
		r_job.progress.report(4.1, RTR("Preparing Environment"), true);
		panorama = _render_environment(panorama_transform);
	}

	if (camera_attributes.is_valid()) {
		r_job.exposure_normalization = r_job.use_physical_light_units ? camera_attributes->calculate_exposure_normalization() : camera_attributes->get_exposure_multiplier();
	}

	LightmapProgressSlice slice{ r_job.progress };
	const Lightmapper::BakeError error = r_job.lightmapper->bake(Lightmapper::BakeQuality(bake_quality), denoiser.enabled, denoiser.strength, denoiser.range, bounces,
			bounce_indirect_energy, bias, max_texture_size, directional, shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE, use_texture_for_bounces,
			Lightmapper::GenerateProbes(gen_probes), panorama, panorama_transform, &LightmapProgressSlice::forward, &slice, r_job.exposure_normalization, (supersampling.enabled ? supersampling.factor : 1));
	return lightmap_bake_result(error);
}

LightmapGI::BakeError LightmapGI::_save_atlases(const LightmapBakeJob &in_job, const String &in_path, LightmapBakedTextures &r_textures) const {
	LightmapAtlasExport target = { in_path.get_basename(), false, supersampling.enabled, supersampling.factor };
	const int shadowmask_texture_count = in_job.lightmapper->get_shadowmask_texture_count();
	r_textures.has_shadowmasks = shadowmask_mode != LightmapGIData::SHADOWMASK_MODE_NONE && shadowmask_texture_count > 0;

	BakeError save_err = lightmap_export_atlas(in_job.lightmapper, target, r_textures.lightmaps);
	RETURN_VALUE_IF(save_err != BAKE_ERROR_OK, save_err);

	if (r_textures.has_shadowmasks) {
		target.base_name += "_shadow";
		target.is_shadowmask = true;
		save_err = lightmap_export_atlas(in_job.lightmapper, target, r_textures.shadowmasks);
		RETURN_VALUE_IF(save_err != BAKE_ERROR_OK, save_err);
	}
	return BAKE_ERROR_OK;
}

LightmapGIData::CaptureData LightmapGI::_build_capture_data(const LightmapBakeJob &in_job, const LightmapGIData &in_previous) const {
	LocalVector<Vector3> points;
	LocalVector<Color> sh;

	LightmapGIData::CaptureData capture;
	capture.lightprobe_hash = lightmap_read_probes(**in_job.lightmapper, points, sh);
	capture.bounds = in_job.bounds;
	capture.interior = interior;
	capture.points = Vector<Vector3>(points);
	capture.sh = Vector<Color>(sh);
	capture.baked_exposure = in_job.exposure_normalization;

	// The volume depends only on where the probes are, so unmoved ones keep it.
	if (capture.lightprobe_hash == in_previous.get_lightprobe_hash()) {
		capture.tetrahedra = in_previous.get_capture_tetrahedra();
		capture.bsp_tree = in_previous.get_capture_bsp_tree();
	} else {
		const LightmapProbeVolume volume = lightmap_build_probe_volume(points, in_job.progress);
		capture.tetrahedra = volume.tetrahedra;
		capture.bsp_tree = volume.bsp_tree;
	}
	return capture;
}

LightmapGI::BakeError LightmapGI::_store_bake(const LightmapBakeJob &in_job, const String &in_path) {
	LightmapBakedTextures textures;
	const BakeError result = _save_atlases(in_job, in_path, textures);
	if (result != BAKE_ERROR_OK) {
		return result;
	}

	Ref<LightmapGIData> gi_data = get_light_data();
	if (gi_data.is_valid()) {
		// Taken off the node while it changes, and shown again once saved.
		set_light_data(Ref<LightmapGIData>());
		gi_data->clear();
	} else {
		gi_data.instantiate();
	}

	lightmap_store_textures(**gi_data, textures, directional);
	lightmap_store_users(**gi_data, **in_job.lightmapper);
	gi_data->set_capture_data(_build_capture_data(in_job, **gi_data));

	gi_data->set_path(in_path, true);
	if (ResourceSaver::save(gi_data) != OK) {
		return BAKE_ERROR_CANT_CREATE_IMAGE;
	}

	set_light_data(gi_data);
	update_configuration_warnings();
	return BAKE_ERROR_OK;
}
