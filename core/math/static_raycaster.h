/**************************************************************************/
/*  static_raycaster.h                                                    */

#pragma once

#include "core/object/ref_counted.h"

class StaticRaycaster : public RefCounted {
	ORBLIT_CLASS(StaticRaycaster, RefCounted)
protected:
	static Ref<StaticRaycaster> (*create_function)();

public:
	// Compatible with embree4 rays.
	struct alignas(16) Ray {
		const static unsigned int INVALID_GEOMETRY_ID = ((unsigned int)-1); // from rtcore_common.h

		/*! Default construction does nothing. */
		_FORCE_INLINE_ Ray() :
				geomID(INVALID_GEOMETRY_ID) {}

		/*! Constructs a ray from origin, direction, and ray segment. Near
		 *  has to be smaller than far. */
		_FORCE_INLINE_ Ray(const Vector3 &in_org,
				const Vector3 &in_dir_arg,
				float in_tnear = 0.0f,
				float in_tfar = Math::INF) :
				org(in_org),
				tnear(in_tnear),
				dir(in_dir_arg),
				time(0.0f),
				tfar(in_tfar),
				mask(-1),
				u(0.0),
				v(0.0),
				primID(INVALID_GEOMETRY_ID),
				geomID(INVALID_GEOMETRY_ID),
				instID(INVALID_GEOMETRY_ID) {}

		/*! Tests if we hit something. */
		_FORCE_INLINE_ explicit operator bool() const { return geomID != INVALID_GEOMETRY_ID; }

	public:
		Vector3 org; //!< Ray origin + tnear
		float tnear; //!< Start of ray segment
		Vector3 dir; //!< Ray direction + tfar
		float time; //!< Time of this ray for motion blur.
		float tfar; //!< End of ray segment
		unsigned int mask; //!< used to mask out objects during traversal
		unsigned int id; //!< ray ID
		unsigned int flags; //!< ray flags

		Vector3 normal; //!< Not normalized geometry normal
		float u; //!< Barycentric u coordinate of hit
		float v; //!< Barycentric v coordinate of hit
		unsigned int primID; //!< primitive ID
		unsigned int geomID; //!< geometry ID
		unsigned int instID; //!< instance ID
	};

	virtual bool intersect(Ray &in_ray) = 0;
	virtual void intersect(Vector<Ray> &out_rays) = 0;

	virtual void add_mesh(const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg, unsigned int in_id_arg) = 0;
	virtual void commit() = 0;

	virtual void set_mesh_filter(const HashSet<int> &in_mesh_ids) = 0;
	virtual void clear_mesh_filter() = 0;

	static Ref<StaticRaycaster> create();
};
