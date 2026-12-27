/**************************************************************************/
/*  ground_grass_surface.cpp                                              */

#include "ground_grass_surface.h"

#include "ground_grass_shader.h"

#include "scene/resources/mesh.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/shader.h"
#include "scene/resources/world_wind.h"
#include "scene/stage/stage.h"

namespace {

constexpr int BLADES = 3;
// Across and along of the corners of one blade, from the foot to the tip.
constexpr float CORNERS[5][2] = { { -1.0f, 0.0f }, { 1.0f, 0.0f }, { -0.65f, 0.55f }, { 0.65f, 0.55f }, { 0.0f, 1.0f } };
constexpr int TRIANGLES[9] = { 0, 1, 2, 1, 3, 2, 2, 3, 4 };
// Twelve floats of transform and four of cell.
constexpr int STRIDE = 16;
// The shader noise repeats after this many cells, and each cell is this many
// meters wide.
constexpr float GUST_CELLS = 64.0f;
constexpr float GUST_CELL_METERS = 1.0f / 0.15f;
// The world's wind, in meters a second, that bends grass like a grass wind of length 1.
constexpr float SPEED_OF_FULL_BEND = 10.0f;

// A vertex is (blade, along, across). The shader shapes it.
Ref<ArrayMesh> make_tuft() {
	Vector<Vector3> vertices;
	Vector<int> indices;
	for (int blade = 0; blade < BLADES; blade++) {
		for (const int index : TRIANGLES) {
			indices.push_back(blade * 5 + index);
		}
		for (const float (&corner)[2] : CORNERS) {
			vertices.push_back(Vector3(blade, corner[1], corner[0]));
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

Vector<float> make_buffer(const LocalVector<Vector3i> &in_cells) {
	Vector<float> buffer;
	buffer.resize_initialized(in_cells.size() * STRIDE);
	float *out = buffer.ptrw();
	for (const Vector3i &cell : in_cells) {
		out[0] = 1.0f;
		out[5] = 1.0f;
		out[10] = 1.0f;
		out[12] = cell.x;
		out[13] = cell.y;
		out[14] = cell.z;
		out += STRIDE;
	}
	return buffer;
}

} // namespace

void GroundGrassSurface::_build_tufts(const GroundGrass &in_grass) {
	const LocalVector<Vector3i> cells = in_grass.make_cells();
	Ref<MultiMesh> tufts;
	tufts.instantiate();
	tufts->set_transform_format(MultiMesh::TRANSFORM_3D);
	tufts->set_use_custom_data(true);
	tufts->set_mesh(make_tuft());
	tufts->set_instance_count(cells.size());
	tufts->set_buffer(make_buffer(cells));
	set_multimesh(tufts);
}

void GroundGrassSurface::show_grass(const GroundGrass &in_grass) {
	const Vector2 wanted(in_grass.get_density(), in_grass.get_range());
	if (wanted != built) {
		built = wanted;
		_build_tufts(in_grass);
	}
	material->set_shader_parameter("near_range", GroundGrass::NEAR_RANGE);
	material->set_shader_parameter("ring_fade", GroundGrass::RING_FADE);
	material->set_shader_parameter("grass_range", in_grass.get_range());
	material->set_shader_parameter("grass_spacing", in_grass.get_spacing());
	material->set_shader_parameter("blade_height", in_grass.get_blade_height());
	material->set_shader_parameter("blade_width", in_grass.get_blade_width());
	material->set_shader_parameter("base_color", in_grass.get_base_color());
	material->set_shader_parameter("tip_color", in_grass.get_tip_color());
	material->set_shader_parameter("slot_mask", in_grass.get_slot_mask());
	material->set_shader_parameter("max_slope", in_grass.get_max_slope());
	wind = in_grass.get_wind();
	material->set_shader_parameter("wind", wind);
	push_radius = in_grass.get_push_radius();
}

// A Wind3D blows the grass too. The grass's own wind applies while none does.
Vector2 GroundGrassSurface::_get_blowing_wind() const {
	const Vector3 world = get_global_basis().orthonormalized().xform_inv(WorldWind::get_state().velocity);
	const Vector2 blowing(world.x, world.z);
	return blowing.is_zero_approx() ? wind : blowing / SPEED_OF_FULL_BEND;
}

// The gusts move on from where they are, so a change of wind does not jump them.
void GroundGrassSurface::_blow() {
	const Vector2 now = _get_blowing_wind();
	if (Vector2(material->get_shader_parameter("wind")) != now) {
		material->set_shader_parameter("wind", now);
	}
	const float strength = now.length();
	if (strength <= 0.0f) {
		return;
	}
	const float travelled = (2.0f + 6.0f * strength) * get_frame_delta();
	drift = (drift + now / strength * (travelled / GUST_CELL_METERS)).posmod(GUST_CELLS);
	material->set_shader_parameter("drift", drift);
}

// shortcut: the first eight entities of the group push, wherever they are.
// Pick the nearest to the camera when a scene has more.
void GroundGrassSurface::_update_pushers() {
	Vector<Vector4> pushers;
	for (Entity *member : get_stage()->get_entities_in_group(CACHED_NAME("grass_push"))) {
		const Entity3D *pusher = Object::cast_to<Entity3D>(member);
		if (pusher != nullptr && pushers.size() < MAX_PUSHERS) {
			const Vector3 at = to_local(pusher->get_global_position());
			pushers.push_back(Vector4(at.x, at.y, at.z, push_radius));
		}
	}
	// An empty field stays as it is, so the material is not touched each frame.
	if (pushers.is_empty() && pushed == 0) {
		return;
	}
	pushed = pushers.size();
	material->set_shader_parameter("pusher_count", pushed);
	pushers.resize_initialized(MAX_PUSHERS);
	material->set_shader_parameter("pushers", pushers);
}

void GroundGrassSurface::_notification(int in_what) {
	if (in_what == NOTIFICATION_INTERNAL_FRAME) {
		_blow();
		_update_pushers();
	}
}

GroundGrassSurface::GroundGrassSurface() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(GroundGrassShader::get_code());
	material.instantiate();
	material->set_shader(shader);
	set_material_override(material);
	// shortcut: blades cast no shadow. Turn it on when a strong machine tier asks for it.
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
	// Swaying blades only add noise to global light, at a cost.
	set_gi_mode(GI_MODE_DISABLED);
	// The tufts follow the camera, so no fixed box holds them.
	set_custom_aabb(AABB(Vector3(-1e6f, -1e6f, -1e6f), Vector3(2e6f, 2e6f, 2e6f)));
	set_internal_frame_enabled(true);
}
