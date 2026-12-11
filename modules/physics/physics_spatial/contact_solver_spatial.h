/**************************************************************************/
/*  contact_solver_spatial.h                                                   */

#pragma once

#include "crew_spatial.h"

#include "core/containers/local_vector.h"
#include "core/math/vector3.h"

#include <atomic>

class OrblitBody3D;
class OrblitBodyPair3D;

// Solves every body pair and joint of the step.
//
// Pairs that share no dynamic body get the same colour. Four pairs of one colour make a block, one pair to a lane,
// and the solve runs the four in vector registers at once. A large step also runs a colour on all threads at once.
// The colors depend only on the order the pairs come in, so the result is the same on any thread count.
//
// The step is soft, as in box3d. It splits into substeps, and each one pushes the bodies apart with a damped
// spring, moves them, then relaxes the push out of their velocity. The spring stays stable at any step size, and
// only the move keeps what the push did, so a stack sits still.
//
// Joints solve at the start of every pass, before the pairs, and soften the same way. A joint takes a level one past
// the highest level of any earlier joint on its bodies, so joints of one level share no body and solve at once on all
// threads, and joints that share a body still solve in the order they came in.
//
// The solve works in float in every build. Only positions need double precision.
class OrblitContactSolver3D final {
public:
	// One direction the solver pushes along, and what a unit of impulse along it does to the two bodies. The
	// iterations then need only dot products.
	struct Row {
		Vector3 direction;
		Vector3 arm_A, arm_B; // Offset from the center of mass crossed with the direction.
		Vector3 spin_A, spin_B; // Angular velocity change per unit of impulse. Zero for a body the pair must not push.
		real_t mass = 0.0; // Impulse that changes the speed along the direction by one.
	};

	struct Point {
		Row normal;
		real_t lever = 0.0; // Distance from the friction center. It sets the point's share of the twist limit.
		real_t separation = 0.0; // Negative while the bodies overlap.
		real_t bounce = 0.0; // Restitution times the speed the bodies met at. Zero or negative.
		real_t acc_normal = 0.0;
	};

	// A pair grips once, at the center of its points, as box3d does. Friction at each point lets the points pull
	// against each other across the slide, and how hard they pull depends on the heading.
	struct Friction {
		Row tangents[2];
		Row twist; // Turns the bodies about the normal. Its direction is zero.
		real_t mass[3] = {}; // The two tangents' coupled mass: xx, xy and yy.
		real_t acc[2] = {};
		real_t acc_twist = 0.0;
	};

	enum {
		MAX_POINTS = 4,
	};

	struct Pair {
		// Zero for a body the pair must not push, so the solve needs no branch for it.
		real_t inv_mass_A = 0.0, inv_mass_B = 0.0;
		real_t friction = 0.0;
		float push_scale = 1.0f; // Times the rate the pair closes an overlap at.
		uint32_t slot_A = 0, slot_B = 0;
		uint32_t point_count = 0;
		Friction central;
		Point points[MAX_POINTS];
	};

	enum {
		LANES = 4,
	};
	static constexpr uint32_t NO_SLOT = UINT32_MAX;

	// Padded to four floats a vector, so one load takes a whole vector.
	struct Motion {
		float linear[4] = {};
		float angular[4] = {};
	};

	// What the solve knows of one body: its velocity, and how far the substeps have moved and turned it.
	struct Slot {
		Motion velocity;
		Motion moved;
	};

	// The block layout. Lane l of every field belongs to the pair in lane l.
	struct WideVector {
		float x[LANES], y[LANES], z[LANES];
	};

	struct WideRow {
		WideVector direction, arm_A, arm_B, spin_A, spin_B;
		float mass[LANES];
	};

	struct WidePoint {
		WideRow normal;
		float lever[LANES], separation[LANES], bounce[LANES], acc_normal[LANES];
	};

	// Each lane's own spring. A pair that holds up a load gets a stiffer one.
	struct WideSoftness {
		float bias_rate[LANES], mass_scale[LANES], impulse_scale[LANES];
	};

	struct WideFriction {
		WideRow tangents[2], twist;
		float mass[3][LANES];
		float acc[2][LANES], acc_twist[LANES];
	};

	struct Block {
		// NO_SLOT in a lane that holds no pair.
		uint32_t slot_A[LANES], slot_B[LANES];
		float inv_mass_A[LANES], inv_mass_B[LANES], friction[LANES];
		// One in the lane whose push is the last to touch that body in a pass. That lane moves the body.
		float move_A[LANES], move_B[LANES];
		uint32_t point_count; // The most points any lane has. A lane's missing points are zero.
		WideSoftness softness;
		WideFriction central;
		WidePoint points[MAX_POINTS];
	};

	// How stiff and how damped the springs are, from the project settings.
	struct Springs {
		float contact_hertz = 0.0f;
		float contact_damping_ratio = 0.0f;
		float push_speed = 0.0f; // The fastest the contact spring pushes two overlapping bodies apart.
		float joint_hertz = 0.0f;
		float joint_damping_ratio = 0.0f;
	};

	// A spring of a given frequency and damping ratio, worked into the substep so it stays stable at any length.
	struct Softness {
		float bias_rate = 0.0f; // Times the separation, the speed that closes it. The mass scale is folded in.
		float mass_scale = 1.0f;
		float impulse_scale = 0.0f; // Times the impulse the pair holds, the part the spring gives back.

		Softness() = default;
		Softness(float in_hertz, float in_damping_ratio, float in_length_arg, uint32_t in_substeps);
	};

	struct Substep {
		float length = 0.0f;
		float inv_length = 0.0f;
		uint32_t count = 1; // Substeps in the step.
		float hertz = 0.0f; // The spring between two bodies the pair pushes, before any load stiffens it.
		float damping_ratio = 0.0f;
		float push_speed = 0.0f;
		Softness dynamic;
		// Against a body the pair does not push. Stiffer, so a pile does not sink into the floor.
		Softness fixed;
		Softness joint;
	};

	// What a joint sees of its two bodies while the step solves.
	struct JointBodies {
		Vector3 linear[2], angular[2];
		// How far the substeps have moved and turned each body.
		Vector3 moved[2], turned[2];
	};

	// One substep as a joint solves it.
	struct JointStep {
		real_t length = 0.0;
		real_t inv_length = 0.0;
		real_t delta = 0.0; // The whole step. A joint holds the whole step's impulse.
		uint32_t count = 1;
		// The joint spring in a push pass. Rigid in a relax pass, so the speed the push added leaves again.
		Softness softness;
	};

	// What the solve needs of a joint.
	class Joint {
	public:
		virtual void warm_start(JointBodies &out_bodies) = 0;
		virtual void solve_substep(JointBodies &out_bodies, const JointStep &in_step_arg) = 0;

	protected:
		// Protected, so the solve can never delete a joint it only borrows. Copy and move stay implicit.
		~Joint() = default;
	};

private:
	enum {
		MAX_COLOURS = 64,
		// The tail colour. A pair that finds no free colour runs there, one pair to a block.
		TAIL = MAX_COLOURS,
		CHUNK_BLOCKS = 8,
		// Below this many pairs the step solves on one thread.
		MIN_PARALLEL_PAIRS = 512,
		// Past this many pairs per thread in the widest colour, the hand-offs cost more than they save.
		PAIRS_PER_THREAD = 128,
		// The same two limits for the joints of the widest level. A joint costs more than a pair.
		JOINTS_PER_THREAD = 32,
		JOINT_CHUNK = 16,
		MOVER_CHUNK = 64,
		SPINS_BEFORE_YIELD = 20000,
		// The first pass over the blocks warm starts them. Each substep then takes a push pass and a relax pass. A
		// bounce pass ends the step when a pair bounces.
		WARM_PASS = 0,
		// Iterations per substep. box3d runs one, and four substeps hold a stack better than sixteen iterations.
		ITERATIONS_PER_SUBSTEP = 4,
	};
	static constexpr uint32_t NO_SOURCE = UINT32_MAX;
	// Marks a dynamic body in the last lane list that only joints touch. The joint stage moves it.
	static constexpr uint32_t JOINT_ONLY = UINT32_MAX;

	struct JointSlots {
		Joint *joint = nullptr;
		uint32_t slot_A = 0, slot_B = 0;
		// Priority, then the order the joints came in. A joint of higher priority solves later, so it has the last word.
		uint64_t order = 0;
		uint32_t level = 0;
		bool operator<(const JointSlots &in_other) const { return order < in_other.order; }
	};

	// What a chunk of a pass runs. A pass lists its parts in the order they must finish.
	enum class Part : uint8_t {
		JOINTS, // A range of the joint order, solved forward.
		JOINTS_BACK, // The same range, solved backward. Push passes only.
		MOVERS, // A range of the joint movers. Push passes only.
		BLOCKS, // A range of the pair blocks.
	};

	struct Chunk {
		uint32_t begin = 0;
		uint32_t end = 0;
		// Index of the first chunk of this chunk's colour or level. It waits for every chunk before it.
		uint32_t colour_first = 0;
		Part part = Part::BLOCKS;
	};

	// Dynamic bodies sit at their island node. A body that never moves gets a slot per pair after them.
	LocalVector<Slot> slots;
	LocalVector<OrblitBody3D *> dynamic_bodies;
	LocalVector<uint64_t> colour_masks;
	// One past the last lane that touches each dynamic body, zero for a body no pair or joint touches.
	LocalVector<uint32_t> last_lane;

	LocalVector<JointSlots> joints;
	// The joints by level, and in the order they came in within a level. Level n ends at level_ends[n].
	LocalVector<uint32_t> joint_order;
	LocalVector<uint32_t> level_ends;
	// Per dynamic body, the level the next joint on it takes.
	LocalVector<uint32_t> body_levels;
	uint32_t widest_level = 0;
	// The slots no pair moves. The joint stage moves them after a push.
	LocalVector<uint32_t> joint_movers;

	LocalVector<OrblitBodyPair3D *> sources;
	LocalVector<uint32_t> source_slots; // The two slots of each source pair.
	// The colour of each source pair.
	LocalVector<uint32_t> colour_of;
	uint32_t colour_count[MAX_COLOURS + 1] = {};
	// The source pair in each lane of each block, NO_SOURCE in an empty lane.
	LocalVector<uint32_t> lane_sources;
	LocalVector<Block> blocks;

	LocalVector<Chunk> chunks;
	uint32_t widest_colour = 0;
	Substep substep;
	uint32_t pass_count = 0;
	uint32_t bounce_pass = 0;
	std::atomic<bool> bouncing{ false };
	std::atomic<uint32_t> done_chunks{ 0 };

	[[nodiscard]] uint32_t _add_slot(OrblitBody3D *in_body);
	void _assign_colour(uint32_t in_slot_A, uint32_t in_slot_B);
	void _order_by_colour();
	void _place_in_blocks();
	[[nodiscard]] uint32_t _blocks_of(uint32_t in_colour) const;
	void _find_joint_movers();
	void _level_joints();
	void _order_by_level();
	void _plan_chunks();
	void _plan_joint_chunks();
	void _plan_level_chunks(Part in_part);
	[[nodiscard]] bool _is_push(uint32_t in_pass) const;
	[[nodiscard]] JointStep _joint_step(bool in_push) const;
	void _solve_joints(uint32_t in_begin, uint32_t in_end_arg, uint32_t in_pass, bool in_backward);
	void _move_joint_bodies(uint32_t in_begin, uint32_t in_end_arg);
	void _run_joints(uint32_t in_pass);
	void _plan_passes(real_t in_delta_arg, int in_iterations, const Springs &in_springs);
	void _run_pass(uint32_t in_begin, uint32_t in_end_arg, uint32_t in_pass);
	void _wait_for(uint32_t in_done) const;
	void _run_chunk(uint32_t in_index);
	void _copy_in(uint32_t in_index);
	void _copy_out(uint32_t in_index);

public:
	// Starts a step. The bodies are the step's dynamic bodies by island node, null for a soft body.
	void begin(const LocalVector<OrblitBody3D *> &in_bodies);
	// Takes a pair whose pre-solve has run. The solve warm starts it.
	void add(OrblitBodyPair3D *in_pair);
	// Takes a joint whose setup has run, with its two bodies. The solve warm starts it.
	void add_joint(Joint *in_joint, OrblitBody3D *in_body_A, OrblitBody3D *in_body_B, int in_priority);
	// Solves the pairs and joints, then hands the velocities back to the bodies and the impulses back to the pairs.
	void solve(real_t in_delta_arg, int in_iterations, const Springs &in_springs, OrblitCrew3D &in_crew);
};
