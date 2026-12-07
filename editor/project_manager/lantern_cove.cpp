/**************************************************************************/
/*  lantern_cove.cpp                                                      */

#include "lantern_cove.h"

#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/sky.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sky_material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/world_environment.h"

namespace {

const Color LAMP_COLOR = Color(1.0f, 0.74f, 0.42f);

struct Lamp {
	Vector3 position;
	float energy = 1.0f;
	float range = 6.0f;
};

struct Hut {
	Vector3 position;
	float turn;
	Color wall;
};

Ref<StandardMaterial3D> paint(const Color &in_albedo, float in_roughness = 0.85f) {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_albedo(in_albedo);
	material->set_roughness(in_roughness);
	return material;
}

Ref<StandardMaterial3D> glow(const Color &in_color, float in_energy) {
	Ref<StandardMaterial3D> material = paint(in_color);
	material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	material->set_emission(in_color);
	material->set_emission_energy_multiplier(in_energy);
	return material;
}

Ref<BoxMesh> box_mesh(const Vector3 &in_size_arg) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(in_size_arg);
	return mesh;
}

Ref<CylinderMesh> cylinder_mesh(float in_top, float in_bottom, float in_height_arg) {
	Ref<CylinderMesh> mesh;
	mesh.instantiate();
	mesh->set_top_radius(in_top);
	mesh->set_bottom_radius(in_bottom);
	mesh->set_height(in_height_arg);
	mesh->set_radial_segments(24);
	mesh->set_rings(1);
	return mesh;
}

Ref<SphereMesh> sphere_mesh(float in_radius) {
	Ref<SphereMesh> mesh;
	mesh.instantiate();
	mesh->set_radius(in_radius);
	mesh->set_height(in_radius * 2.0f);
	mesh->set_radial_segments(32);
	mesh->set_rings(16);
	return mesh;
}

Ref<PrismMesh> prism_mesh(const Vector3 &in_size_arg, float in_left_to_right = 0.5f) {
	Ref<PrismMesh> mesh;
	mesh.instantiate();
	mesh->set_size(in_size_arg);
	mesh->set_left_to_right(in_left_to_right);
	return mesh;
}

MeshInstance3D *add_part(Entity3D *in_parent, const String &in_name_arg, const Ref<Mesh> &in_mesh, const Ref<Material> &in_material) {
	MeshInstance3D *part = heap_new(MeshInstance3D);
	part->set_name(in_name_arg);
	part->set_mesh(in_mesh);
	part->set_material_override(in_material);
	in_parent->add_child(part);
	return part;
}

void add_lamp(Entity3D *in_parent, const String &in_name_arg, const Lamp &in_lamp) {
	OmniLight3D *light = heap_new(OmniLight3D);
	light->set_name(in_name_arg);
	light->set_color(LAMP_COLOR);
	light->set_param(Light3D::PARAM_ENERGY, in_lamp.energy);
	light->set_param(Light3D::PARAM_RANGE, in_lamp.range);
	in_parent->add_child(light);
	light->set_position(in_lamp.position);
}

void add_sky(Entity3D *in_root) {
	Ref<ProceduralSkyMaterial> material;
	material.instantiate();
	material->set_sky_top_color(Color(0.09f, 0.13f, 0.31f));
	material->set_sky_horizon_color(Color(0.96f, 0.52f, 0.36f));
	material->set_sky_curve(0.22f);
	material->set_ground_horizon_color(Color(0.96f, 0.52f, 0.36f));
	material->set_ground_bottom_color(Color(0.04f, 0.06f, 0.12f));
	material->set_sun_angle_max(32.0f);
	material->set_sun_curve(0.12f);

	Ref<Sky> sky;
	sky.instantiate();
	sky->set_material(material);

	Ref<Environment> environment;
	environment.instantiate();
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(sky);
	environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
	environment->set_ambient_light_sky_contribution(0.9f);
	environment->set_tonemapper(Environment::TONE_MAPPER_FILMIC);
	environment->set_glow_enabled(true);
	environment->set_fog_enabled(true);
	environment->set_fog_light_color(Color(0.62f, 0.42f, 0.5f));
	environment->set_fog_density(0.006f);
	// Fog on the sky would wash out the dusk gradient.
	environment->set_fog_sky_affect(0.0f);

	WorldEnvironment *world = heap_new(WorldEnvironment);
	world->set_name("Sky");
	world->set_environment(environment);
	in_root->add_child(world);
}

void add_sun(Entity3D *in_root) {
	// The sun sits low behind the headland, so the huts are lit from the lamps and the sky.
	DirectionalLight3D *sun = heap_new(DirectionalLight3D);
	sun->set_name("Sun");
	sun->set_color(Color(1.0f, 0.62f, 0.36f));
	sun->set_param(Light3D::PARAM_ENERGY, 1.7f);
	sun->set_shadow(true);
	in_root->add_child(sun);
	sun->set_rotation_degrees(Vector3(-6, 160, 0));

	DirectionalLight3D *fill = heap_new(DirectionalLight3D);
	fill->set_name("Sky fill");
	fill->set_color(Color(0.5f, 0.58f, 0.95f));
	fill->set_param(Light3D::PARAM_ENERGY, 0.45f);
	in_root->add_child(fill);
	fill->set_rotation_degrees(Vector3(-28, -20, 0));
}

void add_sea(Entity3D *in_root) {
	Ref<PlaneMesh> plane;
	plane.instantiate();
	plane->set_size(Size2(400, 400));
	add_part(in_root, "Sea", plane, paint(Color(0.04f, 0.14f, 0.21f), 0.06f));

	const Ref<StandardMaterial3D> haze = paint(Color(0.16f, 0.17f, 0.3f), 1.0f);
	MeshInstance3D *near_isle = add_part(in_root, "Far island", sphere_mesh(1), haze);
	near_isle->set_position(Vector3(-55, -3, -100));
	near_isle->set_scale(Vector3(34, 11, 22));
	MeshInstance3D *far_isle = add_part(in_root, "Farther island", sphere_mesh(1), haze);
	far_isle->set_position(Vector3(40, -4, -130));
	far_isle->set_scale(Vector3(46, 15, 22));
}

void add_headland(Entity3D *in_root) {
	// The rock skirt is a wider, lower dome under the grass dome.
	MeshInstance3D *rock = add_part(in_root, "Rock", sphere_mesh(1), paint(Color(0.3f, 0.29f, 0.32f), 1.0f));
	rock->set_position(Vector3(9, -1, -9));
	rock->set_scale(Vector3(18, 3.2f, 15));
	MeshInstance3D *grass = add_part(in_root, "Grass", sphere_mesh(1), paint(Color(0.2f, 0.3f, 0.13f), 1.0f));
	grass->set_position(Vector3(9, -1.5f, -9));
	grass->set_scale(Vector3(16, 6, 13));

	const Ref<StandardMaterial3D> stone = paint(Color(0.24f, 0.24f, 0.28f), 1.0f);
	MeshInstance3D *reef = add_part(in_root, "Reef", sphere_mesh(1), stone);
	reef->set_position(Vector3(16, -0.2f, -1));
	reef->set_scale(Vector3(1.6f, 1.1f, 1.4f));
	MeshInstance3D *skerry = add_part(in_root, "Skerry", sphere_mesh(1), stone);
	skerry->set_position(Vector3(-4, -0.2f, -8));
	skerry->set_scale(Vector3(2.0f, 1.2f, 1.7f));
}

void add_lighthouse(Entity3D *in_root) {
	const float base = 4.3f;
	const Vector3 foot(9, base, -9);
	const Ref<StandardMaterial3D> white = paint(Color(0.92f, 0.9f, 0.86f));
	const Ref<StandardMaterial3D> red = paint(Color(0.68f, 0.16f, 0.14f));
	const Ref<StandardMaterial3D> iron = paint(Color(0.14f, 0.15f, 0.18f), 0.5f);

	add_part(in_root, "Tower", cylinder_mesh(1.0f, 1.5f, 10), white)->set_position(foot + Vector3(0, 5, 0));
	// The tower narrows by 0.05 a meter, so each band follows the same slope.
	add_part(in_root, "Band low", cylinder_mesh(1.31f, 1.43f, 2.2f), red)->set_position(foot + Vector3(0, 2.6f, 0));
	add_part(in_root, "Band high", cylinder_mesh(1.0f, 1.12f, 2.2f), red)->set_position(foot + Vector3(0, 7.2f, 0));
	add_part(in_root, "Gallery", cylinder_mesh(1.45f, 1.45f, 0.3f), iron)->set_position(foot + Vector3(0, 10.15f, 0));
	add_part(in_root, "Lantern room", cylinder_mesh(0.75f, 0.75f, 1.3f), glow(LAMP_COLOR, 4.0f))->set_position(foot + Vector3(0, 10.95f, 0));
	add_part(in_root, "Roof", cylinder_mesh(0.0f, 1.05f, 1.0f), red)->set_position(foot + Vector3(0, 12.1f, 0));

	Lamp beam;
	beam.position = foot + Vector3(0, 10.95f, 0);
	beam.energy = 8.0f;
	beam.range = 42.0f;
	add_lamp(in_root, "Lighthouse lamp", beam);
}

void add_hut(Entity3D *in_root, const String &in_name_arg, const Hut &in_hut) {
	const Ref<StandardMaterial3D> slate = paint(Color(0.2f, 0.2f, 0.26f));
	MeshInstance3D *walls = add_part(in_root, in_name_arg, box_mesh(Vector3(3, 2, 3.2f)), paint(in_hut.wall));
	walls->set_position(in_hut.position);
	walls->set_rotation_degrees(Vector3(0, in_hut.turn, 0));

	add_part(walls, "Roof", prism_mesh(Vector3(3.8f, 1.3f, 3.6f)), slate)->set_position(Vector3(0, 1.65f, 0));
	add_part(walls, "Window", box_mesh(Vector3(0.8f, 0.8f, 0.06f)), glow(LAMP_COLOR, 3.0f))->set_position(Vector3(0.6f, 0.15f, 1.61f));
	add_part(walls, "Door", box_mesh(Vector3(0.7f, 1.3f, 0.06f)), paint(Color(0.22f, 0.13f, 0.1f)))->set_position(Vector3(-0.7f, -0.35f, 1.61f));
}

void add_huts(Entity3D *in_root) {
	static const Hut huts[] = {
		{ Vector3(2, 3.7f, -3), 12, Color(0.86f, 0.8f, 0.68f) },
		{ Vector3(6, 4.7f, -6), -8, Color(0.55f, 0.66f, 0.58f) },
		{ Vector3(-1, 2.4f, -2), 20, Color(0.7f, 0.38f, 0.28f) },
	};
	static const char *const names[] = { "Cottage", "Net shed", "Boathouse" };
	for (int i = 0; i < 3; i++) {
		add_hut(in_root, names[i], huts[i]);
	}
}

void add_quay(Entity3D *in_root) {
	const Ref<StandardMaterial3D> wood = paint(Color(0.34f, 0.23f, 0.15f));
	add_part(in_root, "Quay", box_mesh(Vector3(20, 0.5f, 3)), wood)->set_position(Vector3(-1, 0.1f, 7.5f));

	const Ref<StandardMaterial3D> iron = paint(Color(0.12f, 0.12f, 0.15f), 0.5f);
	for (int i = 0; i < 5; i++) {
		const float x = -9.0f + 4.0f * i;
		const String tag = String::num_int64(i + 1);
		add_part(in_root, "Post " + tag, cylinder_mesh(0.07f, 0.07f, 1.7f), iron)->set_position(Vector3(x, 1.2f, 8.8f));
		add_part(in_root, "Lantern " + tag, sphere_mesh(0.16f), glow(LAMP_COLOR, 5.0f))->set_position(Vector3(x, 2.15f, 8.8f));
		Lamp lamp;
		lamp.position = Vector3(x, 2.15f, 8.8f);
		lamp.energy = 1.1f;
		lamp.range = 7.0f;
		add_lamp(in_root, "Quay lamp " + tag, lamp);
	}
}

void add_boats(Entity3D *in_root) {
	const Ref<StandardMaterial3D> cream = paint(Color(0.9f, 0.86f, 0.76f));
	MeshInstance3D *hull = add_part(in_root, "Boat", box_mesh(Vector3(3.6f, 0.7f, 1.3f)), paint(Color(0.1f, 0.17f, 0.3f), 0.5f));
	hull->set_position(Vector3(-12, 0.05f, 11.5f));
	hull->set_rotation_degrees(Vector3(0, -18, 0));

	add_part(hull, "Cabin", box_mesh(Vector3(1.1f, 0.6f, 0.9f)), cream)->set_position(Vector3(0.7f, 0.65f, 0));
	add_part(hull, "Mast", cylinder_mesh(0.05f, 0.05f, 4), paint(Color(0.3f, 0.2f, 0.12f)))->set_position(Vector3(-0.5f, 2.4f, 0));
	add_part(hull, "Sail", prism_mesh(Vector3(2.0f, 2.8f, 0.04f), 0.0f), cream)->set_position(Vector3(0.5f, 2.0f, 0));

	MeshInstance3D *dinghy = add_part(in_root, "Dinghy", box_mesh(Vector3(1.6f, 0.4f, 0.7f)), paint(Color(0.66f, 0.3f, 0.2f), 0.5f));
	dinghy->set_position(Vector3(-5, -0.05f, 12));
	dinghy->set_rotation_degrees(Vector3(0, 24, 0));
}

void add_camera(Entity3D *in_root) {
	Camera3D *camera = heap_new(Camera3D);
	camera->set_name("Camera");
	// The art panel is taller than it is wide, so the width is what stays fixed.
	camera->set_keep_aspect_mode(Camera3D::KEEP_WIDTH);
	camera->set_fov(62.0f);
	camera->set_far(600.0f);
	in_root->add_child(camera);
	// The tree is not in a stage yet, so the transform is set locally and not through look_at.
	camera->set_transform(Transform3D(Basis(), Vector3(-18, 4.2f, 22)).looking_at(Vector3(4, 5, -4)));
}

void adopt(Entity *in_root, Entity *in_node_arg) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *child = in_node_arg->get_child(i);
		child->set_owner(in_root);
		adopt(in_root, child);
	}
}

} //namespace

Entity *LanternCove::build() {
	Entity3D *root = heap_new(Entity3D);
	root->set_name("LanternCove");
	add_sky(root);
	add_sun(root);
	add_sea(root);
	add_headland(root);
	add_lighthouse(root);
	add_huts(root);
	add_quay(root);
	add_boats(root);
	add_camera(root);
	adopt(root, root);
	return root;
}
