/**************************************************************************/
/*  jolt_shape_spatial.h                                                       */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/rid.h"
#include "core/math/aabb.h"
#include "core/os/mutex.h"
#include "core/variant/variant.h"
#include "systems/physics_spatial/physics_system_spatial_enums.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/Shape.h>

class JoltShapedObject3D;

class JoltShape3D {
protected:
	HashMap<JoltShapedObject3D *, int> ref_counts_by_owner;
	Mutex jolt_ref_mutex;
	RID rid;
	JPH::ShapeRefC jolt_ref;

	virtual JPH::ShapeRefC _build() const = 0;

	String _owners_to_string() const;

public:
	typedef PS3DE::ShapeType ShapeType;

	virtual ~JoltShape3D() = 0;

	RID get_rid() const { return rid; }
	void set_rid(const RID &in_rid) { rid = in_rid; }

	void add_owner(JoltShapedObject3D *in_owner);
	void remove_owner(JoltShapedObject3D *in_owner);
	void remove_self();

	virtual ShapeType get_type() const = 0;
	virtual bool is_convex() const = 0;
	virtual bool has_back_face_collision() const = 0;

	virtual Variant get_data() const = 0;
	virtual void set_data(const Variant &in_data_arg) = 0;

	virtual float get_margin() const = 0;
	virtual void set_margin(float in_margin) = 0;

	virtual AABB get_aabb() const = 0;

	float get_solver_bias() const;
	void set_solver_bias(float in_bias);

	JPH::ShapeRefC try_build();

	void destroy();

	const JPH::Shape *get_jolt_ref() const { return jolt_ref; }

	static JPH::ShapeRefC with_scale(const JPH::Shape *in_shape, const Vector3 &in_scale);
	static JPH::ShapeRefC with_basis_origin(const JPH::Shape *in_shape, const Basis &in_basis, const Vector3 &in_origin);
	static JPH::ShapeRefC with_center_of_mass_offset(const JPH::Shape *in_shape, const Vector3 &in_offset_arg);
	static JPH::ShapeRefC with_center_of_mass(const JPH::Shape *in_shape, const Vector3 &in_center_of_mass);
	static JPH::ShapeRefC with_instance_overrides(const JPH::Shape *in_shape, uint64_t in_user_data, bool in_object_has_back_face_collision, bool in_shape_has_back_face_collision);
	static JPH::ShapeRefC without_custom_shapes(const JPH::Shape *in_shape);

	static Vector3 make_scale_valid(const JPH::Shape *in_shape, const Vector3 &in_scale);
	static bool is_scale_valid(const Vector3 &in_scale, const Vector3 &in_valid_scale, real_t in_tolerance = 0.01f);
};

#ifdef DEBUG_ENABLED

#define JOLT_ENSURE_SCALE_NOT_ZERO(m_transform, m_msg) \
	if (unlikely((m_transform).basis.determinant() == 0.0f)) { \
		PRINT_WARNING(vformat("%s " \
							  "The basis of the transform was singular, which is not supported by Jolt Physics. " \
							  "This is likely caused by one or more axes having a scale of zero. " \
							  "The basis (and thus its scale) will be treated as identity.", \
				m_msg)); \
\
		(m_transform).basis = Basis(); \
	} else \
		((void)0)

#define ERR_PRINT_INVALID_SCALE_MSG(m_scale, m_valid_scale, m_msg) \
	if (unlikely(!JoltShape3D::is_scale_valid(m_scale, valid_scale))) { \
		PRINT_ERROR(vformat("%s " \
							"A scale of %v is not supported by Jolt Physics for this shape/body. " \
							"The scale will instead be treated as %v.", \
				m_msg, m_scale, valid_scale)); \
	} else \
		((void)0)

#else

#define JOLT_ENSURE_SCALE_NOT_ZERO(m_transform, m_msg)

#define ERR_PRINT_INVALID_SCALE_MSG(m_scale, m_valid_scale, m_msg)

#endif

#define JOLT_ENSURE_SCALE_VALID(m_shape, m_scale, m_msg) \
	if (true) { \
		const Vector3 valid_scale = JoltShape3D::make_scale_valid(m_shape, m_scale); \
		ERR_PRINT_INVALID_SCALE_MSG(m_scale, valid_scale, m_msg); \
		(m_scale) = valid_scale; \
	} else \
		((void)0)
