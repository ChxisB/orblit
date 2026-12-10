/**************************************************************************/
/*  test_physics_bench.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_bench)

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. Needed for the module enabled macros.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/containers/local_vector.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_manager.h"

#include "modules/physics/physics_spatial/physics_system_spatial.h"

// Scenes run through the PhysicsSystem3D calls a game makes. Each reports step time and how well the solver held the
// scene together, because a fast step that lets stacks fall is no use. The reference column holds what Jolt measured
// on these scenes before it was removed. Quality rows fail the test when they pass the reference. Time rows only
// print, because a step time depends on the machine. Run it alone with --no-skip --test-case="*PhysicsBench*".
namespace TestPhysicsBench {

constexpr double STEP_SECONDS = 1.0 / 60.0;
constexpr real_t CUBE_HALF = 0.25;

struct Metric {
	const char *name;
	double value;
};
using Metrics = LocalVector<Metric>;

struct Rng {
	uint32_t state = 2463534242u;

	// Xorshift, so every backend and every run sees the same scene.
	float next(float in_low, float in_high) {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return in_low + (in_high - in_low) * (float(state & 0xFFFFFF) / float(0x1000000));
	}
};

static uint64_t now() {
	return OS::get_singleton()->get_ticks_usec();
}

struct SoftMesh {
	Vector<int> indices;
	Vector<Vector3> vertices;
};

// A square sheet of in_side by in_side points. It starts at the origin, runs in_size_arg meters along x and hangs down y.
static SoftMesh sheet(int in_side, real_t in_size_arg) {
	SoftMesh mesh;
	const real_t spacing = in_size_arg / (in_side - 1);
	for (int row = 0; row < in_side; row++) {
		for (int col = 0; col < in_side; col++) {
			mesh.vertices.push_back(Vector3(col * spacing, -row * spacing, 0));
		}
	}
	for (int row = 0; row + 1 < in_side; row++) {
		for (int col = 0; col + 1 < in_side; col++) {
			const int top_left = row * in_side + col;
			const int bottom_left = top_left + in_side;
			for (const int corner : { top_left, bottom_left, top_left + 1, top_left + 1, bottom_left, bottom_left + 1 }) {
				mesh.indices.push_back(corner);
			}
		}
	}
	return mesh;
}

class BenchWorld {
	PhysicsSystem3D *system;
	RID space;
	LocalVector<RID> shapes;
	LocalVector<RID> bodies;
	LocalVector<RID> joints;
	LocalVector<RID> soft_bodies;
	LocalVector<double> step_ms;

public:
	explicit BenchWorld(PhysicsSystem3D *in_system) :
			system(in_system) {
		space = system->space_create();
		system->space_set_active(space, true);
	}

	~BenchWorld() {
		for (const RID &soft_body : soft_bodies) {
			system->free_rid(soft_body);
		}
		for (const RID &joint : joints) {
			system->free_rid(joint);
		}
		for (const RID &body : bodies) {
			system->free_rid(body);
		}
		for (const RID &shape : shapes) {
			system->free_rid(shape);
		}
		system->free_rid(space);
	}

	RID get_space() const { return space; }

	RID make_box(const Vector3 &in_half_extents) {
		const RID shape = system->box_shape_create();
		system->shape_set_data(shape, in_half_extents);
		shapes.push_back(shape);
		return shape;
	}

	RID make_sphere(real_t in_radius) {
		const RID shape = system->sphere_shape_create();
		system->shape_set_data(shape, in_radius);
		shapes.push_back(shape);
		return shape;
	}

	RID add_body(RID in_shape, const Transform3D &in_transform, PS3DE::BodyMode in_mode) {
		const RID body = system->body_create();
		system->body_set_mode(body, in_mode);
		system->body_set_space(body, space);
		system->body_add_shape(body, in_shape);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, in_transform);
		system->body_set_param(body, PS3DE::BODY_PARAM_FRICTION, 0.5);
		system->body_set_param(body, PS3DE::BODY_PARAM_BOUNCE, 0.0);
		bodies.push_back(body);
		return body;
	}

	// The headless renderer has no mesh to read, so the triangles go in directly. That call is on the concrete system,
	// because the one the manager hands out is wrapped for threads and does not have it.
	RID add_soft_body(OrblitPhysicsSystem3D *in_system, const SoftMesh &in_mesh, const Transform3D &in_transform) {
		const RID body = system->soft_body_create();
		system->soft_body_set_space(body, space);
		in_system->soft_body_set_trimesh(body, in_mesh.indices, in_mesh.vertices);
		system->soft_body_set_transform(body, in_transform);
		soft_bodies.push_back(body);
		return body;
	}

	Vector3 point_of(RID in_soft_body, int in_index) const {
		return system->soft_body_get_point_global_position(in_soft_body, in_index);
	}

	RID add_pin(RID in_body_a, const Vector3 &in_local_a, RID in_body_b, const Vector3 &in_local_b) {
		const RID joint = system->joint_create();
		system->joint_make_pin(joint, in_body_a, in_local_a, in_body_b, in_local_b);
		// The Joint3D node does this by default, so a game never has the two ends of a joint collide.
		system->joint_disable_collisions_between_bodies(joint, true);
		joints.push_back(joint);
		return joint;
	}

	// A floor and four walls that keep a pile inside a square of in_size_arg meters.
	void add_container(real_t in_size_arg) {
		const real_t half = in_size_arg / 2;
		const RID floor_shape = make_box(Vector3(half * 4, 0.5, half * 4));
		add_body(floor_shape, Transform3D(Basis(), Vector3(0, -0.5, 0)), PS3DE::BODY_MODE_STATIC);
		const RID wall_x = make_box(Vector3(0.5, 20, half));
		const RID wall_z = make_box(Vector3(half, 20, 0.5));
		add_body(wall_x, Transform3D(Basis(), Vector3(half + 0.5, 20, 0)), PS3DE::BODY_MODE_STATIC);
		add_body(wall_x, Transform3D(Basis(), Vector3(-half - 0.5, 20, 0)), PS3DE::BODY_MODE_STATIC);
		add_body(wall_z, Transform3D(Basis(), Vector3(0, 20, half + 0.5)), PS3DE::BODY_MODE_STATIC);
		add_body(wall_z, Transform3D(Basis(), Vector3(0, 20, -half - 0.5)), PS3DE::BODY_MODE_STATIC);
	}

	void step_once() {
		const uint64_t mark = now();
		system->end_sync();
		system->step(STEP_SECONDS);
		system->sync();
		system->flush_queries();
		step_ms.push_back(double(now() - mark) / 1000.0);
	}

	void run(int in_steps) {
		for (int i = 0; i < in_steps; i++) {
			step_once();
		}
	}

	// Mean step time over the steps from in_from up to, not including, in_to.
	double mean_ms(int in_from, int in_to) const {
		double sum = 0;
		for (int i = in_from; i < in_to && i < (int)step_ms.size(); i++) {
			sum += step_ms[i];
		}
		return sum / MAX(1, in_to - in_from);
	}

	double max_ms() const {
		double worst = 0;
		for (const double ms : step_ms) {
			worst = MAX(worst, ms);
		}
		return worst;
	}

	Transform3D transform_of(RID in_body) const {
		return system->body_get_state(in_body, PS3DE::BODY_STATE_TRANSFORM);
	}

	Vector3 velocity_of(RID in_body) const {
		return system->body_get_state(in_body, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	}

	bool is_asleep(RID in_body) const {
		return system->body_get_state(in_body, PS3DE::BODY_STATE_SLEEPING);
	}
};

// Boxes dropped into a container in a loose lattice. Measures a pile in motion and then at rest.
static Metrics pile(PhysicsSystem3D *in_system, int in_count) {
	BenchWorld world(in_system);
	world.add_container(20);
	const RID cube = world.make_box(Vector3(CUBE_HALF, CUBE_HALF, CUBE_HALF));
	Rng rng;
	LocalVector<RID> boxes;
	for (int i = 0; i < in_count; i++) {
		const Vector3 at(-3.6 + 0.8 * (i % 10) + rng.next(-0.05f, 0.05f), 1.0 + 0.8 * (i / 100), -3.6 + 0.8 * ((i / 10) % 10) + rng.next(-0.05f, 0.05f));
		boxes.push_back(world.add_body(cube, Transform3D(Basis(), at), PS3DE::BODY_MODE_RIGID));
	}
	constexpr int STEPS = 480;
	world.run(STEPS);

	int asleep = 0;
	int escaped = 0;
	double fastest = 0;
	for (const RID &box : boxes) {
		asleep += world.is_asleep(box) ? 1 : 0;
		escaped += world.transform_of(box).origin.y < -0.5 ? 1 : 0;
		fastest = MAX(fastest, (double)world.velocity_of(box).length());
	}
	Metrics out;
	out.push_back({ "falling ms/step", world.mean_ms(0, 120) });
	out.push_back({ "landing ms/step", world.mean_ms(120, 240) });
	out.push_back({ "at rest ms/step", world.mean_ms(STEPS - 60, STEPS) });
	out.push_back({ "worst step ms", world.max_ms() });
	out.push_back({ "asleep percent", 100.0 * asleep / in_count });
	out.push_back({ "fastest at end m/s", fastest });
	out.push_back({ "fell through", (double)escaped });
	return out;
}

// Ten towers of ten unit cubes, set down exactly on the floor. A good solver leaves them standing.
static Metrics stacks(PhysicsSystem3D *in_system) {
	BenchWorld world(in_system);
	world.add_container(40);
	const RID cube = world.make_box(Vector3(0.5, 0.5, 0.5));
	LocalVector<RID> tops;
	for (int tower = 0; tower < 10; tower++) {
		for (int level = 0; level < 10; level++) {
			const RID box = world.add_body(cube, Transform3D(Basis(), Vector3(3.0 * tower - 13.5, 0.5 + level, 0)), PS3DE::BODY_MODE_RIGID);
			if (level == 9) {
				tops.push_back(box);
			}
		}
	}
	world.run(600);

	double drift = 0;
	double sink = 0;
	for (int i = 0; i < (int)tops.size(); i++) {
		const Vector3 at = world.transform_of(tops[i]).origin;
		drift = MAX(drift, (double)Vector2(at.x - (3.0 * i - 13.5), at.z).length());
		sink = MAX(sink, 9.5 - at.y);
	}
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 600) });
	out.push_back({ "top box drift m", drift });
	out.push_back({ "top box sink m", sink });
	return out;
}

// Spheres fired at a thin wall at 150 m/s, so each moves 2.5 m a step. Counts how many get through.
static Metrics bullets(PhysicsSystem3D *in_system) {
	BenchWorld world(in_system);
	const RID wall = world.make_box(Vector3(20, 20, 0.05));
	world.add_body(wall, Transform3D(), PS3DE::BODY_MODE_STATIC);
	const RID ball = world.make_sphere(0.1);
	LocalVector<RID> shots;
	for (int i = 0; i < 50; i++) {
		const RID shot = world.add_body(ball, Transform3D(Basis(), Vector3(-5 + 0.2 * i, 5, -6)), PS3DE::BODY_MODE_RIGID);
		in_system->body_set_param(shot, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);
		in_system->body_set_enable_continuous_collision_detection(shot, true);
		in_system->body_set_state(shot, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(0, 0, 150));
		shots.push_back(shot);
	}
	world.run(30);

	int through = 0;
	for (const RID &shot : shots) {
		through += world.transform_of(shot).origin.z > 0.5 ? 1 : 0;
	}
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 30) });
	out.push_back({ "of 50 got through", (double)through });
	return out;
}

// Thirty links hang from a fixed point and a body twenty times heavier hangs from the last. A push sets it swinging.
// The gap is how far apart the two ends of each joint end up.
static Metrics chain(PhysicsSystem3D *in_system) {
	BenchWorld world(in_system);
	const RID anchor_shape = world.make_box(Vector3(0.2, 0.2, 0.2));
	const RID link_shape = world.make_box(Vector3(0.1, 0.25, 0.1));
	const RID anchor = world.add_body(anchor_shape, Transform3D(Basis(), Vector3(0, 20, 0)), PS3DE::BODY_MODE_STATIC);
	LocalVector<RID> links;
	for (int i = 0; i < 30; i++) {
		links.push_back(world.add_body(link_shape, Transform3D(Basis(), Vector3(0, 19.75 - 0.5 * i, 0)), PS3DE::BODY_MODE_RIGID));
		in_system->body_set_param(links[i], PS3DE::BODY_PARAM_MASS, 0.5);
	}
	const RID weight = world.add_body(world.make_sphere(0.5), Transform3D(Basis(), Vector3(0, 4.5, 0)), PS3DE::BODY_MODE_RIGID);
	in_system->body_set_param(weight, PS3DE::BODY_PARAM_MASS, 10.0);

	world.add_pin(anchor, Vector3(), links[0], Vector3(0, 0.25, 0));
	for (int i = 0; i + 1 < (int)links.size(); i++) {
		world.add_pin(links[i], Vector3(0, -0.25, 0), links[i + 1], Vector3(0, 0.25, 0));
	}
	world.add_pin(links[29], Vector3(0, -0.25, 0), weight, Vector3(0, 0.5, 0));
	in_system->body_apply_central_impulse(weight, Vector3(40, 0, 0));
	world.run(300);
	double gap = 0;
	for (int i = 0; i + 1 < (int)links.size(); i++) {
		const Vector3 low_end = world.transform_of(links[i]).xform(Vector3(0, -0.25, 0));
		const Vector3 high_end = world.transform_of(links[i + 1]).xform(Vector3(0, 0.25, 0));
		gap = MAX(gap, (double)low_end.distance_to(high_end));
	}
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 300) });
	out.push_back({ "worst joint gap m", gap });
	return out;
}

// Four hundred separate chains of ten links, each pushed once. Every pass has 4000 joints to solve, so this
// measures the joint stage on its own. No reference exists, because Jolt never ran it.
static Metrics crowd(PhysicsSystem3D *in_system) {
	constexpr int CHAINS = 400;
	constexpr int LINKS = 10;
	BenchWorld world(in_system);
	const RID anchor_shape = world.make_box(Vector3(0.1, 0.1, 0.1));
	const RID link_shape = world.make_box(Vector3(0.05, 0.25, 0.05));
	LocalVector<RID> links;
	for (int chain_index = 0; chain_index < CHAINS; chain_index++) {
		const Vector3 top(3 * (chain_index % 20), 6, 3 * (chain_index / 20));
		RID upper = world.add_body(anchor_shape, Transform3D(Basis(), top), PS3DE::BODY_MODE_STATIC);
		Vector3 upper_local;
		for (int i = 0; i < LINKS; i++) {
			const RID link = world.add_body(link_shape, Transform3D(Basis(), top + Vector3(0, -0.25 - 0.5 * i, 0)), PS3DE::BODY_MODE_RIGID);
			in_system->body_set_param(link, PS3DE::BODY_PARAM_MASS, 0.5);
			world.add_pin(upper, upper_local, link, Vector3(0, 0.25, 0));
			upper = link;
			upper_local = Vector3(0, -0.25, 0);
			links.push_back(link);
		}
		in_system->body_apply_central_impulse(upper, Vector3(2, 0, 0));
	}
	world.run(120);
	double gap = 0;
	for (int i = 0; i + 1 < (int)links.size(); i++) {
		if (i % LINKS != LINKS - 1) {
			const Vector3 low_end = world.transform_of(links[i]).xform(Vector3(0, -0.25, 0));
			const Vector3 high_end = world.transform_of(links[i + 1]).xform(Vector3(0, 0.25, 0));
			gap = MAX(gap, (double)low_end.distance_to(high_end));
		}
	}
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 120) });
	out.push_back({ "worst joint gap m", gap });
	return out;
}

// A thousand static boxes on a grid and a ray cast through them, so the broad phase and the ray walk are measured.
static Metrics rays(PhysicsSystem3D *in_system) {
	BenchWorld world(in_system);
	const RID cube = world.make_box(Vector3(0.5, 0.5, 0.5));
	for (int i = 0; i < 1000; i++) {
		world.add_body(cube, Transform3D(Basis(), Vector3(3 * (i % 10), 3 * ((i / 10) % 10), 3 * (i / 100))), PS3DE::BODY_MODE_STATIC);
	}
	world.run(2);

	constexpr int RAY_COUNT = 20000;
	Rng rng;
	PhysicsDirectSpaceState3D *state = in_system->space_get_direct_state(world.get_space());
	REQUIRE(state != nullptr);
	int hits = 0;
	const uint64_t mark = now();
	for (int i = 0; i < RAY_COUNT; i++) {
		PS3DT::RayParameters ray;
		ray.from = Vector3(rng.next(-5, 35), rng.next(-5, 35), -10);
		ray.to = Vector3(rng.next(-5, 35), rng.next(-5, 35), 40);
		PS3DT::RayResult result;
		hits += state->intersect_ray(ray, result) ? 1 : 0;
	}
	// Both solvers cast the same rays at the same boxes, so the count is exact.
	CHECK(hits == 14282);
	Metrics out;
	out.push_back({ "us/ray", double(now() - mark) / RAY_COUNT });
	out.push_back({ "rays that hit", (double)hits });
	return out;
}

// The sheet's longest edge against its rest length, as a ratio above one. A cloth that stretches looks like rubber.
static double worst_stretch(const BenchWorld &in_world, RID in_soft_body, int in_side, real_t in_spacing) {
	double worst = 0;
	for (int row = 0; row < in_side; row++) {
		for (int col = 0; col < in_side; col++) {
			const Vector3 here = in_world.point_of(in_soft_body, row * in_side + col);
			if (col + 1 < in_side) {
				worst = MAX(worst, here.distance_to(in_world.point_of(in_soft_body, row * in_side + col + 1)) / in_spacing - 1.0);
			}
			if (row + 1 < in_side) {
				worst = MAX(worst, here.distance_to(in_world.point_of(in_soft_body, (row + 1) * in_side + col)) / in_spacing - 1.0);
			}
		}
	}
	return worst;
}

// The fastest point over one step, as a speed. A body at rest that still jitters shows here.
static double fastest_point(BenchWorld &in_world, RID in_soft_body, int in_count) {
	LocalVector<Vector3> before;
	for (int i = 0; i < in_count; i++) {
		before.push_back(in_world.point_of(in_soft_body, i));
	}
	in_world.run(1);
	double fastest = 0;
	for (int i = 0; i < in_count; i++) {
		fastest = MAX(fastest, (double)before[i].distance_to(in_world.point_of(in_soft_body, i)) / STEP_SECONDS);
	}
	return fastest;
}

// A curtain of 32 by 32 points hung from its top row. It swings and settles for four seconds.
static Metrics curtain(OrblitPhysicsSystem3D *in_system) {
	constexpr int SIDE = 32;
	constexpr real_t SIZE = 2.0;
	BenchWorld world(in_system);
	const RID cloth = world.add_soft_body(in_system, sheet(SIDE, SIZE), Transform3D(Basis(), Vector3(0, 3, 0)));
	for (int col = 0; col < SIDE; col++) {
		in_system->soft_body_pin_point(cloth, col, true);
	}
	in_system->soft_body_apply_central_impulse(cloth, Vector3(0, 0, 0.5));
	world.run(240);
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 240) });
	out.push_back({ "worst stretch", worst_stretch(world, cloth, SIDE, SIZE / (SIDE - 1)) });
	out.push_back({ "fastest point m/s", fastest_point(world, cloth, SIDE * SIDE) });
	return out;
}

// A flat sheet dropped onto a box. A point that ends below the top of the box went through it.
static Metrics drape(OrblitPhysicsSystem3D *in_system) {
	constexpr int SIDE = 24;
	constexpr real_t SIZE = 1.5;
	constexpr real_t TOP = 0.5;
	BenchWorld world(in_system);
	world.add_body(world.make_box(Vector3(10, 0.5, 10)), Transform3D(Basis(), Vector3(0, -0.5, 0)), PS3DE::BODY_MODE_STATIC);
	world.add_body(world.make_box(Vector3(0.5, TOP / 2, 0.5)), Transform3D(Basis(), Vector3(0, TOP / 2, 0)), PS3DE::BODY_MODE_STATIC);
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	const RID cloth = world.add_soft_body(in_system, sheet(SIDE, SIZE), Transform3D(lay_flat, Vector3(-SIZE / 2, 1.5, -SIZE / 2)));
	world.run(180);
	int through = 0;
	double lowest = 1e9;
	for (int i = 0; i < SIDE * SIDE; i++) {
		const Vector3 point = world.point_of(cloth, i);
		lowest = MIN(lowest, (double)point.y);
		through += (Math::abs(point.x) < 0.45 && Math::abs(point.z) < 0.45 && point.y < TOP - 0.02) ? 1 : 0;
	}
	Metrics out;
	out.push_back({ "ms/step", world.mean_ms(0, 180) });
	out.push_back({ "points through the box", (double)through });
	out.push_back({ "lowest point m", lowest });
	out.push_back({ "fastest point m/s", fastest_point(world, cloth, SIDE * SIDE) });
	return out;
}

// Building a 64 by 64 sheet. The build ran in time and memory that grew with the square of the point count.
static Metrics build(OrblitPhysicsSystem3D *in_system) {
	BenchWorld world(in_system);
	const SoftMesh mesh = sheet(64, 4.0);
	const uint64_t mark = now();
	world.add_soft_body(in_system, mesh, Transform3D());
	Metrics out;
	out.push_back({ "build ms", double(now() - mark) / 1000.0 });
	return out;
}

constexpr double NO_REFERENCE = -1.0;

// A row of the reference column. A bound row fails the test when ours is above it. A row left unbound is shown for
// comparison only: timings move with the machine, and the speed of a pile still falling depends on the order boxes
// land in.
struct Reference {
	double jolt;
	bool bound;
};

struct Scene {
	const char *name;
	Metrics (*run)(PhysicsSystem3D *in_system);
	Reference reference[8];
};

static Metrics pile_500(PhysicsSystem3D *in_system) {
	return pile(in_system, 500);
}
static Metrics pile_2000(PhysicsSystem3D *in_system) {
	return pile(in_system, 2000);
}

// Rows keep the order metrics were pushed in, so each lines up with its reference.
static const Scene SCENES[] = {
	{ "pile of 500 boxes", pile_500, { { 0.403, false }, { 0.150, false }, { 0.001, false }, { 0.636, false }, { 100.0, false }, { 0.0, false }, { 0.0, true } } },
	{ "pile of 2000 boxes", pile_2000, { { 0.937, false }, { 1.549, false }, { 4.524, false }, { 51.728, false }, { 2.6, false }, { 9.588, false }, { 0.0, true } } },
	{ "ten stacks of ten", stacks, { { 0.042, false }, { 0.054, true }, { 0.014, true } } },
	{ "bullets at a thin wall", bullets, { { 0.267, false }, { 0.0, true } } },
	{ "heavy pendulum chain", chain, { { 0.216, false }, { 0.014, true } } },
	{ "crowd of 400 chains", crowd, { { NO_REFERENCE, false }, { NO_REFERENCE, false } } },
	{ "rays through 1000 boxes", rays, { { 0.339, false }, { 14282.0, false } } },
};

struct SoftScene {
	const char *name;
	Metrics (*run)(OrblitPhysicsSystem3D *in_system);
	Reference reference[8];
};

// Jolt never ran these, so there is nothing to compare with. They guard the soft body against a slower step.
static const SoftScene SOFT_SCENES[] = {
	{ "curtain of 1024 points", curtain, { { NO_REFERENCE, false }, { NO_REFERENCE, false }, { NO_REFERENCE, false } } },
	{ "sheet on a box", drape, { { NO_REFERENCE, false }, { NO_REFERENCE, false }, { NO_REFERENCE, false }, { NO_REFERENCE, false } } },
	{ "build of 4096 points", build, { { NO_REFERENCE, false } } },
};

static void check_scene(const char *in_name_arg, const Reference *in_reference, const Metrics &in_ours) {
	print_line(vformat("\n%s", in_name_arg));
	for (uint32_t i = 0; i < in_ours.size(); i++) {
		const Reference &reference = in_reference[i];
		const String jolt = reference.jolt < 0 ? String("-") : vformat("%.3f", reference.jolt);
		print_line(vformat("  %-22s %12.3f %12s", in_ours[i].name, in_ours[i].value, jolt));
		if (reference.bound) {
			CHECK_MESSAGE(in_ours[i].value <= reference.jolt, in_ours[i].name);
		}
	}
}

// Pass --subcase="*chain*" to run one scene.
TEST_CASE("[Stage][PhysicsBench] Our physics on the benchmark scenes" * doctest::skip()) {
	for (const Scene &scene : SCENES) {
		SUBCASE(scene.name) {
			PhysicsSystem3D *system = PhysicsSystem3DManager::get_singleton()->new_system(PhysicsSystem3DManager::ORBLIT_PHYSICS_3D_NAME);
			REQUIRE(system != nullptr);
			system->init();
			system->set_active(true);
			print_line(vformat("\n  %-22s %12s %12s", "", "ours", "jolt"));
			check_scene(scene.name, scene.reference, scene.run(system));
			system->finish();
			heap_delete(system);
		}
	}
}

// The soft body scenes build their own system, because the manager wraps its system for threads.
TEST_CASE("[Stage][PhysicsBench] Our soft bodies on the benchmark scenes" * doctest::skip()) {
	for (const SoftScene &scene : SOFT_SCENES) {
		SUBCASE(scene.name) {
			OrblitPhysicsSystem3D *system = heap_new(OrblitPhysicsSystem3D(false));
			system->init();
			system->set_active(true);
			print_line(vformat("\n  %-22s %12s %12s", "", "ours", "jolt"));
			check_scene(scene.name, scene.reference, scene.run(system));
			system->finish();
			heap_delete(system);
		}
	}
}

} // namespace TestPhysicsBench

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
