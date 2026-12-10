/**************************************************************************/
/*  test_physics_internal_edges_spatial.cpp                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_internal_edges_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/config/project_settings.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsInternalEdgesSpatial {

constexpr int CELLS = 12;
constexpr real_t CELL = 1.0;
constexpr real_t START_SPEED = 4.0;
constexpr int STEPS = 120;

struct Slide {
	double speed_lost = 0.0;
	double highest_hop = 0.0;
	double lowest = 0.0;
};

struct Body {
	PS3DE::ShapeType type = PS3DE::SHAPE_SPHERE;
	Variant data;
};

// A static shape for the bodies to slide over, and where its body sits.
struct Ground {
	PS3DE::ShapeType type = PS3DE::SHAPE_CONCAVE_POLYGON;
	Dictionary data;
	Vector3 origin;
};

static Ground mesh_ground(const PackedVector3Array &in_faces) {
	Ground ground;
	ground.data["faces"] = in_faces;
	ground.data["backface_collision"] = true;
	return ground;
}

// The map is centered on its body, so the body moves to the middle of the grid the mesh covers.
static Ground heightmap_ground(real_t (*in_height_at)(int in_column)) {
	Vector<real_t> heights;
	for (int row = 0; row <= CELLS; row++) {
		for (int col = 0; col <= CELLS; col++) {
			heights.push_back(in_height_at(col));
		}
	}
	Ground ground;
	ground.type = PS3DE::SHAPE_HEIGHTMAP;
	ground.data["width"] = CELLS + 1;
	ground.data["depth"] = CELLS + 1;
	ground.data["heights"] = heights;
	ground.origin = Vector3(CELLS * CELL / 2, 0, CELLS * CELL / 2);
	return ground;
}

static Dictionary round_data(real_t in_radius) {
	Dictionary data;
	data["radius"] = in_radius;
	data["height"] = 1.0;
	return data;
}

// Every body has its lowest point half a meter under its center.
static Vector<Body> bodies() {
	Vector<Body> out;
	out.push_back({ PS3DE::SHAPE_SPHERE, 0.5 });
	out.push_back({ PS3DE::SHAPE_BOX, Vector3(0.5, 0.5, 0.5) });
	out.push_back({ PS3DE::SHAPE_CAPSULE, round_data(0.25) });
	out.push_back({ PS3DE::SHAPE_CYLINDER, round_data(0.5) });
	return out;
}

static void add_quad(PackedVector3Array &out_faces, const Vector3 &in_origin, const Vector3 &in_along, const Vector3 &in_across) {
	const Vector3 b = in_origin + in_along;
	const Vector3 c = in_origin + in_across;
	const Vector3 d = b + in_across;
	for (const Vector3 &corner : { in_origin, b, c, b, d, c }) {
		out_faces.push_back(corner);
	}
}

// Two triangles a cell over a flat grid. The cells meet along edges that no surface ever turns at.
static PackedVector3Array flat_grid_faces() {
	PackedVector3Array faces;
	for (int row = 0; row < CELLS; row++) {
		for (int col = 0; col < CELLS; col++) {
			add_quad(faces, Vector3(col * CELL, 0, row * CELL), Vector3(CELL, 0, 0), Vector3(0, 0, CELL));
		}
	}
	return faces;
}

// A flat top that ends in a wall straight down. Its edge is a real corner.
static PackedVector3Array ledge_faces() {
	PackedVector3Array faces;
	for (int row = 0; row < CELLS; row++) {
		for (int col = 0; col < 4; col++) {
			add_quad(faces, Vector3(col * CELL, 0, row * CELL), Vector3(CELL, 0, 0), Vector3(0, 0, CELL));
		}
		for (int drop = 1; drop <= 4; drop++) {
			add_quad(faces, Vector3(4 * CELL, -drop * CELL, row * CELL), Vector3(0, 0, CELL), Vector3(0, CELL, 0));
		}
	}
	return faces;
}

// A flat floor that turns into a ramp. The turn is a valley and the bodies must climb it.
static PackedVector3Array ramp_faces() {
	PackedVector3Array faces;
	for (int row = 0; row < CELLS; row++) {
		for (int col = 0; col < 4; col++) {
			add_quad(faces, Vector3(col * CELL, 0, row * CELL), Vector3(CELL, 0, 0), Vector3(0, 0, CELL));
		}
		for (int step = 0; step < 6; step++) {
			add_quad(faces, Vector3((4 + step) * CELL, step * CELL, row * CELL), Vector3(CELL, CELL, 0), Vector3(0, 0, CELL));
		}
	}
	return faces;
}

// A body slides along x over the mesh with no friction and no damping. Every bit of speed it loses, and every hop it
// takes, comes from an edge in the mesh.
static Slide slide_over(const Ground &in_ground, const Body &in_body, real_t in_offset_arg) {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID ground_shape = system->shape_create(in_ground.type);
	system->shape_set_data(ground_shape, in_ground.data);
	const RID ground = system->body_create();
	system->body_set_mode(ground, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(ground, space);
	system->body_add_shape(ground, ground_shape);
	system->body_set_state(ground, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_ground.origin));
	system->body_set_param(ground, PS3DE::BODY_PARAM_FRICTION, 0.0);

	const RID shape = system->shape_create(in_body.type);
	system->shape_set_data(shape, in_body.data);
	const RID body = system->body_create();
	system->body_set_mode(body, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(body, space);
	system->body_add_shape(body, shape);
	system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0.5, 0.5, CELLS * CELL / 2 + in_offset_arg)));
	system->body_set_param(body, PS3DE::BODY_PARAM_FRICTION, 0.0);
	system->body_set_param(body, PS3DE::BODY_PARAM_LINEAR_DAMP_MODE, PS3DE::BODY_DAMP_MODE_REPLACE);
	system->body_set_param(body, PS3DE::BODY_PARAM_LINEAR_DAMP, 0.0);
	system->body_set_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(START_SPEED, 0, 0));

	Slide slide;
	for (int i = 0; i < STEPS; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
		const Vector3 position = system->body_get_state(body, PS3DE::BODY_STATE_TRANSFORM).operator Transform3D().origin;
		slide.highest_hop = MAX(slide.highest_hop, (double)(position.y - 0.5));
		slide.lowest = MIN(slide.lowest, (double)position.y);
		if (position.x > CELLS * CELL - 1.0) {
			break;
		}
	}
	const Vector3 velocity = system->body_get_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	slide.speed_lost = START_SPEED - velocity.x;

	system->free_rid(body);
	system->free_rid(ground);
	system->free_rid(shape);
	system->free_rid(ground_shape);
	system->free_rid(space);
	return slide;
}

static void check_flat_grid(const Ground &in_ground) {
	for (const Body &body : bodies()) {
		for (const real_t offset : { 0.0, 0.13, 0.3, 0.5, 0.77 }) {
			const Slide slide = slide_over(in_ground, body, offset);
			CHECK_MESSAGE(slide.speed_lost < 0.05, vformat("shape %d offset %s lost %s m/s", (int)body.type, offset, slide.speed_lost));
			CHECK_MESSAGE(slide.highest_hop < 0.002, vformat("shape %d offset %s hopped %s m", (int)body.type, offset, slide.highest_hop));
		}
	}
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies keep their speed over a flat triangle grid") {
	check_flat_grid(mesh_ground(flat_grid_faces()));
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies keep their speed over the back of a flat triangle grid") {
	PackedVector3Array faces = flat_grid_faces();
	faces.reverse();
	check_flat_grid(mesh_ground(faces));
}

// The edges are only marked when a shape is built, so the setting goes in before the mesh does.
TEST_CASE("[Stage][PhysicsSystem3D] Bodies catch on the edges of a flat triangle grid when edge removal is off") {
	const String setting = "physics/spatial/collisions/internal_edge_removal";
	const Variant original = ProjectSettings::get_singleton()->get_setting(setting);
	ProjectSettings::get_singleton()->set_setting(setting, false);
	const Ground ground = mesh_ground(flat_grid_faces());
	int caught = 0;
	for (const Body &body : bodies()) {
		for (const real_t offset : { 0.0, 0.13, 0.3, 0.5, 0.77 }) {
			const Slide slide = slide_over(ground, body, offset);
			caught += (slide.speed_lost >= 0.05 || slide.highest_hop >= 0.002) ? 1 : 0;
		}
	}
	ProjectSettings::get_singleton()->set_setting(setting, original);
	CHECK(caught > 0);
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies still fall off the corner of a ledge") {
	const Ground ground = mesh_ground(ledge_faces());
	for (const Body &body : bodies()) {
		const Slide slide = slide_over(ground, body, 0.0);
		CHECK_MESSAGE(slide.lowest < -2.0, vformat("shape %d only fell to %s m", (int)body.type, slide.lowest));
	}
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies still climb a ramp over the valley at its foot") {
	const Ground ground = mesh_ground(ramp_faces());
	for (const Body &body : bodies()) {
		const Slide slide = slide_over(ground, body, 0.0);
		CHECK_MESSAGE(slide.lowest > -0.05, vformat("shape %d sank to %s m", (int)body.type, slide.lowest));
		CHECK_MESSAGE(slide.highest_hop > 0.25, vformat("shape %d only climbed %s m", (int)body.type, slide.highest_hop));
	}
}

static real_t flat_height(int) {
	return 0.0;
}

static real_t cliff_height(int in_column) {
	return in_column <= 4 ? 0.0 : -4.0;
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies keep their speed over a flat height map") {
	check_flat_grid(heightmap_ground(flat_height));
}

TEST_CASE("[Stage][PhysicsSystem3D] Bodies still fall off the edge of a height map cliff") {
	const Ground ground = heightmap_ground(cliff_height);
	for (const Body &body : bodies()) {
		const Slide slide = slide_over(ground, body, 0.0);
		CHECK_MESSAGE(slide.lowest < -2.0, vformat("shape %d only fell to %s m", (int)body.type, slide.lowest));
	}
}

} // namespace TestPhysicsInternalEdgesSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
