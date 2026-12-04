/**************************************************************************/
/*  navigation_path_query_result_spatial.cpp                                   */

#include "navigation_path_query_result_spatial.h"

#include "core/object/class_registry.h"

void NavigationPathQueryResult3D::set_path(const Vector<Vector3> &in_path) {
	path = in_path;
}

const Vector<Vector3> &NavigationPathQueryResult3D::get_path() const {
	return path;
}

void NavigationPathQueryResult3D::set_path_types(const Vector<int32_t> &in_path_types) {
	path_types = in_path_types;
}

const Vector<int32_t> &NavigationPathQueryResult3D::get_path_types() const {
	return path_types;
}

void NavigationPathQueryResult3D::set_path_rids(const TypedArray<RID> &in_path_rids) {
	path_rids = in_path_rids;
}

TypedArray<RID> NavigationPathQueryResult3D::get_path_rids() const {
	return path_rids;
}

void NavigationPathQueryResult3D::set_path_owner_ids(const Vector<int64_t> &in_path_owner_ids) {
	path_owner_ids = in_path_owner_ids;
}

const Vector<int64_t> &NavigationPathQueryResult3D::get_path_owner_ids() const {
	return path_owner_ids;
}

void NavigationPathQueryResult3D::reset() {
	path.clear();
	path_types.clear();
	path_rids.clear();
	path_owner_ids.clear();
}

void NavigationPathQueryResult3D::set_data(const LocalVector<Vector3> &in_path, const LocalVector<int32_t> &in_path_types, const LocalVector<RID> &in_path_rids, const LocalVector<int64_t> &in_path_owner_ids) {
	path.clear();
	path_types.clear();
	path_rids.clear();
	path_owner_ids.clear();

	{
		path.resize(in_path.size());
		Vector3 *w = path.ptrw();
		const Vector3 *r = in_path.ptr();
		for (uint32_t i = 0; i < in_path.size(); i++) {
			w[i] = r[i];
		}
	}

	{
		path_types.resize(in_path_types.size());
		int32_t *w = path_types.ptrw();
		const int32_t *r = in_path_types.ptr();
		for (uint32_t i = 0; i < in_path_types.size(); i++) {
			w[i] = r[i];
		}
	}

	{
		path_rids.resize(in_path_rids.size());
		for (uint32_t i = 0; i < in_path_rids.size(); i++) {
			path_rids[i] = in_path_rids[i];
		}
	}

	{
		path_owner_ids.resize(in_path_owner_ids.size());
		int64_t *w = path_owner_ids.ptrw();
		const int64_t *r = in_path_owner_ids.ptr();
		for (uint32_t i = 0; i < in_path_owner_ids.size(); i++) {
			w[i] = r[i];
		}
	}
}

void NavigationPathQueryResult3D::set_path_length(float in_length_arg) {
	path_length = in_length_arg;
}

float NavigationPathQueryResult3D::get_path_length() const {
	return path_length;
}

void NavigationPathQueryResult3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_path", "path"), &NavigationPathQueryResult3D::set_path);
	ClassRegistry::bind_method(D_METHOD("get_path"), &NavigationPathQueryResult3D::get_path);

	ClassRegistry::bind_method(D_METHOD("set_path_types", "path_types"), &NavigationPathQueryResult3D::set_path_types);
	ClassRegistry::bind_method(D_METHOD("get_path_types"), &NavigationPathQueryResult3D::get_path_types);

	ClassRegistry::bind_method(D_METHOD("set_path_rids", "path_rids"), &NavigationPathQueryResult3D::set_path_rids);
	ClassRegistry::bind_method(D_METHOD("get_path_rids"), &NavigationPathQueryResult3D::get_path_rids);

	ClassRegistry::bind_method(D_METHOD("set_path_owner_ids", "path_owner_ids"), &NavigationPathQueryResult3D::set_path_owner_ids);
	ClassRegistry::bind_method(D_METHOD("get_path_owner_ids"), &NavigationPathQueryResult3D::get_path_owner_ids);

	ClassRegistry::bind_method(D_METHOD("set_path_length", "length"), &NavigationPathQueryResult3D::set_path_length);
	ClassRegistry::bind_method(D_METHOD("get_path_length"), &NavigationPathQueryResult3D::get_path_length);

	ClassRegistry::bind_method(D_METHOD("reset"), &NavigationPathQueryResult3D::reset);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "path"), "set_path", "get_path");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "path_types"), "set_path_types", "get_path_types");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "path_rids", PROPERTY_HINT_ARRAY_TYPE, "RID"), "set_path_rids", "get_path_rids");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT64_ARRAY, "path_owner_ids"), "set_path_owner_ids", "get_path_owner_ids");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_length"), "set_path_length", "get_path_length");

	BIND_ENUM_VALUE(PATH_SEGMENT_TYPE_REGION);
	BIND_ENUM_VALUE(PATH_SEGMENT_TYPE_LINK);
}
