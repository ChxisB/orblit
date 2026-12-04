/**************************************************************************/
/*  physics_direct_space_state_planar.h                                       */

#pragma once

#include "core/variant/type_info.h"
#include "systems/physics_planar/physics_system_planar_types.h"
#include "systems/physics_planar/queries/physics_cast_motion_result_planar.h"
#include "systems/physics_planar/queries/physics_collide_shape_result_planar.h"
#include "systems/physics_planar/queries/physics_get_rest_info_result_planar.h"
#include "systems/physics_planar/queries/physics_intersect_point_result_planar.h"
#include "systems/physics_planar/queries/physics_intersect_ray_result_planar.h"
#include "systems/physics_planar/queries/physics_intersect_shape_result_planar.h"
#include "systems/physics_planar/queries/physics_point_query_parameters_planar.h"
#include "systems/physics_planar/queries/physics_ray_query_parameters_planar.h"
#include "systems/physics_planar/queries/physics_shape_query_parameters_planar.h"

class PhysicsDirectSpaceState2D : public Object {
	ORBLIT_CLASS(PhysicsDirectSpaceState2D, Object);

	Dictionary _intersect_ray(RequiredParam<PhysicsRayQueryParameters2D> in_ray_query);
	TypedArray<Dictionary> _intersect_point(RequiredParam<PhysicsPointQueryParameters2D> in_point_query, int in_max_results = 32);
	TypedArray<Dictionary> _intersect_shape(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, int in_max_results = 32);
	Vector<real_t> _cast_motion(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query);
	TypedArray<Vector2> _collide_shape(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, int in_max_results = 32);
	Dictionary _get_rest_info(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query);

	bool _intersect_ray_into(RequiredParam<PhysicsRayQueryParameters2D> in_ray_query, RequiredParam<PhysicsIntersectRayResult2D> in_result);
	bool _intersect_point_into(RequiredParam<PhysicsPointQueryParameters2D> in_point_query, RequiredParam<PhysicsIntersectPointResult2D> in_result);
	bool _intersect_shape_into(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, RequiredParam<PhysicsIntersectShapeResult2D> in_result);
	bool _cast_motion_into(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, RequiredParam<PhysicsCastMotionResult2D> in_result);
	bool _collide_shape_into(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, RequiredParam<PhysicsCollideShapeResult2D> in_result);
	bool _get_rest_info_into(RequiredParam<PhysicsShapeQueryParameters2D> in_shape_query, RequiredParam<PhysicsGetRestInfoResult2D> in_result);

protected:
	static void register_members();

public:
	virtual bool intersect_ray(const PS2DT::RayParameters &in_parameters, PS2DT::RayResult &out_result) = 0;
	virtual int intersect_point(const PS2DT::PointParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) = 0;
	virtual int intersect_shape(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) = 0;
	virtual bool cast_motion(const PS2DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe) = 0;
	virtual bool collide_shape(const PS2DT::ShapeParameters &in_parameters, Vector2 *out_results, int in_result_max, int &out_result_count) = 0;
	virtual bool rest_info(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeRestInfo *out_info_arg) = 0;

	PhysicsDirectSpaceState2D();
};
