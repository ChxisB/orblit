/**************************************************************************/
/*  demo_car_models.cpp                                                   */

#include "demo_car_models.h"

#include "core/math/geometry_planar.h"
#include "editor/project_manager/template_parts.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/surface_tool.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/vehicle_body_spatial.h"

// Nested, so that building these files as one unit keeps their names apart.
namespace DemoCarModels {
namespace {

// A body style as two side outlines. Each point is how far along the car it is,
// from -0.5 at the back to 0.5 at the front, and how high it is, from 0 to 1.
struct Style {
	const char *name;
	float length;
	float width;
	float height;
	Vector<Vector2> shell;
	Vector<Vector2> glass;
};

// A list of cases is data.
const Style &style_of(int in_index) {
	static const Style STYLES[] = {
		{ "Hatchback", 3.7f, 1.7f, 1.5f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.4f }, { 0.28f, 0.52f }, { -0.5f, 0.56f } },
				{ { -0.47f, 0.54f }, { 0.24f, 0.5f }, { 0.06f, 0.96f }, { -0.4f, 1 } } },
		{ "Saloon", 4.6f, 1.8f, 1.45f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.42f }, { 0.22f, 0.55f }, { -0.5f, 0.6f } },
				{ { -0.3f, 0.57f }, { 0.19f, 0.54f }, { 0.04f, 0.98f }, { -0.18f, 1 } } },
		{ "Coupe", 4.3f, 1.85f, 1.3f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.36f }, { 0.18f, 0.56f }, { -0.5f, 0.64f } },
				{ { -0.42f, 0.62f }, { 0.14f, 0.54f }, { -0.06f, 0.97f }, { -0.18f, 1 } } },
		{ "Wedge", 4.4f, 1.95f, 1.15f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.18f }, { 0.1f, 0.6f }, { -0.5f, 0.72f } },
				{ { -0.3f, 0.66f }, { 0.08f, 0.58f }, { -0.1f, 0.98f }, { -0.2f, 1 } } },
		{ "Pickup", 5.0f, 1.95f, 1.8f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.42f }, { 0.26f, 0.52f }, { -0.5f, 0.52f } },
				{ { -0.06f, 0.5f }, { 0.23f, 0.5f }, { 0.12f, 1 }, { -0.06f, 1 } } },
		{ "Van", 4.4f, 1.9f, 2.0f,
				{ { -0.5f, 0 }, { 0.5f, 0 }, { 0.5f, 0.34f }, { 0.36f, 0.56f }, { -0.5f, 0.6f } },
				{ { -0.49f, 0.58f }, { 0.34f, 0.54f }, { 0.22f, 1 }, { -0.49f, 1 } } },
	};
	return STYLES[in_index % 6];
}

const char *const NAMES[DemoCarModels::COUNT] = {
	"Brindle", "Quillon", "Tamsin", "Dormer", "Ostrel", "Vellum",
	"Harrow", "Kettle", "Wicker", "Sorrel", "Tallow", "Marrow",
	"Fennel", "Gimlet", "Hobnail", "Larkin", "Morrow", "Nettle",
	"Pinnace", "Rook", "Thimble", "Umber", "Yarrow", "Brackish"
};

// The side faces and the faces that join them, for an outline pushed out to `in_width`.
Ref<ArrayMesh> extrude(const Vector<Vector2> &in_outline, float in_width, const Ref<Material> &in_paint) {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	tool->set_smooth_group(UINT32_MAX);
	const float half = in_width * 0.5f;
	const auto corner = [&](int in_point, float in_x) {
		tool->add_vertex(Vector3(in_x, in_outline[in_point].y, in_outline[in_point].x));
	};
	const Vector<int> cover = Geometry2D::triangulate_polygon(in_outline);
	for (int i = 0; i + 2 < cover.size(); i += 3) {
		// Both windings come from one triangle: each side is seen from outside.
		const bool clockwise = (in_outline[cover[i + 1]] - in_outline[cover[i]]).cross(in_outline[cover[i + 2]] - in_outline[cover[i]]) < 0;
		const int second = clockwise ? cover[i + 1] : cover[i + 2];
		const int third = clockwise ? cover[i + 2] : cover[i + 1];
		corner(cover[i], half);
		corner(third, half);
		corner(second, half);
		corner(cover[i], -half);
		corner(second, -half);
		corner(third, -half);
	}
	// The outlines run anticlockwise, from the back along the bottom to the front.
	for (int i = 0; i < in_outline.size(); i++) {
		const int next = (i + 1) % in_outline.size();
		corner(i, -half);
		corner(next, -half);
		corner(next, half);
		corner(i, -half);
		corner(next, half);
		corner(i, half);
	}
	tool->generate_normals();
	tool->set_material(in_paint);
	return tool->commit();
}

Vector<Vector2> sized(const Vector<Vector2> &in_outline, float in_length, float in_height, float in_floor) {
	Vector<Vector2> result;
	for (const Vector2 &point : in_outline) {
		result.push_back(Vector2(point.x * in_length, in_floor + point.y * in_height));
	}
	return result;
}

MeshInstance3D *add_part(Entity3D *in_on, const String &in_name_arg, const Ref<Mesh> &in_mesh, const Vector3 &in_at) {
	MeshInstance3D *part = heap_new(MeshInstance3D);
	part->set_name(in_name_arg);
	part->set_mesh(in_mesh);
	part->set_position(in_at);
	in_on->add_child(part);
	return part;
}

Ref<BoxMesh> lamp(const Color &in_color) {
	Ref<StandardMaterial3D> glow = TemplateParts::matte(in_color);
	glow->set_feature(StandardMaterial3D::FEATURE_EMISSION, true);
	glow->set_emission(in_color);
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(Vector3(0.35f, 0.14f, 0.06f));
	mesh->set_material(glow);
	return mesh;
}

struct Figures {
	float mass;
	float power;
	float grip;
	float radius;
};

// Heavier styles pull harder, and each later batch of six is a little quicker.
Figures figures_of(int in_index) {
	const Style &style = style_of(in_index);
	const int batch = in_index / 6;
	const float mass = 260.0f * style.length + 60.0f * batch;
	const float wedge = in_index % 6 == 3 ? 1.35f : 1.0f;
	return { mass, mass * (4.0f + 0.6f * batch) * wedge, 2.6f + 0.3f * ((batch + in_index) % 4), 0.3f + 0.02f * style.height };
}

void add_wheel(VehicleBody3D *in_car, const String &in_name_arg, const Vector3 &in_at, const Figures &in_figures, bool in_front) {
	VehicleWheel3D *wheel = heap_new(VehicleWheel3D);
	wheel->set_name(in_name_arg);
	wheel->set_position(in_at);
	wheel->set_radius(in_figures.radius);
	wheel->set_use_as_steering(in_front);
	wheel->set_use_as_traction(!in_front);
	wheel->set_friction_slip(in_figures.grip);
	wheel->set_roll_influence(0.1f);
	wheel->set_suspension_rest_length(0.15f);
	wheel->set_suspension_travel(0.2f);
	wheel->set_suspension_stiffness(45.0f);
	wheel->set_suspension_max_force(in_figures.mass * 12.0f);
	wheel->set_damping_compression(3.5f);
	wheel->set_damping_relaxation(4.5f);
	in_car->add_child(wheel);

	Ref<CylinderMesh> tyre;
	tyre.instantiate();
	tyre->set_top_radius(in_figures.radius);
	tyre->set_bottom_radius(in_figures.radius);
	tyre->set_height(0.24f);
	tyre->set_radial_segments(20);
	tyre->set_material(TemplateParts::matte(Color(0.04f, 0.04f, 0.045f)));
	// Six sides, so the hub is seen to turn.
	Ref<CylinderMesh> hub;
	hub.instantiate();
	hub->set_top_radius(in_figures.radius * 0.55f);
	hub->set_bottom_radius(in_figures.radius * 0.55f);
	hub->set_height(0.26f);
	hub->set_radial_segments(6);
	hub->set_material(TemplateParts::matte(Color(0.55f, 0.57f, 0.62f)));
	// A cylinder stands upright, and a wheel lies on its side.
	add_part(wheel, "Tyre", tyre, Vector3())->set_rotation_degrees(Vector3(0, 0, 90));
	add_part(wheel, "Hub", hub, Vector3())->set_rotation_degrees(Vector3(0, 0, 90));
}

void add_wheels(VehicleBody3D *in_car, const Style &in_style, const Figures &in_figures) {
	const float side = in_style.width * 0.5f;
	const float front = in_style.length * 0.32f;
	const float height = in_figures.radius;
	add_wheel(in_car, "Front left", Vector3(side, height, front), in_figures, true);
	add_wheel(in_car, "Front right", Vector3(-side, height, front), in_figures, true);
	add_wheel(in_car, "Back left", Vector3(side, height, -front), in_figures, false);
	add_wheel(in_car, "Back right", Vector3(-side, height, -front), in_figures, false);
}

void add_looks(VehicleBody3D *in_car, const Style &in_style, int in_index) {
	const Color color = Color::from_hsv(Math::fposmod(in_index * 0.381966f, 1.0f), 0.55f + 0.1f * (in_index % 4), 0.55f + 0.09f * ((in_index / 4) % 5));
	Ref<StandardMaterial3D> paint = TemplateParts::matte(color);
	paint->set_metallic(0.55f);
	paint->set_roughness(0.28f);
	Ref<StandardMaterial3D> glass = TemplateParts::matte(Color(0.07f, 0.1f, 0.14f));
	glass->set_metallic(0.8f);
	glass->set_roughness(0.08f);

	constexpr float FLOOR = 0.28f;
	const float height = in_style.height - FLOOR;
	add_part(in_car, "Shell", extrude(sized(in_style.shell, in_style.length, height, FLOOR), in_style.width, paint), Vector3());
	add_part(in_car, "Glass", extrude(sized(in_style.glass, in_style.length, height, FLOOR), in_style.width * 0.86f, glass), Vector3());

	const float nose = in_style.length * 0.5f;
	const float lamp_height = FLOOR + height * 0.14f;
	const float inset = in_style.width * 0.3f;
	add_part(in_car, "Head left", lamp(Color(1.0f, 0.96f, 0.8f)), Vector3(inset, lamp_height, nose));
	add_part(in_car, "Head right", lamp(Color(1.0f, 0.96f, 0.8f)), Vector3(-inset, lamp_height, nose));
	add_part(in_car, "Tail left", lamp(Color(0.9f, 0.1f, 0.08f)), Vector3(inset, lamp_height + 0.2f, -nose));
	add_part(in_car, "Tail right", lamp(Color(0.9f, 0.1f, 0.08f)), Vector3(-inset, lamp_height + 0.2f, -nose));
}

void add_hull(VehicleBody3D *in_car, const Style &in_style) {
	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(in_style.width, in_style.height * 0.55f, in_style.length));
	CollisionShape3D *hull = heap_new(CollisionShape3D);
	hull->set_name("Hull");
	hull->set_shape(box);
	hull->set_position(Vector3(0, 0.4f + in_style.height * 0.275f, 0));
	in_car->add_child(hull);
}

} // namespace
} // namespace DemoCarModels

VehicleBody3D *DemoCarModels::build(int in_index) {
	const Style &style = style_of(in_index);
	const Figures figures = figures_of(in_index);
	VehicleBody3D *car = heap_new(VehicleBody3D);
	car->set_name(NAMES[in_index]);
	car->set_mass(figures.mass);
	// Low in the body, so a hard turn does not tip the car over.
	car->set_center_of_mass_mode(RigidBody3D::CENTER_OF_MASS_MODE_CUSTOM);
	car->set_center_of_mass(Vector3(0, 0.05f, 0));
	car->set_freeze_enabled(true);
	car->set_meta("title", vformat("%d of %d    %s", in_index + 1, COUNT, NAMES[in_index]));
	car->set_meta("specs", vformat("%s\n%d kg\n%d N drive\n%.1f grip", style.name, int(figures.mass), int(figures.power), figures.grip));
	car->set_meta("power", figures.power * 0.5f);
	add_looks(car, style, in_index);
	add_hull(car, style);
	add_wheels(car, style, figures);
	return car;
}
