/**************************************************************************/
/*  body_pair_spatial.h                                                        */

#pragma once

#include "body_spatial.h"
#include "box_box_spatial.h"
#include "constraint_spatial.h"
#include "contact_solver_spatial.h"
#include "soft_body_spatial.h"

#include "core/containers/local_vector.h"

class OrblitBodyContact3D : public OrblitConstraint3D {
protected:
	struct Contact {
		Vector3 position;
		Vector3 normal;
		int index_A = 0, index_B = 0;
		Vector3 local_A, local_B;
		Vector3 acc_impulse; // accumulated impulse - only one of the object's impulse is needed as impulse_a == -impulse_b
		real_t acc_normal_impulse = 0.0; // accumulated normal impulse (Pn)
		Vector3 acc_tangent_impulse; // accumulated tangent impulse (Pt)
		real_t acc_bias_impulse = 0.0; // accumulated normal impulse for position bias (Pnb)
		real_t acc_bias_impulse_center_of_mass = 0.0; // accumulated normal impulse for position bias applied to com
		real_t mass_normal = 0.0;
		real_t bias = 0.0;
		real_t bounce = 0.0;

		real_t depth = 0.0;
		bool active = false;
		bool used = false;
		Vector3 rA, rB; // Offset in world orientation with respect to center of mass
	};

	Vector3 sep_axis;
	bool collided = false;
	bool check_ccd = false;

	OrblitSpace3D *space = nullptr;

	OrblitBodyContact3D(OrblitBody3D **in_body_ptr = nullptr, int in_body_count = 0) :
			OrblitConstraint3D(in_body_ptr, in_body_count) {
	}
};

class OrblitBodyPair3D : public OrblitBodyContact3D {
	enum {
		MAX_CONTACTS = 4
	};

	union {
		struct {
			OrblitBody3D *A;
			OrblitBody3D *B;
		};

		OrblitBody3D *_arr[2] = { nullptr, nullptr };
	};

	int shape_A = 0;
	int shape_B = 0;

	bool collide_A = false;
	bool collide_B = false;

	bool report_contacts_only = false;

	Vector3 offset_B; //use local A coordinates to avoid numerical issues on collision detection

	using Row = OrblitContactSolver3D::Row;
	using Friction = OrblitContactSolver3D::Friction;

	struct PairContact : Contact {
		Row normal_row;
		real_t lever = 0.0; // Distance from the friction center. It sets the contact's share of the twist limit.
		Vector3 normal_B; // The normal in B's frame, so it turns with B while the narrow phase is skipped.
	};

	// Where B sat in A's frame when the narrow phase last ran. While B has not moved or turned past the cache limits in
	// that frame since, the contacts still hold and the narrow phase is skipped. A pile that settles as a whole moves
	// every body but keeps most pairs still in this frame.
	// Setup reads these for every pair, touching or not, so they sit ahead of the contacts in the same cache lines
	// as the bodies.
	Vector3 cached_offset;
	Basis cached_turn;
	uint32_t cached_version_A = 0;
	uint32_t cached_version_B = 0;
	bool cache_valid = false;
	// The axis that last parted two boxes. Any axis is a fair first guess.
	uint8_t box_separating_axis = 0;
	int contact_count = 0;

	real_t inv_mass_A = 0.0;
	real_t inv_mass_B = 0.0;
	real_t friction = 0.0;
	real_t push_scale = 1.0; // See combine_bias.

	// The whole pair grips once, at the center of its contacts. See OrblitContactSolver3D::Friction.
	Friction central;
	PairContact contacts[MAX_CONTACTS];

	static constexpr real_t CACHE_MAX_TRAVEL_SQ = 0.001 * 0.001;
	// A turn by angle a moves a basis by 4 (1 - cos a) squared, against 3 for the whole basis at any scale. This
	// is 2 degrees.
	static constexpr real_t CACHE_MAX_TURN = (4.0 / 3.0) * (1.0 - 0.9993908270190958);

	[[nodiscard]] static bool _is_turn_near(const Basis &in_from, const Basis &in_to);
	[[nodiscard]] bool _is_cache_fresh() const;
	void _turn_normals();

	// The points one narrow phase pass reports, before they are cut down to the contacts.
	struct Candidates;

	static void _contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata);

	void contact_added_callback(Candidates &in_found, const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B);
	void add_box_contacts(Candidates &out_found, const OrblitBoxBox3D::Manifold &in_manifold) const;
	void merge_contacts(const Candidates &in_found);

	void validate_contacts();
	void find_contacts();
	void prepare_contacts();
	// The impulse each contact reports and the speed each must part at. It reads the bodies only, so setup runs it.
	void prepare_response(real_t in_step_arg);
	void build_row(Row &out_row_arg, const Vector3 &in_direction, const Vector3 &in_rA, const Vector3 &in_rB) const;
	void build_friction(const Vector3 &in_normal, const Vector3 &in_rA, const Vector3 &in_rB);
	[[nodiscard]] Vector3 get_friction_impulse() const;
	bool _test_ccd(real_t in_step_arg, OrblitBody3D *in_A, int in_shape_A, const Transform3D &in_xform_A, OrblitBody3D *in_B, int in_shape_B, const Transform3D &in_xform_B);

public:
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override;
	// The contact solver solves every body pair, so there is nothing left to do here.
	virtual void solve(real_t in_step_arg) override {}
	virtual OrblitBodyPair3D *get_body_pair() override { return this; }

	// Copies the contacts out for the contact solver, which fills in the velocity slots.
	void write_contacts(OrblitContactSolver3D::Pair &out_pair) const;
	// Takes back the impulses the contact solver found.
	void read_contacts(const OrblitContactSolver3D::Pair &in_pair);

	OrblitBodyPair3D(OrblitBody3D *in_A, int in_shape_A, OrblitBody3D *in_B, int in_shape_B);
	~OrblitBodyPair3D();
};

class OrblitBodySoftBodyPair3D : public OrblitBodyContact3D {
	OrblitBody3D *body = nullptr;
	OrblitSoftBody3D *soft_body = nullptr;

	int body_shape = 0;

	bool body_collides = false;
	bool soft_body_collides = false;

	bool report_contacts_only = false;

	LocalVector<Contact> contacts;

	static void _contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata);

	void contact_added_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal);

	void validate_contacts();

public:
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override;
	virtual void solve(real_t in_step_arg) override;

	virtual OrblitSoftBody3D *get_soft_body_ptr(int in_index) const override { return soft_body; }
	virtual int get_soft_body_count() const override { return 1; }

	OrblitBodySoftBodyPair3D(OrblitBody3D *in_A, int in_shape_A, OrblitSoftBody3D *in_B);
	~OrblitBodySoftBodyPair3D();
};
