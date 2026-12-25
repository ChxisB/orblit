/**************************************************************************/
/*  renderer_scene_cull.cpp                                               */

#include "renderer_scene_cull.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/geometry_spatial.h"
#include "core/object/callable_mp.h"
#include "core/object/worker_thread_pool.h"
#include "systems/rendering/rendering_light_culler.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_default.h"

#ifndef XR_DISABLED
#include "systems/xr/xr_interface.h"
#endif

#ifndef SPATIAL_DISABLED
static float get_halton_value(int in_index, int in_base) {
	float f = 1;
	float r = 0;
	while (in_index > 0) {
		f = f / static_cast<float>(in_base);
		r = r + f * (in_index % in_base);
		in_index = in_index / in_base;
	}
	return r * 2.0f - 1.0f;
}
#endif // SPATIAL_DISABLED

namespace SceneCullSlots {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::InstanceData Slot;
typedef RendererSceneCull::InstanceGeometryData GeometryData;

// The packed slot exists only while the instance is indexed in its scenario.
Slot *of(Inst *in_inst) {
	if (in_inst->scenario && in_inst->array_index >= 0) {
		return &in_inst->scenario->instance_data[in_inst->array_index];
	}
	return nullptr;
}

void set_flag(Inst *in_inst, uint32_t in_flag, bool in_on) {
	Slot *slot = of(in_inst);
	if (slot == nullptr) {
		return;
	}
	if (in_on) {
		slot->flags |= in_flag;
	} else {
		slot->flags &= ~in_flag;
	}
}

bool holds_geometry(const Inst *in_inst) {
	return ((1 << in_inst->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) && in_inst->base_data;
}

// Runs the call on the renderer's geometry instance. False when the instance should have one and has none.
template <typename Call>
bool with_geometry(Inst *in_inst, Call in_call) {
	if (!holds_geometry(in_inst)) {
		return true;
	}
	GeometryData *geom = static_cast<GeometryData *>(in_inst->base_data);
	RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
	in_call(*geom->geometry_instance);
	return true;
}

// Lights that shine on a shadow caster redraw their shadow when the caster changes.
void dirty_light_shadows(const GeometryData &in_geom) {
	if (!in_geom.can_cast_shadows) {
		return;
	}
	for (const Inst *light_inst : in_geom.lights) {
		static_cast<RendererSceneCull::InstanceLightData *>(light_inst->base_data)->make_shadow_dirty();
	}
}

} // namespace SceneCullSlots

void RendererSceneCull::tick() {
	if (_interpolation_data.interpolation_enabled) {
		update_interpolation_tick(true);
	}
}

void RendererSceneCull::pre_draw(bool in_will_draw) {
	if (_interpolation_data.interpolation_enabled) {
		update_interpolation_frame(in_will_draw);
	}
}

/* CAMERA API */

RID RendererSceneCull::camera_allocate() {
	return camera_owner.allocate_rid();
}
void RendererSceneCull::camera_initialize(RID in_rid) {
	camera_owner.initialize_rid(in_rid);
}

void RendererSceneCull::camera_set_perspective(RID in_camera, float in_fovy_degrees, float in_z_near, float in_z_far) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->type = Camera::PERSPECTIVE;
	camera->fov = in_fovy_degrees;
	camera->znear = in_z_near;
	camera->zfar = in_z_far;
	camera->offsets.clear();
	camera->projections.clear();
}

void RendererSceneCull::camera_set_orthogonal(RID in_camera, float in_size_arg, float in_z_near, float in_z_far) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->type = Camera::ORTHOGONAL;
	camera->size = in_size_arg;
	camera->znear = in_z_near;
	camera->zfar = in_z_far;
	camera->offsets.clear();
	camera->projections.clear();
}

void RendererSceneCull::camera_set_frustum(RID in_camera, float in_size_arg, Vector2 in_offset_arg, float in_z_near, float in_z_far) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->type = Camera::FRUSTUM;
	camera->size = in_size_arg;
	camera->offset = in_offset_arg;
	camera->znear = in_z_near;
	camera->zfar = in_z_far;
	camera->offsets.clear();
	camera->projections.clear();
}

void RendererSceneCull::camera_set_xr_projections(RID in_camera, TypedArray<Projection> in_projections, TypedArray<Transform3D> in_offsets) {
	RETURN_IF(in_projections.is_empty());
	bool has_offsets = !in_offsets.is_empty();
	RETURN_IF(has_offsets && in_offsets.size() != in_projections.size());

	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->type = Camera::XR;
	camera->offsets.resize(in_projections.size());
	camera->projections.resize(in_projections.size());
	for (int i = 0; i < in_projections.size(); i++) {
		if (has_offsets) {
			camera->offsets[i] = in_offsets[i];
		} else {
			camera->offsets[i] = Transform3D();
		}
		camera->projections[i] = in_projections[i];
	}
}

void RendererSceneCull::camera_set_transform(RID in_camera, const Transform3D &in_transform) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);

	camera->transform = in_transform.orthonormalized();
}

void RendererSceneCull::camera_set_cull_mask(RID in_camera, uint32_t in_layers) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);

	camera->visible_layers = in_layers;
}

void RendererSceneCull::camera_set_environment(RID in_camera, RID in_env) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->env = in_env;
}

void RendererSceneCull::camera_set_camera_attributes(RID in_camera, RID in_attributes) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->attributes = in_attributes;
}

void RendererSceneCull::camera_set_compositor(RID in_camera, RID in_compositor) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->compositor = in_compositor;
}

void RendererSceneCull::camera_set_use_vertical_aspect(RID in_camera, bool in_enable) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);
	camera->vaspect = in_enable;
}

bool RendererSceneCull::is_camera(RID in_camera) const {
	return camera_owner.owns(in_camera);
}

#ifndef XR_DISABLED
bool RendererSceneCull::is_xr_camera(RID in_camera) const {
	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_VALUE_IF_NULL(camera, false);
	return camera->type == Camera::XR;
}
#endif

/* OCCLUDER API */

RID RendererSceneCull::occluder_allocate() {
	return RendererSceneOcclusionCull::get_singleton()->occluder_allocate();
}

void RendererSceneCull::occluder_initialize(RID in_rid) {
	RendererSceneOcclusionCull::get_singleton()->occluder_initialize(in_rid);
}

void RendererSceneCull::occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) {
	RendererSceneOcclusionCull::get_singleton()->occluder_set_mesh(in_occluder, in_vertices, in_indices_arg);
}

/* SCENARIO API */

namespace SceneCullLinks {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::InstanceData Slot;

enum class Dir { JOIN,
	SPLIT };

template <Dir D>
void track(HashSet<Inst *> &set, Inst *member) {
	if (D == Dir::JOIN) {
		set.insert(member);
	} else {
		set.erase(member);
	}
}

bool is_geometry(const Inst *inst) {
	return (1 << inst->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK;
}

void raise(Inst *geom, uint32_t flag) {
	SceneCullSlots::set_flag(geom, flag, true);
}

// Counts users of a feature on a geometry. True when the count crossed zero.
template <Dir D>
bool bump(uint32_t &count, const char *in_underflow_message) {
	if (D == Dir::JOIN) {
		return ++count == 1;
	}
#ifdef DEBUG_ENABLED
	if (count == 0) {
		PRINT_ERROR(in_underflow_message);
	}
#endif
	return --count == 0;
}

template <Dir D>
void link_light(Inst *geom, Inst *light_inst) {
	auto *light = static_cast<RendererSceneCull::InstanceLightData *>(light_inst->base_data);
	auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(geom->base_data);
	if (!(light->cull_mask & geom->layer_mask)) {
		return;
	}

	track<D>(data->lights, light_inst);
	track<D>(light->geometries, geom);
	if (data->can_cast_shadows) {
		light->make_shadow_dirty();
	}
	raise(geom, Slot::FLAG_GEOM_LIGHTING_DIRTY);

	if (light->uses_projector && bump<D>(data->projector_count, "geom->projector_count==0 - BUG!")) {
		raise(geom, Slot::FLAG_GEOM_PROJECTOR_SOFTSHADOW_DIRTY);
	}
	if (light->uses_softshadow && bump<D>(data->softshadow_count, "geom->softshadow_count==0 - BUG!")) {
		raise(geom, Slot::FLAG_GEOM_PROJECTOR_SOFTSHADOW_DIRTY);
	}
}

template <Dir D>
void link_reflection_probe(Inst *geom, Inst *probe_inst) {
	if (D == Dir::JOIN && !(geom->layer_mask & RSG::light_storage->reflection_probe_get_reflection_mask(probe_inst->base))) {
		return;
	}
	auto *probe = static_cast<RendererSceneCull::InstanceReflectionProbeData *>(probe_inst->base_data);
	auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(geom->base_data);

	track<D>(data->reflection_probes, probe_inst);
	track<D>(probe->geometries, geom);
	raise(geom, Slot::FLAG_GEOM_REFLECTION_DIRTY);
}

template <Dir D>
void link_decal(Inst *geom, Inst *decal_inst) {
	auto *decal = static_cast<RendererSceneCull::InstanceDecalData *>(decal_inst->base_data);
	auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(geom->base_data);
	if (!(decal->cull_mask & geom->layer_mask)) {
		return;
	}

	track<D>(data->decals, decal_inst);
	track<D>(decal->geometries, geom);
	raise(geom, Slot::FLAG_GEOM_DECAL_DIRTY);
}

// Only dynamic objects take their ambient light from a lightmap probe grid.
template <Dir D>
void link_lightmap(RendererSceneCull *self, Inst *geom, Inst *lightmap_inst) {
	if (!geom->dynamic_gi) {
		return;
	}
	auto *lightmap = static_cast<RendererSceneCull::InstanceLightmapData *>(lightmap_inst->base_data);
	auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(geom->base_data);

	track<D>(data->lightmap_captures, lightmap_inst);
	track<D>(lightmap->geometries, geom);
	if (D == Dir::JOIN) {
		raise(geom, Slot::FLAG_LIGHTMAP_CAPTURE);
	} else if (Slot *slot = SceneCullSlots::of(geom)) {
		if (data->lightmap_captures.is_empty()) {
			slot->flags &= ~Slot::FLAG_LIGHTMAP_CAPTURE;
		}
	}
	self->_instance_queue_update(geom, false, false);
}

template <Dir D>
void link_voxel_gi(Inst *geom, Inst *gi_inst) {
	auto *gi = static_cast<RendererSceneCull::InstanceVoxelGIData *>(gi_inst->base_data);
	auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(geom->base_data);

	track<D>(data->voxel_gi_instances, gi_inst);
	track<D>(geom->dynamic_gi ? gi->dynamic_geometries : gi->geometries, geom);
	raise(geom, Slot::FLAG_GEOM_VOXEL_GI_DIRTY);
}

template <Dir D>
void link_particle_collision(Inst *particles, Inst *collision_inst) {
	auto *collision = static_cast<RendererSceneCull::InstanceParticlesCollisionData *>(collision_inst->base_data);
	if (!(collision->cull_mask & particles->layer_mask)) {
		return;
	}
	if (D == Dir::JOIN) {
		RSG::particles_storage->particles_add_collision(particles->base, collision->instance);
	} else {
		RSG::particles_storage->particles_remove_collision(particles->base, collision->instance);
	}
}

// Pairing is symmetric in what it touches, so one walk serves both directions.
template <Dir D>
void relate(RendererSceneCull *self, Inst *first, Inst *second) {
	// Base types are ordered so the container type is always the larger one.
	Inst *small = first->base_type > second->base_type ? second : first;
	Inst *large = small == first ? second : first;
	const uint32_t mask = self->geometry_instance_pair_mask;
	const bool small_is_geometry = is_geometry(small);

	switch (large->base_type) {
		case RenderingSystemEnums::INSTANCE_LIGHT:
			if (small_is_geometry) {
				link_light<D>(small, large);
			}
			break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
			if (small_is_geometry && (mask & (1 << RenderingSystemEnums::INSTANCE_REFLECTION_PROBE))) {
				link_reflection_probe<D>(small, large);
			}
			break;
		case RenderingSystemEnums::INSTANCE_DECAL:
			if (small_is_geometry && (mask & (1 << RenderingSystemEnums::INSTANCE_DECAL))) {
				link_decal<D>(small, large);
			}
			break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP:
			if (small_is_geometry) {
				link_lightmap<D>(self, small, large);
			}
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			if (small_is_geometry && (mask & (1 << RenderingSystemEnums::INSTANCE_VOXEL_GI))) {
				link_voxel_gi<D>(small, large);
			} else if (small->base_type == RenderingSystemEnums::INSTANCE_LIGHT) {
				track<D>(static_cast<RendererSceneCull::InstanceVoxelGIData *>(large->base_data)->lights, small);
			}
			break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION:
			if (small->base_type == RenderingSystemEnums::INSTANCE_PARTICLES) {
				link_particle_collision<D>(small, large);
			}
			break;
		default:
			break;
	}
}

} // namespace SceneCullLinks

void RendererSceneCull::_instance_pair(Instance *in_A, Instance *in_B) {
	SceneCullLinks::relate<SceneCullLinks::Dir::JOIN>(singleton, in_A, in_B);
}

void RendererSceneCull::_instance_unpair(Instance *in_A, Instance *in_B) {
	SceneCullLinks::relate<SceneCullLinks::Dir::SPLIT>(singleton, in_A, in_B);
}

RID RendererSceneCull::scenario_allocate() {
	return scenario_owner.allocate_rid();
}
void RendererSceneCull::scenario_initialize(RID in_rid) {
	scenario_owner.initialize_rid(in_rid);

	Scenario *scenario = scenario_owner.get_or_null(in_rid);
	scenario->self = in_rid;

	scenario->reflection_probe_shadow_atlas = RSG::light_storage->shadow_atlas_create();
	RSG::light_storage->shadow_atlas_set_size(scenario->reflection_probe_shadow_atlas, 1024); //make enough shadows for close distance, don't bother with rest
	const int quadrant_subdivisions[4] = { 4, 4, 4, 8 };
	for (int quadrant = 0; quadrant < 4; quadrant++) {
		RSG::light_storage->shadow_atlas_set_quadrant_subdivision(scenario->reflection_probe_shadow_atlas, quadrant, quadrant_subdivisions[quadrant]);
	}

	scenario->reflection_atlas = RSG::light_storage->reflection_atlas_create();

	scenario->instance_aabbs.set_page_pool(&instance_aabb_page_pool);
	scenario->instance_data.set_page_pool(&instance_data_page_pool);
	scenario->instance_visibility.set_page_pool(&instance_visibility_data_page_pool);

	RendererSceneOcclusionCull::get_singleton()->add_scenario(in_rid);
}

void RendererSceneCull::scenario_set_environment(RID in_scenario, RID in_environment) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	scenario->environment = in_environment;
}

void RendererSceneCull::scenario_set_camera_attributes(RID in_scenario, RID in_camera_attributes) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	scenario->camera_attributes = in_camera_attributes;
}

void RendererSceneCull::scenario_set_compositor(RID in_scenario, RID in_compositor) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	scenario->compositor = in_compositor;
}

void RendererSceneCull::scenario_set_fallback_environment(RID in_scenario, RID in_environment) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	scenario->fallback_environment = in_environment;
}

void RendererSceneCull::scenario_set_reflection_atlas_size(RID in_scenario, int in_reflection_size, int in_reflection_count) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	RSG::light_storage->reflection_atlas_set_size(scenario->reflection_atlas, in_reflection_size, in_reflection_count);
}

bool RendererSceneCull::is_scenario(RID in_scenario) const {
	return scenario_owner.owns(in_scenario);
}

RID RendererSceneCull::scenario_get_environment(RID in_scenario) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_VALUE_IF_NULL(scenario, RID());
	return scenario->environment;
}

void RendererSceneCull::scenario_remove_viewport_visibility_mask(RID in_scenario, RID in_viewport) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	if (!scenario->viewport_visibility_masks.has(in_viewport)) {
		return;
	}

	uint64_t mask = scenario->viewport_visibility_masks[in_viewport];
	scenario->used_viewport_visibility_bits &= ~mask;
	scenario->viewport_visibility_masks.erase(in_viewport);
}

void RendererSceneCull::scenario_add_viewport_visibility_mask(RID in_scenario, RID in_viewport) {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_IF_NULL(scenario);
	RETURN_IF(scenario->viewport_visibility_masks.has(in_viewport));

	uint64_t new_mask = 1;
	while (new_mask & scenario->used_viewport_visibility_bits) {
		new_mask <<= 1;
	}

	if (new_mask == 0) {
		PRINT_ERROR("Only 64 viewports per scenario allowed when using visibility ranges.");
		new_mask = ((uint64_t)1) << 63;
	}

	scenario->viewport_visibility_masks[in_viewport] = new_mask;
	scenario->used_viewport_visibility_bits |= new_mask;
}

/* INSTANCING API */

void RendererSceneCull::_instance_queue_update(Instance *in_instance, bool in_update_aabb, bool in_update_dependencies) const {
	if (in_update_aabb) {
		in_instance->update_aabb = true;
	}
	if (in_update_dependencies) {
		in_instance->update_dependencies = true;
	}

	if (in_instance->update_item.in_list()) {
		return;
	}

	_instance_update_list.add(&in_instance->update_item);
}

RID RendererSceneCull::instance_allocate() {
	return instance_owner.allocate_rid();
}
void RendererSceneCull::instance_initialize(RID in_rid) {
	instance_owner.initialize_rid(in_rid);
	Instance *instance = instance_owner.get_or_null(in_rid);
	instance->self = in_rid;
}

void RendererSceneCull::_instance_update_mesh_instance(Instance *in_instance) const {
	bool needs_instance = RSG::mesh_storage->mesh_needs_instance(in_instance->base, in_instance->skeleton.is_valid());
	if (needs_instance != in_instance->mesh_instance.is_valid()) {
		if (needs_instance) {
			in_instance->mesh_instance = RSG::mesh_storage->mesh_instance_create(in_instance->base);

		} else {
			RSG::mesh_storage->mesh_instance_free(in_instance->mesh_instance);
			in_instance->mesh_instance = RID();
		}

		InstanceGeometryData *geom = static_cast<InstanceGeometryData *>(in_instance->base_data);
		geom->geometry_instance->set_mesh_instance(in_instance->mesh_instance);

		if (in_instance->scenario && in_instance->array_index >= 0) {
			InstanceData &idata = in_instance->scenario->instance_data[in_instance->array_index];
			if (in_instance->mesh_instance.is_valid()) {
				idata.flags |= InstanceData::FLAG_USES_MESH_INSTANCE;
			} else {
				idata.flags &= ~InstanceData::FLAG_USES_MESH_INSTANCE;
			}
		}
	}

	if (in_instance->mesh_instance.is_valid()) {
		RSG::mesh_storage->mesh_instance_set_skeleton(in_instance->mesh_instance, in_instance->skeleton);
	}
}

namespace SceneCullBase {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::Scenario Scene;
typedef RendererSceneCull::InstanceLightData LightData;
typedef RendererSceneCull::InstanceVoxelGIData VoxelGIData;
typedef RendererSceneCull::InstanceGeometryData GeometryData;

// Unpairing has to empty these sets before an instance leaves its scenario or loses its base.
void check_unpaired([[maybe_unused]] uint32_t in_leftover_count, [[maybe_unused]] const char *in_message) {
#ifdef DEBUG_ENABLED
	if (in_leftover_count) {
		PRINT_ERROR(in_message);
	}
#endif
}

// The scenario may be null when the instance only loses its base.
void leave_light_lists(Scene *in_scenario, Inst *in_inst, LightData *in_light) {
	if (in_scenario && in_inst->visible && RSG::light_storage->light_get_type(in_inst->base) != RenderingSystemEnums::LIGHT_DIRECTIONAL && in_light->bake_mode == RenderingSystemEnums::LIGHT_BAKE_DYNAMIC) {
		in_scenario->dynamic_lights.erase(in_light->instance);
	}
	check_unpaired(in_light->geometries.size(), "BUG, indexing did not unpair geometries from light.");
	if (in_scenario && in_light->D) {
		in_scenario->directional_lights.erase(in_light->D);
		in_light->D = nullptr;
	}
}

void leave_voxel_gi_lists(RendererSceneCull &io_cull, VoxelGIData *in_voxel_gi) {
	check_unpaired(in_voxel_gi->geometries.size(), "BUG, indexing did not unpair geometries from VoxelGI.");
	check_unpaired(in_voxel_gi->lights.size(), "BUG, indexing did not unpair lights from VoxelGI.");
	if (in_voxel_gi->update_element.in_list()) {
		io_cull.voxel_gi_update_list.remove(&in_voxel_gi->update_element);
	}
}

void release_reflection_probe(RendererSceneCull &io_cull, Inst *in_inst) {
	auto *probe = static_cast<RendererSceneCull::InstanceReflectionProbeData *>(in_inst->base_data);
	RSG::light_storage->reflection_probe_instance_free(probe->instance);
	if (probe->update_list.in_list()) {
		io_cull.reflection_probe_render_list.remove(&probe->update_list);
	}
}

void release_lightmap(RendererSceneCull &io_cull, Inst *in_inst) {
	auto *lightmap = static_cast<RendererSceneCull::InstanceLightmapData *>(in_inst->base_data);
	//erase dependencies, since no longer a lightmap
	while (lightmap->users.begin()) {
		io_cull.instance_geometry_set_lightmap((*lightmap->users.begin())->self, RID(), Rect2(), 0);
	}
	RSG::light_storage->lightmap_instance_free(lightmap->instance);
}

void release_typed_data(RendererSceneCull &io_cull, Inst *in_inst) {
	Scene *scenario = in_inst->scenario;
	switch (in_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_MESH:
		case RenderingSystemEnums::INSTANCE_MULTIMESH:
		case RenderingSystemEnums::INSTANCE_PARTICLES:
			io_cull.scene_render->geometry_instance_free(static_cast<GeometryData *>(in_inst->base_data)->geometry_instance);
			break;
		case RenderingSystemEnums::INSTANCE_LIGHT: {
			auto *light = static_cast<LightData *>(in_inst->base_data);
			leave_light_lists(scenario, in_inst, light);
			RSG::light_storage->light_instance_free(light->instance);
		} break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION:
			RSG::utilities->free(static_cast<RendererSceneCull::InstanceParticlesCollisionData *>(in_inst->base_data)->instance);
			break;
		case RenderingSystemEnums::INSTANCE_FOG_VOLUME:
			io_cull.scene_render->free(static_cast<RendererSceneCull::InstanceFogVolumeData *>(in_inst->base_data)->instance);
			break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
			release_reflection_probe(io_cull, in_inst);
			break;
		case RenderingSystemEnums::INSTANCE_DECAL:
			RSG::texture_storage->decal_instance_free(static_cast<RendererSceneCull::InstanceDecalData *>(in_inst->base_data)->instance);
			break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP:
			release_lightmap(io_cull, in_inst);
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI: {
			auto *voxel_gi = static_cast<VoxelGIData *>(in_inst->base_data);
			leave_voxel_gi_lists(io_cull, voxel_gi);
			io_cull.scene_render->free(voxel_gi->probe_instance);
		} break;
		case RenderingSystemEnums::INSTANCE_OCCLUDER:
			if (scenario && in_inst->visible) {
				RendererSceneOcclusionCull::get_singleton()->scenario_remove_instance(scenario->self, in_inst->self);
			}
			break;
		default:
			break; // Notifiers hold no resources.
	}
}

// Frees everything the current base created, so the instance can take a new one.
void release_base(RendererSceneCull &io_cull, Inst *in_inst) {
	if (in_inst->scenario && in_inst->indexer_id.is_valid()) {
		io_cull._unpair_instance(in_inst);
	}

	if (in_inst->mesh_instance.is_valid()) {
		RSG::mesh_storage->mesh_instance_free(in_inst->mesh_instance);
		in_inst->mesh_instance = RID();
		// no need to set instance data flag here, as it was freed above
	}

	release_typed_data(io_cull, in_inst);

	if (in_inst->base_data) {
		heap_delete(in_inst->base_data);
		in_inst->base_data = nullptr;
	}
	in_inst->materials.clear();
}

void attach_light(Inst *io_inst, RID in_base) {
	LightData *light = heap_new(LightData);
	if (io_inst->scenario && RSG::light_storage->light_get_type(in_base) == RenderingSystemEnums::LIGHT_DIRECTIONAL) {
		light->D = io_inst->scenario->directional_lights.push_back(io_inst);
	}
	light->instance = RSG::light_storage->light_instance_create(in_base);
	io_inst->base_data = light;
}

// Gives a new geometry instance the state the instance already holds.
void copy_state_to_geometry(RenderGeometryInstance &out_target, Inst &in_source) {
	out_target.set_skeleton(in_source.skeleton);
	out_target.set_material_override(in_source.material_override);
	out_target.set_material_overlay(in_source.material_overlay);
	out_target.set_surface_materials(in_source.materials);
	out_target.set_transform(in_source.transform, in_source.aabb, in_source.transformed_aabb);
	out_target.set_layer_mask(in_source.layer_mask);
	out_target.set_pivot_data(in_source.sorting_offset, in_source.use_aabb_center);
	out_target.set_lod_bias(in_source.lod_bias);
	out_target.set_extra_cull_margin(in_source.extra_margin);
	out_target.set_transparency(in_source.transparency);
	out_target.set_use_baked_light(in_source.baked_light);
	out_target.set_use_dynamic_gi(in_source.dynamic_gi);
	out_target.set_use_lightmap(RID(), in_source.lightmap_uv_scale, in_source.lightmap_slice_index);
	out_target.set_instance_shader_uniforms_offset(in_source.instance_uniforms.location());
	out_target.set_cast_double_sided_shadows(in_source.cast_shadows == RenderingSystemEnums::SHADOW_CASTING_SETTING_DOUBLE_SIDED);
	if (in_source.lightmap_sh.size() == 9) {
		out_target.set_lightmap_capture(in_source.lightmap_sh.ptr());
	}
}

// Instances waiting on this one as their visibility parent now point at its slot.
void adopt_visibility_dependents(Inst *in_parent) {
	for (Inst *dep_instance : in_parent->visibility_dependencies) {
		CONTINUE_IF(dep_instance->array_index == -1);
		CONTINUE_IF(dep_instance->scenario->instance_data[dep_instance->array_index].parent_array_index != -1);
		dep_instance->scenario->instance_data[dep_instance->array_index].parent_array_index = in_parent->array_index;
	}
}

// False when the renderer gave no geometry instance, which leaves the instance without a base.
bool attach_geometry(RendererSceneCull &io_cull, Inst *io_inst, RID in_base) {
	GeometryData *geom = heap_new(GeometryData);
	io_inst->base_data = geom;
	geom->geometry_instance = io_cull.scene_render->geometry_instance_create(in_base);

	RETURN_VALUE_IF_NULL(geom->geometry_instance, false);

	copy_state_to_geometry(*geom->geometry_instance, *io_inst);
	adopt_visibility_dependents(io_inst);
	return true;
}

void attach_voxel_gi(RendererSceneCull &io_cull, Inst *io_inst, RID in_base) {
	VoxelGIData *voxel_gi = heap_new(VoxelGIData);
	io_inst->base_data = voxel_gi;
	voxel_gi->owner = io_inst;

	if (io_inst->scenario && !voxel_gi->update_element.in_list()) {
		io_cull.voxel_gi_update_list.add(&voxel_gi->update_element);
	}
	voxel_gi->probe_instance = io_cull.scene_render->voxel_gi_instance_create(in_base);
}

// Builds the type specific data. False when the base cannot be used.
bool attach_typed_data(RendererSceneCull &io_cull, Inst *io_inst, RID in_base) {
	switch (io_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_NONE:
			PRINT_ERROR_ONCE("unimplemented base type encountered in renderer scene cull");
			return false;
		case RenderingSystemEnums::INSTANCE_LIGHT:
			attach_light(io_inst, in_base);
			break;
		case RenderingSystemEnums::INSTANCE_MESH:
		case RenderingSystemEnums::INSTANCE_MULTIMESH:
		case RenderingSystemEnums::INSTANCE_PARTICLES:
			return attach_geometry(io_cull, io_inst, in_base);
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION: {
			auto *collision = heap_new(RendererSceneCull::InstanceParticlesCollisionData);
			collision->instance = RSG::particles_storage->particles_collision_instance_create(in_base);
			RSG::particles_storage->particles_collision_instance_set_active(collision->instance, io_inst->visible);
			io_inst->base_data = collision;
		} break;
		case RenderingSystemEnums::INSTANCE_FOG_VOLUME: {
			auto *volume = heap_new(RendererSceneCull::InstanceFogVolumeData);
			volume->instance = io_cull.scene_render->fog_volume_instance_create(in_base);
			io_cull.scene_render->fog_volume_instance_set_active(volume->instance, io_inst->visible);
			io_inst->base_data = volume;
		} break;
		case RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER: {
			auto *notifier = heap_new(RendererSceneCull::InstanceVisibilityNotifierData);
			notifier->base = in_base;
			io_inst->base_data = notifier;
		} break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE: {
			auto *probe = heap_new(RendererSceneCull::InstanceReflectionProbeData);
			probe->owner = io_inst;
			io_inst->base_data = probe;
			probe->instance = RSG::light_storage->reflection_probe_instance_create(in_base);
		} break;
		case RenderingSystemEnums::INSTANCE_DECAL: {
			auto *decal = heap_new(RendererSceneCull::InstanceDecalData);
			decal->owner = io_inst;
			io_inst->base_data = decal;
			decal->instance = RSG::texture_storage->decal_instance_create(in_base);
			RSG::texture_storage->decal_instance_set_sorting_offset(decal->instance, io_inst->sorting_offset);
		} break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP: {
			auto *lightmap = heap_new(RendererSceneCull::InstanceLightmapData);
			io_inst->base_data = lightmap;
			lightmap->instance = RSG::light_storage->lightmap_instance_create(in_base);
		} break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			attach_voxel_gi(io_cull, io_inst, in_base);
			break;
		case RenderingSystemEnums::INSTANCE_OCCLUDER:
			if (io_inst->scenario) {
				RendererSceneOcclusionCull::get_singleton()->scenario_set_instance(io_inst->scenario->self, io_inst->self, in_base, io_inst->transform, io_inst->visible);
			}
			break;
		default:
			break;
	}
	return true;
}

// False when the new base was rejected.
bool attach_base(RendererSceneCull &io_cull, Inst *io_inst, RID in_base) {
	io_inst->base_type = RSG::utilities->get_base_type(in_base);

	// fix up a specific malfunctioning case before the switch, so it can be handled
	if (io_inst->base_type == RenderingSystemEnums::INSTANCE_NONE && RendererSceneOcclusionCull::get_singleton()->is_occluder(in_base)) {
		io_inst->base_type = RenderingSystemEnums::INSTANCE_OCCLUDER;
	}
	if (!attach_typed_data(io_cull, io_inst, in_base)) {
		return false;
	}

	io_inst->base = in_base;
	if (io_inst->base_type == RenderingSystemEnums::INSTANCE_MESH) {
		io_cull._instance_update_mesh_instance(io_inst);
	}

	//forcefully update the dependency now, so if for some reason it gets removed, we can immediately clear it
	RSG::utilities->base_update_dependency(in_base, &io_inst->dependency_tracker);
	return true;
}

void leave_scenario(RendererSceneCull &io_cull, Inst *io_inst) {
	Scene *scenario = io_inst->scenario;
	scenario->instances.remove(&io_inst->scenario_item);

	if (io_inst->indexer_id.is_valid()) {
		io_cull._unpair_instance(io_inst);
	}

	switch (io_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_LIGHT:
			leave_light_lists(scenario, io_inst, static_cast<LightData *>(io_inst->base_data));
			break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
			RSG::light_storage->reflection_probe_release_atlas_index(static_cast<RendererSceneCull::InstanceReflectionProbeData *>(io_inst->base_data)->instance);
			break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION:
			io_cull.heightfield_particle_colliders_update_list.erase(io_inst);
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			leave_voxel_gi_lists(io_cull, static_cast<VoxelGIData *>(io_inst->base_data));
			break;
		case RenderingSystemEnums::INSTANCE_OCCLUDER:
			if (io_inst->visible) {
				RendererSceneOcclusionCull::get_singleton()->scenario_remove_instance(scenario->self, io_inst->self);
			}
			break;
		default:
			break;
	}

	io_inst->scenario = nullptr;
}

// False when the scenario does not exist, which leaves the instance outside of any scenario.
bool join_scenario(RendererSceneCull &io_cull, Inst *io_inst, RID in_scenario) {
	Scene *scenario = io_cull.scenario_owner.get_or_null(in_scenario);
	RETURN_VALUE_IF_NULL(scenario, false);

	io_inst->scenario = scenario;
	scenario->instances.add(&io_inst->scenario_item);

	switch (io_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_LIGHT:
			if (RSG::light_storage->light_get_type(io_inst->base) == RenderingSystemEnums::LIGHT_DIRECTIONAL) {
				static_cast<LightData *>(io_inst->base_data)->D = scenario->directional_lights.push_back(io_inst);
			}
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI: {
			auto *voxel_gi = static_cast<VoxelGIData *>(io_inst->base_data);
			if (!voxel_gi->update_element.in_list()) {
				io_cull.voxel_gi_update_list.add(&voxel_gi->update_element);
			}
		} break;
		case RenderingSystemEnums::INSTANCE_OCCLUDER:
			RendererSceneOcclusionCull::get_singleton()->scenario_set_instance(scenario->self, io_inst->self, io_inst->base, io_inst->transform, io_inst->visible);
			break;
		default:
			break;
	}
	return true;
}

} // namespace SceneCullBase

void RendererSceneCull::instance_set_base(RID in_instance, RID in_base) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->base_type != RenderingSystemEnums::INSTANCE_NONE) {
		SceneCullBase::release_base(*this, instance);
	}

	instance->base_type = RenderingSystemEnums::INSTANCE_NONE;
	instance->base = RID();

	if (in_base.is_valid() && !SceneCullBase::attach_base(*this, instance, in_base)) {
		return;
	}

	_instance_queue_update(instance, true, true);
}

void RendererSceneCull::instance_set_scenario(RID in_instance, RID in_scenario) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->scenario) {
		SceneCullBase::leave_scenario(*this, instance);
	}

	if (in_scenario.is_valid() && SceneCullBase::join_scenario(*this, instance, in_scenario)) {
		_instance_queue_update(instance, true, true);
	}
}

void RendererSceneCull::instance_set_layer_mask(RID in_instance, uint32_t in_mask_arg) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->layer_mask == in_mask_arg) {
		return;
	}

	// Particles and geometries need to be unpaired.
	// Needs to happen before layer mask changes so we can avoid attempting to unpair something that was never paired.
	if (instance->base_type == RenderingSystemEnums::INSTANCE_PARTICLES || ((1 << instance->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK)) {
		_unpair_instance(instance);
		singleton->_instance_queue_update(instance, false, false);
	}

	instance->layer_mask = in_mask_arg;
	if (SceneCullSlots::Slot *slot = SceneCullSlots::of(instance)) {
		slot->layer_mask = in_mask_arg;
	}

	if (!SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_layer_mask(in_mask_arg); })) {
		return;
	}
	if (SceneCullSlots::holds_geometry(instance)) {
		SceneCullSlots::dirty_light_shadows(*static_cast<InstanceGeometryData *>(instance->base_data));
	}
}

void RendererSceneCull::instance_set_pivot_data(RID in_instance, float in_sorting_offset, bool in_use_aabb_center) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->sorting_offset = in_sorting_offset;
	instance->use_aabb_center = in_use_aabb_center;

	if (SceneCullSlots::holds_geometry(instance)) {
		SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_pivot_data(in_sorting_offset, in_use_aabb_center); });
	} else if (instance->base_type == RenderingSystemEnums::INSTANCE_DECAL && instance->base_data) {
		InstanceDecalData *decal = static_cast<InstanceDecalData *>(instance->base_data);
		RSG::texture_storage->decal_instance_set_sorting_offset(decal->instance, instance->sorting_offset);
	}
}

void RendererSceneCull::instance_geometry_set_transparency(RID in_instance, float in_transparency) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->transparency = in_transparency;
	SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_transparency(in_transparency); });
}

void RendererSceneCull::instance_set_transform(RID in_instance, const Transform3D &in_transform) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->transform == in_transform) {
		return; // Must be checked to avoid worst evil.
	}

#ifdef DEBUG_ENABLED

	for (int i = 0; i < 4; i++) {
		const Vector3 &v = i < 3 ? in_transform.basis.rows[i] : in_transform.origin;
		RETURN_IF(!v.is_finite());
	}

#endif
	instance->transform = in_transform;
	_instance_queue_update(instance, true);
}

void RendererSceneCull::instance_attach_object_instance_id(RID in_instance, ObjectID in_id_arg) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->object_id = in_id_arg;
}

void RendererSceneCull::instance_set_blend_shape_weight(RID in_instance, int in_shape, float in_weight) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->update_item.in_list()) {
		_update_dirty_instance(instance);
	}

	if (instance->mesh_instance.is_valid()) {
		RSG::mesh_storage->mesh_instance_set_blend_shape_weight(instance->mesh_instance, in_shape, in_weight);
	}

	_instance_queue_update(instance, false, false);
}

void RendererSceneCull::instance_set_surface_override_material(RID in_instance, int in_surface, RID in_material) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->base_type == RenderingSystemEnums::INSTANCE_MESH) {
		//may not have been updated yet, may also have not been set yet. When updated will be correcte, worst case
		instance->materials.resize(MAX(in_surface + 1, RSG::mesh_storage->mesh_get_surface_count(instance->base)));
	}

	RETURN_IF_BAD_INDEX(in_surface, instance->materials.size());

	instance->materials.write[in_surface] = in_material;

	_instance_queue_update(instance, false, true);
}

void RendererSceneCull::instance_set_visible(RID in_instance, bool in_visible) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->visible == in_visible) {
		return;
	}

	instance->visible = in_visible;

	if (in_visible) {
		if (instance->scenario != nullptr) {
			_instance_queue_update(instance, true, false);
		}
	} else if (instance->indexer_id.is_valid()) {
		_unpair_instance(instance);
	}

	if (instance->base_type == RenderingSystemEnums::INSTANCE_LIGHT) {
		InstanceLightData *light = static_cast<InstanceLightData *>(instance->base_data);
		if (instance->scenario && RSG::light_storage->light_get_type(instance->base) != RenderingSystemEnums::LIGHT_DIRECTIONAL && light->bake_mode == RenderingSystemEnums::LIGHT_BAKE_DYNAMIC) {
			if (in_visible) {
				instance->scenario->dynamic_lights.push_back(light->instance);
			} else {
				instance->scenario->dynamic_lights.erase(light->instance);
			}
		}
	}

	if (instance->base_type == RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION) {
		InstanceParticlesCollisionData *collision = static_cast<InstanceParticlesCollisionData *>(instance->base_data);
		RSG::particles_storage->particles_collision_instance_set_active(collision->instance, in_visible);
	}

	if (instance->base_type == RenderingSystemEnums::INSTANCE_FOG_VOLUME) {
		InstanceFogVolumeData *volume = static_cast<InstanceFogVolumeData *>(instance->base_data);
		scene_render->fog_volume_instance_set_active(volume->instance, in_visible);
	}

	if (instance->base_type == RenderingSystemEnums::INSTANCE_OCCLUDER) {
		if (instance->scenario) {
			RendererSceneOcclusionCull::get_singleton()->scenario_set_instance(instance->scenario->self, in_instance, instance->base, instance->transform, in_visible);
		}
	}
}

void RendererSceneCull::instance_teleport(RID in_instance) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);
	instance->teleported = true;
}

void RendererSceneCull::instance_set_custom_aabb(RID in_instance, AABB in_aabb_arg) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (in_aabb_arg != AABB()) {
		// Set custom AABB
		if (instance->custom_aabb == nullptr) {
			instance->custom_aabb = heap_new(AABB);
		}
		*instance->custom_aabb = in_aabb_arg;

	} else {
		// Clear custom AABB
		if (instance->custom_aabb != nullptr) {
			heap_delete(instance->custom_aabb);
			instance->custom_aabb = nullptr;
		}
	}

	if (instance->scenario) {
		_instance_queue_update(instance, true, false);
	}
}

void RendererSceneCull::instance_attach_skeleton(RID in_instance, RID in_skeleton) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->skeleton == in_skeleton) {
		return;
	}

	instance->skeleton = in_skeleton;

	if (in_skeleton.is_valid()) {
		//update the dependency now, so if cleared, we remove it
		RSG::mesh_storage->skeleton_update_dependency(in_skeleton, &instance->dependency_tracker);
	}

	_instance_queue_update(instance, true, true);

	if (SceneCullSlots::holds_geometry(instance)) {
		_instance_update_mesh_instance(instance);
		SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_skeleton(in_skeleton); });
	}
}

void RendererSceneCull::instance_set_extra_visibility_margin(RID in_instance, real_t in_margin) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->extra_margin = in_margin;
	_instance_queue_update(instance, true, false);
}

void RendererSceneCull::instance_set_ignore_culling(RID in_instance, bool in_enabled) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);
	instance->ignore_all_culling = in_enabled;
	SceneCullSlots::set_flag(instance, InstanceData::FLAG_IGNORE_ALL_CULLING, in_enabled);
}

namespace SceneCullQuery {

// Gathers the object ids of the instances an indexer query reports.
struct ObjectIds {
	Vector<ObjectID> ids;
	bool operator()(void *in_data) {
		const RendererSceneCull::Instance *found = static_cast<RendererSceneCull::Instance *>(in_data);
		if (!found->object_id.is_null()) {
			ids.push_back(found->object_id);
		}
		return false;
	}
};

} // namespace SceneCullQuery

Vector<ObjectID> RendererSceneCull::instances_cull_aabb(const AABB &in_aabb_arg, RID in_scenario) const {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_VALUE_IF_NULL(scenario, Vector<ObjectID>());

	update_dirty_instances(); // check dirty instances before culling

	SceneCullQuery::ObjectIds hits;
	scenario->indexers[Scenario::INDEXER_GEOMETRY].aabb_query(in_aabb_arg, hits);
	scenario->indexers[Scenario::INDEXER_VOLUMES].aabb_query(in_aabb_arg, hits);
	return hits.ids;
}

Vector<ObjectID> RendererSceneCull::instances_cull_ray(const Vector3 &in_from, const Vector3 &in_to, RID in_scenario) const {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_VALUE_IF_NULL(scenario, Vector<ObjectID>());
	update_dirty_instances(); // check dirty instances before culling

	SceneCullQuery::ObjectIds hits;
	scenario->indexers[Scenario::INDEXER_GEOMETRY].ray_query(in_from, in_to, hits);
	scenario->indexers[Scenario::INDEXER_VOLUMES].ray_query(in_from, in_to, hits);
	return hits.ids;
}

Vector<ObjectID> RendererSceneCull::instances_cull_convex(const Vector<Plane> &in_convex, RID in_scenario) const {
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	RETURN_VALUE_IF_NULL(scenario, Vector<ObjectID>());
	update_dirty_instances(); // check dirty instances before culling

	Vector<Vector3> points = Geometry3D::compute_convex_mesh_points(&in_convex[0], in_convex.size());

	SceneCullQuery::ObjectIds hits;
	scenario->indexers[Scenario::INDEXER_GEOMETRY].convex_query(in_convex.ptr(), in_convex.size(), points.ptr(), points.size(), hits);
	scenario->indexers[Scenario::INDEXER_VOLUMES].convex_query(in_convex.ptr(), in_convex.size(), points.ptr(), points.size(), hits);
	return hits.ids;
}

void RendererSceneCull::instance_geometry_set_flag(RID in_instance, RenderingSystemEnums::InstanceFlags in_flags_arg, bool in_enabled) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	switch (in_flags_arg) {
		case RenderingSystemEnums::INSTANCE_FLAG_USE_BAKED_LIGHT:
			instance->baked_light = in_enabled;
			SceneCullSlots::set_flag(instance, InstanceData::FLAG_USES_BAKED_LIGHT, in_enabled);
			SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_use_baked_light(in_enabled); });
			break;
		case RenderingSystemEnums::INSTANCE_FLAG_USE_DYNAMIC_GI:
			if (in_enabled == instance->dynamic_gi) {
				return; //redundant
			}
			if (instance->indexer_id.is_valid()) {
				_unpair_instance(instance);
				_instance_queue_update(instance, true, true);
			}
			//only out of the indexer can the flag change
			instance->dynamic_gi = in_enabled;
			SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_use_dynamic_gi(in_enabled); });
			break;
		case RenderingSystemEnums::INSTANCE_FLAG_DRAW_NEXT_FRAME_IF_VISIBLE:
			instance->redraw_if_visible = in_enabled;
			SceneCullSlots::set_flag(instance, InstanceData::FLAG_REDRAW_IF_VISIBLE, in_enabled);
			break;
		case RenderingSystemEnums::INSTANCE_FLAG_IGNORE_OCCLUSION_CULLING:
			instance->ignore_occlusion_culling = in_enabled;
			SceneCullSlots::set_flag(instance, InstanceData::FLAG_IGNORE_OCCLUSION_CULLING, in_enabled);
			break;
		default:
			break;
	}
}

void RendererSceneCull::instance_geometry_set_cast_shadows_setting(RID in_instance, RenderingSystemEnums::ShadowCastingSetting in_shadow_casting_setting) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->cast_shadows = in_shadow_casting_setting;
	SceneCullSlots::set_flag(instance, InstanceData::FLAG_CAST_SHADOWS, in_shadow_casting_setting != RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF);
	SceneCullSlots::set_flag(instance, InstanceData::FLAG_CAST_SHADOWS_ONLY, in_shadow_casting_setting == RenderingSystemEnums::SHADOW_CASTING_SETTING_SHADOWS_ONLY);

	const bool double_sided = in_shadow_casting_setting == RenderingSystemEnums::SHADOW_CASTING_SETTING_DOUBLE_SIDED;
	if (!SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_cast_double_sided_shadows(double_sided); })) {
		return;
	}

	_instance_queue_update(instance, false, true);
}

void RendererSceneCull::instance_geometry_set_material_override(RID in_instance, RID in_material) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->material_override = in_material;
	_instance_queue_update(instance, false, true);
	SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_material_override(in_material); });
}

void RendererSceneCull::instance_geometry_set_material_overlay(RID in_instance, RID in_material) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->material_overlay = in_material;
	_instance_queue_update(instance, false, true);
	SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_material_overlay(in_material); });
}

void RendererSceneCull::instance_geometry_set_visibility_range(RID in_instance, float in_min, float in_max, float in_min_margin, float in_max_margin, RenderingSystemEnums::VisibilityRangeFadeMode in_fade_mode) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->visibility_range_begin = in_min;
	instance->visibility_range_end = in_max;
	instance->visibility_range_begin_margin = in_min_margin;
	instance->visibility_range_end_margin = in_max_margin;
	instance->visibility_range_fade_mode = in_fade_mode;

	_update_instance_visibility_dependencies(instance);

	if (instance->scenario && instance->visibility_index != -1) {
		InstanceVisibilityData &vd = instance->scenario->instance_visibility[instance->visibility_index];
		vd.range_begin = instance->visibility_range_begin;
		vd.range_end = instance->visibility_range_end;
		vd.range_begin_margin = instance->visibility_range_begin_margin;
		vd.range_end_margin = instance->visibility_range_end_margin;
		vd.fade_mode = in_fade_mode;
	}
}

namespace SceneCullVisibilityTree {

void drop_parent(RendererSceneCull::Instance *in_child) {
	in_child->visibility_parent->visibility_dependencies.erase(in_child);
	in_child->visibility_parent = nullptr;
}

// A node sits one level above its deepest dependent.
uint32_t depth_above_dependents(const RendererSceneCull::Instance *in_node) {
	if (in_node->visibility_dependencies.is_empty()) {
		return 0;
	}
	uint32_t deepest = 0;
	for (const RendererSceneCull::Instance *dependent : in_node->visibility_dependencies) {
		deepest = MAX(deepest, dependent->visibility_dependencies_depth);
	}
	return deepest + 1;
}

} // namespace SceneCullVisibilityTree

void RendererSceneCull::instance_set_visibility_parent(RID in_instance, RID in_parent_instance) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (Instance *old_parent = instance->visibility_parent) {
		SceneCullVisibilityTree::drop_parent(instance);
		_update_instance_visibility_depth(old_parent);
	}

	Instance *parent = instance_owner.get_or_null(in_parent_instance);
	RETURN_IF(in_parent_instance.is_valid() && !parent);

	if (parent) {
		parent->visibility_dependencies.insert(instance);
		instance->visibility_parent = parent;

		if (_update_instance_visibility_depth(parent)) {
			PRINT_ERROR("Cycle detected in the visibility dependencies tree. The latest change to visibility_parent will have no effect.");
			SceneCullVisibilityTree::drop_parent(instance);
		}
	}

	_update_instance_visibility_dependencies(instance);
}

bool RendererSceneCull::_update_instance_visibility_depth(Instance *in_instance) {
	HashSet<Instance *> visited;

	for (Instance *node = in_instance; node;) {
		node->visibility_dependencies_depth = SceneCullVisibilityTree::depth_above_dependents(node);

		if (node->scenario && node->visibility_index != -1) {
			node->scenario->instance_visibility.move(node->visibility_index, node->visibility_dependencies_depth);
		}

		visited.insert(node);
		node = node->visibility_parent;
		if (visited.has(node)) {
			return true;
		}
	}
	return false;
}

void RendererSceneCull::_update_instance_visibility_dependencies(Instance *in_instance) const {
	bool is_geometry_instance = ((1 << in_instance->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) && in_instance->base_data;
	bool has_visibility_range = in_instance->visibility_range_begin > 0.0 || in_instance->visibility_range_end > 0.0;
	bool needs_visibility_cull = has_visibility_range && is_geometry_instance && in_instance->array_index != -1;

	if (!needs_visibility_cull && in_instance->visibility_index != -1) {
		in_instance->scenario->instance_visibility.remove_at(in_instance->visibility_index);
		in_instance->visibility_index = -1;
	} else if (needs_visibility_cull && in_instance->visibility_index == -1) {
		InstanceVisibilityData vd;
		vd.instance = in_instance;
		vd.range_begin = in_instance->visibility_range_begin;
		vd.range_end = in_instance->visibility_range_end;
		vd.range_begin_margin = in_instance->visibility_range_begin_margin;
		vd.range_end_margin = in_instance->visibility_range_end_margin;
		vd.position = in_instance->transformed_aabb.get_center();
		vd.array_index = in_instance->array_index;
		vd.fade_mode = in_instance->visibility_range_fade_mode;

		in_instance->scenario->instance_visibility.insert(vd, in_instance->visibility_dependencies_depth);
	}

	if (in_instance->scenario && in_instance->array_index != -1) {
		InstanceData &idata = in_instance->scenario->instance_data[in_instance->array_index];
		idata.visibility_index = in_instance->visibility_index;

		if (is_geometry_instance) {
			if (has_visibility_range && in_instance->visibility_range_fade_mode == RenderingSystemEnums::VISIBILITY_RANGE_FADE_SELF) {
				bool begin_enabled = in_instance->visibility_range_begin > 0.0f;
				float begin_min = in_instance->visibility_range_begin - in_instance->visibility_range_begin_margin;
				float begin_max = in_instance->visibility_range_begin + in_instance->visibility_range_begin_margin;
				bool end_enabled = in_instance->visibility_range_end > 0.0f;
				float end_min = in_instance->visibility_range_end - in_instance->visibility_range_end_margin;
				float end_max = in_instance->visibility_range_end + in_instance->visibility_range_end_margin;
				idata.instance_geometry->set_fade_range(begin_enabled, begin_min, begin_max, end_enabled, end_min, end_max);
			} else {
				idata.instance_geometry->set_fade_range(false, 0.0f, 0.0f, false, 0.0f, 0.0f);
			}
		}

		if (in_instance->visibility_index == -1) {
			// Only entries in instance_visibility refresh this flag. A stale one sends children to a missing entry.
			idata.flags &= ~InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN;
		}

		if ((has_visibility_range || in_instance->visibility_parent) && (in_instance->visibility_index == -1 || in_instance->visibility_dependencies_depth == 0)) {
			idata.flags |= InstanceData::FLAG_VISIBILITY_DEPENDENCY_NEEDS_CHECK;
		} else {
			idata.flags &= ~InstanceData::FLAG_VISIBILITY_DEPENDENCY_NEEDS_CHECK;
		}

		if (in_instance->visibility_parent) {
			idata.parent_array_index = in_instance->visibility_parent->array_index;
		} else {
			idata.parent_array_index = -1;
			if (is_geometry_instance) {
				idata.instance_geometry->set_parent_fade_alpha(1.0f);
			}
		}
	}
}

void RendererSceneCull::instance_geometry_set_lightmap(RID in_instance, RID in_lightmap, const Rect2 &in_lightmap_uv_scale, int in_slice_index) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	if (instance->lightmap) {
		InstanceLightmapData *lightmap_data = static_cast<InstanceLightmapData *>(((Instance *)instance->lightmap)->base_data);
		lightmap_data->users.erase(instance);
		instance->lightmap = nullptr;
	}

	Instance *lightmap_instance = instance_owner.get_or_null(in_lightmap);

	instance->lightmap = lightmap_instance;
	instance->lightmap_uv_scale = in_lightmap_uv_scale;
	instance->lightmap_slice_index = in_slice_index;

	RID lightmap_instance_rid;

	if (lightmap_instance) {
		InstanceLightmapData *lightmap_data = static_cast<InstanceLightmapData *>(lightmap_instance->base_data);
		lightmap_data->users.insert(instance);
		lightmap_instance_rid = lightmap_data->instance;
	}

	SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_use_lightmap(lightmap_instance_rid, in_lightmap_uv_scale, in_slice_index); });
}

void RendererSceneCull::instance_geometry_set_lod_bias(RID in_instance, float in_lod_bias) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->lod_bias = in_lod_bias;
	SceneCullSlots::with_geometry(instance, [&](RenderGeometryInstance &in_target) { in_target.set_lod_bias(in_lod_bias); });
}

void RendererSceneCull::instance_geometry_set_shader_parameter(RID in_instance, const StringName &in_parameter, const Variant &in_value) {
	Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	instance->instance_uniforms.set(instance->self, in_parameter, in_value);
}

Variant RendererSceneCull::instance_geometry_get_shader_parameter(RID in_instance, const StringName &in_parameter) const {
	const Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(instance, Variant());

	return instance->instance_uniforms.get(in_parameter);
}

Variant RendererSceneCull::instance_geometry_get_shader_parameter_default_value(RID in_instance, const StringName &in_parameter) const {
	const Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_VALUE_IF_NULL(instance, Variant());

	return instance->instance_uniforms.get_default(in_parameter);
}

void RendererSceneCull::mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) {
	scene_render->mesh_generate_pipelines(in_mesh, in_background_compilation);
}

uint32_t RendererSceneCull::get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) {
	return scene_render->get_pipeline_compilations(in_source);
}

void RendererSceneCull::instance_geometry_get_shader_parameter_list(RID in_instance, List<PropertyInfo> *in_parameters) const {
	RETURN_IF_NULL(in_parameters);
	const Instance *instance = instance_owner.get_or_null(in_instance);
	RETURN_IF_NULL(instance);

	update_dirty_instances();

	instance->instance_uniforms.get_property_list(*in_parameters);
}

namespace SceneCullUpdate {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::Scenario Scene;
typedef RendererSceneCull::InstanceData Slot;
typedef RendererSceneCull::InstanceLightData LightData;

// Geometry is indexed apart from everything else.
DynamicBVH &indexer_of(Inst *in_inst) {
	const bool geometry = (1 << in_inst->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK;
	return in_inst->scenario->indexers[geometry ? Scene::INDEXER_GEOMETRY : Scene::INDEXER_VOLUMES];
}

void sync_light(Inst *in_inst, const Transform3D &in_xform) {
	auto *light = static_cast<LightData *>(in_inst->base_data);

	RSG::light_storage->light_instance_set_transform(light->instance, in_xform);
	RSG::light_storage->light_instance_set_aabb(light->instance, in_xform.xform(in_inst->aabb));
	light->make_shadow_dirty();

	RenderingSystemEnums::LightBakeMode bake_mode = RSG::light_storage->light_get_bake_mode(in_inst->base);
	if (RSG::light_storage->light_get_type(in_inst->base) != RenderingSystemEnums::LIGHT_DIRECTIONAL && bake_mode != light->bake_mode) {
		const bool listed = in_inst->visible && in_inst->scenario;
		if (listed && light->bake_mode == RenderingSystemEnums::LIGHT_BAKE_DYNAMIC) {
			in_inst->scenario->dynamic_lights.erase(light->instance);
		}
		light->bake_mode = bake_mode;
		if (listed && light->bake_mode == RenderingSystemEnums::LIGHT_BAKE_DYNAMIC) {
			in_inst->scenario->dynamic_lights.push_back(light->instance);
		}
	}

	uint32_t max_sdfgi_cascade = RSG::light_storage->light_get_max_sdfgi_cascade(in_inst->base);
	if (light->max_sdfgi_cascade != max_sdfgi_cascade) {
		light->max_sdfgi_cascade = max_sdfgi_cascade; //should most likely make sdfgi dirty in scenario
	}
	light->cull_mask = RSG::light_storage->light_get_cull_mask(in_inst->base);
}

void sync_particles_collision(const RendererSceneCull &in_cull, Inst *in_inst) {
	auto *collision = static_cast<RendererSceneCull::InstanceParticlesCollisionData *>(in_inst->base_data);
	if (RSG::particles_storage->particles_collision_is_heightfield(in_inst->base)) {
		in_cull.heightfield_particle_colliders_update_list.insert(in_inst);
	}
	RSG::particles_storage->particles_collision_instance_set_transform(collision->instance, in_inst->transform);
	collision->cull_mask = RSG::particles_storage->particles_collision_get_cull_mask(in_inst->base);
}

// Moves the renderer objects that mirror the instance to its transform. False for an instance without a base.
bool sync_typed_data(const RendererSceneCull &in_cull, Inst *in_inst) {
	const Transform3D &xform = in_inst->transform;
	switch (in_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_LIGHT:
			sync_light(in_inst, xform);
			break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
			RSG::light_storage->reflection_probe_instance_set_transform(static_cast<RendererSceneCull::InstanceReflectionProbeData *>(in_inst->base_data)->instance, xform);
			SceneCullSlots::set_flag(in_inst, Slot::FLAG_REFLECTION_PROBE_DIRTY, true);
			break;
		case RenderingSystemEnums::INSTANCE_DECAL: {
			auto *decal = static_cast<RendererSceneCull::InstanceDecalData *>(in_inst->base_data);
			RSG::texture_storage->decal_instance_set_transform(decal->instance, xform);
			decal->cull_mask = RSG::texture_storage->decal_get_cull_mask(in_inst->base);
		} break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP:
			RSG::light_storage->lightmap_instance_set_transform(static_cast<RendererSceneCull::InstanceLightmapData *>(in_inst->base_data)->instance, xform);
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			in_cull.scene_render->voxel_gi_instance_set_transform_to_data(static_cast<RendererSceneCull::InstanceVoxelGIData *>(in_inst->base_data)->probe_instance, xform);
			break;
		case RenderingSystemEnums::INSTANCE_PARTICLES:
			RSG::particles_storage->particles_set_emission_transform(in_inst->base, xform);
			break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION:
			sync_particles_collision(in_cull, in_inst);
			break;
		case RenderingSystemEnums::INSTANCE_FOG_VOLUME:
			in_cull.scene_render->fog_volume_instance_set_transform(static_cast<RendererSceneCull::InstanceFogVolumeData *>(in_inst->base_data)->instance, xform);
			break;
		case RenderingSystemEnums::INSTANCE_OCCLUDER:
			if (in_inst->scenario) {
				RendererSceneOcclusionCull::get_singleton()->scenario_set_instance(in_inst->scenario->self, in_inst->self, in_inst->base, xform, in_inst->visible);
			}
			break;
		case RenderingSystemEnums::INSTANCE_NONE:
			return false;
		default:
			break;
	}
	return true;
}

// False when the geometry instance is missing, which ends the update.
bool sync_geometry(const RendererSceneCull &in_cull, Inst *in_inst) {
	auto *geom = static_cast<RendererSceneCull::InstanceGeometryData *>(in_inst->base_data);
	//make sure lights are updated if it casts shadow
	SceneCullSlots::dirty_light_shadows(*geom);

	if (!in_inst->lightmap && geom->lightmap_captures.size()) {
		//affected by lightmap captures, must update capture info!
		in_cull._update_instance_lightmap_captures(in_inst);
	} else if (!in_inst->lightmap_sh.is_empty()) {
		in_inst->lightmap_sh.clear(); //don't need SH
		in_inst->lightmap_target_sh.clear(); //don't need SH
		RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
		geom->geometry_instance->set_lightmap_capture(nullptr);
	}

	RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
	geom->geometry_instance->set_transform(in_inst->transform, in_inst->aabb, in_inst->transformed_aabb);
	geom->geometry_instance->set_extra_cull_margin(in_inst->extra_margin);
	if (in_inst->teleported) {
		geom->geometry_instance->reset_motion_vectors();
	}
	return true;
}

// A small move is rounded outward to a power of two, so the BVH does not refit on every step.
AABB bvh_bounds(const Inst *in_inst) {
	AABB bounds = in_inst->transformed_aabb;
	if (in_inst->indexer_id.is_valid() && bounds != in_inst->prev_transformed_aabb) {
		//assume motion, see if bounds need to be quantized
		AABB motion_aabb = bounds.merge(in_inst->prev_transformed_aabb);
		float motion_longest_axis = motion_aabb.get_longest_axis_size();
		float longest_axis = in_inst->transformed_aabb.get_longest_axis_size();

		if (motion_longest_axis < longest_axis * 2) {
			//moved but not a lot, use motion aabb quantizing
			float quantize_size = Math::pow(2.0, Math::ceil(Math::log(motion_longest_axis) / Math::log(2.0))) * 0.5; //one fifth
			bounds.quantize(quantize_size);
		}
	}
	return bounds;
}

// What the packed slot of each instance kind points at.
void point_slot_at_data(Slot &io_slot, Inst *in_inst) {
	switch (in_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_MESH:
		case RenderingSystemEnums::INSTANCE_MULTIMESH:
		case RenderingSystemEnums::INSTANCE_PARTICLES:
			io_slot.instance_geometry = static_cast<RendererSceneCull::InstanceGeometryData *>(in_inst->base_data)->geometry_instance;
			break;
		case RenderingSystemEnums::INSTANCE_LIGHT: {
			auto *light = static_cast<LightData *>(in_inst->base_data);
			io_slot.instance_data_rid = light->instance.get_id();
			light->uses_projector = RSG::light_storage->light_has_projector(in_inst->base);
			light->uses_softshadow = RSG::light_storage->light_get_type(in_inst->base) == RenderingSystemEnums::LIGHT_AREA || RSG::light_storage->light_get_param(in_inst->base, RenderingSystemEnums::LIGHT_PARAM_SIZE) > CMP_EPSILON;
		} break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
			io_slot.instance_data_rid = static_cast<RendererSceneCull::InstanceReflectionProbeData *>(in_inst->base_data)->instance.get_id();
			break;
		case RenderingSystemEnums::INSTANCE_DECAL:
			io_slot.instance_data_rid = static_cast<RendererSceneCull::InstanceDecalData *>(in_inst->base_data)->instance.get_id();
			break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP:
			io_slot.instance_data_rid = static_cast<RendererSceneCull::InstanceLightmapData *>(in_inst->base_data)->instance.get_id();
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			io_slot.instance_data_rid = static_cast<RendererSceneCull::InstanceVoxelGIData *>(in_inst->base_data)->probe_instance.get_id();
			break;
		case RenderingSystemEnums::INSTANCE_FOG_VOLUME:
			io_slot.instance_data_rid = static_cast<RendererSceneCull::InstanceFogVolumeData *>(in_inst->base_data)->instance.get_id();
			break;
		case RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER:
			io_slot.visibility_notifier = static_cast<RendererSceneCull::InstanceVisibilityNotifierData *>(in_inst->base_data);
			break;
		default:
			break;
	}
}

// The dirty flags stay clear, since no pairing has happened yet.
uint32_t initial_flags(const Inst *in_inst) {
	const struct {
		bool on;
		uint32_t flag;
	} rules[] = {
		{ in_inst->base_type == RenderingSystemEnums::INSTANCE_REFLECTION_PROBE, Slot::FLAG_REFLECTION_PROBE_DIRTY }, //always dirty when added
		{ in_inst->cast_shadows != RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF, Slot::FLAG_CAST_SHADOWS },
		{ in_inst->cast_shadows == RenderingSystemEnums::SHADOW_CASTING_SETTING_SHADOWS_ONLY, Slot::FLAG_CAST_SHADOWS_ONLY },
		{ in_inst->redraw_if_visible, Slot::FLAG_REDRAW_IF_VISIBLE },
		{ in_inst->baked_light, Slot::FLAG_USES_BAKED_LIGHT },
		{ in_inst->mesh_instance.is_valid(), Slot::FLAG_USES_MESH_INSTANCE },
		{ in_inst->ignore_occlusion_culling, Slot::FLAG_IGNORE_OCCLUSION_CULLING },
		{ in_inst->ignore_all_culling, Slot::FLAG_IGNORE_ALL_CULLING },
	};
	uint32_t flags = 0;
	for (const auto &rule : rules) {
		if (rule.on) {
			flags |= rule.flag;
		}
	}
	return flags;
}

void add_to_scenario(Inst *in_inst, const AABB &in_bounds) {
	Scene *scenario = in_inst->scenario;
	in_inst->indexer_id = indexer_of(in_inst).insert(in_bounds, in_inst);
	in_inst->array_index = scenario->instance_data.size();

	Slot slot;
	slot.instance = in_inst;
	slot.layer_mask = in_inst->layer_mask;
	slot.flags = in_inst->base_type; //changing it means de-indexing, so this never needs to be changed later
	slot.base_rid = in_inst->base;
	slot.parent_array_index = in_inst->visibility_parent ? in_inst->visibility_parent->array_index : -1;
	slot.visibility_index = in_inst->visibility_index;
	slot.occlusion_timeout = 0;

	for (Inst *dep_instance : in_inst->visibility_dependencies) {
		if (dep_instance->array_index != -1) {
			dep_instance->scenario->instance_data[dep_instance->array_index].parent_array_index = in_inst->array_index;
		}
	}

	point_slot_at_data(slot, in_inst);
	slot.flags |= initial_flags(in_inst);

	scenario->instance_data.push_back(slot);
	scenario->instance_aabbs.push_back(RendererSceneCull::InstanceBounds(in_inst->transformed_aabb));
}

// Chooses what an instance must pair with after it moved, and which indexers hold those candidates.
void choose_pair_targets(uint32_t in_geometry_pair_mask, Inst *in_inst, RendererSceneCull::PairInstances &out_pair) {
	DynamicBVH *geometry = &in_inst->scenario->indexers[Scene::INDEXER_GEOMETRY];
	DynamicBVH *volumes = &in_inst->scenario->indexers[Scene::INDEXER_VOLUMES];

	if ((1 << in_inst->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) {
		out_pair.pair_mask |= (1 << RenderingSystemEnums::INSTANCE_LIGHT) | (1 << RenderingSystemEnums::INSTANCE_VOXEL_GI) | (1 << RenderingSystemEnums::INSTANCE_LIGHTMAP);
		if (in_inst->base_type == RenderingSystemEnums::INSTANCE_PARTICLES) {
			out_pair.pair_mask |= 1 << RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION;
		}
		out_pair.pair_mask |= in_geometry_pair_mask;
		out_pair.bvh2 = volumes;
		return;
	}

	switch (in_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_LIGHT: {
			out_pair.pair_mask |= RenderingSystemEnums::INSTANCE_GEOMETRY_MASK;
			out_pair.bvh = geometry;

			RenderingSystemEnums::LightBakeMode bake_mode = RSG::light_storage->light_get_bake_mode(in_inst->base);
			if (bake_mode == RenderingSystemEnums::LIGHT_BAKE_STATIC || bake_mode == RenderingSystemEnums::LIGHT_BAKE_DYNAMIC) {
				out_pair.pair_mask |= (1 << RenderingSystemEnums::INSTANCE_VOXEL_GI);
				out_pair.bvh2 = volumes;
			}
		} break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP:
			out_pair.pair_mask = RenderingSystemEnums::INSTANCE_GEOMETRY_MASK;
			out_pair.bvh = geometry;
			break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
		case RenderingSystemEnums::INSTANCE_DECAL:
			// Only probes and decals the renderer pairs per geometry need to look for geometry.
			if (in_geometry_pair_mask & (1 << in_inst->base_type)) {
				out_pair.pair_mask = RenderingSystemEnums::INSTANCE_GEOMETRY_MASK;
				out_pair.bvh = geometry;
			}
			break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION:
			out_pair.pair_mask = (1 << RenderingSystemEnums::INSTANCE_PARTICLES);
			out_pair.bvh = geometry;
			break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI:
			//lights and geometries
			out_pair.pair_mask = RenderingSystemEnums::INSTANCE_GEOMETRY_MASK | (1 << RenderingSystemEnums::INSTANCE_LIGHT);
			out_pair.bvh = geometry;
			out_pair.bvh2 = volumes;
			break;
		default:
			break;
	}
}

// Frees the slot by moving the last one into its place.
void remove_slot(Inst *in_inst) {
	Scene *scenario = in_inst->scenario;
	const int32_t last = scenario->instance_data.size() - 1;
	if (last != in_inst->array_index) {
		Inst *moved = scenario->instance_data[last].instance;
		moved->array_index = in_inst->array_index; //swap
		scenario->instance_data[in_inst->array_index] = scenario->instance_data[last];
		scenario->instance_aabbs[in_inst->array_index] = scenario->instance_aabbs[last];

		if (moved->visibility_index != -1) {
			moved->scenario->instance_visibility[moved->visibility_index].array_index = moved->array_index;
		}
		for (Inst *dep_instance : moved->visibility_dependencies) {
			if (dep_instance != in_inst && dep_instance->array_index != -1) {
				dep_instance->scenario->instance_data[dep_instance->array_index].parent_array_index = moved->array_index;
			}
		}
	}
	scenario->instance_data.pop_back();
	scenario->instance_aabbs.pop_back();
}

} // namespace SceneCullUpdate

void RendererSceneCull::_update_instance(Instance *in_instance) const {
	in_instance->version++;

	if (!SceneCullUpdate::sync_typed_data(*this, in_instance) || !in_instance->aabb.has_surface()) {
		return;
	}

	if (in_instance->base_type == RenderingSystemEnums::INSTANCE_LIGHTMAP) {
		//if this moved, update the captured objects
		for (Instance *captured : static_cast<InstanceLightmapData *>(in_instance->base_data)->geometries) {
			_instance_queue_update(captured, true, false);
		}
	}

	in_instance->transformed_aabb = in_instance->transform.xform(in_instance->aabb);

	if (SceneCullSlots::holds_geometry(in_instance) && !SceneCullUpdate::sync_geometry(*this, in_instance)) {
		return;
	}

	// note: we had to remove is equal approx check here, it meant that det == 0.000004 won't work, which is the case for some of our scenes.
	if (in_instance->scenario == nullptr || !in_instance->visible || in_instance->transform.basis.determinant() == 0) {
		in_instance->prev_transformed_aabb = in_instance->transformed_aabb;
		return;
	}

	const AABB bounds = SceneCullUpdate::bvh_bounds(in_instance);
	if (in_instance->indexer_id.is_valid()) {
		SceneCullUpdate::indexer_of(in_instance).update(in_instance->indexer_id, bounds);
		in_instance->scenario->instance_aabbs[in_instance->array_index] = InstanceBounds(in_instance->transformed_aabb);
	} else {
		SceneCullUpdate::add_to_scenario(in_instance, bounds);
		_update_instance_visibility_dependencies(in_instance);
	}

	if (in_instance->visibility_index != -1) {
		in_instance->scenario->instance_visibility[in_instance->visibility_index].position = in_instance->transformed_aabb.get_center();
	}

	//move instance and repair
	pair_pass++;

	PairInstances pair;
	pair.instance = in_instance;
	pair.pair_allocator = &pair_allocator;
	pair.pair_pass = pair_pass;
	pair.pair_mask = 0;
	SceneCullUpdate::choose_pair_targets(geometry_instance_pair_mask, in_instance, pair);
	pair.pair();

	in_instance->prev_transformed_aabb = in_instance->transformed_aabb;
}

void RendererSceneCull::_unpair_instance(Instance *in_instance) {
	if (!in_instance->indexer_id.is_valid()) {
		return; //nothing to do
	}

	while (in_instance->pairs.first()) {
		InstancePair *pair = in_instance->pairs.first()->self();
		Instance *other_instance = in_instance == pair->a ? pair->b : pair->a;
		_instance_unpair(in_instance, other_instance);
		pair_allocator.free(pair);
	}

	SceneCullUpdate::indexer_of(in_instance).remove(in_instance->indexer_id);
	in_instance->indexer_id = DynamicBVH::ID();

	SceneCullUpdate::remove_slot(in_instance);
	in_instance->array_index = -1;

	if ((1 << in_instance->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) {
		// Clear these now because the InstanceData containing the dirty flags is gone
		InstanceGeometryData *geom = static_cast<InstanceGeometryData *>(in_instance->base_data);
		RETURN_IF_NULL(geom->geometry_instance);

		geom->geometry_instance->clear_light_instances();
		geom->geometry_instance->pair_reflection_probe_instances(nullptr, 0);
		geom->geometry_instance->pair_decal_instances(nullptr, 0);
		geom->geometry_instance->pair_voxel_gi_instances(nullptr, 0);
	}

	for (Instance *dependent : in_instance->visibility_dependencies) {
		if (dependent->array_index == -1) {
			continue;
		}
		InstanceData &slot = dependent->scenario->instance_data[dependent->array_index];
		slot.parent_array_index = -1;
		if ((1 << dependent->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) {
			slot.instance_geometry->set_parent_fade_alpha(1.0f);
		}
	}

	_update_instance_visibility_dependencies(in_instance);
}

void RendererSceneCull::_update_instance_aabb(Instance *in_instance) const {
	AABB new_aabb;

	RETURN_IF(in_instance->base_type != RenderingSystemEnums::INSTANCE_NONE && !in_instance->base.is_valid());

	switch (in_instance->base_type) {
		case RenderingSystemEnums::INSTANCE_NONE: {
			// do nothing
		} break;
		case RenderingSystemEnums::INSTANCE_MESH: {
			if (in_instance->custom_aabb) {
				new_aabb = *in_instance->custom_aabb;
			} else {
				new_aabb = RSG::mesh_storage->mesh_get_aabb(in_instance->base, in_instance->skeleton);
			}

		} break;

		case RenderingSystemEnums::INSTANCE_MULTIMESH: {
			if (in_instance->custom_aabb) {
				new_aabb = *in_instance->custom_aabb;
			} else {
				new_aabb = RSG::mesh_storage->multimesh_get_aabb(in_instance->base);
			}

		} break;
		case RenderingSystemEnums::INSTANCE_PARTICLES: {
			if (in_instance->custom_aabb) {
				new_aabb = *in_instance->custom_aabb;
			} else {
				new_aabb = RSG::particles_storage->particles_get_aabb(in_instance->base);
			}

		} break;
		case RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION: {
			new_aabb = RSG::particles_storage->particles_collision_get_aabb(in_instance->base);

		} break;
		case RenderingSystemEnums::INSTANCE_FOG_VOLUME: {
			new_aabb = RSG::fog->fog_volume_get_aabb(in_instance->base);
		} break;
		case RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER: {
			new_aabb = RSG::utilities->visibility_notifier_get_aabb(in_instance->base);
		} break;
		case RenderingSystemEnums::INSTANCE_LIGHT: {
			new_aabb = RSG::light_storage->light_get_aabb(in_instance->base);

		} break;
		case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE: {
			new_aabb = RSG::light_storage->reflection_probe_get_aabb(in_instance->base);

		} break;
		case RenderingSystemEnums::INSTANCE_DECAL: {
			new_aabb = RSG::texture_storage->decal_get_aabb(in_instance->base);

		} break;
		case RenderingSystemEnums::INSTANCE_VOXEL_GI: {
			new_aabb = RSG::gi->voxel_gi_get_bounds(in_instance->base);

		} break;
		case RenderingSystemEnums::INSTANCE_LIGHTMAP: {
			new_aabb = RSG::light_storage->lightmap_get_aabb(in_instance->base);

		} break;
		default: {
		}
	}

	if (in_instance->extra_margin) {
		new_aabb.grow_by(in_instance->extra_margin);
	}

	in_instance->aabb = new_aabb;
}

namespace SceneCullLightmap {

typedef RendererSceneCull::Instance Inst;

// One lightmap's contribution to a dynamic object: spherical harmonics in world space and a weight.
struct Tap {
	Color sh[9];
	real_t blend = 1.0;
};

void rotate_to_world(Color (&io_sh)[9], Basis in_rotation) {
	for (int channel = 0; channel < 3; channel++) {
		real_t coefficients[9];
		for (int j = 0; j < 9; j++) {
			coefficients[j] = io_sh[j][channel];
		}
		in_rotation.rotate_sh(coefficients);
		for (int j = 0; j < 9; j++) {
			io_sh[j][channel] = coefficients[j];
		}
	}
}

// The weight falls off toward the edge of the lightmap volume so neighboring lightmaps fade into each other.
real_t edge_weight(const Vector3 &in_inner_pos) {
	real_t weight = MAX(Math::abs(in_inner_pos.x), MAX(Math::abs(in_inner_pos.y), Math::abs(in_inner_pos.z)));
	// Make blend more rounded.
	weight = Math::lerp(in_inner_pos.length(), weight, weight);
	weight *= weight;
	return MAX(0.0, 1.0 - weight);
}

void sample(const Inst *in_object, const Inst *in_lightmap, bool in_use_blending, Tap &out_tap) {
	const Transform3D to_bounds = in_lightmap->transform.affine_inverse();
	const Vector3 center = in_object->transform.xform(in_object->aabb.get_center()); //use aabb center
	const Vector3 lm_pos = to_bounds.xform(center);
	const AABB bounds = RSG::light_storage->lightmap_get_aabb(in_lightmap->base);

	RSG::light_storage->lightmap_tap_sh_light(in_lightmap->base, lm_pos, out_tap.sh);
	rotate_to_world(out_tap.sh, in_lightmap->transform.basis.orthonormalized());

	const Vector3 inner_pos = ((lm_pos - bounds.position) / bounds.size) * 2.0 - Vector3(1.0, 1.0, 1.0);
	out_tap.blend = in_use_blending ? edge_weight(inner_pos) : 1.0;
}

} // namespace SceneCullLightmap

void RendererSceneCull::_update_instance_lightmap_captures(Instance *in_instance) const {
	const bool first_set = in_instance->lightmap_sh.is_empty();
	in_instance->lightmap_sh.resize(9); //using SH
	in_instance->lightmap_target_sh.resize(9); //using SH

	InstanceGeometryData *geom = static_cast<InstanceGeometryData *>(in_instance->base_data);
	// Don't blend if only one lightmap affects the dynamic object.
	// This prevents ambient light from being pure black until the object has fully entered the LightmapGI's AABB.
	const bool use_blending = geom->lightmap_captures.size() >= 2;

	Color accum_sh[9];
	float accum_weight = 0.0;
	bool inside_interior = false;
	for (const Instance *lightmap : geom->lightmap_captures) {
		const bool interior = RSG::light_storage->lightmap_is_interior(lightmap->base);
		if (inside_interior && !interior) {
			continue; //we are inside, ignore exteriors
		}

		SceneCullLightmap::Tap tap;
		SceneCullLightmap::sample(in_instance, lightmap, use_blending, tap);

		// The first interior lightmap replaces what the exteriors gathered, the rest blend in.
		const bool replaces = interior && !inside_interior;
		for (int j = 0; j < 9; j++) {
			if (replaces) {
				accum_sh[j] = tap.sh[j] * tap.blend;
			} else {
				accum_sh[j] += tap.sh[j] * tap.blend;
			}
		}
		accum_weight = replaces ? tap.blend : accum_weight + tap.blend;
		inside_interior = inside_interior || replaces;
	}

	if (accum_weight > 0.0) {
		Color *target_sh = in_instance->lightmap_target_sh.ptrw();
		for (int j = 0; j < 9; j++) {
			target_sh[j] = accum_sh[j] / accum_weight;
			if (first_set) {
				in_instance->lightmap_sh.write[j] = target_sh[j];
			}
		}
	}

	RETURN_IF_NULL(geom->geometry_instance);
	geom->geometry_instance->set_lightmap_capture(in_instance->lightmap_sh.ptr());
}

namespace SceneCullShadow {

typedef RendererSceneCull::Cull::Shadow::Cascade Cascade;
typedef RendererSceneCull::Instance Inst;

struct Extent {
	real_t lo = 0;
	real_t hi = 0;
};

Extent extent_along(const Vector3 &in_axis, const Vector3 *in_corners) {
	Extent extent;
	for (int j = 0; j < 8; j++) {
		const real_t along = in_axis.dot(in_corners[j]);
		if (j == 0 || along < extent.lo) {
			extent.lo = along;
		}
		if (j == 0 || along > extent.hi) {
			extent.hi = along;
		}
	}
	return extent;
}

struct SplitPlan {
	int count = 0;
	real_t edges[5] = {};
};

SplitPlan plan_splits(RID in_light, const Projection &in_projection, bool in_orthogonal) {
	real_t far_edge = in_projection.get_z_far();
	const real_t shadow_max = RSG::light_storage->light_get_param(in_light, RenderingSystemEnums::LIGHT_PARAM_SHADOW_MAX_DISTANCE);
	// A distance cap is impractical with an orthogonal camera and gives unwanted results.
	if (shadow_max > 0 && !in_orthogonal) {
		far_edge = MIN(shadow_max, far_edge);
	}
	far_edge = MAX(far_edge, in_projection.get_z_near() + 0.001);
	const real_t near_edge = MIN(in_projection.get_z_near(), far_edge);
	const real_t range = far_edge - near_edge;

	SplitPlan plan;
	switch (RSG::light_storage->light_directional_get_shadow_mode(in_light)) {
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_ORTHOGONAL:
			plan.count = 1;
			break;
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_2_SPLITS:
			plan.count = 2;
			break;
		case RenderingSystemEnums::LIGHT_DIRECTIONAL_SHADOW_PARALLEL_4_SPLITS:
			plan.count = 4;
			break;
	}

	plan.edges[0] = near_edge;
	for (int i = 0; i < plan.count; i++) {
		plan.edges[i + 1] = near_edge + RSG::light_storage->light_get_param(in_light, RenderingSystemEnums::LightParam(RenderingSystemEnums::LIGHT_PARAM_SHADOW_SPLIT_1_OFFSET + i)) * range;
	}
	plan.edges[plan.count] = far_edge;
	return plan;
}

Projection split_camera(const Projection &in_projection, bool in_orthogonal, real_t in_near, real_t in_far) {
	Projection camera_matrix;
	const real_t aspect = in_projection.get_aspect();
	if (in_orthogonal) {
		const Vector2 half_extents = in_projection.get_viewport_half_extents();
		camera_matrix.set_orthogonal(half_extents.y * 2.0, aspect, in_near, in_far, false);
	} else {
		// The projection keeps the vertical fov when its aspect changes.
		const real_t fov = in_projection.get_fov();
		camera_matrix.set_perspective(fov, aspect, in_near, in_far, true);
	}
	return camera_matrix;
}

struct CascadeSetup {
	Transform3D light_transform;
	Vector3 camera_origin;
	real_t texture_size = 0;
	real_t pancake_size = 0;
	float soft_shadow_angle = 0;
	real_t split_far = 0;
};

void fit_cascade(const CascadeSetup &in_setup, const Vector3 *in_corners, Cascade &out_cascade) {
	const Basis &basis = in_setup.light_transform.basis;
	const real_t texture_size = in_setup.texture_size;
	// The z axis points against the camera, like in default opengl.
	const Vector3 x_vec = basis.get_column(Vector3::AXIS_X).normalized();
	const Vector3 y_vec = basis.get_column(Vector3::AXIS_Y).normalized();
	const Vector3 z_vec = basis.get_column(Vector3::AXIS_Z).normalized();

	Extent ex = extent_along(x_vec, in_corners);
	Extent ey = extent_along(y_vec, in_corners);
	const Extent ez = extent_along(z_vec, in_corners);

	Vector3 center;
	for (int j = 0; j < 8; j++) {
		center += in_corners[j];
	}
	center /= 8.0;

	real_t radius = 0;
	for (int j = 0; j < 8; j++) {
		const real_t reach = center.distance_to(in_corners[j]);
		if (reach > radius) {
			radius = reach;
		}
	}
	radius *= texture_size / (texture_size - 2.0); //add a texel by each side
	const real_t z_floor = z_vec.dot(center) - radius;

	real_t soft_shadow_expand = 0;
	if (in_setup.soft_shadow_angle > 0.0) {
		float z_range = (z_vec.dot(center) + radius + in_setup.pancake_size) - z_floor;
		soft_shadow_expand = Math::tan(Math::deg_to_rad(in_setup.soft_shadow_angle)) * z_range;
		ex.hi += soft_shadow_expand;
		ey.hi += soft_shadow_expand;
		ex.lo -= soft_shadow_expand;
		ey.lo -= soft_shadow_expand;
	}

	// Snapping the bounds to texel-sized steps stops the shadow edges from crawling when the camera moves.
	const real_t unit = (radius + soft_shadow_expand) * 4.0 / texture_size;
	const real_t x_max_cam = Math::snapped(x_vec.dot(center) + radius + soft_shadow_expand, unit);
	const real_t x_min_cam = Math::snapped(x_vec.dot(center) - radius - soft_shadow_expand, unit);
	const real_t y_max_cam = Math::snapped(y_vec.dot(center) + radius + soft_shadow_expand, unit);
	const real_t y_min_cam = Math::snapped(y_vec.dot(center) - radius - soft_shadow_expand, unit);

	// Casters beyond the far side of the light volume are not needed, so z_min bounds the far plane.
	const Plane bounds[6] = {
		Plane(x_vec, ex.hi),
		Plane(-x_vec, -ex.lo),
		Plane(y_vec, ey.hi),
		Plane(-y_vec, -ey.lo),
		Plane(z_vec, ez.hi + 1e6),
		Plane(-z_vec, -ez.lo)
	};
	Vector<Plane> light_frustum_planes;
	for (const Plane &bound : bounds) {
		light_frustum_planes.push_back(bound);
	}

	const real_t z_top = z_vec.dot(center) + radius + in_setup.pancake_size;
	const real_t depth = z_top - z_floor;
	const real_t half_x = (x_max_cam - x_min_cam) * 0.5;
	const real_t half_y = (y_max_cam - y_min_cam) * 0.5;

	Projection ortho_camera;
	ortho_camera.set_orthogonal(-half_x, half_x, -half_y, half_y, 0, depth);

	Transform3D ortho_transform;
	ortho_transform.basis = basis;
	ortho_transform.origin = x_vec * (x_min_cam + half_x) + y_vec * (y_min_cam + half_y) + z_vec * z_top;

	out_cascade.frustum = RendererSceneCull::Frustum(light_frustum_planes);
	out_cascade.projection = ortho_camera;
	out_cascade.transform = ortho_transform;
	out_cascade.zfar = depth;
	out_cascade.split = in_setup.split_far;
	out_cascade.shadow_texel_size = radius * 2.0 / texture_size;
	out_cascade.bias_scale = depth;
	out_cascade.range_begin = z_top - z_vec.dot(in_setup.camera_origin);
	out_cascade.uv_scale = Vector2(1.0 / (x_max_cam - x_min_cam), 1.0 / (y_max_cam - y_min_cam));
}

struct ConvexCollector {
	PagedArray<Inst *> *result;
	bool operator()(void *in_data) {
		result->push_back(static_cast<Inst *>(in_data));
		return false;
	}
};

struct ShadowView {
	Projection projection;
	Transform3D transform;
	real_t far_plane = 0;
};

// Collects the shadow casters of one light for the shadow passes it needs this frame.
struct ShadowPass {
	RendererSceneCull *cull;
	Inst *light_inst;
	RendererSceneCull::InstanceLightData *light;
	RendererSceneCull::Scenario *scenario;
	Vector3 camera_origin;
	uint32_t visible_layers;
	uint64_t visibility_mask;
	bool animated_material_found = false;

	bool lacks_budget(uint32_t in_passes) const {
		return cull->max_shadows_used + in_passes > RendererSceneCull::MAX_UPDATE_SHADOWS;
	}

	bool is_caster(Inst *in_instance) const {
		if (!in_instance->visible || !((1 << in_instance->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK)) {
			return false;
		}
		const auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(in_instance->base_data);
		if (!data->can_cast_shadows) {
			return false;
		}
		if (!(visible_layers & in_instance->layer_mask & RSG::light_storage->light_get_shadow_caster_mask(light_inst->base))) {
			return false;
		}
		if (in_instance->base_type == RenderingSystemEnums::INSTANCE_PARTICLES && RSG::particles_storage->particles_is_inactive(in_instance->base)) {
			return false;
		}
		return !cull->_is_hidden_by_visibility(in_instance, scenario, camera_origin, visibility_mask);
	}

	void gather_casters(RendererSceneRender::RenderShadowData &out_shadow) {
		PagedArray<Inst *> &found = cull->instance_shadow_cull_result;
		for (uint64_t j = 0; j < found.size(); j++) {
			Inst *caster = found[j];
			if (!is_caster(caster)) {
				continue;
			}
			const auto *data = static_cast<RendererSceneCull::InstanceGeometryData *>(caster->base_data);
			animated_material_found = animated_material_found || data->material_is_animated;
			if (caster->mesh_instance.is_valid()) {
				RSG::mesh_storage->mesh_instance_check_for_update(caster->mesh_instance);
			}
			out_shadow.instances.push_back(data->geometry_instance);
		}
	}

	void render(const Vector<Plane> &in_planes, const ShadowView &in_view, int in_pass) {
		cull->instance_shadow_cull_result.clear();

		const Vector<Vector3> points = Geometry3D::compute_convex_mesh_points(in_planes.ptr(), in_planes.size());
		ConvexCollector collector{ &cull->instance_shadow_cull_result };
		scenario->indexers[RendererSceneCull::Scenario::INDEXER_GEOMETRY].convex_query(in_planes.ptr(), in_planes.size(), points.ptr(), points.size(), collector);

		RendererSceneRender::RenderShadowData &shadow_data = cull->render_shadow_data[cull->max_shadows_used++];
		if (!light->is_shadow_update_full()) {
			cull->light_culler->cull_regular_light(cull->instance_shadow_cull_result);
		}
		gather_casters(shadow_data);

		RSG::mesh_storage->update_mesh_instances();
		RSG::light_storage->light_instance_set_shadow_transform(light->instance, in_view.projection, in_view.transform, in_view.far_plane, 0, in_pass, 0);
		shadow_data.light = light->instance;
		shadow_data.pass = in_pass;
	}

	real_t light_range() const {
		return RSG::light_storage->light_get_param(light_inst->base, RenderingSystemEnums::LIGHT_PARAM_RANGE);
	}
};

Vector<Plane> transformed_planes(const Transform3D &in_transform, const Plane (&in_planes)[6]) {
	Vector<Plane> result;
	for (const Plane &plane : in_planes) {
		result.push_back(in_transform.xform(plane));
	}
	return result;
}

bool cull_paraboloid_halves(ShadowPass &io_pass, const Transform3D &in_light_transform) {
	if (io_pass.lacks_budget(2)) {
		return true;
	}
	const real_t radius = io_pass.light_range();
	for (int i = 0; i < 2; i++) {
		//using this one ensures that raster deferred will have it
		RENDER_TIMESTAMP("Cull OmniLight3D Shadow Paraboloid, Half " + itos(i));

		const real_t z = i == 0 ? -1 : 1;
		const Plane local[6] = {
			Plane(Vector3(0, 0, z), radius),
			Plane(Vector3(1, 0, z).normalized(), radius),
			Plane(Vector3(-1, 0, z).normalized(), radius),
			Plane(Vector3(0, 1, z).normalized(), radius),
			Plane(Vector3(0, -1, z).normalized(), radius),
			Plane(Vector3(0, 0, -z), 0)
		};
		ShadowView view;
		view.transform = in_light_transform;
		view.far_plane = radius;
		io_pass.render(transformed_planes(in_light_transform, local), view, i);
	}
	return false;
}

bool cull_cube_faces(ShadowPass &io_pass, const Transform3D &in_light_transform) {
	static const Vector3 view_normals[6] = {
		Vector3(+1, 0, 0),
		Vector3(-1, 0, 0),
		Vector3(0, -1, 0),
		Vector3(0, +1, 0),
		Vector3(0, 0, +1),
		Vector3(0, 0, -1)
	};
	static const Vector3 view_up[6] = {
		Vector3(0, -1, 0),
		Vector3(0, -1, 0),
		Vector3(0, 0, -1),
		Vector3(0, 0, +1),
		Vector3(0, -1, 0),
		Vector3(0, -1, 0)
	};

	if (io_pass.lacks_budget(6)) {
		return true;
	}
	ShadowView view;
	view.far_plane = io_pass.light_range();
	const real_t z_near = MIN(0.025f, view.far_plane);
	view.projection.set_perspective(90, 1, z_near, view.far_plane);

	for (int i = 0; i < 6; i++) {
		//using this one ensures that raster deferred will have it
		RENDER_TIMESTAMP("Cull OmniLight3D Shadow Cube, Side " + itos(i));
		view.transform = in_light_transform * Transform3D().looking_at(view_normals[i], view_up[i]);
		io_pass.render(view.projection.get_projection_planes(view.transform), view, i);
	}
	return false;
}

bool cull_omni(ShadowPass &io_pass, const Transform3D &in_light_transform) {
	const RenderingSystemEnums::LightOmniShadowMode mode = RSG::light_storage->light_omni_get_shadow_mode(io_pass.light_inst->base);
	if (mode == RenderingSystemEnums::LIGHT_OMNI_SHADOW_DUAL_PARABOLOID || !RSG::light_storage->light_instances_can_render_shadow_cube()) {
		return cull_paraboloid_halves(io_pass, in_light_transform);
	}
	return cull_cube_faces(io_pass, in_light_transform);
}

bool cull_spot(ShadowPass &io_pass, const Transform3D &in_light_transform) {
	RENDER_TIMESTAMP("Cull SpotLight3D Shadow");
	if (io_pass.lacks_budget(1)) {
		return true;
	}

	ShadowView view;
	view.far_plane = io_pass.light_range();
	const real_t angle = RSG::light_storage->light_get_param(io_pass.light_inst->base, RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE);
	const real_t z_near = MIN(0.025f, view.far_plane);
	view.projection.set_perspective(angle * 2.0, 1.0, z_near, view.far_plane);
	view.transform = in_light_transform;
	io_pass.render(view.projection.get_projection_planes(in_light_transform), view, 0);
	return false;
}

bool cull_area(ShadowPass &io_pass, const Transform3D &in_light_transform) {
	if (io_pass.lacks_budget(1)) {
		return true;
	}
	RENDER_TIMESTAMP("Cull AreaLight3D Shadow Paraboloid");

	const real_t radius = io_pass.light_range();
	const Vector2 half_size = RSG::light_storage->light_area_get_size(io_pass.light_inst->base) / 2.0;
	const real_t z = -1;
	const Plane local[6] = {
		Plane(Vector3(0, 0, z), radius),
		Plane(Vector3(1, 0, 0).normalized(), radius + half_size.x),
		Plane(Vector3(-1, 0, 0).normalized(), radius + half_size.x),
		Plane(Vector3(0, 1, 0).normalized(), radius + half_size.y),
		Plane(Vector3(0, -1, 0).normalized(), radius + half_size.y),
		Plane(Vector3(0, 0, -z), 0)
	};
	ShadowView view;
	view.transform = in_light_transform;
	view.far_plane = radius;
	io_pass.render(transformed_planes(in_light_transform, local), view, 0);
	return false;
}

} // namespace SceneCullShadow

void RendererSceneCull::_light_instance_setup_directional_shadow(int in_shadow_index, Instance *in_instance, const Transform3D in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, bool in_cam_vaspect) {
	// For later tight culling, the light culler needs to know the details of the directional light.
	light_culler->prepare_directional_light_begin(in_instance, in_shadow_index);

	InstanceLightData *light = static_cast<InstanceLightData *>(in_instance->base_data);
	const RID base = in_instance->base;
	const SceneCullShadow::SplitPlan plan = SceneCullShadow::plan_splits(base, in_cam_projection, in_cam_orthogonal);
	const bool overlap = RSG::light_storage->light_directional_get_blend_splits(base);

	SceneCullShadow::CascadeSetup setup;
	setup.light_transform = in_instance->transform;
	setup.light_transform.orthonormalize(); //scale does not count on lights
	setup.camera_origin = in_cam_transform.origin;
	setup.texture_size = RSG::light_storage->get_directional_light_shadow_size(light->instance);
	setup.pancake_size = RSG::light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_SHADOW_PANCAKE_SIZE);
	setup.soft_shadow_angle = RSG::light_storage->light_get_param(base, RenderingSystemEnums::LIGHT_PARAM_SIZE);

	Cull::Shadow &shadow = cull.shadows[in_shadow_index];
	cull.shadow_count = in_shadow_index + 1;
	shadow.cascade_count = plan.count;
	shadow.light_instance = light->instance;
	shadow.caster_mask = RSG::light_storage->light_get_shadow_caster_mask(base);

	for (int i = 0; i < plan.count; i++) {
		RENDER_TIMESTAMP("Cull DirectionalLight3D, Split " + itos(i));

		// With blending, each split starts where the previous one started.
		const real_t split_near = plan.edges[(i == 0 || !overlap) ? i : i - 1];
		Projection camera_matrix = SceneCullShadow::split_camera(in_cam_projection, in_cam_orthogonal, split_near, plan.edges[i + 1]);
		Vector<Plane> receiver_frustum_planes = camera_matrix.get_projection_planes(in_cam_transform);

		Vector3 endpoints[8]; // frustum plane endpoints
		bool res = camera_matrix.get_endpoints(in_cam_transform, endpoints);
		CONTINUE_IF(!res);

		light_culler->prepare_directional_light_cascade(in_shadow_index, i, receiver_frustum_planes, endpoints);
		setup.split_far = plan.edges[i + 1];
		SceneCullShadow::fit_cascade(setup, endpoints, shadow.cascades[i]);
	}
}

bool RendererSceneCull::_light_instance_update_shadow(Instance *in_instance, const Transform3D in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, bool in_cam_vaspect, RID in_shadow_atlas, Scenario *in_scenario, float in_screen_mesh_lod_threshold, uint32_t in_visible_layers, uint64_t in_visibility_viewport_mask) {
	Transform3D light_transform = in_instance->transform;
	light_transform.orthonormalize(); //scale does not count on lights

	SceneCullShadow::ShadowPass pass{ this, in_instance, static_cast<InstanceLightData *>(in_instance->base_data), in_scenario, in_cam_transform.origin, in_visible_layers, in_visibility_viewport_mask };

	bool out_of_budget = false;
	switch (RSG::light_storage->light_get_type(in_instance->base)) {
		case RenderingSystemEnums::LIGHT_DIRECTIONAL:
			break;
		case RenderingSystemEnums::LIGHT_OMNI:
			out_of_budget = SceneCullShadow::cull_omni(pass, light_transform);
			break;
		case RenderingSystemEnums::LIGHT_SPOT:
			out_of_budget = SceneCullShadow::cull_spot(pass, light_transform);
			break;
		case RenderingSystemEnums::LIGHT_AREA:
			out_of_budget = SceneCullShadow::cull_area(pass, light_transform);
			break;
	}

	return out_of_budget || pass.animated_material_found;
}

#ifndef SPATIAL_DISABLED
namespace SceneCullCamera {

struct Jitter {
	Vector2 offset;
	float frame_count = 0.0f;
};

// Camera jitter for temporal anti aliasing, taken from a Halton sequence.
Jitter pick_jitter(LocalVector<Vector2> &io_sequence, uint32_t in_phase_count, const Size2 &in_viewport_size) {
	Jitter jitter;
	if (in_phase_count == 0) {
		return jitter;
	}

	const uint32_t known_count = io_sequence.size();
	if (in_phase_count != known_count) {
		// Resize the jitter array and fill it with the pre-computed Halton sequence.
		io_sequence.resize(in_phase_count);
		for (uint32_t i = known_count; i < in_phase_count; i++) {
			io_sequence[i].x = get_halton_value(i, 2);
			io_sequence[i].y = get_halton_value(i, 3);
		}
	}

	const uint64_t phase = RSG::rasterizer->get_frame_number() % in_phase_count;
	jitter.offset = io_sequence[phase] / in_viewport_size;
	jitter.frame_count = float(phase);
	return jitter;
}

// Gives a flat camera its single projection. An XR camera keeps the projections its interface set.
void set_flat_projection(RendererSceneCull::Camera &io_camera, const Size2 &in_viewport_size) {
	const float aspect = in_viewport_size.width / (float)in_viewport_size.height;
	Projection projection;
	switch (io_camera.type) {
		case RendererSceneCull::Camera::ORTHOGONAL:
			projection.set_orthogonal(io_camera.size, aspect, io_camera.znear, io_camera.zfar, io_camera.vaspect);
			break;
		case RendererSceneCull::Camera::PERSPECTIVE:
			projection.set_perspective(io_camera.fov, aspect, io_camera.znear, io_camera.zfar, io_camera.vaspect);
			break;
		case RendererSceneCull::Camera::FRUSTUM:
			projection.set_frustum(io_camera.size, aspect, io_camera.offset, io_camera.znear, io_camera.zfar, io_camera.vaspect);
			break;
		case RendererSceneCull::Camera::XR:
			return;
	}

	io_camera.offsets.resize(1);
	io_camera.offsets[0] = Transform3D();
	io_camera.projections.resize(1);
	io_camera.projections[0] = projection;
}

} // namespace SceneCullCamera
#endif // SPATIAL_DISABLED

void RendererSceneCull::render_camera(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_camera, RID in_scenario, RID in_viewport, Size2 in_viewport_size, uint32_t in_jitter_phase_count, float in_screen_mesh_lod_threshold, RID in_shadow_atlas, float in_window_output_max_value, RenderingSystemTypes::RenderInfo *out_render_info) {
#ifndef SPATIAL_DISABLED

	Camera *camera = camera_owner.get_or_null(in_camera);
	RETURN_IF_NULL(camera);

	const SceneCullCamera::Jitter jitter = SceneCullCamera::pick_jitter(camera_jitter_array, in_jitter_phase_count, in_viewport_size);

	SceneCullCamera::set_flat_projection(*camera, in_viewport_size);
	bool is_orthogonal = camera->type == Camera::ORTHOGONAL;
	for (const Projection &projection : camera->projections) {
		is_orthogonal |= projection.is_orthogonal();
	}

	RendererSceneRender::CameraData camera_data;
	if (camera->projections.size() == 1) {
		camera_data.set_camera(camera->transform * camera->offsets[0], camera->projections[0], is_orthogonal, camera->vaspect, jitter.offset, jitter.frame_count, camera->visible_layers);
	} else if (camera->projections.size() == 2) {
		camera_data.set_multiview_camera(camera->transform, camera->offsets, camera->projections, is_orthogonal, camera->vaspect, camera->visible_layers);
	} else {
		RETURN_AFTER_ERROR_MSG("Unsupported camera setup.");
	}

	RID environment = _render_get_environment(in_camera, in_scenario);
	RID compositor = _render_get_compositor(in_camera, in_scenario);

	RENDER_TIMESTAMP("Update Occlusion Buffer")

	// For now just cull on the first camera
	RendererSceneOcclusionCull::get_singleton()->buffer_update(in_viewport, camera_data.main_transform, camera_data.main_projection, camera_data.is_orthogonal);

	_render_scene(&camera_data, in_render_buffers, environment, camera->attributes, compositor, camera->visible_layers, in_scenario, in_viewport, in_shadow_atlas, RID(), -1, in_screen_mesh_lod_threshold, in_window_output_max_value, true, out_render_info);
#endif
}

void RendererSceneCull::_visibility_cull_threaded(uint32_t in_thread, VisibilityCullData *cull_data) {
	uint32_t total_threads = WorkerThreadPool::get_singleton()->get_thread_count();
	uint32_t bin_from = in_thread * cull_data->cull_count / total_threads;
	uint32_t bin_to = (in_thread + 1 == total_threads) ? cull_data->cull_count : ((in_thread + 1) * cull_data->cull_count / total_threads);

	_visibility_cull(*cull_data, cull_data->cull_offset + bin_from, cull_data->cull_offset + bin_to);
}

namespace SceneCullVisibility {

constexpr uint32_t STATE_MASK = RendererSceneCull::InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN | RendererSceneCull::InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE | RendererSceneCull::InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN;

// The three dependency flags are mutually exclusive states of the range check, so each update rewrites all of them.
void set_state(RendererSceneCull::InstanceData &io_slot, uint32_t in_state) {
	io_slot.flags = (io_slot.flags & ~STATE_MASK) | in_state;
}

} // namespace SceneCullVisibility

void RendererSceneCull::_visibility_cull(const VisibilityCullData &cull_data, uint64_t in_from, uint64_t in_to) {
	Scenario *scenario = cull_data.scenario;
	for (unsigned int i = in_from; i < in_to; i++) {
		InstanceVisibilityData &vd = scenario->instance_visibility[i];
		InstanceData &idata = scenario->instance_data[vd.array_index];

		if (idata.parent_array_index >= 0) {
			const uint32_t parent_flags = scenario->instance_data[idata.parent_array_index].flags;
			const bool parent_shows_children = parent_flags & (InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE | InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN);
			if ((parent_flags & InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN) || !parent_shows_children) {
				SceneCullVisibility::set_state(idata, InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN);
				continue;
			}
		}

		switch (_visibility_range_check<true>(vd, cull_data.camera_position, cull_data.viewport_mask)) {
			case -1:
				SceneCullVisibility::set_state(idata, InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN);
				break;
			case 1:
				SceneCullVisibility::set_state(idata, InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE);
				break;
			case 2:
				SceneCullVisibility::set_state(idata, InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN);
				break;
			default:
				SceneCullVisibility::set_state(idata, 0);
				break;
		}
	}
}

template <bool in_fade_check>
int RendererSceneCull::_visibility_range_check(InstanceVisibilityData &out_vis_data, const Vector3 &in_camera_pos, uint64_t in_viewport_mask) {
	float dist = in_camera_pos.distance_to(out_vis_data.position);
	const RenderingSystemEnums::VisibilityRangeFadeMode &fade_mode = out_vis_data.fade_mode;

	float begin_offset = -out_vis_data.range_begin_margin;
	float end_offset = out_vis_data.range_end_margin;

	if (fade_mode == RenderingSystemEnums::VISIBILITY_RANGE_FADE_DISABLED && !(in_viewport_mask & out_vis_data.viewport_state)) {
		begin_offset = -begin_offset;
		end_offset = -end_offset;
	}

	if (out_vis_data.range_end > 0.0f && dist > out_vis_data.range_end + end_offset) {
		out_vis_data.viewport_state &= ~in_viewport_mask;
		return -1;
	} else if (out_vis_data.range_begin > 0.0f && dist < out_vis_data.range_begin + begin_offset) {
		out_vis_data.viewport_state &= ~in_viewport_mask;
		return 1;
	} else {
		out_vis_data.viewport_state |= in_viewport_mask;
		if (in_fade_check) {
			if (fade_mode != RenderingSystemEnums::VISIBILITY_RANGE_FADE_DISABLED) {
				out_vis_data.children_fade_alpha = 1.0f;
				if (out_vis_data.range_end > 0.0f && dist > out_vis_data.range_end - end_offset) {
					if (fade_mode == RenderingSystemEnums::VISIBILITY_RANGE_FADE_DEPENDENCIES) {
						out_vis_data.children_fade_alpha = MIN(1.0f, (dist - (out_vis_data.range_end - end_offset)) / (2.0f * out_vis_data.range_end_margin));
					}
					return 2;
				} else if (out_vis_data.range_begin > 0.0f && dist < out_vis_data.range_begin - begin_offset) {
					if (fade_mode == RenderingSystemEnums::VISIBILITY_RANGE_FADE_DEPENDENCIES) {
						out_vis_data.children_fade_alpha = MIN(1.0f, 1.0 - (dist - (out_vis_data.range_begin + begin_offset)) / (2.0f * out_vis_data.range_begin_margin));
					}
					return 2;
				}
			}
		}
		return 0;
	}
}

bool RendererSceneCull::_visibility_parent_check(const Scenario *in_scenario, const InstanceData &in_instance_data) {
	if (in_instance_data.parent_array_index == -1) {
		return true;
	}
	const uint32_t &parent_flags = in_scenario->instance_data[in_instance_data.parent_array_index].flags;
	return ((parent_flags & InstanceData::FLAG_VISIBILITY_DEPENDENCY_NEEDS_CHECK) == InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE) || (parent_flags & InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN);
}

// Shadow casters skip the main camera cull, so they need the same visibility test as the objects it keeps.
bool RendererSceneCull::_is_hidden_by_visibility(const Instance *in_instance, Scenario *in_scenario, const Vector3 &in_camera_origin, uint64_t in_viewport_mask) {
	if (in_instance->array_index == -1) {
		return false;
	}
	const InstanceData &idata = in_scenario->instance_data[in_instance->array_index];
	const uint32_t visibility_flags = idata.flags & (InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE | InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN | InstanceData::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN);
	if (visibility_flags == InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE || visibility_flags == InstanceData::FLAG_VISIBILITY_DEPENDENCY_HIDDEN) {
		return true;
	}
	if (visibility_flags != InstanceData::FLAG_VISIBILITY_DEPENDENCY_NEEDS_CHECK) {
		return false;
	}
	if (idata.visibility_index != -1 && _visibility_range_check<false>(in_scenario->instance_visibility[idata.visibility_index], in_camera_origin, in_viewport_mask) != 0) {
		return true;
	}
	return !_visibility_parent_check(in_scenario, idata);
}

void RendererSceneCull::_scene_cull_threaded(uint32_t in_thread, CullData *cull_data) {
	uint32_t cull_total = cull_data->scenario->instance_data.size();
	uint32_t total_threads = WorkerThreadPool::get_singleton()->get_thread_count();
	uint32_t cull_from = in_thread * cull_total / total_threads;
	uint32_t cull_to = (in_thread + 1 == total_threads) ? cull_total : ((in_thread + 1) * cull_total / total_threads);

	_scene_cull(*cull_data, scene_cull_result_threads[in_thread], cull_from, cull_to);
}

namespace SceneCullWalk {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::InstanceData Slot;
typedef RendererSceneCull::InstanceGeometryData GeometryData;
typedef Pair<float, uint32_t> LightScore;

constexpr uint32_t VISIBILITY_DEPENDENCY_MASK = Slot::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE | Slot::FLAG_VISIBILITY_DEPENDENCY_HIDDEN | Slot::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN;

// The score storage is reused between meshes to avoid allocating per mesh.
thread_local LocalVector<LightScore> light_scores[3];

// The best few lights of one type for the current mesh, kept as a max heap on score.
struct TypeSlots {
	LocalVector<LightScore> *scores = nullptr;
	uint32_t seen = 0;
	uint32_t used = 0;
	bool heapified = false;
};

// Lights of each type compete for the per-mesh slots. A light replaces the current worst one
// when its score is lower. The worst score sits at element 0 of the heap, so checking it is O(1)
// and replacing it is O(log n).
class LightPicker {
	TypeSlots slots[3];
	SortArray<LightScore> heap_ops; // SortArray has heap functions, but no local storage.
	RenderGeometryInstance *target;
	uint32_t max_per_mesh;

public:
	LightPicker(RenderGeometryInstance *in_target, uint32_t in_max_per_mesh) :
			target(in_target), max_per_mesh(in_max_per_mesh) {
		for (int i = 0; i < 3; i++) {
			light_scores[i].clear();
			slots[i].scores = &light_scores[i];
		}
	}

	// Directional lights have no slots.
	TypeSlots *slots_for(RenderingSystemEnums::LightType in_type) {
		if (in_type < RenderingSystemEnums::LIGHT_OMNI || in_type > RenderingSystemEnums::LIGHT_AREA) {
			return nullptr;
		}
		return &slots[in_type - RenderingSystemEnums::LIGHT_OMNI];
	}

	void offer(TypeSlots &io_slots, RID in_light_instance, RenderingSystemEnums::LightType in_type, float in_score) {
		LocalVector<LightScore> &scores = *io_slots.scores;
		if (io_slots.used < max_per_mesh) {
			scores.push_back(LightScore(in_score, io_slots.used));
			target->pair_light_instance(in_light_instance, in_type, io_slots.used++);
			return;
		}
		if (!io_slots.heapified) {
			heap_ops.make_heap(0, io_slots.used, &scores[0]);
			io_slots.heapified = true;
		}
		if (in_score < scores[0].first) {
			const uint32_t replace_index = scores[0].second;
			target->pair_light_instance(in_light_instance, in_type, replace_index);
			heap_ops.adjust_heap(0, 0, io_slots.used, LightScore(in_score, replace_index), &scores[0]);
		}
	}
};

// Walks a range of the scenario's packed instances and sorts what the camera and the shadows can see.
class CullWalker {
	RendererSceneCull &self;
	RendererSceneCull::CullData &cull_data;
	RendererSceneCull::InstanceCullResult &result;

	const uint64_t frame_number;
	const float lightmap_probe_update_speed;
	const uint32_t max_lights_per_mesh;
	const uint32_t max_lights_total;
	const Transform3D inv_cam_transform;
	const float z_near;
	const bool is_orthogonal;

	RID pair_buffer[RendererSceneCull::MAX_INSTANCE_PAIRS];
	uint32_t sdfgi_last_light_index = 0xFFFFFFFF;
	uint32_t sdfgi_last_light_cascade = 0xFFFFFFFF;

	// The instance being visited.
	uint64_t index = 0;
	Slot *idata = nullptr;
	uint32_t visibility_flags = 0;
	int32_t visibility_check = -1;
	bool mesh_visible = false;

	RID instance_rid() const {
		return RID::from_uint64(idata->instance_data_rid);
	}

	GeometryData *geometry() const {
		return static_cast<GeometryData *>(idata->instance->base_data);
	}

	bool hidden_by_visibility_checks() const {
		return visibility_flags == Slot::FLAG_VISIBILITY_DEPENDENCY_HIDDEN_CLOSE_RANGE || visibility_flags == Slot::FLAG_VISIBILITY_DEPENDENCY_HIDDEN;
	}

	// The range and parent checks are costly, so the answer is kept for the other tests on this instance.
	bool passes_visibility() {
		if (visibility_check < 0) {
			visibility_check = visibility_flags != Slot::FLAG_VISIBILITY_DEPENDENCY_NEEDS_CHECK || (in_visibility_range() && self._visibility_parent_check(cull_data.scenario, *idata));
		}
		return visibility_check;
	}

	bool in_visibility_range() {
		if (idata->visibility_index == -1) {
			return true;
		}
		return self._visibility_range_check<false>(cull_data.scenario->instance_visibility[idata->visibility_index], cull_data.cam_transform.origin, cull_data.visibility_viewport_mask) == 0;
	}

	bool is_occluded() const {
		if (cull_data.occlusion_buffer == nullptr || (idata->flags & Slot::FLAG_IGNORE_OCCLUSION_CULLING) != 0) {
			return false;
		}
		return cull_data.occlusion_buffer->is_occluded(cull_data.scenario->instance_aabbs[index].bounds, cull_data.cam_transform.origin, inv_cam_transform, *cull_data.camera_matrix, z_near, is_orthogonal, idata->occlusion_timeout);
	}

	bool is_seen_by_camera() {
		return (cull_data.visible_layers & idata->layer_mask) && cull_data.scenario->instance_aabbs[index].in_frustum(cull_data.cull->frustum) && passes_visibility() && !is_occluded();
	}

	void add_light() {
		result.lights.push_back(idata->instance);
		result.light_instances.push_back(instance_rid());
		if (cull_data.shadow_atlas.is_valid() && RSG::light_storage->light_has_shadow(idata->base_rid)) {
			RSG::light_storage->light_instance_mark_visible(instance_rid()); //mark it visible for shadow allocation later
		}
	}

	void queue_probe_render() {
		auto *probe = static_cast<RendererSceneCull::InstanceReflectionProbeData *>(idata->instance->base_data);
		cull_data.cull->lock.lock();
		if (!probe->update_list.in_list()) {
			probe->render_step = 0;
			self.reflection_probe_render_list.add_last(&probe->update_list);
		}
		cull_data.cull->lock.unlock();
	}

	void add_reflection_probe() {
		if (cull_data.render_reflection_probe == idata->instance) {
			return; //avoid entering The Matrix
		}
		if ((idata->flags & Slot::FLAG_REFLECTION_PROBE_DIRTY) || RSG::light_storage->reflection_probe_instance_needs_redraw(instance_rid())) {
			queue_probe_render();
			idata->flags &= ~Slot::FLAG_REFLECTION_PROBE_DIRTY;
		}
		if (RSG::light_storage->reflection_probe_instance_has_reflection(instance_rid())) {
			result.reflections.push_back(instance_rid());
		}
	}

	void add_voxel_gi() {
		auto *voxel_gi = static_cast<RendererSceneCull::InstanceVoxelGIData *>(idata->instance->base_data);
		cull_data.cull->lock.lock();
		if (!voxel_gi->update_element.in_list()) {
			self.voxel_gi_update_list.add(&voxel_gi->update_element);
		}
		cull_data.cull->lock.unlock();
		result.voxel_gi_instances.push_back(instance_rid());
	}

	void add_notifier() {
		RendererSceneCull::InstanceVisibilityNotifierData *notifier = idata->visibility_notifier;
		if (!notifier->list_element.in_list()) {
			self.visible_notifier_list_lock.lock();
			self.visible_notifier_list.add(&notifier->list_element);
			self.visible_notifier_list_lock.unlock();
			notifier->just_visible = true;
		}
		notifier->visible_in_frame = RSG::rasterizer->get_frame_number();
	}

	// False when the particles are idle and should not be drawn.
	bool process_particles() {
		if (RSG::particles_storage->particles_is_inactive(idata->base_rid)) {
			return false;
		}
		cull_data.cull->lock.lock();
		RSG::particles_storage->particles_request_process(idata->base_rid);
		cull_data.cull->lock.unlock();

		RS::get_singleton()->call_on_render_thread(static_callable(&RendererSceneCull::_scene_particles_set_view_axis).bind(idata->base_rid, -cull_data.cam_transform.basis.get_column(2).normalized(), cull_data.cam_transform.basis.get_column(1).normalized()));
		RenderingSystemDefault::redraw_request();
		return true;
	}

	void apply_parent_fade() {
		if (idata->parent_array_index == -1) {
			return;
		}
		float fade = 1.0f;
		const Slot &parent = cull_data.scenario->instance_data[idata->parent_array_index];
		if (parent.flags & Slot::FLAG_VISIBILITY_DEPENDENCY_FADE_CHILDREN) {
			fade = cull_data.scenario->instance_visibility[parent.visibility_index].children_fade_alpha;
		}
		idata->instance_geometry->set_parent_fade_alpha(fade);
	}

	float light_score(const Vector3 &in_mesh_center, const Inst *in_light) const {
		// Large scores are worse, so linear with distance, inverse with energy and range.
		Vector3 light_center = in_light->transformed_aabb.get_center();
		float light_range_energy =
				RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LightParam::LIGHT_PARAM_RANGE) *
				RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LightParam::LIGHT_PARAM_ENERGY);
		return in_mesh_center.distance_to(light_center) / MAX(0.01f, light_range_energy);
	}

	bool affects_mesh(const Inst *in_light) const {
		if (!(RSG::light_storage->light_get_cull_mask(in_light->base) & idata->layer_mask)) {
			return false;
		}
		// A baked light is already in the lightmap.
		return !((RSG::light_storage->light_get_bake_mode(in_light->base) == RenderingSystemEnums::LIGHT_BAKE_STATIC) && idata->instance->lightmap);
	}

	// Of the lights paired with a mesh only the closest few are sent to the renderer.
	bool refresh_lights() {
		if (!(self.geometry_instance_pair_mask & (1 << RenderingSystemEnums::INSTANCE_LIGHT)) || !(idata->flags & Slot::FLAG_GEOM_LIGHTING_DIRTY)) {
			return true;
		}
		GeometryData *geom = geometry();
		RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
		geom->geometry_instance->clear_light_instances();

		if (max_lights_per_mesh > 0 && max_lights_total > 0) {
			LightPicker picker(geom->geometry_instance, max_lights_per_mesh);
			const Vector3 mesh_center = idata->instance->transformed_aabb.get_center();
			for (const Inst *light_inst : geom->lights) {
				const RenderingSystemEnums::LightType type = RSG::light_storage->light_get_type(light_inst->base);
				TypeSlots *slots = picker.slots_for(type);
				if (slots == nullptr || slots->seen++ >= max_lights_total || !affects_mesh(light_inst)) {
					continue;
				}
				const auto *light = static_cast<RendererSceneCull::InstanceLightData *>(light_inst->base_data);
				picker.offer(*slots, light->instance, type, light_score(mesh_center, light_inst));
			}
		}
		idata->flags &= ~Slot::FLAG_GEOM_LIGHTING_DIRTY;
		return true;
	}

	bool refresh_projector_softshadow() {
		if (!(idata->flags & Slot::FLAG_GEOM_PROJECTOR_SOFTSHADOW_DIRTY)) {
			return true;
		}
		GeometryData *geom = geometry();
		RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
		cull_data.cull->lock.lock();
		geom->geometry_instance->set_softshadow_projector_pairing(geom->softshadow_count > 0, geom->projector_count > 0);
		cull_data.cull->lock.unlock();
		idata->flags &= ~Slot::FLAG_GEOM_PROJECTOR_SOFTSHADOW_DIRTY;
		return true;
	}

	// Hands one kind of paired instances to the geometry, at most MAX_INSTANCE_PAIRS of them.
	template <typename Pick, typename Apply>
	bool publish_pairs(const HashSet<Inst *> &in_members, uint32_t in_dirty_flag, Pick in_pick, Apply in_apply) {
		uint32_t count = 0;
		for (const Inst *member : in_members) {
			pair_buffer[count++] = in_pick(member);
			if (count == RendererSceneCull::MAX_INSTANCE_PAIRS) {
				break;
			}
		}
		RenderGeometryInstance *target = geometry()->geometry_instance;
		RETURN_VALUE_IF_NULL(target, false);
		in_apply(target, pair_buffer, count);
		idata->flags &= ~in_dirty_flag;
		return true;
	}

	bool refresh_reflection_probes() {
		if (!(self.geometry_instance_pair_mask & (1 << RenderingSystemEnums::INSTANCE_REFLECTION_PROBE)) || !(idata->flags & Slot::FLAG_GEOM_REFLECTION_DIRTY)) {
			return true;
		}
		return publish_pairs(
				geometry()->reflection_probes, Slot::FLAG_GEOM_REFLECTION_DIRTY,
				[](const Inst *in_member) { return static_cast<RendererSceneCull::InstanceReflectionProbeData *>(in_member->base_data)->instance; },
				[](RenderGeometryInstance *in_target, const RID *in_rids, uint32_t in_count) { in_target->pair_reflection_probe_instances(in_rids, in_count); });
	}

	bool refresh_decals() {
		if (!(self.geometry_instance_pair_mask & (1 << RenderingSystemEnums::INSTANCE_DECAL)) || !(idata->flags & Slot::FLAG_GEOM_DECAL_DIRTY)) {
			return true;
		}
		return publish_pairs(
				geometry()->decals, Slot::FLAG_GEOM_DECAL_DIRTY,
				[](const Inst *in_member) { return static_cast<RendererSceneCull::InstanceDecalData *>(in_member->base_data)->instance; },
				[](RenderGeometryInstance *in_target, const RID *in_rids, uint32_t in_count) { in_target->pair_decal_instances(in_rids, in_count); });
	}

	bool refresh_voxel_gi() {
		if (!(idata->flags & Slot::FLAG_GEOM_VOXEL_GI_DIRTY)) {
			return true;
		}
		return publish_pairs(
				geometry()->voxel_gi_instances, Slot::FLAG_GEOM_VOXEL_GI_DIRTY,
				[](const Inst *in_member) { return static_cast<RendererSceneCull::InstanceVoxelGIData *>(in_member->base_data)->probe_instance; },
				[](RenderGeometryInstance *in_target, const RID *in_rids, uint32_t in_count) { in_target->pair_voxel_gi_instances(in_rids, in_count); });
	}

	// Eases the spherical harmonics of a dynamic object toward the ones its lightmap probe gave it.
	bool refresh_lightmap_capture() {
		Inst *instance = idata->instance;
		if (!(idata->flags & Slot::FLAG_LIGHTMAP_CAPTURE) || instance->last_frame_pass == frame_number || instance->lightmap_target_sh.is_empty() || instance->lightmap_sh.is_empty()) {
			return true;
		}
		Color *sh = instance->lightmap_sh.ptrw();
		const Color *target_sh = instance->lightmap_target_sh.ptr();
		for (uint32_t j = 0; j < 9; j++) {
			sh[j] = sh[j].lerp(target_sh[j], MIN(1.0, lightmap_probe_update_speed));
		}
		RenderGeometryInstance *target = geometry()->geometry_instance;
		RETURN_VALUE_IF_NULL(target, false);
		cull_data.cull->lock.lock();
		target->set_lightmap_capture(sh);
		cull_data.cull->lock.unlock();
		instance->last_frame_pass = frame_number;
		return true;
	}

	// False when the geometry instance is missing, which ends the whole walk.
	bool add_geometry(uint32_t in_base_type) {
		bool keep = true;
		if (idata->flags & Slot::FLAG_REDRAW_IF_VISIBLE) {
			RenderingSystemDefault::redraw_request();
		}
		if (in_base_type == RenderingSystemEnums::INSTANCE_MESH) {
			mesh_visible = true;
		} else if (in_base_type == RenderingSystemEnums::INSTANCE_PARTICLES) {
			keep = process_particles();
		}
		apply_parent_fade();

		if (!(refresh_lights() && refresh_projector_softshadow() && refresh_reflection_probes() && refresh_decals() && refresh_voxel_gi() && refresh_lightmap_capture())) {
			return false;
		}
		if (keep) {
			result.geometry_instances.push_back(idata->instance_geometry);
		}
		return true;
	}

	bool add_visible() {
		const uint32_t base_type = idata->flags & Slot::FLAG_BASE_TYPE_MASK;
		switch (base_type) {
			case RenderingSystemEnums::INSTANCE_LIGHT:
				add_light();
				break;
			case RenderingSystemEnums::INSTANCE_REFLECTION_PROBE:
				add_reflection_probe();
				break;
			case RenderingSystemEnums::INSTANCE_DECAL:
				result.decals.push_back(instance_rid());
				break;
			case RenderingSystemEnums::INSTANCE_VOXEL_GI:
				add_voxel_gi();
				break;
			case RenderingSystemEnums::INSTANCE_LIGHTMAP:
				result.lightmaps.push_back(instance_rid());
				break;
			case RenderingSystemEnums::INSTANCE_FOG_VOLUME:
				result.fog_volumes.push_back(instance_rid());
				break;
			case RenderingSystemEnums::INSTANCE_VISIBLITY_NOTIFIER:
				add_notifier();
				break;
			default:
				if (((1 << base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) && !(idata->flags & Slot::FLAG_CAST_SHADOWS_ONLY)) {
					return add_geometry(base_type);
				}
				break;
		}
		return true;
	}

	bool casts_into(const RendererSceneCull::Cull::Shadow &in_shadow) const {
		const uint32_t base_type = idata->flags & Slot::FLAG_BASE_TYPE_MASK;
		if (!((1 << base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) || !(idata->flags & Slot::FLAG_CAST_SHADOWS)) {
			return false;
		}
		if (!(cull_data.visible_layers & idata->layer_mask & in_shadow.caster_mask)) {
			return false;
		}
		return !(base_type == RenderingSystemEnums::INSTANCE_PARTICLES && RSG::particles_storage->particles_is_inactive(idata->base_rid));
	}

	void add_directional_casters() {
		const RendererSceneCull::Cull &culled = *cull_data.cull;
		for (uint32_t j = 0; j < culled.shadow_count; j++) {
			for (uint32_t k = 0; k < culled.shadows[j].cascade_count; k++) {
				if (!self.light_culler->cull_directional_light(cull_data.scenario->instance_aabbs[index], j, k)) { // pass the cascade index
					continue;
				}
				if (!cull_data.scenario->instance_aabbs[index].in_frustum(culled.shadows[j].cascades[k].frustum) || !passes_visibility()) {
					continue;
				}
				if (casts_into(culled.shadows[j])) {
					result.directional_shadows[j].cascade_geometry_instances[k].push_back(idata->instance_geometry);
					mesh_visible = true;
				}
			}
		}
	}

	void add_sdfgi_light(uint32_t in_region) {
		const RendererSceneCull::Cull::SDFGI &sdfgi = cull_data.cull->sdfgi;
		auto *light = static_cast<RendererSceneCull::InstanceLightData *>(idata->instance->base_data);
		if (light->bake_mode != RenderingSystemEnums::LIGHT_BAKE_STATIC || sdfgi.region_cascade[in_region] > light->max_sdfgi_cascade) {
			return;
		}
		if (sdfgi_last_light_index != index || sdfgi_last_light_cascade != sdfgi.region_cascade[in_region]) {
			sdfgi_last_light_index = index;
			sdfgi_last_light_cascade = sdfgi.region_cascade[in_region];
			result.sdfgi_cascade_lights[sdfgi_last_light_cascade].push_back(light->instance);
		}
	}

	void add_sdfgi_instances() {
		const RendererSceneCull::Cull::SDFGI &sdfgi = cull_data.cull->sdfgi;
		for (uint32_t j = 0; j < sdfgi.region_count; j++) {
			if (!cull_data.scenario->instance_aabbs[index].in_aabb(sdfgi.region_aabb[j])) {
				continue;
			}
			const uint32_t base_type = idata->flags & Slot::FLAG_BASE_TYPE_MASK;
			if (base_type == RenderingSystemEnums::INSTANCE_LIGHT) {
				add_sdfgi_light(j);
			} else if (((1 << base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) && (idata->flags & Slot::FLAG_USES_BAKED_LIGHT) && (cull_data.visible_layers & idata->layer_mask)) {
				result.sdfgi_region_geometry_instances[j].push_back(idata->instance_geometry);
				mesh_visible = true;
			}
		}
	}

	bool visit(uint64_t in_index) {
		index = in_index;
		idata = &cull_data.scenario->instance_data[index];
		visibility_flags = idata->flags & VISIBILITY_DEPENDENCY_MASK;
		visibility_check = -1;
		mesh_visible = false;

		if (!hidden_by_visibility_checks()) {
			if ((is_seen_by_camera() || (idata->flags & Slot::FLAG_IGNORE_ALL_CULLING)) && !add_visible()) {
				return false;
			}
			add_directional_casters();
		}
		add_sdfgi_instances();

		if (mesh_visible && idata->flags & Slot::FLAG_USES_MESH_INSTANCE) {
			result.mesh_instances.push_back(idata->instance->mesh_instance);
		}
		return true;
	}

public:
	CullWalker(RendererSceneCull &in_self, RendererSceneCull::CullData &in_cull_data, RendererSceneCull::InstanceCullResult &in_result) :
			self(in_self),
			cull_data(in_cull_data),
			result(in_result),
			frame_number(RSG::rasterizer->get_frame_number()),
			lightmap_probe_update_speed(RSG::light_storage->lightmap_get_probe_capture_update_speed() * RSG::rasterizer->get_frame_delta_time()),
			max_lights_per_mesh(in_self.scene_render->get_max_lights_per_mesh()),
			max_lights_total(in_self.scene_render->get_max_lights_total()),
			inv_cam_transform(in_cull_data.cam_transform.inverse()),
			z_near(in_cull_data.camera_matrix->get_z_near()),
			is_orthogonal(in_cull_data.camera_matrix->is_orthogonal()) {}

	void run(uint64_t in_from, uint64_t in_to) {
		for (uint64_t i = in_from; i < in_to; i++) {
			if (!visit(i)) {
				return;
			}
		}
	}
};

} // namespace SceneCullWalk

void RendererSceneCull::_scene_cull(CullData &cull_data, InstanceCullResult &cull_result, uint64_t in_from, uint64_t in_to) {
	SceneCullWalk::CullWalker walker(*this, cull_data, cull_result);
	walker.run(in_from, in_to);
}

void RendererSceneCull::_scene_particles_set_view_axis(RID in_particles, const Vector3 &in_axis, const Vector3 &in_up_axis) {
	RSG::particles_storage->particles_set_view_axis(in_particles, in_axis, in_up_axis);
}

namespace SceneCullFrame {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::InstanceLightData LightData;

// What _render_scene was asked to draw.
struct Inputs {
	const RendererSceneRender::CameraData *camera_data = nullptr;
	Ref<RenderSceneBuffers> render_buffers;
	RID environment;
	RID force_camera_attributes;
	RID compositor;
	uint32_t visible_layers = 0;
	RID scenario;
	RID viewport;
	RID shadow_atlas;
	RID reflection_probe;
	int reflection_probe_pass = 0;
	float screen_mesh_lod_threshold = 0;
	float window_output_max_value = 0;
	bool using_shadows = true;
	RenderingSystemTypes::RenderInfo *render_info = nullptr;
};

// Measures how much of the screen a light covers by projecting its extent onto the camera near plane.
class CoverageProbe {
	const Transform3D cam_xf;
	const float zn;
	const Plane near_plane;
	const Vector2 half_extents;
	const bool orthogonal;

	float of_segment(const Vector3 &in_start, const Vector3 &in_end) const {
		Vector3 points[2] = { in_start, in_end };
		if (!orthogonal) {
			//if using perspetive, map them to near plane
			for (int j = 0; j < 2; j++) {
				if (near_plane.distance_to(points[j]) < 0) {
					points[j].z = -zn; //small hack to keep size constant when hitting the screen
				}

				near_plane.intersects_segment(cam_xf.origin, points[j], &points[j]); //map to plane
			}
		}

		float screen_diameter = points[0].distance_to(points[1]) * 2;
		return screen_diameter / (half_extents.x + half_extents.y);
	}

	float of_sphere(const Inst *in_light, float in_radius) const {
		const Vector3 &origin = in_light->transform.origin;
		return of_segment(origin, origin + cam_xf.basis.get_column(0) * in_radius);
	}

	float of_cone(const Inst *in_light) const {
		float radius = RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LIGHT_PARAM_RANGE);
		float angle = RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE);

		float w = radius * Math::sin(Math::deg_to_rad(angle));
		float d = radius * Math::cos(Math::deg_to_rad(angle));

		Vector3 base = in_light->transform.origin - in_light->transform.basis.get_column(2).normalized() * d;
		return of_segment(base, base + cam_xf.basis.get_column(0) * w);
	}

public:
	explicit CoverageProbe(const RendererSceneRender::CameraData *in_camera) :
			cam_xf(in_camera->main_transform),
			zn(in_camera->main_projection.get_z_near()),
			near_plane(-cam_xf.basis.get_column(2), cam_xf.origin + cam_xf.basis.get_column(2) * -zn),
			half_extents(in_camera->main_projection.get_viewport_half_extents()),
			orthogonal(in_camera->is_orthogonal) {}

	float of(const Inst *in_light) const {
		switch (RSG::light_storage->light_get_type(in_light->base)) {
			case RenderingSystemEnums::LIGHT_OMNI:
				return of_sphere(in_light, RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LIGHT_PARAM_RANGE));
			case RenderingSystemEnums::LIGHT_SPOT:
				return of_cone(in_light);
			case RenderingSystemEnums::LIGHT_AREA: {
				float diagonal = RSG::light_storage->light_area_get_size(in_light->base).length();
				return of_sphere(in_light, RSG::light_storage->light_get_param(in_light->base, RenderingSystemEnums::LIGHT_PARAM_RANGE) + diagonal);
			}
			default:
				PRINT_ERROR("Invalid Light Type");
				return 0.f;
		}
	}
};

// One call of _render_scene: culls the scenario for a camera and hands the result to the renderer.
class Frame {
	RendererSceneCull &self;
	const Inputs &in;
	RendererSceneCull::Scenario *scenario;
	Inst *render_reflection_probe;
	Vector3 camera_position;
	Vector<RID> directional_lights;

	const RendererSceneRender::CameraData &camera() const {
		return *in.camera_data;
	}

	uint64_t viewport_visibility_mask() const {
		return scenario->viewport_visibility_masks.has(in.viewport) ? scenario->viewport_visibility_masks[in.viewport] : 0;
	}

	void cull_visibility_bins() {
		if (!scenario->viewport_visibility_masks.has(in.viewport)) {
			self.scenario_add_viewport_visibility_mask(scenario->self, in.viewport);
		}

		RendererSceneCull::VisibilityCullData bins;
		bins.scenario = scenario;
		bins.viewport_mask = scenario->viewport_visibility_masks[in.viewport];
		bins.camera_position = camera_position;

		for (int i = scenario->instance_visibility.get_bin_count() - 1; i > 0; i--) { // We skip bin 0
			bins.cull_offset = scenario->instance_visibility.get_bin_start(i);
			bins.cull_count = scenario->instance_visibility.get_bin_size(i);
			if (bins.cull_count == 0) {
				continue;
			}

			if (bins.cull_count > self.thread_cull_threshold) {
				WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(&self, &RendererSceneCull::_visibility_cull_threaded, &bins, WorkerThreadPool::get_singleton()->get_thread_count(), -1, true, CACHED_NAME("VisibilityCullInstances"));
				WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);
			} else {
				self._visibility_cull(bins, bins.cull_offset, bins.cull_offset + bins.cull_count);
			}
		}
	}

	bool wants_directional_shadow(const Inst *in_light) const {
		if (!in.using_shadows || !in.shadow_atlas.is_valid() || !RSG::light_storage->light_has_shadow(in_light->base)) {
			return false;
		}
		const bool sky_only = RSG::light_storage->light_get_type(in_light->base) == RenderingSystemEnums::LIGHT_DIRECTIONAL && RSG::light_storage->light_directional_get_sky_mode(in_light->base) == RenderingSystemEnums::LIGHT_DIRECTIONAL_SKY_MODE_SKY_ONLY;
		return !sky_only;
	}

	void collect_directional_lights() {
		self.cull.shadow_count = 0;

		Vector<Inst *> lights_with_shadow;
		for (Inst *candidate : scenario->directional_lights) {
			if (!candidate->visible || !(candidate->layer_mask & in.visible_layers)) {
				continue;
			}
			if (directional_lights.size() >= RendererSceneRender::MAX_DIRECTIONAL_LIGHTS) {
				break;
			}
			LightData *light = static_cast<LightData *>(candidate->base_data);
			if (light == nullptr) {
				continue;
			}
			if (wants_directional_shadow(candidate)) {
				lights_with_shadow.push_back(candidate);
			}
			directional_lights.push_back(light->instance);
		}

		RSG::light_storage->set_directional_shadow_count(lights_with_shadow.size());
		for (int i = 0; i < lights_with_shadow.size(); i++) {
			self._light_instance_setup_directional_shadow(i, lights_with_shadow[i], camera().main_transform, camera().main_projection, camera().is_orthogonal, camera().vaspect);
		}
	}

	void collect_sdfgi_regions() {
		RendererSceneCull::Cull::SDFGI &sdfgi = self.cull.sdfgi;
		sdfgi.region_count = 0;
		if (!in.reflection_probe.is_null()) {
			return;
		}
		sdfgi.cascade_light_count = 0;

		uint32_t prev_cascade = 0xFFFFFFFF;
		const uint32_t pending_region_count = self.scene_render->sdfgi_get_pending_region_count(in.render_buffers);
		for (uint32_t i = 0; i < pending_region_count; i++) {
			sdfgi.region_aabb[i] = self.scene_render->sdfgi_get_pending_region_bounds(in.render_buffers, i);
			const uint32_t region_cascade = self.scene_render->sdfgi_get_pending_region_cascade(in.render_buffers, i);
			sdfgi.region_cascade[i] = region_cascade;

			if (region_cascade != prev_cascade) {
				sdfgi.cascade_light_index[sdfgi.cascade_light_count++] = region_cascade;
				prev_cascade = region_cascade;
			}
		}
		sdfgi.region_count = pending_region_count;
	}

	void cull_instances() {
		self.scene_cull_result.clear();

		const uint64_t cull_to = scenario->instance_data.size();
		RendererSceneCull::CullData cull_data;
		//prepare for eventual thread usage
		cull_data.cull = &self.cull;
		cull_data.scenario = scenario;
		cull_data.shadow_atlas = in.shadow_atlas;
		cull_data.cam_transform = camera().main_transform;
		cull_data.visible_layers = in.visible_layers;
		cull_data.render_reflection_probe = render_reflection_probe;
		cull_data.occlusion_buffer = RendererSceneOcclusionCull::get_singleton()->buffer_get_ptr(in.viewport);
		cull_data.camera_matrix = &camera().main_projection;
		cull_data.visibility_viewport_mask = viewport_visibility_mask();

		if (cull_to > self.thread_cull_threshold) {
			//multiple threads
			for (RendererSceneCull::InstanceCullResult &thread : self.scene_cull_result_threads) {
				thread.clear();
			}

			WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(&self, &RendererSceneCull::_scene_cull_threaded, &cull_data, self.scene_cull_result_threads.size(), -1, true, CACHED_NAME("RenderCullInstances"));
			WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);

			for (RendererSceneCull::InstanceCullResult &thread : self.scene_cull_result_threads) {
				self.scene_cull_result.append_from(thread);
			}
		} else {
			self._scene_cull(cull_data, self.scene_cull_result, 0, cull_to);
		}

		const PagedArray<RID> &mesh_instances = self.scene_cull_result.mesh_instances;
		if (mesh_instances.size()) {
			for (uint64_t i = 0; i < mesh_instances.size(); i++) {
				RSG::mesh_storage->mesh_instance_check_for_update(mesh_instances[i]);
			}
			RSG::mesh_storage->update_mesh_instances();
		}
	}

	void queue_directional_shadow_passes() {
		for (uint32_t i = 0; i < self.cull.shadow_count; i++) {
			for (uint32_t j = 0; j < self.cull.shadows[i].cascade_count; j++) {
				const RendererSceneCull::Cull::Shadow::Cascade &c = self.cull.shadows[i].cascades[j];
				RSG::light_storage->light_instance_set_shadow_transform(self.cull.shadows[i].light_instance, c.projection, c.transform, c.zfar, c.split, j, c.shadow_texel_size, c.bias_scale, c.range_begin, c.uv_scale);
				if (self.max_shadows_used == RendererSceneCull::MAX_UPDATE_SHADOWS) {
					continue;
				}
				RendererSceneRender::RenderShadowData &pass = self.render_shadow_data[self.max_shadows_used++];
				pass.light = self.cull.shadows[i].light_instance;
				pass.pass = j;
				pass.instances.merge_unordered(self.scene_cull_result.directional_shadows[i].cascade_geometry_instances[j]);
			}
		}
	}

	void refresh_positional_shadow(uint32_t in_index, Inst *ins, const CoverageProbe &in_coverage) {
		LightData *light = static_cast<LightData *>(ins->base_data);
		if (!RSG::light_storage->light_instance_is_shadow_visible_at_position(light->instance, camera_position)) {
			return;
		}

		const float coverage = in_coverage.of(ins);

		// We can detect whether multiple cameras are hitting this light, whether or not the shadow is dirty,
		// so that we can turn off tighter caster culling.
		light->detect_light_intersects_multiple_cameras(Engine::get_singleton()->get_frames_drawn());

		if (light->is_shadow_dirty()) {
			// A dirty shadow needs no redraw when the light volume misses the camera frustum.
			// The culler returns false if the whole light can be culled.
			bool allow_redraw = self.light_culler->prepare_regular_light(*ins);

			// Directional lights are not handled here, _light_instance_update_shadow is called from elsewhere.
			CHECK_ONCE_IN_DEV_BUILD(RSG::light_storage->light_get_type(ins->base) != RenderingSystemEnums::LIGHT_DIRECTIONAL);

			// The first camera culls casters tightly. A light seen by a second camera gets a full render that
			// clears the dirty state, which costs two shadow updates in one frame, so decrement_shadow_dirty()
			// switches tight culling off when it detects that.
			if (allow_redraw) {
				light->last_version++;
				light->decrement_shadow_dirty();
			}
		}

		const bool redraw = RSG::light_storage->shadow_atlas_update_light(in.shadow_atlas, light->instance, coverage, light->last_version);
		if (!redraw) {
			return;
		}
		if (self.max_shadows_used >= RendererSceneCull::MAX_UPDATE_SHADOWS) {
			light->make_shadow_dirty();
			return;
		}

		//must redraw!
		RENDER_TIMESTAMP("> Render Light3D " + itos(in_index));
		if (self._light_instance_update_shadow(ins, camera().main_transform, camera().main_projection, camera().is_orthogonal, camera().vaspect, in.shadow_atlas, scenario, in.screen_mesh_lod_threshold, in.visible_layers, viewport_visibility_mask())) {
			light->make_shadow_dirty();
		}
		RENDER_TIMESTAMP("< Render Light3D " + itos(in_index));
	}

	void setup_shadows() {
		self.max_shadows_used = 0;
		if (!in.using_shadows) {
			return;
		}
		queue_directional_shadow_passes();

		if (!in.shadow_atlas.is_valid()) {
			return;
		}
		const CoverageProbe coverage(&camera());
		for (uint32_t i = 0; i < (uint32_t)self.scene_cull_result.lights.size(); i++) {
			refresh_positional_shadow(i, self.scene_cull_result.lights[i], coverage);
		}
	}

	bool has_static_lights_culled() const {
		for (uint32_t i = 0; i < self.cull.sdfgi.cascade_light_count; i++) {
			if (self.scene_cull_result.sdfgi_cascade_lights[i].size()) {
				return true;
			}
		}
		return false;
	}

	void prepare_sdfgi_update() {
		// Q: Should this whole block be skipped if we're rendering our reflection probe?
		self.sdfgi_update_data.update_static = false;

		if (self.cull.sdfgi.region_count > 0) {
			//update regions
			for (uint32_t i = 0; i < self.cull.sdfgi.region_count; i++) {
				self.render_sdfgi_data[i].instances.merge_unordered(self.scene_cull_result.sdfgi_region_geometry_instances[i]);
				self.render_sdfgi_data[i].region = i;
			}
			if (has_static_lights_culled()) {
				self.sdfgi_update_data.static_cascade_count = self.cull.sdfgi.cascade_light_count;
				self.sdfgi_update_data.static_cascade_indices = self.cull.sdfgi.cascade_light_index;
				self.sdfgi_update_data.static_positional_lights = self.scene_cull_result.sdfgi_cascade_lights;
				self.sdfgi_update_data.update_static = true;
			}
		}

		if (in.reflection_probe.is_null()) {
			self.sdfgi_update_data.directional_lights = &directional_lights;
			self.sdfgi_update_data.positional_light_instances = scenario->dynamic_lights.ptr();
			self.sdfgi_update_data.positional_light_count = scenario->dynamic_lights.size();
		}
	}

	void submit() {
		// The renderer draws the directional lights after the positional ones.
		for (int i = 0; i < directional_lights.size(); i++) {
			self.scene_cull_result.light_instances.push_back(directional_lights[i]);
		}

		const RID camera_attributes = in.force_camera_attributes.is_valid() ? in.force_camera_attributes : scenario->camera_attributes;

		RID occluders_tex;
		const RendererSceneRender::CameraData *prev_camera_data = in.camera_data;
		if (in.viewport.is_valid()) {
			occluders_tex = RSG::viewport->viewport_get_occluder_debug_texture(in.viewport);
			prev_camera_data = RSG::viewport->viewport_get_prev_camera_data(in.viewport);
		}

		RendererSceneCull::InstanceCullResult &culled = self.scene_cull_result;
		RENDER_TIMESTAMP("Render 3D Scene");
		self.scene_render->render_scene(in.render_buffers, in.camera_data, prev_camera_data, culled.geometry_instances, culled.light_instances, culled.reflections, culled.voxel_gi_instances, culled.decals, culled.lightmaps, culled.fog_volumes, in.environment, camera_attributes, in.compositor, in.shadow_atlas, occluders_tex, in.reflection_probe.is_valid() ? RID() : scenario->reflection_atlas, in.reflection_probe, in.reflection_probe_pass, in.screen_mesh_lod_threshold, self.render_shadow_data, self.max_shadows_used, self.render_sdfgi_data, self.cull.sdfgi.region_count, in.window_output_max_value, &self.sdfgi_update_data, in.render_info);

		if (in.viewport.is_valid()) {
			RSG::viewport->viewport_set_prev_camera_data(in.viewport, in.camera_data);
		}
	}

	void release_instances() {
		for (uint32_t i = 0; i < self.max_shadows_used; i++) {
			self.render_shadow_data[i].instances.clear();
		}
		self.max_shadows_used = 0;

		for (uint32_t i = 0; i < self.cull.sdfgi.region_count; i++) {
			self.render_sdfgi_data[i].instances.clear();
		}
	}

public:
	Frame(RendererSceneCull &in_self, const Inputs &in_inputs) :
			self(in_self),
			in(in_inputs),
			scenario(in_self.scenario_owner.get_or_null(in_inputs.scenario)),
			render_reflection_probe(in_self.instance_owner.get_or_null(in_inputs.reflection_probe)), //if null, not rendering to it
			camera_position(in_inputs.camera_data->main_transform.origin) {}

	void render() {
		self.render_pass++;
		self.scene_render->set_scene_pass(self.render_pass);

		if (in.reflection_probe.is_null()) {
			//no rendering code here, this is only to set up what needs to be done, request regions, etc.
			self.scene_render->sdfgi_update(in.render_buffers, in.environment, camera_position); //update conditions for SDFGI (whether its used or not)
		}

		RENDER_TIMESTAMP("Update Visibility Dependencies");
		if (scenario->instance_visibility.get_bin_count() > 0) {
			cull_visibility_bins();
		}

		RENDER_TIMESTAMP("Cull 3D Scene");
		self.cull.frustum = RendererSceneCull::Frustum(camera().main_projection.get_projection_planes(camera().main_transform));
		collect_directional_lights();
		collect_sdfgi_regions();
		cull_instances();

		setup_shadows();
		prepare_sdfgi_update();
		submit();
		release_instances();
	}
};

} // namespace SceneCullFrame

void RendererSceneCull::_render_scene(const RendererSceneRender::CameraData *in_camera_data, const Ref<RenderSceneBuffers> &in_render_buffers, RID in_environment, RID in_force_camera_attributes, RID in_compositor, uint32_t in_visible_layers, RID in_scenario, RID in_viewport, RID in_shadow_atlas, RID in_reflection_probe, int in_reflection_probe_pass, float in_screen_mesh_lod_threshold, float in_window_output_max_value, bool in_using_shadows, RenderingSystemTypes::RenderInfo *out_render_info) {
	// Prepare the light - camera volume culling system.
	light_culler->prepare_camera(in_camera_data->main_transform, in_camera_data->main_projection);

	RETURN_IF(in_render_buffers.is_null());

	SceneCullFrame::Inputs inputs;
	inputs.camera_data = in_camera_data;
	inputs.render_buffers = in_render_buffers;
	inputs.environment = in_environment;
	inputs.force_camera_attributes = in_force_camera_attributes;
	inputs.compositor = in_compositor;
	inputs.visible_layers = in_visible_layers;
	inputs.scenario = in_scenario;
	inputs.viewport = in_viewport;
	inputs.shadow_atlas = in_shadow_atlas;
	inputs.reflection_probe = in_reflection_probe;
	inputs.reflection_probe_pass = in_reflection_probe_pass;
	inputs.screen_mesh_lod_threshold = in_screen_mesh_lod_threshold;
	inputs.window_output_max_value = in_window_output_max_value;
	inputs.using_shadows = in_using_shadows;
	inputs.render_info = out_render_info;

	SceneCullFrame::Frame frame(*this, inputs);
	frame.render();
}

RID RendererSceneCull::_render_get_environment(RID in_camera, RID in_scenario) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	if (camera && scene_render->is_environment(camera->env)) {
		return camera->env;
	}

	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	if (!scenario) {
		return RID();
	}
	if (scene_render->is_environment(scenario->environment)) {
		return scenario->environment;
	}

	if (scene_render->is_environment(scenario->fallback_environment)) {
		return scenario->fallback_environment;
	}

	return RID();
}

RID RendererSceneCull::_render_get_compositor(RID in_camera, RID in_scenario) {
	Camera *camera = camera_owner.get_or_null(in_camera);
	if (camera && scene_render->is_compositor(camera->compositor)) {
		return camera->compositor;
	}

	Scenario *scenario = scenario_owner.get_or_null(in_scenario);
	if (scenario && scene_render->is_compositor(scenario->compositor)) {
		return scenario->compositor;
	}

	return RID();
}

void RendererSceneCull::render_empty_scene(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_scenario, RID in_shadow_atlas, float in_window_output_max_value) {
#ifndef SPATIAL_DISABLED
	Scenario *scenario = scenario_owner.get_or_null(in_scenario);

	RID environment;
	if (scenario->environment.is_valid()) {
		environment = scenario->environment;
	} else {
		environment = scenario->fallback_environment;
	}
	RID compositor = scenario->compositor;
	RENDER_TIMESTAMP("Render Empty 3D Scene");

	RendererSceneRender::CameraData camera_data;
	camera_data.set_camera(Transform3D(), Projection(), true, false);

	scene_render->render_scene(in_render_buffers, &camera_data, &camera_data, PagedArray<RenderGeometryInstance *>(), PagedArray<RID>(), PagedArray<RID>(), PagedArray<RID>(), PagedArray<RID>(), PagedArray<RID>(), PagedArray<RID>(), environment, RID(), compositor, in_shadow_atlas, RID(), scenario->reflection_atlas, RID(), 0, 0, nullptr, 0, nullptr, 0, in_window_output_max_value, nullptr);
#endif
}

namespace SceneCullProbes {

typedef RendererSceneCull::Instance Inst;
typedef RendererSceneCull::InstanceVoxelGIData VoxelGI;
typedef VoxelGI::LightCache LightCache;

// Light values a voxel GI bake depends on. The cache is stale as soon as one of them changes.
struct CachedParam {
	RenderingSystemEnums::LightParam param;
	float LightCache::*field;
};

const CachedParam CACHED_PARAMS[] = {
	{ RenderingSystemEnums::LIGHT_PARAM_ENERGY, &LightCache::energy },
	{ RenderingSystemEnums::LIGHT_PARAM_INTENSITY, &LightCache::intensity },
	{ RenderingSystemEnums::LIGHT_PARAM_INDIRECT_ENERGY, &LightCache::bake_energy },
	{ RenderingSystemEnums::LIGHT_PARAM_RANGE, &LightCache::radius },
	{ RenderingSystemEnums::LIGHT_PARAM_ATTENUATION, &LightCache::attenuation },
	{ RenderingSystemEnums::LIGHT_PARAM_SPOT_ANGLE, &LightCache::spot_angle },
	{ RenderingSystemEnums::LIGHT_PARAM_SPOT_ATTENUATION, &LightCache::spot_attenuation },
};

void remember_shared(LightCache &out_cache, const Inst *in_light) {
	const RID base = in_light->base;
	out_cache.has_shadow = RSG::light_storage->light_has_shadow(base);
	out_cache.type = RSG::light_storage->light_get_type(base);
	out_cache.transform = in_light->transform;
	out_cache.color = RSG::light_storage->light_get_color(base);
	for (const CachedParam &entry : CACHED_PARAMS) {
		out_cache.*(entry.field) = RSG::light_storage->light_get_param(base, entry.param);
	}
}

bool differs_shared(const LightCache &in_cache, const Inst *in_light) {
	const RID base = in_light->base;
	if (in_cache.has_shadow != RSG::light_storage->light_has_shadow(base) || in_cache.type != RSG::light_storage->light_get_type(base) || in_cache.transform != in_light->transform || in_cache.color != RSG::light_storage->light_get_color(base)) {
		return true;
	}
	for (const CachedParam &entry : CACHED_PARAMS) {
		if (in_cache.*(entry.field) != RSG::light_storage->light_get_param(base, entry.param)) {
			return true;
		}
	}
	return false;
}

// Only positional lights have an area, and only directional lights have a sky mode.
void remember_positional(LightCache &out_cache, const Inst *in_light) {
	remember_shared(out_cache, in_light);
	out_cache.area_size = RSG::light_storage->light_area_get_size(in_light->base);
	out_cache.area_normalize_energy = RSG::light_storage->light_area_get_normalize_energy(in_light->base);
	out_cache.area_texture = RSG::light_storage->light_area_get_texture(in_light->base);
}

bool differs_positional(const LightCache &in_cache, const Inst *in_light) {
	return differs_shared(in_cache, in_light) || in_cache.area_size != RSG::light_storage->light_area_get_size(in_light->base) || in_cache.area_normalize_energy != RSG::light_storage->light_area_get_normalize_energy(in_light->base) || in_cache.area_texture != RSG::light_storage->light_area_get_texture(in_light->base);
}

void remember_directional(LightCache &out_cache, const Inst *in_light) {
	remember_shared(out_cache, in_light);
	out_cache.sky_mode = RSG::light_storage->light_directional_get_sky_mode(in_light->base);
}

bool differs_directional(const LightCache &in_cache, const Inst *in_light) {
	return differs_shared(in_cache, in_light) || in_cache.sky_mode != RSG::light_storage->light_directional_get_sky_mode(in_light->base);
}

RID light_rid(const Inst *in_light) {
	return static_cast<RendererSceneCull::InstanceLightData *>(in_light->base_data)->instance;
}

struct LightScan {
	bool dirty = false;
	int count = 0;
};

// Every visible light takes a cache slot, even after the cache is known to be stale.
template <typename Differs>
void scan_light(LightScan &io_scan, const VoxelGI &in_probe, const Inst *in_light, Differs in_differs) {
	if (!in_light->visible) {
		return;
	}
	if (!io_scan.dirty) {
		const int slot = io_scan.count;
		io_scan.dirty = slot >= in_probe.light_cache.size() || in_probe.light_instances[slot] != light_rid(in_light) || in_differs(in_probe.light_cache[slot], in_light);
	}
	io_scan.count++;
}

LightScan scan_light_cache(const VoxelGI &in_probe) {
	LightScan scan;
	for (const Inst *light : in_probe.lights) {
		scan_light(scan, in_probe, light, differs_positional);
	}
	for (const Inst *light : in_probe.owner->scenario->directional_lights) {
		scan_light(scan, in_probe, light, differs_directional);
	}
	if (scan.count != in_probe.light_cache.size()) {
		scan.dirty = true;
	}
	return scan;
}

template <typename Lights, typename Remember>
int store_visible_lights(const Lights &in_lights, int in_first_slot, VoxelGI &io_probe, Remember in_remember) {
	int slot = in_first_slot;
	for (const Inst *light : in_lights) {
		if (!light->visible) {
			continue;
		}
		in_remember(io_probe.light_cache.ptrw()[slot], light);
		io_probe.light_instances.ptrw()[slot] = light_rid(light);
		slot++;
	}
	return slot;
}

void rebuild_light_cache(VoxelGI &io_probe, int in_count) {
	io_probe.light_cache.resize(in_count);
	io_probe.light_instances.resize(in_count);
	if (in_count == 0) {
		return;
	}
	const int after_positional = store_visible_lights(io_probe.lights, 0, io_probe, remember_positional);
	store_visible_lights(io_probe.owner->scenario->directional_lights, after_positional, io_probe, remember_directional);
}

// False when a geometry instance is missing, which ends the whole probe update.
bool gather_dynamic_geometry(RendererSceneCull &io_cull, VoxelGI &io_probe) {
	RID pair_buffer[RendererSceneCull::MAX_INSTANCE_PAIRS];

	for (Inst *ins : io_probe.dynamic_geometries) {
		if (!ins->visible) {
			continue;
		}
		auto *geom = static_cast<RendererSceneCull::InstanceGeometryData *>(ins->base_data);

		if (ins->scenario && ins->array_index >= 0 && (ins->scenario->instance_data[ins->array_index].flags & RendererSceneCull::InstanceData::FLAG_GEOM_VOXEL_GI_DIRTY)) {
			uint32_t count = 0;
			for (const Inst *gi_inst : geom->voxel_gi_instances) {
				pair_buffer[count++] = static_cast<VoxelGI *>(gi_inst->base_data)->probe_instance;
				if (count == RendererSceneCull::MAX_INSTANCE_PAIRS) {
					break;
				}
			}

			RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
			geom->geometry_instance->pair_voxel_gi_instances(pair_buffer, count);

			ins->scenario->instance_data[ins->array_index].flags &= ~RendererSceneCull::InstanceData::FLAG_GEOM_VOXEL_GI_DIRTY;
		}

		RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
		io_cull.scene_cull_result.geometry_instances.push_back(geom->geometry_instance);
	}
	return true;
}

bool update_voxel_gi(RendererSceneCull &io_cull, VoxelGI &io_probe) {
	const LightScan scan = scan_light_cache(io_probe);
	bool update_lights = io_cull.scene_render->voxel_gi_needs_update(io_probe.probe_instance);
	if (scan.dirty) {
		rebuild_light_cache(io_probe, scan.count);
		update_lights = true;
	}

	io_cull.scene_cull_result.geometry_instances.clear();
	if (!gather_dynamic_geometry(io_cull, io_probe)) {
		return false;
	}
	io_cull.scene_render->voxel_gi_update(io_probe.probe_instance, update_lights, io_probe.light_instances, io_cull.scene_cull_result.geometry_instances);
	return true;
}

bool update_voxel_gis(RendererSceneCull &io_cull) {
	SelfList<VoxelGI> *entry = io_cull.voxel_gi_update_list.first();
	if (entry) {
		RENDER_TIMESTAMP("Render VoxelGI");
	}
	while (entry) {
		SelfList<VoxelGI> *next = entry->next();
		if (!update_voxel_gi(io_cull, *entry->self())) {
			return false;
		}
		io_cull.voxel_gi_update_list.remove(entry);
		entry = next;
	}
	return true;
}

void render_reflection_probes(RendererSceneCull &io_cull) {
	typedef RendererSceneCull::InstanceReflectionProbeData ProbeData;

	SelfList<ProbeData> *entry = io_cull.reflection_probe_render_list.first();
	if (!entry) {
		return;
	}
	RENDER_TIMESTAMP("Render ReflectionProbes");

	Vector<SelfList<ProbeData> *> finished;
	bool busy = false;
	for (SelfList<ProbeData> *next; entry; entry = next) {
		next = entry->next();
		ProbeData *probe = entry->self();

		switch (RSG::light_storage->reflection_probe_get_update_mode(probe->owner->base)) {
			case RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ONCE:
				if (busy) { // Already rendering something.
					break;
				}
				if (io_cull._render_reflection_probe_step(probe->owner, probe->render_step)) {
					finished.push_back(entry);
				} else {
					probe->render_step++;
				}
				busy = true; // Do not render another one of this kind.
				break;
			case RenderingSystemEnums::REFLECTION_PROBE_UPDATE_ALWAYS: {
				int step = 0;
				while (!io_cull._render_reflection_probe_step(probe->owner, step)) {
					step++;
				}
				finished.push_back(entry);
			} break;
		}
	}

	for (SelfList<ProbeData> *done : finished) {
		io_cull.reflection_probe_render_list.remove(done);
	}
}

// The cube faces point along these axes, with the up vector chosen so no face looks along its own up.
const Vector3 FACE_NORMALS[6] = {
	Vector3(+1, 0, 0),
	Vector3(-1, 0, 0),
	Vector3(0, +1, 0),
	Vector3(0, -1, 0),
	Vector3(0, 0, +1),
	Vector3(0, 0, -1)
};
const Vector3 FACE_UPS[6] = {
	Vector3(0, -1, 0),
	Vector3(0, -1, 0),
	Vector3(0, 0, +1),
	Vector3(0, 0, -1),
	Vector3(0, -1, 0),
	Vector3(0, -1, 0)
};

} // namespace SceneCullProbes

bool RendererSceneCull::_render_reflection_probe_step(Instance *in_instance, int in_step_arg) {
	InstanceReflectionProbeData *reflection_probe = static_cast<InstanceReflectionProbeData *>(in_instance->base_data);
	Scenario *scenario = in_instance->scenario;
	RETURN_VALUE_IF_NULL(scenario, true);

	RenderingSystemDefault::redraw_request(); //update, so it updates in editor

	if (in_step_arg != 0) {
		if (!RSG::light_storage->reflection_probe_has_atlas_index(reflection_probe->instance)) {
			// We don't have an atlas to render to, just round off.
			// This is likely due to the atlas being reset.
			// If so the probe will be marked as dirty and start over.
			return true;
		}
		// Do roughness postprocess step until it believes it's done.
		RENDER_TIMESTAMP("Post-Process ReflectionProbe, Step " + itos(in_step_arg));
		return RSG::light_storage->reflection_probe_instance_postprocess_step(reflection_probe->instance);
	}

	if (!RSG::light_storage->reflection_probe_instance_begin_render(reflection_probe->instance, scenario->reflection_atlas)) {
		return true; // All full, no atlas entry to render to.
	}

	const RID base = in_instance->base;
	const Vector3 probe_size = RSG::light_storage->reflection_probe_get_size(base);
	const Vector3 origin_offset = RSG::light_storage->reflection_probe_get_origin_offset(base);
	float max_distance = RSG::light_storage->reflection_probe_get_origin_max_distance(base);
	const float atlas_size = RSG::light_storage->reflection_atlas_get_size(scenario->reflection_atlas);
	const float mesh_lod_threshold = RSG::light_storage->reflection_probe_get_mesh_lod_threshold(base) / atlas_size;
	const bool use_shadows = RSG::light_storage->reflection_probe_renders_shadows(base);
	const RID shadow_atlas = use_shadows ? scenario->reflection_probe_shadow_atlas : RID();
	const RID environment = scenario->environment.is_valid() ? scenario->environment : scenario->fallback_environment;
	const Ref<RenderSceneBuffers> render_buffers = RSG::light_storage->reflection_probe_atlas_get_render_buffers(scenario->reflection_atlas);

	for (uint32_t face = 0; face < 6; face++) {
		// The view distance only ever grows, so later faces keep the reach of the earlier ones.
		const Vector3 &normal = SceneCullProbes::FACE_NORMALS[face];
		Vector3 edge = normal * probe_size / 2;
		float distance = Math::abs(normal.dot(edge) - normal.dot(origin_offset));
		max_distance = MAX(max_distance, distance);

		Projection cm;
		cm.set_perspective(90, 1, 0.01, max_distance);

		Transform3D local_view;
		local_view.set_look_at(origin_offset, origin_offset + normal, SceneCullProbes::FACE_UPS[face]);

		RendererSceneRender::CameraData camera_data;
		camera_data.set_camera(in_instance->transform * local_view, cm, false, false);

		RENDER_TIMESTAMP("Render ReflectionProbe, Face " + itos(face));
		_render_scene(&camera_data, render_buffers, environment, RID(), RID(), RSG::light_storage->reflection_probe_get_cull_mask(base), scenario->self, RID(), shadow_atlas, reflection_probe->instance, face, mesh_lod_threshold, use_shadows);
	}

	RSG::light_storage->reflection_probe_instance_end_render(reflection_probe->instance, scenario->reflection_atlas);
	return false;
}

void RendererSceneCull::render_probes() {
	SceneCullProbes::render_reflection_probes(*this);
	SceneCullProbes::update_voxel_gis(*this);
}

namespace SceneCullParticles {

typedef RendererSceneCull::Instance Inst;

// Keeps what overlaps a heightfield collider and sits on one of the layers the collider captures.
struct HeightfieldCollector {
	PagedArray<Inst *> *result;
	uint32_t layers;
	bool operator()(void *in_data) {
		Inst *candidate = static_cast<Inst *>(in_data);
		if (candidate->layer_mask & layers) {
			result->push_back(candidate);
		}
		return false;
	}
};

// False when a geometry instance is missing, which stops the collider pass.
bool render_heightfield(RendererSceneCull &io_cull, Inst *in_collider) {
	io_cull.instance_cull_result.clear();
	io_cull.scene_cull_result.geometry_instances.clear();

	HeightfieldCollector collector{ &io_cull.instance_cull_result, RSG::particles_storage->particles_collision_get_height_field_mask(in_collider->base) };
	in_collider->scenario->indexers[RendererSceneCull::Scenario::INDEXER_GEOMETRY].aabb_query(in_collider->transformed_aabb, collector);
	in_collider->scenario->indexers[RendererSceneCull::Scenario::INDEXER_VOLUMES].aabb_query(in_collider->transformed_aabb, collector);

	// Particles are left out so they do not collide with themselves.
	const uint32_t collidable_types = RenderingSystemEnums::INSTANCE_GEOMETRY_MASK & ~(1 << RenderingSystemEnums::INSTANCE_PARTICLES);
	for (uint64_t i = 0; i < io_cull.instance_cull_result.size(); i++) {
		Inst *candidate = io_cull.instance_cull_result[i];
		if (!candidate || !((1 << candidate->base_type) & collidable_types)) {
			continue;
		}
		auto *geom = static_cast<RendererSceneCull::InstanceGeometryData *>(candidate->base_data);
		RETURN_VALUE_IF_NULL(geom->geometry_instance, false);
		io_cull.scene_cull_result.geometry_instances.push_back(geom->geometry_instance);
	}

	io_cull.scene_render->render_particle_collider_heightfield(in_collider->base, in_collider->transform, io_cull.scene_cull_result.geometry_instances);
	return true;
}

} // namespace SceneCullParticles

void RendererSceneCull::render_particle_colliders() {
	while (heightfield_particle_colliders_update_list.begin()) {
		Instance *collider = *heightfield_particle_colliders_update_list.begin();

		if (collider->scenario && collider->base_type == RenderingSystemEnums::INSTANCE_PARTICLES_COLLISION && RSG::particles_storage->particles_collision_is_heightfield(collider->base) && !SceneCullParticles::render_heightfield(*this, collider)) {
			return;
		}
		heightfield_particle_colliders_update_list.remove(heightfield_particle_colliders_update_list.begin());
	}
}

namespace SceneCullDirty {

typedef RendererSceneCull::Instance Inst;

// Collects what the material slots of one instance say about shadows and animation.
struct MaterialScan {
	Inst *inst;
	bool any_casts_shadows = false;
	bool animated = false;

	void add(RID in_material) {
		if (!in_material.is_valid()) {
			any_casts_shadows = true; // An empty slot draws with the default material.
			return;
		}
		if (RSG::material_storage->material_casts_shadows(in_material)) {
			any_casts_shadows = true;
		}
		if (RSG::material_storage->material_is_animated(in_material)) {
			animated = true;
		}
		inst->instance_uniforms.materials_append(in_material);
		RSG::material_storage->material_update_dependency(in_material, &inst->dependency_tracker);
	}

	void add_surfaces_of(RID in_mesh) {
		const int surface_count = RSG::mesh_storage->mesh_get_surface_count(in_mesh);
		for (int surface = 0; surface < surface_count; surface++) {
			add(RSG::mesh_storage->mesh_surface_get_material(in_mesh, surface));
		}
	}
};

// Returns false when the instance's materials force shadows off.
bool slots_allow_shadows(Inst *in_inst, bool &io_animated) {
	MaterialScan scan{ in_inst, false, io_animated };
	switch (in_inst->base_type) {
		case RenderingSystemEnums::INSTANCE_MESH: {
			RID mesh = in_inst->base;
			if (!mesh.is_valid()) {
				return true;
			}
			for (int i = 0; i < in_inst->materials.size(); i++) {
				scan.add(in_inst->materials[i].is_valid() ? in_inst->materials[i] : RSG::mesh_storage->mesh_surface_get_material(mesh, i));
			}
		} break;
		case RenderingSystemEnums::INSTANCE_MULTIMESH: {
			RID mesh = RSG::mesh_storage->multimesh_get_mesh(in_inst->base);
			if (!mesh.is_valid()) {
				return true;
			}
			scan.add_surfaces_of(mesh);
			RSG::utilities->base_update_dependency(mesh, &in_inst->dependency_tracker);
		} break;
		case RenderingSystemEnums::INSTANCE_PARTICLES: {
			const int draw_passes = RSG::particles_storage->particles_get_draw_passes(in_inst->base);
			for (int pass = 0; pass < draw_passes; pass++) {
				RID mesh = RSG::particles_storage->particles_get_draw_pass_mesh(in_inst->base, pass);
				if (mesh.is_valid()) {
					scan.add_surfaces_of(mesh);
				}
			}
		} break;
		default:
			return true;
	}
	io_animated = scan.animated;
	return scan.any_casts_shadows;
}

void refresh_geometry_materials(Inst *in_inst) {
	auto *geom = static_cast<RendererSceneCull::InstanceGeometryData *>(in_inst->base_data);

	bool can_cast_shadows = in_inst->cast_shadows != RenderingSystemEnums::SHADOW_CASTING_SETTING_OFF;
	bool is_animated = false;
	in_inst->instance_uniforms.materials_start();

	if (in_inst->material_override.is_valid()) {
		if (!RSG::material_storage->material_casts_shadows(in_inst->material_override)) {
			can_cast_shadows = false;
		}
		is_animated = RSG::material_storage->material_is_animated(in_inst->material_override);
		in_inst->instance_uniforms.materials_append(in_inst->material_override);
	} else {
		if (!slots_allow_shadows(in_inst, is_animated)) {
			can_cast_shadows = false;
		}
	}

	if (in_inst->material_overlay.is_valid()) {
		can_cast_shadows = can_cast_shadows && RSG::material_storage->material_casts_shadows(in_inst->material_overlay);
		is_animated = is_animated || RSG::material_storage->material_is_animated(in_inst->material_overlay);
		in_inst->instance_uniforms.materials_append(in_inst->material_overlay);
	}

	if (can_cast_shadows != geom->can_cast_shadows) {
		//ability to cast shadows change, let lights now
		for (const Inst *light_inst : geom->lights) {
			static_cast<RendererSceneCull::InstanceLightData *>(light_inst->base_data)->make_shadow_dirty();
		}
		geom->can_cast_shadows = can_cast_shadows;
	}

	geom->material_is_animated = is_animated;

	if (in_inst->instance_uniforms.materials_finish(in_inst->self)) {
		geom->geometry_instance->set_instance_shader_uniforms_offset(in_inst->instance_uniforms.location());
	}
}

// Re-registers everything the instance depends on, so a change in any of it queues another update.
void refresh_dependencies(const RendererSceneCull &in_cull, Inst *in_inst) {
	in_inst->dependency_tracker.update_begin();

	if (in_inst->base.is_valid()) {
		RSG::utilities->base_update_dependency(in_inst->base, &in_inst->dependency_tracker);
	}
	for (const RID &override_material : { in_inst->material_override, in_inst->material_overlay }) {
		if (override_material.is_valid()) {
			RSG::material_storage->material_update_dependency(override_material, &in_inst->dependency_tracker);
		}
	}

	if (in_inst->base_type == RenderingSystemEnums::INSTANCE_MESH) {
		//remove materials no longer used and un-own them
		in_inst->materials.resize(RSG::mesh_storage->mesh_get_surface_count(in_inst->base));
		in_cull._instance_update_mesh_instance(in_inst);
	}

	if (in_inst->base_type == RenderingSystemEnums::INSTANCE_PARTICLES) {
		// update the process material dependency
		RID process_material = RSG::particles_storage->particles_get_process_material(in_inst->base);
		if (process_material.is_valid()) {
			RSG::material_storage->material_update_dependency(process_material, &in_inst->dependency_tracker);
		}
	}

	if ((1 << in_inst->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) {
		refresh_geometry_materials(in_inst);
	}

	if (in_inst->skeleton.is_valid()) {
		RSG::mesh_storage->skeleton_update_dependency(in_inst->skeleton, &in_inst->dependency_tracker);
	}

	in_inst->dependency_tracker.update_end();
}

} // namespace SceneCullDirty

void RendererSceneCull::_update_dirty_instance(Instance *in_instance) const {
	if (in_instance->update_aabb) {
		_update_instance_aabb(in_instance);
	}

	if (in_instance->update_dependencies) {
		SceneCullDirty::refresh_dependencies(*this, in_instance);

		if ((1 << in_instance->base_type) & RenderingSystemEnums::INSTANCE_GEOMETRY_MASK) {
			InstanceGeometryData *geom = static_cast<InstanceGeometryData *>(in_instance->base_data);
			RETURN_IF_NULL(geom->geometry_instance);
			geom->geometry_instance->set_surface_materials(in_instance->materials);
		}
	}

	_instance_update_list.remove(&in_instance->update_item);

	_update_instance(in_instance);

	in_instance->teleported = false;
	in_instance->update_aabb = false;
	in_instance->update_dependencies = false;
}

void RendererSceneCull::update_dirty_instances() const {
	while (_instance_update_list.first()) {
		_update_dirty_instance(_instance_update_list.first()->self());
	}

	// Update dirty resources after dirty instances as instance updates may affect resources.
	RSG::utilities->update_dirty_resources();
}

void RendererSceneCull::update() {
	//optimize bvhs

	uint32_t rid_count = scenario_owner.get_rid_count();
	RID *rids = (RID *)alloca(sizeof(RID) * rid_count);
	scenario_owner.fill_owned_buffer(rids);
	for (uint32_t i = 0; i < rid_count; i++) {
		Scenario *s = scenario_owner.get_or_null(rids[i]);
		s->indexers[Scenario::INDEXER_GEOMETRY].optimize_incremental(indexer_update_iterations);
		s->indexers[Scenario::INDEXER_VOLUMES].optimize_incremental(indexer_update_iterations);
	}
	scene_render->update();
	update_dirty_instances();
	render_particle_colliders();
}

bool RendererSceneCull::free(RID in_rid) {
	if (in_rid.is_null()) {
		return true;
	}

	if (scene_render->free(in_rid)) {
		return true;
	}

	if (camera_owner.owns(in_rid)) {
		camera_owner.free(in_rid);

	} else if (scenario_owner.owns(in_rid)) {
		Scenario *scenario = scenario_owner.get_or_null(in_rid);

		while (scenario->instances.first()) {
			instance_set_scenario(scenario->instances.first()->self()->self, RID());
		}
		scenario->instance_aabbs.reset();
		scenario->instance_data.reset();
		scenario->instance_visibility.reset();

		RSG::light_storage->shadow_atlas_free(scenario->reflection_probe_shadow_atlas);
		RSG::light_storage->reflection_atlas_free(scenario->reflection_atlas);
		scenario_owner.free(in_rid);
		RendererSceneOcclusionCull::get_singleton()->remove_scenario(in_rid);

	} else if (RendererSceneOcclusionCull::get_singleton() && RendererSceneOcclusionCull::get_singleton()->is_occluder(in_rid)) {
		RendererSceneOcclusionCull::get_singleton()->free_occluder(in_rid);
	} else if (instance_owner.owns(in_rid)) {
		// delete the instance

		update_dirty_instances();

		Instance *instance = instance_owner.get_or_null(in_rid);

		instance_geometry_set_lightmap(in_rid, RID(), Rect2(), 0);
		instance_set_scenario(in_rid, RID());
		instance_set_base(in_rid, RID());
		instance_geometry_set_material_override(in_rid, RID());
		instance_geometry_set_material_overlay(in_rid, RID());
		instance_attach_skeleton(in_rid, RID());

		instance->instance_uniforms.free(instance->self);
		update_dirty_instances(); //in case something changed this

		instance_owner.free(in_rid);
	} else {
		return false;
	}

	return true;
}

TypedArray<Image> RendererSceneCull::bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) {
	return scene_render->bake_render_uv2(in_base, in_material_overrides, in_image_size);
}

PackedByteArray RendererSceneCull::bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) {
	return scene_render->bake_render_area_light_atlas(in_area_light_textures, in_area_light_atlas_texture_rects, in_size_arg, in_mipmaps);
}

void RendererSceneCull::update_visibility_notifiers() {
	SelfList<InstanceVisibilityNotifierData> *E = visible_notifier_list.first();
	while (E) {
		SelfList<InstanceVisibilityNotifierData> *N = E->next();

		InstanceVisibilityNotifierData *visibility_notifier = E->self();
		if (visibility_notifier->just_visible) {
			visibility_notifier->just_visible = false;

			RSG::utilities->visibility_notifier_call(visibility_notifier->base, true, RSG::threaded);
		} else {
			if (visibility_notifier->visible_in_frame != RSG::rasterizer->get_frame_number()) {
				visible_notifier_list.remove(E);

				RSG::utilities->visibility_notifier_call(visibility_notifier->base, false, RSG::threaded);
			}
		}

		E = N;
	}
}

/*******************************/
/* Passthrough to Scene Render */
/*******************************/

/* ENVIRONMENT API */

RendererSceneCull *RendererSceneCull::singleton = nullptr;

void RendererSceneCull::set_scene_render(RendererSceneRender *in_scene_render) {
	scene_render = in_scene_render;
	geometry_instance_pair_mask = scene_render->geometry_instance_get_pair_mask();
}

/* INTERPOLATION API */

void RendererSceneCull::update_interpolation_tick(bool in_process) {
	// MultiMesh: Update interpolation in storage.
	RSG::mesh_storage->update_interpolation_tick(in_process);
}

void RendererSceneCull::update_interpolation_frame(bool in_process) {
	// MultiMesh: Update interpolation in storage.
	RSG::mesh_storage->update_interpolation_frame(in_process);
}

void RendererSceneCull::set_physics_interpolation_enabled(bool in_enabled) {
	_interpolation_data.interpolation_enabled = in_enabled;
}

RendererSceneCull::RendererSceneCull() {
	render_pass = 1;
	singleton = this;

	instance_cull_result.set_page_pool(&instance_cull_page_pool);
	instance_shadow_cull_result.set_page_pool(&instance_cull_page_pool);

	for (uint32_t i = 0; i < MAX_UPDATE_SHADOWS; i++) {
		render_shadow_data[i].instances.set_page_pool(&geometry_instance_cull_page_pool);
	}
	for (uint32_t i = 0; i < SDFGI_MAX_CASCADES * SDFGI_MAX_REGIONS_PER_CASCADE; i++) {
		render_sdfgi_data[i].instances.set_page_pool(&geometry_instance_cull_page_pool);
	}

	scene_cull_result.init(&rid_cull_page_pool, &geometry_instance_cull_page_pool, &instance_cull_page_pool);
	scene_cull_result_threads.resize(WorkerThreadPool::get_singleton()->get_thread_count());
	for (InstanceCullResult &thread : scene_cull_result_threads) {
		thread.init(&rid_cull_page_pool, &geometry_instance_cull_page_pool, &instance_cull_page_pool);
	}

	indexer_update_iterations = GET_PROJECT_SETTING("rendering/limits/spatial_indexer/update_iterations_per_frame");
	thread_cull_threshold = GET_PROJECT_SETTING("rendering/limits/spatial_indexer/threaded_cull_minimum_instances");
	thread_cull_threshold = MAX(thread_cull_threshold, (uint32_t)WorkerThreadPool::get_singleton()->get_thread_count()); //make sure there is at least one thread per CPU
	RendererSceneOcclusionCull::HZBuffer::occlusion_jitter_enabled = GET_PROJECT_SETTING("rendering/occlusion_culling/jitter_projection");

	dummy_occlusion_culling = heap_new(RendererSceneOcclusionCull);

	light_culler = heap_new(RenderingLightCuller);

	bool tighter_caster_culling = DEFINE_PROJECT_SETTING("rendering/lights_and_shadows/tighter_shadow_caster_culling", true);
	light_culler->set_caster_culling_active(tighter_caster_culling);
	light_culler->set_light_culling_active(tighter_caster_culling);
}

RendererSceneCull::~RendererSceneCull() {
	instance_cull_result.reset();
	instance_shadow_cull_result.reset();

	for (uint32_t i = 0; i < MAX_UPDATE_SHADOWS; i++) {
		render_shadow_data[i].instances.reset();
	}
	for (uint32_t i = 0; i < SDFGI_MAX_CASCADES * SDFGI_MAX_REGIONS_PER_CASCADE; i++) {
		render_sdfgi_data[i].instances.reset();
	}

	scene_cull_result.reset();
	for (InstanceCullResult &thread : scene_cull_result_threads) {
		thread.reset();
	}
	scene_cull_result_threads.clear();

	heap_delete(dummy_occlusion_culling);

	if (light_culler) {
		heap_delete(light_culler);
		light_culler = nullptr;
	}
}
