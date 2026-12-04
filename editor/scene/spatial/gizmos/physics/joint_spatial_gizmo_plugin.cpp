/**************************************************************************/
/*  joint_spatial_gizmo_plugin.cpp                                             */

#include "joint_spatial_gizmo_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/physics/joints/cone_twist_joint_spatial.h"
#include "scene/spatial/physics/joints/generic_6dof_joint_spatial.h"
#include "scene/spatial/physics/joints/hinge_joint_spatial.h"
#include "scene/spatial/physics/joints/pin_joint_spatial.h"
#include "scene/spatial/physics/joints/slider_joint_spatial.h"
#include "scene/stage/timer.h"

#define BODY_A_RADIUS 0.25
#define BODY_B_RADIUS 0.27

Basis JointGizmosDrawer::look_body(const Transform3D &in_joint_transform, const Transform3D &in_body_transform) {
	const Vector3 &in_eye(in_joint_transform.origin);
	const Vector3 &in_target(in_body_transform.origin);

	Vector3 v_x, v_y, v_z;

	// Look the body with X
	v_x = in_target - in_eye;
	v_x.normalize();

	v_z = v_x.cross(Vector3(0, 1, 0));
	v_z.normalize();

	v_y = v_z.cross(v_x);
	v_y.normalize();

	Basis base;
	base.set_columns(v_x, v_y, v_z);

	// Absorb current joint transform
	base = in_joint_transform.basis.inverse() * base;

	return base;
}

Basis JointGizmosDrawer::look_body_toward(Vector3::Axis in_axis, const Transform3D &joint_transform, const Transform3D &body_transform) {
	switch (in_axis) {
		case Vector3::AXIS_X:
			return look_body_toward_x(joint_transform, body_transform);
		case Vector3::AXIS_Y:
			return look_body_toward_y(joint_transform, body_transform);
		case Vector3::AXIS_Z:
			return look_body_toward_z(joint_transform, body_transform);
		default:
			return Basis();
	}
}

Basis JointGizmosDrawer::look_body_toward_x(const Transform3D &in_joint_transform, const Transform3D &in_body_transform) {
	const Vector3 &in_eye(in_joint_transform.origin);
	const Vector3 &in_target(in_body_transform.origin);

	const Vector3 in_front(in_joint_transform.basis.get_column(0));

	Vector3 v_x, v_y, v_z;

	// Look the body with X
	v_x = in_target - in_eye;
	v_x.normalize();

	v_y = in_front.cross(v_x);
	v_y.normalize();

	v_z = v_y.cross(in_front);
	v_z.normalize();

	// Clamp X to FRONT axis
	v_x = in_front;
	v_x.normalize();

	Basis base;
	base.set_columns(v_x, v_y, v_z);

	// Absorb current joint transform
	base = in_joint_transform.basis.inverse() * base;

	return base;
}

Basis JointGizmosDrawer::look_body_toward_y(const Transform3D &in_joint_transform, const Transform3D &in_body_transform) {
	const Vector3 &in_eye(in_joint_transform.origin);
	const Vector3 &in_target(in_body_transform.origin);

	const Vector3 in_up(in_joint_transform.basis.get_column(1));

	Vector3 v_x, v_y, v_z;

	// Look the body with X
	v_x = in_target - in_eye;
	v_x.normalize();

	v_z = v_x.cross(in_up);
	v_z.normalize();

	v_x = in_up.cross(v_z);
	v_x.normalize();

	// Clamp Y to UP axis
	v_y = in_up;
	v_y.normalize();

	Basis base;
	base.set_columns(v_x, v_y, v_z);

	// Absorb current joint transform
	base = in_joint_transform.basis.inverse() * base;

	return base;
}

Basis JointGizmosDrawer::look_body_toward_z(const Transform3D &in_joint_transform, const Transform3D &in_body_transform) {
	const Vector3 &in_eye(in_joint_transform.origin);
	const Vector3 &in_target(in_body_transform.origin);

	const Vector3 in_lateral(in_joint_transform.basis.get_column(2));

	Vector3 v_x, v_y, v_z;

	// Look the body with X
	v_x = in_target - in_eye;
	v_x.normalize();

	v_z = in_lateral;
	v_z.normalize();

	v_y = v_z.cross(v_x);
	v_y.normalize();

	// Clamp X to Z axis
	v_x = v_y.cross(v_z);
	v_x.normalize();

	Basis base;
	base.set_columns(v_x, v_y, v_z);

	// Absorb current joint transform
	base = in_joint_transform.basis.inverse() * base;

	return base;
}

void JointGizmosDrawer::draw_circle(Vector3::Axis in_axis, real_t in_radius, const Transform3D &in_offset_arg, const Basis &in_base, real_t in_limit_lower, real_t in_limit_upper, Vector<Vector3> &out_points_arg, bool in_inverse) {
	if (in_limit_lower == in_limit_upper) {
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3()).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(0.5, 0, 0))).origin);

	} else {
		if (in_limit_lower > in_limit_upper) {
			in_limit_lower = -Math::PI;
			in_limit_upper = Math::PI;
		}

		const int points = 32;

		for (int i = 0; i < points; i++) {
			real_t s = in_limit_lower + i * (in_limit_upper - in_limit_lower) / points;
			real_t n = in_limit_lower + (i + 1) * (in_limit_upper - in_limit_lower) / points;

			Vector3 from;
			Vector3 to;
			switch (in_axis) {
				case Vector3::AXIS_X:
					if (in_inverse) {
						from = in_base.xform(Vector3(0, Math::sin(s), Math::cos(s))) * in_radius;
						to = in_base.xform(Vector3(0, Math::sin(n), Math::cos(n))) * in_radius;
					} else {
						from = in_base.xform(Vector3(0, -Math::sin(s), Math::cos(s))) * in_radius;
						to = in_base.xform(Vector3(0, -Math::sin(n), Math::cos(n))) * in_radius;
					}
					break;
				case Vector3::AXIS_Y:
					if (in_inverse) {
						from = in_base.xform(Vector3(Math::cos(s), 0, -Math::sin(s))) * in_radius;
						to = in_base.xform(Vector3(Math::cos(n), 0, -Math::sin(n))) * in_radius;
					} else {
						from = in_base.xform(Vector3(Math::cos(s), 0, Math::sin(s))) * in_radius;
						to = in_base.xform(Vector3(Math::cos(n), 0, Math::sin(n))) * in_radius;
					}
					break;
				case Vector3::AXIS_Z:
					from = in_base.xform(Vector3(Math::cos(s), Math::sin(s), 0)) * in_radius;
					to = in_base.xform(Vector3(Math::cos(n), Math::sin(n), 0)) * in_radius;
					break;
			}

			if (i == points - 1) {
				out_points_arg.push_back(in_offset_arg.translated_local(to).origin);
				out_points_arg.push_back(in_offset_arg.translated_local(Vector3()).origin);
			}
			if (i == 0) {
				out_points_arg.push_back(in_offset_arg.translated_local(from).origin);
				out_points_arg.push_back(in_offset_arg.translated_local(Vector3()).origin);
			}

			out_points_arg.push_back(in_offset_arg.translated_local(from).origin);
			out_points_arg.push_back(in_offset_arg.translated_local(to).origin);
		}

		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(0, in_radius * 1.5, 0)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3()).origin);
	}
}

void JointGizmosDrawer::draw_cone(const Transform3D &in_offset_arg, const Basis &in_base, real_t in_swing, real_t in_twist, Vector<Vector3> &out_points_arg) {
	float r = 1.0;
	float w = r * Math::sin(in_swing);
	float d = r * Math::cos(in_swing);

	//swing
	for (int i = 0; i < 360; i += 10) {
		float ra = Math::deg_to_rad((float)i);
		float rb = Math::deg_to_rad((float)i + 10);
		Point2 a = Vector2(Math::sin(ra), Math::cos(ra)) * w;
		Point2 b = Vector2(Math::sin(rb), Math::cos(rb)) * w;

		out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(d, a.x, a.y))).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(d, b.x, b.y))).origin);

		if (i % 90 == 0) {
			out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(d, a.x, a.y))).origin);
			out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3())).origin);
		}
	}

	out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3())).origin);
	out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(1, 0, 0))).origin);

	/// Twist
	float ts = Math::rad_to_deg(in_twist);
	ts = MIN(ts, 720);

	for (int i = 0; i < int(ts); i += 5) {
		float ra = Math::deg_to_rad((float)i);
		float rb = Math::deg_to_rad((float)i + 5);
		float c = i / 720.0;
		float cn = (i + 5) / 720.0;
		Point2 a = Vector2(Math::sin(ra), Math::cos(ra)) * w * c;
		Point2 b = Vector2(Math::sin(rb), Math::cos(rb)) * w * cn;

		out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(c, a.x, a.y))).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(in_base.xform(Vector3(cn, b.x, b.y))).origin);
	}
}

////

Joint3DGizmoPlugin::Joint3DGizmoPlugin() {
	create_material("joint_material", GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/joint"));
	create_material("joint_body_a_material", GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/joint_body_a"));
	create_material("joint_body_b_material", GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/joint_body_b"));

	update_timer = heap_new(Timer);
	update_timer->set_name("JointGizmoUpdateTimer");
	update_timer->set_wait_time(1.0 / 120.0);
	update_timer->connect("timeout", member_callable(this, &Joint3DGizmoPlugin::incremental_update_gizmos));
	update_timer->set_autostart(true);
	member_callable((Entity *)EditorNode::get_singleton(), &Entity::add_child).call_deferred(update_timer, false, Entity::INTERNAL_MODE_DISABLED);
}

void Joint3DGizmoPlugin::incremental_update_gizmos() {
	if (!current_gizmos.is_empty()) {
		HashSet<EditorEntity3DGizmo *>::Iterator E = current_gizmos.find(last_drawn);
		if (E) {
			++E;
		}
		if (!E) {
			E = current_gizmos.begin();
		}
		redraw(*E);
		last_drawn = *E;
	}
}

bool Joint3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<Joint3D>(in_spatial) != nullptr;
}

String Joint3DGizmoPlugin::get_gizmo_name() const {
	return "Joint3D";
}

int Joint3DGizmoPlugin::get_priority() const {
	return -1;
}

void Joint3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	Joint3D *joint = Object::cast_to<Joint3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	Entity3D *node_body_a = nullptr;
	if (!joint->get_node_a().is_empty()) {
		node_body_a = Object::cast_to<Entity3D>(joint->get_entity(joint->get_node_a()));
	}

	Entity3D *node_body_b = nullptr;
	if (!joint->get_node_b().is_empty()) {
		node_body_b = Object::cast_to<Entity3D>(joint->get_entity(joint->get_node_b()));
	}

	if (!node_body_a && !node_body_b) {
		return;
	}

	Ref<Material> common_material = get_material("joint_material", in_gizmo);
	Ref<Material> body_a_material = get_material("joint_body_a_material", in_gizmo);
	Ref<Material> body_b_material = get_material("joint_body_b_material", in_gizmo);

	Vector<Vector3> points;
	Vector<Vector3> body_a_points;
	Vector<Vector3> body_b_points;

	if (Object::cast_to<PinJoint3D>(joint)) {
		CreatePinJointGizmo(Transform3D(), points);
		in_gizmo->add_collision_segments(points);
		in_gizmo->add_lines(points, common_material);
	}

	HingeJoint3D *hinge = Object::cast_to<HingeJoint3D>(joint);
	if (hinge) {
		CreateHingeJointGizmo(
				Transform3D(),
				hinge->get_global_transform(),
				node_body_a ? node_body_a->get_global_transform() : Transform3D(),
				node_body_b ? node_body_b->get_global_transform() : Transform3D(),
				hinge->get_param(HingeJoint3D::PARAM_LIMIT_LOWER),
				hinge->get_param(HingeJoint3D::PARAM_LIMIT_UPPER),
				hinge->get_flag(HingeJoint3D::FLAG_USE_LIMIT),
				points,
				node_body_a ? &body_a_points : nullptr,
				node_body_b ? &body_b_points : nullptr);

		in_gizmo->add_collision_segments(points);
		in_gizmo->add_collision_segments(body_a_points);
		in_gizmo->add_collision_segments(body_b_points);

		in_gizmo->add_lines(points, common_material);
		in_gizmo->add_lines(body_a_points, body_a_material);
		in_gizmo->add_lines(body_b_points, body_b_material);
	}

	SliderJoint3D *slider = Object::cast_to<SliderJoint3D>(joint);
	if (slider) {
		CreateSliderJointGizmo(
				Transform3D(),
				slider->get_global_transform(),
				node_body_a ? node_body_a->get_global_transform() : Transform3D(),
				node_body_b ? node_body_b->get_global_transform() : Transform3D(),
				slider->get_param(SliderJoint3D::PARAM_ANGULAR_LIMIT_LOWER),
				slider->get_param(SliderJoint3D::PARAM_ANGULAR_LIMIT_UPPER),
				slider->get_param(SliderJoint3D::PARAM_LINEAR_LIMIT_LOWER),
				slider->get_param(SliderJoint3D::PARAM_LINEAR_LIMIT_UPPER),
				points,
				node_body_a ? &body_a_points : nullptr,
				node_body_b ? &body_b_points : nullptr);

		in_gizmo->add_collision_segments(points);
		in_gizmo->add_collision_segments(body_a_points);
		in_gizmo->add_collision_segments(body_b_points);

		in_gizmo->add_lines(points, common_material);
		in_gizmo->add_lines(body_a_points, body_a_material);
		in_gizmo->add_lines(body_b_points, body_b_material);
	}

	ConeTwistJoint3D *cone = Object::cast_to<ConeTwistJoint3D>(joint);
	if (cone) {
		CreateConeTwistJointGizmo(
				Transform3D(),
				cone->get_global_transform(),
				node_body_a ? node_body_a->get_global_transform() : Transform3D(),
				node_body_b ? node_body_b->get_global_transform() : Transform3D(),
				cone->get_param(ConeTwistJoint3D::PARAM_SWING_SPAN),
				cone->get_param(ConeTwistJoint3D::PARAM_TWIST_SPAN),
				node_body_a ? &body_a_points : nullptr,
				node_body_b ? &body_b_points : nullptr);

		in_gizmo->add_collision_segments(body_a_points);
		in_gizmo->add_collision_segments(body_b_points);

		in_gizmo->add_lines(body_a_points, body_a_material);
		in_gizmo->add_lines(body_b_points, body_b_material);
	}

	Generic6DOFJoint3D *gen = Object::cast_to<Generic6DOFJoint3D>(joint);
	if (gen) {
		CreateGeneric6DOFJointGizmo(
				Transform3D(),
				gen->get_global_transform(),
				node_body_a ? node_body_a->get_global_transform() : Transform3D(),
				node_body_b ? node_body_b->get_global_transform() : Transform3D(),

				gen->get_param_x(Generic6DOFJoint3D::PARAM_ANGULAR_LOWER_LIMIT),
				gen->get_param_x(Generic6DOFJoint3D::PARAM_ANGULAR_UPPER_LIMIT),
				gen->get_param_x(Generic6DOFJoint3D::PARAM_LINEAR_LOWER_LIMIT),
				gen->get_param_x(Generic6DOFJoint3D::PARAM_LINEAR_UPPER_LIMIT),
				gen->get_flag_x(Generic6DOFJoint3D::FLAG_ENABLE_ANGULAR_LIMIT),
				gen->get_flag_x(Generic6DOFJoint3D::FLAG_ENABLE_LINEAR_LIMIT),

				gen->get_param_y(Generic6DOFJoint3D::PARAM_ANGULAR_LOWER_LIMIT),
				gen->get_param_y(Generic6DOFJoint3D::PARAM_ANGULAR_UPPER_LIMIT),
				gen->get_param_y(Generic6DOFJoint3D::PARAM_LINEAR_LOWER_LIMIT),
				gen->get_param_y(Generic6DOFJoint3D::PARAM_LINEAR_UPPER_LIMIT),
				gen->get_flag_y(Generic6DOFJoint3D::FLAG_ENABLE_ANGULAR_LIMIT),
				gen->get_flag_y(Generic6DOFJoint3D::FLAG_ENABLE_LINEAR_LIMIT),

				gen->get_param_z(Generic6DOFJoint3D::PARAM_ANGULAR_LOWER_LIMIT),
				gen->get_param_z(Generic6DOFJoint3D::PARAM_ANGULAR_UPPER_LIMIT),
				gen->get_param_z(Generic6DOFJoint3D::PARAM_LINEAR_LOWER_LIMIT),
				gen->get_param_z(Generic6DOFJoint3D::PARAM_LINEAR_UPPER_LIMIT),
				gen->get_flag_z(Generic6DOFJoint3D::FLAG_ENABLE_ANGULAR_LIMIT),
				gen->get_flag_z(Generic6DOFJoint3D::FLAG_ENABLE_LINEAR_LIMIT),

				points,
				node_body_a ? &body_a_points : nullptr,
				node_body_a ? &body_b_points : nullptr);

		in_gizmo->add_collision_segments(points);
		in_gizmo->add_collision_segments(body_a_points);
		in_gizmo->add_collision_segments(body_b_points);

		in_gizmo->add_lines(points, common_material);
		in_gizmo->add_lines(body_a_points, body_a_material);
		in_gizmo->add_lines(body_b_points, body_b_material);
	}
}

void Joint3DGizmoPlugin::CreatePinJointGizmo(const Transform3D &in_offset_arg, Vector<Vector3> &out_cursor_points) {
	float cs = 0.25;

	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(+cs, 0, 0)).origin);
	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(-cs, 0, 0)).origin);
	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(0, +cs, 0)).origin);
	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(0, -cs, 0)).origin);
	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(0, 0, +cs)).origin);
	out_cursor_points.push_back(in_offset_arg.translated_local(Vector3(0, 0, -cs)).origin);
}

void Joint3DGizmoPlugin::CreateHingeJointGizmo(const Transform3D &in_offset_arg, const Transform3D &in_trs_joint, const Transform3D &in_trs_body_a, const Transform3D &in_trs_body_b, real_t in_limit_lower, real_t in_limit_upper, bool in_use_limit, Vector<Vector3> &out_common_points, Vector<Vector3> *out_body_a_points, Vector<Vector3> *out_body_b_points) {
	out_common_points.push_back(in_offset_arg.translated_local(Vector3(0, 0, 0.5)).origin);
	out_common_points.push_back(in_offset_arg.translated_local(Vector3(0, 0, -0.5)).origin);

	if (!in_use_limit) {
		in_limit_upper = -1;
		in_limit_lower = 0;
	}

	if (out_body_a_points) {
		JointGizmosDrawer::draw_circle(Vector3::AXIS_Z,
				BODY_A_RADIUS,
				in_offset_arg,
				JointGizmosDrawer::look_body_toward_z(in_trs_joint, in_trs_body_a),
				in_limit_lower,
				in_limit_upper,
				*out_body_a_points);
	}

	if (out_body_b_points) {
		JointGizmosDrawer::draw_circle(Vector3::AXIS_Z,
				BODY_B_RADIUS,
				in_offset_arg,
				JointGizmosDrawer::look_body_toward_z(in_trs_joint, in_trs_body_b),
				in_limit_lower,
				in_limit_upper,
				*out_body_b_points);
	}
}

void Joint3DGizmoPlugin::CreateSliderJointGizmo(const Transform3D &in_offset_arg, const Transform3D &in_trs_joint, const Transform3D &in_trs_body_a, const Transform3D &in_trs_body_b, real_t in_angular_limit_lower, real_t in_angular_limit_upper, real_t in_linear_limit_lower, real_t in_linear_limit_upper, Vector<Vector3> &out_points_arg, Vector<Vector3> *out_body_a_points, Vector<Vector3> *out_body_b_points) {
	in_linear_limit_lower = -in_linear_limit_lower;
	in_linear_limit_upper = -in_linear_limit_upper;

	float cs = 0.25;
	out_points_arg.push_back(in_offset_arg.translated_local(Vector3(0, 0, 0.5)).origin);
	out_points_arg.push_back(in_offset_arg.translated_local(Vector3(0, 0, -0.5)).origin);

	if (in_linear_limit_lower >= in_linear_limit_upper) {
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, 0, 0)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, 0, 0)).origin);

		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, -cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, -cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, -cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_upper, -cs, -cs)).origin);

		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, -cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, -cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, -cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, cs, cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, cs, -cs)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(in_linear_limit_lower, -cs, -cs)).origin);

	} else {
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(+cs * 2, 0, 0)).origin);
		out_points_arg.push_back(in_offset_arg.translated_local(Vector3(-cs * 2, 0, 0)).origin);
	}

	if (out_body_a_points) {
		JointGizmosDrawer::draw_circle(
				Vector3::AXIS_X,
				BODY_A_RADIUS,
				in_offset_arg,
				JointGizmosDrawer::look_body_toward(Vector3::AXIS_X, in_trs_joint, in_trs_body_a),
				in_angular_limit_lower,
				in_angular_limit_upper,
				*out_body_a_points);
	}

	if (out_body_b_points) {
		JointGizmosDrawer::draw_circle(
				Vector3::AXIS_X,
				BODY_B_RADIUS,
				in_offset_arg,
				JointGizmosDrawer::look_body_toward(Vector3::AXIS_X, in_trs_joint, in_trs_body_b),
				in_angular_limit_lower,
				in_angular_limit_upper,
				*out_body_b_points,
				true);
	}
}

void Joint3DGizmoPlugin::CreateConeTwistJointGizmo(const Transform3D &in_offset_arg, const Transform3D &in_trs_joint, const Transform3D &in_trs_body_a, const Transform3D &in_trs_body_b, real_t in_swing, real_t in_twist, Vector<Vector3> *out_body_a_points, Vector<Vector3> *out_body_b_points) {
	if (out_body_a_points) {
		JointGizmosDrawer::draw_cone(
				in_offset_arg,
				JointGizmosDrawer::look_body(in_trs_joint, in_trs_body_a),
				in_swing,
				in_twist,
				*out_body_a_points);
	}

	if (out_body_b_points) {
		JointGizmosDrawer::draw_cone(
				in_offset_arg,
				JointGizmosDrawer::look_body(in_trs_joint, in_trs_body_b),
				in_swing,
				in_twist,
				*out_body_b_points);
	}
}

void Joint3DGizmoPlugin::CreateGeneric6DOFJointGizmo(
		const Transform3D &in_offset_arg,
		const Transform3D &in_trs_joint,
		const Transform3D &in_trs_body_a,
		const Transform3D &in_trs_body_b,
		real_t in_angular_limit_lower_x,
		real_t in_angular_limit_upper_x,
		real_t in_linear_limit_lower_x,
		real_t in_linear_limit_upper_x,
		bool in_enable_angular_limit_x,
		bool in_enable_linear_limit_x,
		real_t in_angular_limit_lower_y,
		real_t in_angular_limit_upper_y,
		real_t in_linear_limit_lower_y,
		real_t in_linear_limit_upper_y,
		bool in_enable_angular_limit_y,
		bool in_enable_linear_limit_y,
		real_t in_angular_limit_lower_z,
		real_t in_angular_limit_upper_z,
		real_t in_linear_limit_lower_z,
		real_t in_linear_limit_upper_z,
		bool in_enable_angular_limit_z,
		bool in_enable_linear_limit_z,
		Vector<Vector3> &out_points_arg,
		Vector<Vector3> *out_body_a_points,
		Vector<Vector3> *out_body_b_points) {
	float cs = 0.25;

	for (int ax = 0; ax < 3; ax++) {
		float ll = 0;
		float ul = 0;
		float lll = 0;
		float lul = 0;

		int a1 = 0;
		int a2 = 0;
		int a3 = 0;
		bool enable_ang = false;
		bool enable_lin = false;

		switch (ax) {
			case 0:
				ll = in_angular_limit_lower_x;
				ul = in_angular_limit_upper_x;
				lll = -in_linear_limit_lower_x;
				lul = -in_linear_limit_upper_x;
				enable_ang = in_enable_angular_limit_x;
				enable_lin = in_enable_linear_limit_x;
				a1 = 0;
				a2 = 1;
				a3 = 2;
				break;
			case 1:
				ll = in_angular_limit_lower_y;
				ul = in_angular_limit_upper_y;
				lll = -in_linear_limit_lower_y;
				lul = -in_linear_limit_upper_y;
				enable_ang = in_enable_angular_limit_y;
				enable_lin = in_enable_linear_limit_y;
				a1 = 1;
				a2 = 2;
				a3 = 0;
				break;
			case 2:
				ll = in_angular_limit_lower_z;
				ul = in_angular_limit_upper_z;
				lll = -in_linear_limit_lower_z;
				lul = -in_linear_limit_upper_z;
				enable_ang = in_enable_angular_limit_z;
				enable_lin = in_enable_linear_limit_z;
				a1 = 2;
				a2 = 0;
				a3 = 1;
				break;
		}

#define ADD_VTX(x, y, z) \
	{ \
		Vector3 v; \
		v[a1] = (x); \
		v[a2] = (y); \
		v[a3] = (z); \
		out_points_arg.push_back(in_offset_arg.translated_local(v).origin); \
	}

		if (enable_lin && lll >= lul) {
			ADD_VTX(lul, 0, 0);
			ADD_VTX(lll, 0, 0);

			ADD_VTX(lul, -cs, -cs);
			ADD_VTX(lul, -cs, cs);
			ADD_VTX(lul, -cs, cs);
			ADD_VTX(lul, cs, cs);
			ADD_VTX(lul, cs, cs);
			ADD_VTX(lul, cs, -cs);
			ADD_VTX(lul, cs, -cs);
			ADD_VTX(lul, -cs, -cs);

			ADD_VTX(lll, -cs, -cs);
			ADD_VTX(lll, -cs, cs);
			ADD_VTX(lll, -cs, cs);
			ADD_VTX(lll, cs, cs);
			ADD_VTX(lll, cs, cs);
			ADD_VTX(lll, cs, -cs);
			ADD_VTX(lll, cs, -cs);
			ADD_VTX(lll, -cs, -cs);

		} else {
			ADD_VTX(+cs * 2, 0, 0);
			ADD_VTX(-cs * 2, 0, 0);
		}

		if (!enable_ang) {
			ll = 0;
			ul = -1;
		}

		if (out_body_a_points) {
			JointGizmosDrawer::draw_circle(
					static_cast<Vector3::Axis>(ax),
					BODY_A_RADIUS,
					in_offset_arg,
					JointGizmosDrawer::look_body_toward(static_cast<Vector3::Axis>(ax), in_trs_joint, in_trs_body_a),
					ll,
					ul,
					*out_body_a_points,
					true);
		}

		if (out_body_b_points) {
			JointGizmosDrawer::draw_circle(
					static_cast<Vector3::Axis>(ax),
					BODY_B_RADIUS,
					in_offset_arg,
					JointGizmosDrawer::look_body_toward(static_cast<Vector3::Axis>(ax), in_trs_joint, in_trs_body_b),
					ll,
					ul,
					*out_body_b_points);
		}
	}

#undef ADD_VTX
}
