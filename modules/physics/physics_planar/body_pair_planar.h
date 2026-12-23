/**************************************************************************/
/*  body_pair_planar.h                                                        */

#pragma once

#include "body_planar.h"
#include "constraint_planar.h"

class OrblitBodyPair2D : public OrblitConstraint2D {
	enum {
		MAX_CONTACTS = 2
	};
	union {
		struct {
			OrblitBody2D *A;
			OrblitBody2D *B;
		};

		OrblitBody2D *_arr[2] = { nullptr, nullptr };
	};

	int shape_A = 0;
	int shape_B = 0;

	bool collide_A = false;
	bool collide_B = false;

	OrblitSpace2D *space = nullptr;

	struct Contact {
		Vector2 normal;
		Vector2 local_A, local_B;
		Vector2 rA, rB; // from each center of mass to the contact
		Vector2 acc_impulse; // accumulated impulse
		real_t acc_normal_impulse = 0.0; // accumulated normal impulse (Pn)
		real_t acc_tangent_impulse = 0.0; // accumulated tangent impulse (Pt)
		real_t acc_bias_impulse = 0.0; // accumulated normal impulse for position bias (Pnb)
		real_t acc_bias_impulse_center_of_mass = 0.0; // accumulated normal impulse for position bias applied to com
		real_t mass_normal = 0.0;
		real_t mass_tangent = 0.0;
		real_t bias = 0.0;
		real_t depth = 0.0;
		real_t bounce = 0.0;
		bool active = false;
		bool used = false;
	};

	struct Response {
		real_t inv_mass_A = 0.0;
		real_t inv_mass_B = 0.0;
		real_t inv_inertia_A = 0.0;
		real_t inv_inertia_B = 0.0;
	};

	struct StepSettings {
		Response response;
		real_t inv_step = 0.0;
		real_t max_penetration = 0.0;
		real_t bias = 0.0;
	};

	struct CcdSide {
		OrblitBody2D *body = nullptr;
		int shape = 0;
		Transform2D xform;
	};

	Vector2 offset_B; //use local A coordinates to avoid numerical issues on collision detection

	Vector2 sep_axis;
	Contact contacts[MAX_CONTACTS];
	int contact_count = 0;
	bool collided = false;
	bool check_ccd = false;
	bool oneway_disabled = false;
	bool report_contacts_only = false;

	static void _add_contact(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_self);
	void _record_contact(const Vector2 &in_point_A, const Vector2 &in_point_B);
	void _get_contact_points(const Contact &in_contact, Vector2 &r_global_A, Vector2 &r_global_B) const;
	[[nodiscard]] real_t _depth_along_normal(const Contact &in_contact) const;
	[[nodiscard]] int _find_recyclable_contact(const Contact &in_contact) const;
	[[nodiscard]] int _find_contact_to_replace(const Contact &in_contact) const;
	[[nodiscard]] bool _has_separated(const Contact &in_contact) const;
	void _validate_contacts();

	void _get_shape_transforms(Transform2D &r_xform_A, Transform2D &r_xform_B) const;
	void _choose_responders();
	[[nodiscard]] bool _needs_ray_ccd() const;
	[[nodiscard]] bool _has_contact_against(const Vector2 &in_direction) const;
	[[nodiscard]] bool _is_one_way_pass(const Transform2D &in_xform_A, const Transform2D &in_xform_B) const;

	void _apply_ray_ccd(real_t in_step_arg, const CcdSide &in_A, const CcdSide &in_B);
	void _run_ray_ccd(real_t in_step_arg);
	[[nodiscard]] Response _get_response() const;
	void _report_contact(const Contact &in_contact, const Vector2 &in_global_A, const Vector2 &in_global_B);
	void _prepare_contact(Contact &r_contact, const StepSettings &in_settings);

	void _apply_impulses(const Contact &in_contact, const Vector2 &in_impulse);
	void _apply_bias_impulses(const Vector2 &in_impulse, const Vector2 &in_position_A, const Vector2 &in_position_B, real_t in_max_delta_av);
	[[nodiscard]] real_t _bias_normal_velocity(const Contact &in_contact) const;
	void _solve_penetration(Contact &r_contact, const Response &in_response, real_t in_max_bias_av);
	void _solve_velocity(Contact &r_contact);

public:
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override;
	virtual void solve(real_t in_step_arg) override;

	OrblitBodyPair2D(OrblitBody2D *in_A, int in_shape_A, OrblitBody2D *in_B, int in_shape_B);
	~OrblitBodyPair2D();
};
