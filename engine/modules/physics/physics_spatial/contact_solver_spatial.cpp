/**************************************************************************/
/*  contact_solver_spatial.cpp                                                 */

#include "contact_solver_spatial.h"

#include "body_pair_spatial.h"

#if defined(__aarch64__) || defined(_M_ARM64)
#define ORBLIT_LANES_NEON
#include <arm_neon.h>
#elif defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define ORBLIT_LANES_SSE
#include <emmintrin.h>
#endif

namespace {

using Solver = OrblitContactSolver3D;
constexpr uint32_t LANES = Solver::LANES;

// The contact spring, as box3d sets it. A stack sinks by its load over mass times (2 pi hertz) squared. A stiffer
// spring on every pair keeps a column of small boxes shaking, so a settled pile never sleeps. Only a pair that holds up
// a load stiffens. The cap keeps a short substep from making the spring stiffer than it can hold.
constexpr float CONTACT_HERTZ_PER_SUBSTEP_RATE = 0.125f;
// A loaded pair stiffens until its load sinks it no deeper than this, so a tall stack keeps its height. The pairs of a
// settled pile hold too little to reach it, so they keep the soft spring and sleep. The range that does both is narrow.
// At 1.2 mm part of a settled pile stays awake, and at 1.6 mm a tower of ten sinks 14 mm.
constexpr float CONTACT_SINK = 0.0014f;
// The fixed spring, and the stiffest a loaded pair gets, as a multiple of the contact hertz. Any stiffer topples a
// tower of unit cubes.
constexpr float FIXED_HERTZ_SCALE = 2.0f;
// Blocks copied in or out per task.
constexpr uint32_t COPY_BLOCKS = 16;
// The joint spring, as box3d sets it. Joints hold far less load than a pile, so they take a stiffer one.
constexpr float JOINT_HERTZ_PER_SUBSTEP_RATE = 0.25f;

#if defined(ORBLIT_LANES_NEON)

using Lanes = float32x4_t;
using Mask = uint32x4_t;

_FORCE_INLINE_ Lanes _load(const float *p_lanes) {
	return vld1q_f32(p_lanes);
}
_FORCE_INLINE_ void _store(float *r_lanes, Lanes p_value) {
	vst1q_f32(r_lanes, p_value);
}
_FORCE_INLINE_ Lanes _splat(float p_value) {
	return vdupq_n_f32(p_value);
}
_FORCE_INLINE_ Lanes _add(Lanes p_a, Lanes p_b) {
	return vaddq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _sub(Lanes p_a, Lanes p_b) {
	return vsubq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _mul(Lanes p_a, Lanes p_b) {
	return vmulq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _div(Lanes p_a, Lanes p_b) {
	return vdivq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _mul_add(Lanes p_a, Lanes p_b, Lanes p_c) {
	return vfmaq_f32(p_a, p_b, p_c);
}
_FORCE_INLINE_ Lanes _mul_sub(Lanes p_a, Lanes p_b, Lanes p_c) {
	return vfmsq_f32(p_a, p_b, p_c);
}
_FORCE_INLINE_ Lanes _min(Lanes p_a, Lanes p_b) {
	return vminq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _max(Lanes p_a, Lanes p_b) {
	return vmaxq_f32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _sqrt(Lanes p_a) {
	return vsqrtq_f32(p_a);
}
_FORCE_INLINE_ Mask _greater(Lanes p_a, Lanes p_b) {
	return vcgtq_f32(p_a, p_b);
}
_FORCE_INLINE_ Mask _both(Mask p_a, Mask p_b) {
	return vandq_u32(p_a, p_b);
}
_FORCE_INLINE_ Lanes _select(Mask p_mask, Lanes p_a, Lanes p_b) {
	return vbslq_f32(p_mask, p_a, p_b);
}

_FORCE_INLINE_ void _transpose(Lanes &r_0, Lanes &r_1, Lanes &r_2, Lanes &r_3) {
	const Lanes t_0 = vzip1q_f32(r_0, r_2);
	const Lanes t_1 = vzip1q_f32(r_1, r_3);
	const Lanes t_2 = vzip2q_f32(r_0, r_2);
	const Lanes t_3 = vzip2q_f32(r_1, r_3);
	r_0 = vzip1q_f32(t_0, t_1);
	r_1 = vzip2q_f32(t_0, t_1);
	r_2 = vzip1q_f32(t_2, t_3);
	r_3 = vzip2q_f32(t_2, t_3);
}

#elif defined(ORBLIT_LANES_SSE)

using Lanes = __m128;
using Mask = __m128;

_FORCE_INLINE_ Lanes _load(const float *p_lanes) {
	return _mm_loadu_ps(p_lanes);
}
_FORCE_INLINE_ void _store(float *r_lanes, Lanes p_value) {
	_mm_storeu_ps(r_lanes, p_value);
}
_FORCE_INLINE_ Lanes _splat(float p_value) {
	return _mm_set1_ps(p_value);
}
_FORCE_INLINE_ Lanes _add(Lanes p_a, Lanes p_b) {
	return _mm_add_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _sub(Lanes p_a, Lanes p_b) {
	return _mm_sub_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _mul(Lanes p_a, Lanes p_b) {
	return _mm_mul_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _div(Lanes p_a, Lanes p_b) {
	return _mm_div_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _mul_add(Lanes p_a, Lanes p_b, Lanes p_c) {
	return _mm_add_ps(p_a, _mm_mul_ps(p_b, p_c));
}
_FORCE_INLINE_ Lanes _mul_sub(Lanes p_a, Lanes p_b, Lanes p_c) {
	return _mm_sub_ps(p_a, _mm_mul_ps(p_b, p_c));
}
_FORCE_INLINE_ Lanes _min(Lanes p_a, Lanes p_b) {
	return _mm_min_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _max(Lanes p_a, Lanes p_b) {
	return _mm_max_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _sqrt(Lanes p_a) {
	return _mm_sqrt_ps(p_a);
}
_FORCE_INLINE_ Mask _greater(Lanes p_a, Lanes p_b) {
	return _mm_cmpgt_ps(p_a, p_b);
}
_FORCE_INLINE_ Mask _both(Mask p_a, Mask p_b) {
	return _mm_and_ps(p_a, p_b);
}
_FORCE_INLINE_ Lanes _select(Mask p_mask, Lanes p_a, Lanes p_b) {
	return _mm_or_ps(_mm_and_ps(p_mask, p_a), _mm_andnot_ps(p_mask, p_b));
}

_FORCE_INLINE_ void _transpose(Lanes &r_0, Lanes &r_1, Lanes &r_2, Lanes &r_3) {
	_MM_TRANSPOSE4_PS(r_0, r_1, r_2, r_3);
}

#else

// shortcut: with no vector unit each op loops over the lanes. Add the platform's intrinsics if it needs the speed.
struct Lanes {
	float v[LANES];
};

struct Mask {
	bool v[LANES];
};

template <typename Op>
_FORCE_INLINE_ Lanes _each(const Lanes &p_a, const Lanes &p_b, Op p_op) {
	Lanes result;
	for (uint32_t lane = 0; lane < LANES; lane++) {
		result.v[lane] = p_op(p_a.v[lane], p_b.v[lane]);
	}
	return result;
}

template <typename Op>
_FORCE_INLINE_ Mask _each_mask(const Mask &p_a, const Mask &p_b, Op p_op) {
	Mask result;
	for (uint32_t lane = 0; lane < LANES; lane++) {
		result.v[lane] = p_op(p_a.v[lane], p_b.v[lane]);
	}
	return result;
}

_FORCE_INLINE_ Lanes _load(const float *p_lanes) {
	return { { p_lanes[0], p_lanes[1], p_lanes[2], p_lanes[3] } };
}
_FORCE_INLINE_ void _store(float *r_lanes, const Lanes &p_value) {
	for (uint32_t lane = 0; lane < LANES; lane++) {
		r_lanes[lane] = p_value.v[lane];
	}
}
_FORCE_INLINE_ Lanes _splat(float p_value) {
	return { { p_value, p_value, p_value, p_value } };
}
_FORCE_INLINE_ Lanes _add(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return a + b; });
}
_FORCE_INLINE_ Lanes _sub(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return a - b; });
}
_FORCE_INLINE_ Lanes _mul(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return a * b; });
}
_FORCE_INLINE_ Lanes _div(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return a / b; });
}
_FORCE_INLINE_ Lanes _mul_add(const Lanes &p_a, const Lanes &p_b, const Lanes &p_c) {
	return _add(p_a, _mul(p_b, p_c));
}
_FORCE_INLINE_ Lanes _mul_sub(const Lanes &p_a, const Lanes &p_b, const Lanes &p_c) {
	return _sub(p_a, _mul(p_b, p_c));
}
_FORCE_INLINE_ Lanes _min(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return MIN(a, b); });
}
_FORCE_INLINE_ Lanes _max(const Lanes &p_a, const Lanes &p_b) {
	return _each(p_a, p_b, [](float a, float b) { return MAX(a, b); });
}
_FORCE_INLINE_ Lanes _sqrt(const Lanes &p_a) {
	return _each(p_a, p_a, [](float a, float) { return Math::sqrt(a); });
}

_FORCE_INLINE_ Mask _greater(const Lanes &p_a, const Lanes &p_b) {
	Mask result;
	for (uint32_t lane = 0; lane < LANES; lane++) {
		result.v[lane] = p_a.v[lane] > p_b.v[lane];
	}
	return result;
}

_FORCE_INLINE_ Mask _both(const Mask &p_a, const Mask &p_b) {
	return _each_mask(p_a, p_b, [](bool a, bool b) { return a && b; });
}

_FORCE_INLINE_ Lanes _select(const Mask &p_mask, const Lanes &p_a, const Lanes &p_b) {
	Lanes result;
	for (uint32_t lane = 0; lane < LANES; lane++) {
		result.v[lane] = p_mask.v[lane] ? p_a.v[lane] : p_b.v[lane];
	}
	return result;
}

_FORCE_INLINE_ void _transpose(Lanes &r_0, Lanes &r_1, Lanes &r_2, Lanes &r_3) {
	Lanes *rows[LANES] = { &r_0, &r_1, &r_2, &r_3 };
	for (uint32_t row = 0; row < LANES; row++) {
		for (uint32_t column = row + 1; column < LANES; column++) {
			SWAP(rows[row]->v[column], rows[column]->v[row]);
		}
	}
}

#endif

struct Wide3 {
	Lanes x, y, z;
};

_FORCE_INLINE_ Wide3 _load3(const Solver::WideVector &p_vector) {
	return { _load(p_vector.x), _load(p_vector.y), _load(p_vector.z) };
}

_FORCE_INLINE_ Lanes _dot(const Wide3 &p_a, const Wide3 &p_b) {
	return _mul_add(_mul_add(_mul(p_a.x, p_b.x), p_a.y, p_b.y), p_a.z, p_b.z);
}

_FORCE_INLINE_ Wide3 _sub3(const Wide3 &p_a, const Wide3 &p_b) {
	return { _sub(p_a.x, p_b.x), _sub(p_a.y, p_b.y), _sub(p_a.z, p_b.z) };
}

// p_a + p_b * p_scale.
_FORCE_INLINE_ Wide3 _mul_add3(const Wide3 &p_a, const Wide3 &p_b, Lanes p_scale) {
	return { _mul_add(p_a.x, p_b.x, p_scale), _mul_add(p_a.y, p_b.y, p_scale), _mul_add(p_a.z, p_b.z, p_scale) };
}

// p_a - p_b * p_scale.
_FORCE_INLINE_ Wide3 _mul_sub3(const Wide3 &p_a, const Wide3 &p_b, Lanes p_scale) {
	return { _mul_sub(p_a.x, p_b.x, p_scale), _mul_sub(p_a.y, p_b.y, p_scale), _mul_sub(p_a.z, p_b.z, p_scale) };
}

struct WideMotion {
	Wide3 linear, angular;
};

struct WideBody {
	WideMotion velocity, moved;
};

struct LoadedRow {
	Wide3 direction, arm_A, arm_B, spin_A, spin_B;
	Lanes mass;
};

_FORCE_INLINE_ LoadedRow _load_row(const Solver::WideRow &p_row) {
	return { _load3(p_row.direction), _load3(p_row.arm_A), _load3(p_row.arm_B), _load3(p_row.spin_A), _load3(p_row.spin_B), _load(p_row.mass) };
}

// The speed of B against A along the row. Given how far the bodies moved, it is how far the gap along the row
// changed, to first order in the turn.
_FORCE_INLINE_ Lanes _speed(const LoadedRow &p_row, const WideMotion &p_a, const WideMotion &p_b) {
	return _sub(_add(_dot(_sub3(p_b.linear, p_a.linear), p_row.direction), _dot(p_b.angular, p_row.arm_B)), _dot(p_a.angular, p_row.arm_A));
}

const Solver::Motion STILL;
const Solver::Point EMPTY_POINT;

using Part = Solver::Motion Solver::Slot::*;

// Each lane's vector loads as a row, and the transpose turns the rows into lanes.
_FORCE_INLINE_ Wide3 _gather3(const float *p_0, const float *p_1, const float *p_2, const float *p_3) {
	Lanes x = _load(p_0);
	Lanes y = _load(p_1);
	Lanes z = _load(p_2);
	Lanes w = _load(p_3);
	_transpose(x, y, z, w);
	return { x, y, z };
}

// Null slots are empty lanes, which read as still and are never written.
_FORCE_INLINE_ WideMotion _gather(Solver::Slot *const p_slots[LANES], Part p_part) {
	const Solver::Motion *m[LANES];
	for (uint32_t lane = 0; lane < LANES; lane++) {
		m[lane] = p_slots[lane] ? &(p_slots[lane]->*p_part) : &STILL;
	}
	return { _gather3(m[0]->linear, m[1]->linear, m[2]->linear, m[3]->linear), _gather3(m[0]->angular, m[1]->angular, m[2]->angular, m[3]->angular) };
}

_FORCE_INLINE_ void _scatter3(const Wide3 &p_vector, float *const r_slots[LANES]) {
	Lanes rows[LANES] = { p_vector.x, p_vector.y, p_vector.z, _splat(0.0f) };
	_transpose(rows[0], rows[1], rows[2], rows[3]);
	for (uint32_t lane = 0; lane < LANES; lane++) {
		if (r_slots[lane]) {
			_store(r_slots[lane], rows[lane]);
		}
	}
}

_FORCE_INLINE_ void _scatter(const WideMotion &p_motion, Solver::Slot *const r_slots[LANES], Part p_part) {
	float *linear[LANES], *angular[LANES];
	for (uint32_t lane = 0; lane < LANES; lane++) {
		Solver::Motion *motion = r_slots[lane] ? &(r_slots[lane]->*p_part) : nullptr;
		linear[lane] = motion ? motion->linear : nullptr;
		angular[lane] = motion ? motion->angular : nullptr;
	}
	_scatter3(p_motion.linear, linear);
	_scatter3(p_motion.angular, angular);
}

struct LoadedSoftness {
	Lanes bias_rate, mass_scale, impulse_scale;
	// Below zero, the fastest the spring pushes overlapping bodies apart. A deep overlap then never throws them.
	Lanes lowest_bias;
};

_FORCE_INLINE_ LoadedSoftness _load_softness(const Solver::WideSoftness &p_softness, float p_push_speed) {
	return { _load(p_softness.bias_rate), _load(p_softness.mass_scale), _load(p_softness.impulse_scale), _splat(-p_push_speed) };
}

// One block's solve. The two bodies of every lane stay in registers for the whole block.
struct BlockSolve final {
	Lanes inv_mass_A, inv_mass_B;
	WideBody a, b;

	_FORCE_INLINE_ void push(const LoadedRow &p_row, Lanes p_impulse) {
		a.velocity.linear = _mul_sub3(a.velocity.linear, p_row.direction, _mul(inv_mass_A, p_impulse));
		a.velocity.angular = _mul_sub3(a.velocity.angular, p_row.spin_A, p_impulse);
		b.velocity.linear = _mul_add3(b.velocity.linear, p_row.direction, _mul(inv_mass_B, p_impulse));
		b.velocity.angular = _mul_add3(b.velocity.angular, p_row.spin_B, p_impulse);
	}

	// The gap at a point now, from the gap at the start of the step and how far the bodies have moved since.
	_FORCE_INLINE_ Lanes separation(const Solver::WidePoint &p_point, const LoadedRow &p_normal) const {
		return _add(_load(p_point.separation), _speed(p_normal, a.moved, b.moved));
	}

	// Drives the speed along the normal up to the target, holding the impulse at zero or more.
	_FORCE_INLINE_ void solve_normal(Solver::WidePoint &r_point, const LoadedRow &p_normal, Lanes p_target) {
		const Lanes old = _load(r_point.acc_normal);
		const Lanes acc = _max(_mul_sub(old, _add(_speed(p_normal, a.velocity, b.velocity), p_target), p_normal.mass), _splat(0.0f));
		_store(r_point.acc_normal, acc);
		push(p_normal, _sub(acc, old));
	}

	// An open gap lets the bodies close it within the substep. An overlap gets the spring, which also gives back a
	// share of the impulse the pair holds.
	_FORCE_INLINE_ void push_apart(Solver::WidePoint &r_point, const LoadedRow &p_normal, const LoadedSoftness &p_soft, Lanes p_inv_length) {
		const Lanes zero = _splat(0.0f);
		const Lanes s = separation(r_point, p_normal);
		const Mask open = _greater(s, zero);
		const Lanes bias = _select(open, _mul(s, p_inv_length), _max(_mul(p_soft.bias_rate, s), p_soft.lowest_bias));
		const Lanes mass_scale = _select(open, _splat(1.0f), p_soft.mass_scale);
		const Lanes impulse_scale = _select(open, zero, p_soft.impulse_scale);

		const Lanes old = _load(r_point.acc_normal);
		const Lanes wanted = _mul_add(_mul(p_normal.mass, _mul_add(bias, mass_scale, _speed(p_normal, a.velocity, b.velocity))), impulse_scale, old);
		const Lanes acc = _max(_sub(old, wanted), zero);
		_store(r_point.acc_normal, acc);
		push(p_normal, _sub(acc, old));
	}

	// The spin about the normal, held by each point's friction at its distance from the center.
	_FORCE_INLINE_ void solve_twist(Solver::WideFriction &r_central, Lanes p_limit) {
		const LoadedRow row = _load_row(r_central.twist);
		const Lanes old = _load(r_central.acc_twist);
		const Lanes acc = _min(_max(_mul_sub(old, _speed(row, a.velocity, b.velocity), row.mass), _sub(_splat(0.0f), p_limit)), p_limit);
		_store(r_central.acc_twist, acc);
		push(row, _sub(acc, old));
	}

	// Both tangents solve at once through their coupled mass. The result is then scaled back into the circle the
	// total normal impulse sets, so friction is the same in every direction.
	_FORCE_INLINE_ void solve_friction(Solver::WideFriction &r_central, Lanes p_limit) {
		const LoadedRow row_0 = _load_row(r_central.tangents[0]);
		const LoadedRow row_1 = _load_row(r_central.tangents[1]);
		const Lanes speed_0 = _speed(row_0, a.velocity, b.velocity);
		const Lanes speed_1 = _speed(row_1, a.velocity, b.velocity);
		const Lanes mass_xy = _load(r_central.mass[1]);
		const Lanes old_0 = _load(r_central.acc[0]);
		const Lanes old_1 = _load(r_central.acc[1]);
		Lanes acc_0 = _mul_sub(_mul_sub(old_0, _load(r_central.mass[0]), speed_0), mass_xy, speed_1);
		Lanes acc_1 = _mul_sub(_mul_sub(old_1, mass_xy, speed_0), _load(r_central.mass[2]), speed_1);

		const Lanes length_sq = _mul_add(_mul(acc_0, acc_0), acc_1, acc_1);
		// A lane with no friction may divide by zero here. The select throws that lane's result away.
		const Lanes scale = _select(_greater(length_sq, _mul(p_limit, p_limit)), _div(p_limit, _sqrt(length_sq)), _splat(1.0f));
		acc_0 = _mul(acc_0, scale);
		acc_1 = _mul(acc_1, scale);
		_store(r_central.acc[0], acc_0);
		_store(r_central.acc[1], acc_1);
		push(row_0, _sub(acc_0, old_0));
		push(row_1, _sub(acc_1, old_1));
	}

	// Pushes the bodies with the impulses of the last step, so the solve starts near where it ended.
	_FORCE_INLINE_ void warm_start(const Solver::Block &p_block) {
		for (uint32_t k = 0; k < p_block.point_count; k++) {
			const Solver::WidePoint &point = p_block.points[k];
			push(_load_row(point.normal), _load(point.acc_normal));
		}
		const Solver::WideFriction &central = p_block.central;
		push(_load_row(central.tangents[0]), _load(central.acc[0]));
		push(_load_row(central.tangents[1]), _load(central.acc[1]));
		push(_load_row(central.twist), _load(central.acc_twist));
	}

	// Each body moves once a substep, in the last lane that pushes it.
	_FORCE_INLINE_ void move(const Solver::Block &p_block, Lanes p_length) {
		const Lanes step_A = _mul(_load(p_block.move_A), p_length);
		const Lanes step_B = _mul(_load(p_block.move_B), p_length);
		a.moved.linear = _mul_add3(a.moved.linear, a.velocity.linear, step_A);
		a.moved.angular = _mul_add3(a.moved.angular, a.velocity.angular, step_A);
		b.moved.linear = _mul_add3(b.moved.linear, b.velocity.linear, step_B);
		b.moved.angular = _mul_add3(b.moved.angular, b.velocity.angular, step_B);
	}
};

struct BlockSlots {
	Solver::Slot *a[LANES];
	Solver::Slot *b[LANES];
};

_FORCE_INLINE_ BlockSlots _find_slots(const Solver::Block &p_block, Solver::Slot *p_slots) {
	BlockSlots found;
	for (uint32_t lane = 0; lane < LANES; lane++) {
		found.a[lane] = p_block.slot_A[lane] == Solver::NO_SLOT ? nullptr : p_slots + p_block.slot_A[lane];
		found.b[lane] = p_block.slot_B[lane] == Solver::NO_SLOT ? nullptr : p_slots + p_block.slot_B[lane];
	}
	return found;
}

_FORCE_INLINE_ BlockSolve _load_block(const Solver::Block &p_block, const BlockSlots &p_slots, bool p_moved) {
	BlockSolve solve;
	solve.inv_mass_A = _load(p_block.inv_mass_A);
	solve.inv_mass_B = _load(p_block.inv_mass_B);
	solve.a.velocity = _gather(p_slots.a, &Solver::Slot::velocity);
	solve.b.velocity = _gather(p_slots.b, &Solver::Slot::velocity);
	if (p_moved) {
		solve.a.moved = _gather(p_slots.a, &Solver::Slot::moved);
		solve.b.moved = _gather(p_slots.b, &Solver::Slot::moved);
	}
	return solve;
}

_FORCE_INLINE_ void _store_velocities(const BlockSolve &p_solve, const BlockSlots &p_slots) {
	_scatter(p_solve.a.velocity, p_slots.a, &Solver::Slot::velocity);
	_scatter(p_solve.b.velocity, p_slots.b, &Solver::Slot::velocity);
}

// Every block warm starts before any block solves. Folding the warm start into the first pass, one colour at a time,
// lets a contact solve before the one under it has pushed back, so it drops the impulse it held and towers sink.
void _warm_block(const Solver::Block &p_block, Solver::Slot *p_slots) {
	const BlockSlots slots = _find_slots(p_block, p_slots);
	BlockSolve warm = _load_block(p_block, slots, false);
	warm.warm_start(p_block);
	_store_velocities(warm, slots);
}

// Gauss-Seidel favors the point it solves first. Turning the order round on every other substep cancels that, so a
// stack does not lean whichever way the collider listed its corners.
_FORCE_INLINE_ uint32_t _point_at(const Solver::Block &p_block, uint32_t p_k, bool p_backward) {
	return p_backward ? p_block.point_count - 1 - p_k : p_k;
}

// The normals only, with the spring, then each body moves.
void _push_block(Solver::Block &r_block, Solver::Slot *p_slots, const Solver::Substep &p_substep, bool p_backward) {
	const BlockSlots slots = _find_slots(r_block, p_slots);
	BlockSolve solve = _load_block(r_block, slots, true);
	const LoadedSoftness soft = _load_softness(r_block.softness, p_substep.push_speed);
	const Lanes inv_length = _splat(p_substep.inv_length);
	for (uint32_t k = 0; k < r_block.point_count; k++) {
		Solver::WidePoint &point = r_block.points[_point_at(r_block, k, p_backward)];
		solve.push_apart(point, _load_row(point.normal), soft, inv_length);
	}
	solve.move(r_block, _splat(p_substep.length));
	_store_velocities(solve, slots);
	_scatter(solve.a.moved, slots.a, &Solver::Slot::moved);
	_scatter(solve.b.moved, slots.b, &Solver::Slot::moved);
}

// The normals with no spring, so the speed the push added to close an overlap leaves again, then the friction.
void _relax_block(Solver::Block &r_block, Solver::Slot *p_slots, const Solver::Substep &p_substep, bool p_backward) {
	const BlockSlots slots = _find_slots(r_block, p_slots);
	BlockSolve solve = _load_block(r_block, slots, true);
	const Lanes zero = _splat(0.0f);
	const Lanes inv_length = _splat(p_substep.inv_length);
	Lanes total_normal = zero;
	Lanes twist_limit = zero;
	for (uint32_t k = 0; k < r_block.point_count; k++) {
		Solver::WidePoint &point = r_block.points[_point_at(r_block, k, p_backward)];
		const LoadedRow normal = _load_row(point.normal);
		solve.solve_normal(point, normal, _max(_mul(solve.separation(point, normal), inv_length), zero));
		const Lanes acc_normal = _load(point.acc_normal);
		total_normal = _add(total_normal, acc_normal);
		twist_limit = _mul_add(twist_limit, _load(point.lever), acc_normal);
	}
	const Lanes friction = _load(r_block.friction);
	solve.solve_twist(r_block.central, _mul(twist_limit, friction));
	solve.solve_friction(r_block.central, _mul(total_normal, friction));
	_store_velocities(solve, slots);
}

// Restitution, once the relax has stopped the bodies. Only a point that still pushes may bounce, as one that came
// apart in the substeps already left.
void _bounce_block(Solver::Block &r_block, Solver::Slot *p_slots) {
	const BlockSlots slots = _find_slots(r_block, p_slots);
	BlockSolve solve = _load_block(r_block, slots, false);
	const Lanes zero = _splat(0.0f);
	for (uint32_t k = 0; k < r_block.point_count; k++) {
		Solver::WidePoint &point = r_block.points[k];
		const LoadedRow normal = _load_row(point.normal);
		const Lanes bounce = _load(point.bounce);
		const Lanes old = _load(point.acc_normal);
		const Mask armed = _both(_greater(zero, bounce), _greater(old, zero));
		const Lanes acc = _select(armed, _max(_mul_sub(old, _add(_speed(normal, solve.a.velocity, solve.b.velocity), bounce), normal.mass), zero), old);
		_store(point.acc_normal, acc);
		solve.push(normal, _sub(acc, old));
	}
	_store_velocities(solve, slots);
}

_FORCE_INLINE_ void _write_vector(Solver::WideVector &r_vector, uint32_t p_lane, const Vector3 &p_value) {
	r_vector.x[p_lane] = float(p_value.x);
	r_vector.y[p_lane] = float(p_value.y);
	r_vector.z[p_lane] = float(p_value.z);
}

_FORCE_INLINE_ void _write_row(Solver::WideRow &r_row, uint32_t p_lane, const Solver::Row &p_value) {
	_write_vector(r_row.direction, p_lane, p_value.direction);
	_write_vector(r_row.arm_A, p_lane, p_value.arm_A);
	_write_vector(r_row.arm_B, p_lane, p_value.arm_B);
	_write_vector(r_row.spin_A, p_lane, p_value.spin_A);
	_write_vector(r_row.spin_B, p_lane, p_value.spin_B);
	r_row.mass[p_lane] = float(p_value.mass);
}

// A point the pair lacks is all zero, so it pushes nothing. Returns whether a point bounces.
bool _write_lane(Solver::Block &r_block, uint32_t p_lane, const Solver::Pair &p_pair, const Solver::Softness &p_softness) {
	r_block.slot_A[p_lane] = p_pair.slot_A;
	r_block.slot_B[p_lane] = p_pair.slot_B;
	r_block.inv_mass_A[p_lane] = float(p_pair.inv_mass_A);
	r_block.inv_mass_B[p_lane] = float(p_pair.inv_mass_B);
	r_block.friction[p_lane] = float(p_pair.friction);
	r_block.softness.bias_rate[p_lane] = p_softness.bias_rate;
	r_block.softness.mass_scale[p_lane] = p_softness.mass_scale;
	r_block.softness.impulse_scale[p_lane] = p_softness.impulse_scale;

	const Solver::Friction &central = p_pair.central;
	Solver::WideFriction &wide_central = r_block.central;
	for (int k = 0; k < 2; k++) {
		_write_row(wide_central.tangents[k], p_lane, central.tangents[k]);
		wide_central.acc[k][p_lane] = float(central.acc[k]);
	}
	_write_row(wide_central.twist, p_lane, central.twist);
	wide_central.acc_twist[p_lane] = float(central.acc_twist);
	for (int k = 0; k < 3; k++) {
		wide_central.mass[k][p_lane] = float(central.mass[k]);
	}

	bool bounces = false;
	for (uint32_t i = 0; i < Solver::MAX_POINTS; i++) {
		const Solver::Point &point = i < p_pair.point_count ? p_pair.points[i] : EMPTY_POINT;
		Solver::WidePoint &wide = r_block.points[i];
		_write_row(wide.normal, p_lane, point.normal);
		wide.lever[p_lane] = float(point.lever);
		wide.separation[p_lane] = float(point.separation);
		wide.bounce[p_lane] = float(point.bounce);
		wide.acc_normal[p_lane] = float(point.acc_normal);
		bounces |= point.bounce < 0.0;
	}
	return bounces;
}

// The pair's spring. A spring holds a force at a depth of the force over mass times omega squared, so a pair whose last
// step held more than the soft spring can at the sink depth stiffens to hold it there.
Solver::Softness _softness_of(const Solver::Pair &p_pair, const Solver::Substep &p_substep) {
	if (p_pair.inv_mass_A == 0.0 || p_pair.inv_mass_B == 0.0) {
		return p_substep.fixed;
	}
	float held = 0.0f;
	float mass = 0.0f;
	for (uint32_t i = 0; i < p_pair.point_count; i++) {
		held += float(p_pair.points[i].acc_normal);
		mass += float(p_pair.points[i].normal.mass);
	}
	if (held <= 0.0f || mass <= 0.0f) {
		return p_substep.dynamic;
	}
	const float force = held / (p_substep.length * float(p_substep.count));
	const float hertz = Math::sqrt(force / (mass * CONTACT_SINK)) / (2.0f * float(Math::PI));
	if (hertz <= p_substep.hertz) {
		return p_substep.dynamic;
	}
	return Solver::Softness(MIN(hertz, FIXED_HERTZ_SCALE * p_substep.hertz), p_substep.damping_ratio, p_substep.length, p_substep.count);
}

void _read_lane(const Solver::Block &p_block, uint32_t p_lane, Solver::Pair &r_pair) {
	r_pair.central.acc[0] = p_block.central.acc[0][p_lane];
	r_pair.central.acc[1] = p_block.central.acc[1][p_lane];
	r_pair.central.acc_twist = p_block.central.acc_twist[p_lane];
	for (uint32_t i = 0; i < p_block.point_count; i++) {
		r_pair.points[i].acc_normal = p_block.points[i].acc_normal[p_lane];
	}
}

_FORCE_INLINE_ void _write_floats(float *r_out, const Vector3 &p_value) {
	r_out[0] = float(p_value.x);
	r_out[1] = float(p_value.y);
	r_out[2] = float(p_value.z);
}

// A body starts the step where it is, at the velocity it has.
Solver::Slot _slot_of(const OrblitBody3D *p_body) {
	Solver::Slot slot;
	_write_floats(slot.velocity.linear, p_body->get_linear_velocity());
	_write_floats(slot.velocity.angular, p_body->get_angular_velocity());
	return slot;
}

_FORCE_INLINE_ Vector3 _vector_of(const float *p_floats) {
	return Vector3(p_floats[0], p_floats[1], p_floats[2]);
}

void _read_body(const Solver::Slot &p_slot, Solver::JointBodies &r_bodies, uint32_t p_side) {
	r_bodies.linear[p_side] = _vector_of(p_slot.velocity.linear);
	r_bodies.angular[p_side] = _vector_of(p_slot.velocity.angular);
	r_bodies.moved[p_side] = _vector_of(p_slot.moved.linear);
	r_bodies.turned[p_side] = _vector_of(p_slot.moved.angular);
}

// A joint changes only velocities. The pairs and the joint stage move the bodies.
void _write_body(const Solver::JointBodies &p_bodies, uint32_t p_side, Solver::Slot &r_slot) {
	_write_floats(r_slot.velocity.linear, p_bodies.linear[p_side]);
	_write_floats(r_slot.velocity.angular, p_bodies.angular[p_side]);
}

void _move(Solver::Slot &r_slot, float p_length) {
	for (uint32_t axis = 0; axis < 3; axis++) {
		r_slot.moved.linear[axis] += r_slot.velocity.linear[axis] * p_length;
		r_slot.moved.angular[axis] += r_slot.velocity.angular[axis] * p_length;
	}
}

} // namespace

OrblitContactSolver3D::Softness::Softness(float p_hertz, float p_damping_ratio, float p_length, uint32_t p_substeps) {
	ERR_FAIL_COND(p_hertz <= 0.0f || p_damping_ratio < 0.0f || p_length <= 0.0f || p_substeps == 0);
	const float omega = 2.0f * float(Math::PI) * p_hertz;
	const float a1 = 2.0f * p_damping_ratio + p_length * omega;
	const float a2 = p_length * omega * a1;
	const float a3 = 1.0f / (1.0f + a2);
	mass_scale = a2 * a3;
	bias_rate = mass_scale * omega / a1;
	// box3d holds a substep's impulse, this solve the whole step's. A substep's share is one part in the count.
	impulse_scale = a3 / float(p_substeps);
}

void OrblitContactSolver3D::begin(const LocalVector<OrblitBody3D *> &p_bodies) {
	dynamic_bodies = p_bodies;
	slots.resize(p_bodies.size());
	sources.clear();
	joints.clear();
}

uint32_t OrblitContactSolver3D::_add_slot(OrblitBody3D *p_body) {
	if (p_body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) {
		return p_body->get_island_node();
	}
	slots.push_back(_slot_of(p_body));
	return slots.size() - 1;
}

void OrblitContactSolver3D::add(OrblitBodyPair3D *p_pair) {
	sources.push_back(p_pair);
	source_slots.push_back(_add_slot(p_pair->get_body_ptr()[0]));
	source_slots.push_back(_add_slot(p_pair->get_body_ptr()[1]));
}

void OrblitContactSolver3D::add_joint(Joint *p_joint, OrblitBody3D *p_body_A, OrblitBody3D *p_body_B, int p_priority) {
	const uint64_t order = (uint64_t(MAX(p_priority, 0)) << 32) | joints.size();
	const uint32_t slot_A = _add_slot(p_body_A);
	joints.push_back({ p_joint, slot_A, _add_slot(p_body_B), order });
}

void OrblitContactSolver3D::_assign_colour(uint32_t p_slot_A, uint32_t p_slot_B) {
	// Only dynamic bodies take impulses, so only they can make two pairs collide.
	const uint32_t dynamic_count = dynamic_bodies.size();
	const bool written_A = p_slot_A < dynamic_count;
	const bool written_B = p_slot_B < dynamic_count;
	const uint64_t taken = (written_A ? colour_masks[p_slot_A] : 0) | (written_B ? colour_masks[p_slot_B] : 0);

	uint32_t colour = 0;
	while (colour < MAX_COLOURS && ((taken >> colour) & 1)) {
		colour++;
	}
	if (colour < MAX_COLOURS) {
		const uint64_t bit = uint64_t(1) << colour;
		if (written_A) {
			colour_masks[p_slot_A] |= bit;
		}
		if (written_B) {
			colour_masks[p_slot_B] |= bit;
		}
	}
	colour_of.push_back(colour);
	colour_count[colour]++;
}

void OrblitContactSolver3D::_order_by_colour() {
	const uint32_t count = sources.size();
	for (uint32_t &colour : colour_count) {
		colour = 0;
	}
	colour_of.clear();

	colour_masks.resize(dynamic_bodies.size());
	for (uint64_t &mask : colour_masks) {
		mask = 0;
	}
	for (uint32_t index = 0; index < count; index++) {
		_assign_colour(source_slots[index * 2], source_slots[index * 2 + 1]);
	}
}

uint32_t OrblitContactSolver3D::_blocks_of(uint32_t p_colour) const {
	// A colour takes a block per four pairs. The tail takes a block per pair, because its pairs may share bodies.
	return p_colour == TAIL ? colour_count[p_colour] : (colour_count[p_colour] + LANES - 1) / LANES;
}

void OrblitContactSolver3D::_place_in_blocks() {
	uint32_t block_start[MAX_COLOURS + 1];
	uint32_t block_count = 0;
	for (uint32_t colour = 0; colour <= MAX_COLOURS; colour++) {
		block_start[colour] = block_count;
		block_count += _blocks_of(colour);
	}

	blocks.resize(block_count);
	lane_sources.resize(block_count * LANES);
	for (uint32_t &source : lane_sources) {
		source = NO_SOURCE;
	}
	last_lane.resize(dynamic_bodies.size());
	for (uint32_t &lane : last_lane) {
		lane = 0;
	}
	const uint32_t dynamic_count = dynamic_bodies.size();
	uint32_t placed[MAX_COLOURS + 1] = {};
	for (uint32_t index = 0; index < sources.size(); index++) {
		const uint32_t colour = colour_of[index];
		const uint32_t lane = block_start[colour] * LANES + (colour == TAIL ? placed[colour] * LANES : placed[colour]);
		lane_sources[lane] = index;
		placed[colour]++;
		// Lanes run in index order within a pass, so the highest lane that touches a body is the last.
		for (uint32_t side = 0; side < 2; side++) {
			const uint32_t slot = source_slots[index * 2 + side];
			if (slot < dynamic_count) {
				last_lane[slot] = MAX(last_lane[slot], lane + 1);
			}
		}
	}
}

void OrblitContactSolver3D::_level_joints() {
	const uint32_t dynamic_count = dynamic_bodies.size();
	body_levels.resize(dynamic_count);
	for (uint32_t &level : body_levels) {
		level = 0;
	}
	level_ends.clear();
	for (JointSlots &joint : joints) {
		const uint32_t level_A = joint.slot_A < dynamic_count ? body_levels[joint.slot_A] : 0;
		const uint32_t level_B = joint.slot_B < dynamic_count ? body_levels[joint.slot_B] : 0;
		joint.level = MAX(level_A, level_B);
		if (joint.slot_A < dynamic_count) {
			body_levels[joint.slot_A] = joint.level + 1;
		}
		if (joint.slot_B < dynamic_count) {
			body_levels[joint.slot_B] = joint.level + 1;
		}
		if (joint.level == level_ends.size()) {
			level_ends.push_back(0);
		}
		level_ends[joint.level]++;
	}
	_order_by_level();
}

void OrblitContactSolver3D::_order_by_level() {
	// Counts become starts, and placing the joints turns each start into its level's end.
	widest_level = 0;
	uint32_t start = 0;
	for (uint32_t &count : level_ends) {
		widest_level = MAX(widest_level, count);
		const uint32_t next = start + count;
		count = start;
		start = next;
	}
	joint_order.resize(joints.size());
	for (uint32_t index = 0; index < joints.size(); index++) {
		joint_order[level_ends[joints[index].level]++] = index;
	}
}

void OrblitContactSolver3D::_plan_joint_chunks() {
	if (joints.is_empty()) {
		return;
	}
	// A narrow joint stage is one chunk each way, so one thread keeps its order.
	const bool wide = widest_level >= 2 * JOINTS_PER_THREAD;
	for (const Part part : { Part::JOINTS, Part::JOINTS_BACK }) {
		if (wide) {
			_plan_level_chunks(part);
		} else {
			chunks.push_back({ 0, uint32_t(joint_order.size()), uint32_t(chunks.size()), part });
		}
	}
	const uint32_t first = chunks.size();
	for (uint32_t begin = 0; begin < joint_movers.size(); begin += MOVER_CHUNK) {
		chunks.push_back({ begin, MIN(begin + MOVER_CHUNK, uint32_t(joint_movers.size())), first, Part::MOVERS });
	}
}

void OrblitContactSolver3D::_plan_level_chunks(Part p_part) {
	const uint32_t level_count = level_ends.size();
	for (uint32_t n = 0; n < level_count; n++) {
		const uint32_t level = p_part == Part::JOINTS ? n : level_count - 1 - n;
		const uint32_t end = level_ends[level];
		const uint32_t first = chunks.size();
		for (uint32_t begin = level == 0 ? 0 : level_ends[level - 1]; begin < end; begin += JOINT_CHUNK) {
			chunks.push_back({ begin, MIN(begin + JOINT_CHUNK, end), first, p_part });
		}
	}
}

void OrblitContactSolver3D::_plan_chunks() {
	chunks.clear();
	widest_colour = 0;
	_plan_joint_chunks();
	uint32_t block_count = 0;
	for (uint32_t colour = 0; colour <= MAX_COLOURS; colour++) {
		const uint32_t colour_blocks = _blocks_of(colour);
		// The tail runs as one chunk, so one thread keeps its order.
		const uint32_t step = colour == TAIL ? MAX(colour_blocks, 1u) : uint32_t(CHUNK_BLOCKS);
		const uint32_t first = chunks.size();
		const uint32_t end = block_count + colour_blocks;
		for (uint32_t begin = block_count; begin < end; begin += step) {
			chunks.push_back({ begin, MIN(begin + step, end), first, Part::BLOCKS });
		}
		block_count = end;
		if (colour < TAIL) {
			widest_colour = MAX(widest_colour, colour_count[colour]);
		}
	}
}

void OrblitContactSolver3D::_find_joint_movers() {
	joint_movers.clear();
	const uint32_t dynamic_count = dynamic_bodies.size();
	for (const JointSlots &joint : joints) {
		for (const uint32_t slot : { joint.slot_A, joint.slot_B }) {
			// A slot past the dynamic bodies belongs to this joint alone.
			if (slot >= dynamic_count) {
				joint_movers.push_back(slot);
			} else if (last_lane[slot] == 0) {
				last_lane[slot] = JOINT_ONLY;
				joint_movers.push_back(slot);
			}
		}
	}
}

bool OrblitContactSolver3D::_is_push(uint32_t p_pass) const {
	return p_pass != WARM_PASS && p_pass != bounce_pass && p_pass % 2 == 1;
}

OrblitContactSolver3D::JointStep OrblitContactSolver3D::_joint_step(bool p_push) const {
	JointStep step;
	step.length = substep.length;
	step.inv_length = substep.inv_length;
	step.delta = real_t(substep.length) * substep.count;
	step.count = substep.count;
	step.softness = p_push ? substep.joint : Softness();
	return step;
}

void OrblitContactSolver3D::_solve_joints(uint32_t p_begin, uint32_t p_end, uint32_t p_pass, bool p_backward) {
	if (p_pass == bounce_pass) {
		return;
	}
	const JointStep step = _joint_step(_is_push(p_pass));
	JointBodies bodies;
	for (uint32_t n = p_begin; n < p_end; n++) {
		const JointSlots &joint = joints[joint_order[p_backward ? p_begin + p_end - 1 - n : n]];
		_read_body(slots[joint.slot_A], bodies, 0);
		_read_body(slots[joint.slot_B], bodies, 1);
		if (p_pass == WARM_PASS) {
			joint.joint->warm_start(bodies);
		} else {
			joint.joint->solve_substep(bodies, step);
		}
		_write_body(bodies, 0, slots[joint.slot_A]);
		_write_body(bodies, 1, slots[joint.slot_B]);
	}
}

void OrblitContactSolver3D::_move_joint_bodies(uint32_t p_begin, uint32_t p_end) {
	for (uint32_t n = p_begin; n < p_end; n++) {
		_move(slots[joint_movers[n]], substep.length);
	}
}

void OrblitContactSolver3D::_run_joints(uint32_t p_pass) {
	const uint32_t count = joint_order.size();
	_solve_joints(0, count, p_pass, false);
	// A forward then a backward sweep carries a correction down a chain in one pass. One sweep leaves a long chain
	// with a heavy end whipping.
	if (_is_push(p_pass)) {
		_solve_joints(0, count, p_pass, true);
		_move_joint_bodies(0, joint_movers.size());
	}
}

void OrblitContactSolver3D::_plan_passes(real_t p_delta, int p_iterations, const Springs &p_springs) {
	const uint32_t substeps = MAX(1, p_iterations / ITERATIONS_PER_SUBSTEP);
	substep.length = float(p_delta / substeps);
	substep.inv_length = 1.0f / substep.length;
	substep.count = substeps;
	substep.hertz = MIN(p_springs.contact_hertz, CONTACT_HERTZ_PER_SUBSTEP_RATE * substep.inv_length);
	substep.damping_ratio = p_springs.contact_damping_ratio;
	substep.push_speed = p_springs.push_speed;
	substep.dynamic = Softness(substep.hertz, substep.damping_ratio, substep.length, substeps);
	substep.fixed = Softness(FIXED_HERTZ_SCALE * substep.hertz, 0.5f * substep.damping_ratio, substep.length, substeps);
	substep.joint = Softness(MIN(p_springs.joint_hertz, JOINT_HERTZ_PER_SUBSTEP_RATE * substep.inv_length), p_springs.joint_damping_ratio, substep.length, substeps);
	bounce_pass = 1 + 2 * substeps;
}

void OrblitContactSolver3D::_copy_in(uint32_t p_index) {
	Pair pair;
	Pair empty;
	empty.slot_A = NO_SLOT;
	empty.slot_B = NO_SLOT;
	const uint32_t dynamic_count = dynamic_bodies.size();
	bool bounces = false;

	const uint32_t end = MIN((p_index + 1) * COPY_BLOCKS, blocks.size());
	for (uint32_t index = p_index * COPY_BLOCKS; index < end; index++) {
		Block &block = blocks[index];
		block.point_count = 0;
		for (uint32_t lane = 0; lane < LANES; lane++) {
			const uint32_t source = lane_sources[index * LANES + lane];
			if (source == NO_SOURCE) {
				_write_lane(block, lane, empty, substep.dynamic);
				block.move_A[lane] = block.move_B[lane] = 0.0f;
				continue;
			}
			sources[source]->write_contacts(pair);
			pair.slot_A = source_slots[source * 2];
			pair.slot_B = source_slots[source * 2 + 1];
			Solver::Softness softness = _softness_of(pair, substep);
			softness.bias_rate *= pair.push_scale;
			bounces |= _write_lane(block, lane, pair, softness);
			block.point_count = MAX(block.point_count, pair.point_count);
			// A slot past the dynamic bodies belongs to this pair alone.
			const uint32_t key = index * LANES + lane + 1;
			block.move_A[lane] = pair.slot_A >= dynamic_count || last_lane[pair.slot_A] == key ? 1.0f : 0.0f;
			block.move_B[lane] = pair.slot_B >= dynamic_count || last_lane[pair.slot_B] == key ? 1.0f : 0.0f;
		}
	}
	// Written only when true, so the tasks do not fight over the line.
	if (bounces) {
		bouncing.store(true, std::memory_order_relaxed);
	}
}

void OrblitContactSolver3D::_copy_out(uint32_t p_index) {
	Pair pair;
	const uint32_t end = MIN((p_index + 1) * COPY_BLOCKS, blocks.size());
	for (uint32_t index = p_index * COPY_BLOCKS; index < end; index++) {
		for (uint32_t lane = 0; lane < LANES; lane++) {
			const uint32_t source = lane_sources[index * LANES + lane];
			if (source != NO_SOURCE) {
				_read_lane(blocks[index], lane, pair);
				sources[source]->read_contacts(pair);
			}
		}
	}
}

void OrblitContactSolver3D::_run_pass(uint32_t p_begin, uint32_t p_end, uint32_t p_pass) {
	Slot *slot_ptr = slots.ptr();
	const bool backward = ((p_pass - 1) / 2) % 2 == 1;
	for (uint32_t index = p_begin; index < p_end; index++) {
		Block &block = blocks[index];
		if (p_pass == WARM_PASS) {
			_warm_block(block, slot_ptr);
		} else if (p_pass == bounce_pass) {
			_bounce_block(block, slot_ptr);
		} else if (p_pass % 2 == 1) {
			_push_block(block, slot_ptr, substep, backward);
		} else {
			_relax_block(block, slot_ptr, substep, backward);
		}
	}
}

void OrblitContactSolver3D::_wait_for(uint32_t p_done) const {
	// A hand-off takes microseconds, so a yield system call on every check would cost more than the wait.
	uint32_t spins = 0;
	while (done_chunks.load(std::memory_order_acquire) < p_done) {
		if (++spins > SPINS_BEFORE_YIELD) {
			OrblitCrew3D::yield_slice();
		}
	}
}

void OrblitContactSolver3D::_run_chunk(uint32_t p_index) {
	const uint32_t per_pass = chunks.size();
	const Chunk &chunk = chunks[p_index % per_pass];
	const uint32_t pass = p_index / per_pass;
	// The crew claims chunks in order, so every chunk before this colour is running or done, and the wait ends.
	_wait_for(p_index - p_index % per_pass + chunk.colour_first);
	switch (chunk.part) {
		case Part::JOINTS:
			_solve_joints(chunk.begin, chunk.end, pass, false);
			break;
		case Part::JOINTS_BACK:
			if (_is_push(pass)) {
				_solve_joints(chunk.begin, chunk.end, pass, true);
			}
			break;
		case Part::MOVERS:
			if (_is_push(pass)) {
				_move_joint_bodies(chunk.begin, chunk.end);
			}
			break;
		case Part::BLOCKS:
			_run_pass(chunk.begin, chunk.end, pass);
			break;
	}
	done_chunks.fetch_add(1, std::memory_order_release);
}

void OrblitContactSolver3D::solve(real_t p_delta, int p_iterations, const Springs &p_springs, OrblitCrew3D &p_crew) {
	const uint32_t count = sources.size();
	if (count == 0 && joints.is_empty()) {
		source_slots.clear();
		return;
	}

	joints.sort();
	_level_joints();
	_order_by_colour();
	_place_in_blocks();
	_find_joint_movers();
	_plan_chunks();
	const uint32_t dynamic_count = dynamic_bodies.size();
	for (uint32_t node = 0; node < dynamic_count; node++) {
		if (last_lane[node]) {
			slots[node] = _slot_of(dynamic_bodies[node]);
		}
	}

	const bool parallel = count >= MIN_PARALLEL_PAIRS;
	const uint32_t copy_tasks = (blocks.size() + COPY_BLOCKS - 1) / COPY_BLOCKS;
	const uint32_t copy_helpers = parallel ? p_crew.get_helper_limit() : 0;
	bouncing.store(false, std::memory_order_relaxed);
	_plan_passes(p_delta, p_iterations, p_springs);
	p_crew.run(OrblitCrew3D::job_of<&OrblitContactSolver3D::_copy_in>(this), copy_tasks, copy_helpers);
	pass_count = bounce_pass + (bouncing.load(std::memory_order_relaxed) ? 1 : 0);

	const uint32_t pair_helpers = parallel && widest_colour >= 2 * PAIRS_PER_THREAD ? widest_colour / PAIRS_PER_THREAD - 1 : 0;
	const uint32_t joint_helpers = widest_level >= 2 * JOINTS_PER_THREAD ? widest_level / JOINTS_PER_THREAD - 1 : 0;
	if (pair_helpers > 0 || joint_helpers > 0) {
		done_chunks.store(0, std::memory_order_relaxed);
		p_crew.run(OrblitCrew3D::job_of<&OrblitContactSolver3D::_run_chunk>(this), chunks.size() * pass_count, MAX(pair_helpers, joint_helpers));
	} else {
		for (uint32_t pass = WARM_PASS; pass < pass_count; pass++) {
			_run_joints(pass);
			_run_pass(0, blocks.size(), pass);
		}
	}

	p_crew.run(OrblitCrew3D::job_of<&OrblitContactSolver3D::_copy_out>(this), copy_tasks, copy_helpers);

	// The body moves by its velocity plus the biased one. Setting the biased one to the rest moves it exactly as far
	// as the substeps did.
	const real_t inv_delta = 1.0 / p_delta;
	for (uint32_t node = 0; node < dynamic_count; node++) {
		if (last_lane[node]) {
			const Slot &slot = slots[node];
			const Vector3 linear = _vector_of(slot.velocity.linear);
			const Vector3 angular = _vector_of(slot.velocity.angular);
			dynamic_bodies[node]->set_solver_velocities(linear, angular, _vector_of(slot.moved.linear) * inv_delta - linear, _vector_of(slot.moved.angular) * inv_delta - angular);
		}
	}
	source_slots.clear();
}
