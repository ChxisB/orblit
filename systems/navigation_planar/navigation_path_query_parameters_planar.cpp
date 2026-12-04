/**************************************************************************/
/*  navigation_path_query_parameters_planar.cpp                               */

#include "navigation_path_query_parameters_planar.h"

#include "core/object/class_registry.h"
#include "core/variant/typed_array.h"

void NavigationPathQueryParameters2D::set_pathfinding_algorithm(const NavigationPathQueryParameters2D::PathfindingAlgorithm in_pathfinding_algorithm) {
	pathfinding_algorithm = in_pathfinding_algorithm;
}

NavigationPathQueryParameters2D::PathfindingAlgorithm NavigationPathQueryParameters2D::get_pathfinding_algorithm() const {
	return pathfinding_algorithm;
}

void NavigationPathQueryParameters2D::set_path_postprocessing(const NavigationPathQueryParameters2D::PathPostProcessing in_path_postprocessing) {
	path_postprocessing = in_path_postprocessing;
}

NavigationPathQueryParameters2D::PathPostProcessing NavigationPathQueryParameters2D::get_path_postprocessing() const {
	return path_postprocessing;
}

void NavigationPathQueryParameters2D::set_map(RID in_map) {
	map = in_map;
}

RID NavigationPathQueryParameters2D::get_map() const {
	return map;
}

void NavigationPathQueryParameters2D::set_start_position(Vector2 in_start_position) {
	start_position = in_start_position;
}

Vector2 NavigationPathQueryParameters2D::get_start_position() const {
	return start_position;
}

void NavigationPathQueryParameters2D::set_target_position(Vector2 in_target_position) {
	target_position = in_target_position;
}

Vector2 NavigationPathQueryParameters2D::get_target_position() const {
	return target_position;
}

void NavigationPathQueryParameters2D::set_navigation_layers(uint32_t in_navigation_layers) {
	navigation_layers = in_navigation_layers;
}

uint32_t NavigationPathQueryParameters2D::get_navigation_layers() const {
	return navigation_layers;
}

void NavigationPathQueryParameters2D::set_metadata_flags(BitField<NavigationPathQueryParameters2D::PathMetadataFlags> in_flags_arg) {
	metadata_flags = (int64_t)in_flags_arg;
}

BitField<NavigationPathQueryParameters2D::PathMetadataFlags> NavigationPathQueryParameters2D::get_metadata_flags() const {
	return (int64_t)metadata_flags;
}

void NavigationPathQueryParameters2D::set_simplify_path(bool in_enabled) {
	simplify_path = in_enabled;
}

bool NavigationPathQueryParameters2D::get_simplify_path() const {
	return simplify_path;
}

void NavigationPathQueryParameters2D::set_simplify_epsilon(real_t in_epsilon) {
	simplify_epsilon = MAX(0.0, in_epsilon);
}

real_t NavigationPathQueryParameters2D::get_simplify_epsilon() const {
	return simplify_epsilon;
}

void NavigationPathQueryParameters2D::set_included_regions(const TypedArray<RID> &in_regions) {
	_included_regions.resize(in_regions.size());
	for (uint32_t i = 0; i < _included_regions.size(); i++) {
		_included_regions[i] = in_regions[i];
	}
}

TypedArray<RID> NavigationPathQueryParameters2D::get_included_regions() const {
	TypedArray<RID> out_regions;
	out_regions.resize(_included_regions.size());
	for (uint32_t i = 0; i < _included_regions.size(); i++) {
		out_regions[i] = _included_regions[i];
	}
	return out_regions;
}

void NavigationPathQueryParameters2D::set_excluded_regions(const TypedArray<RID> &in_regions) {
	_excluded_regions.resize(in_regions.size());
	for (uint32_t i = 0; i < _excluded_regions.size(); i++) {
		_excluded_regions[i] = in_regions[i];
	}
}

TypedArray<RID> NavigationPathQueryParameters2D::get_excluded_regions() const {
	TypedArray<RID> out_regions;
	out_regions.resize(_excluded_regions.size());
	for (uint32_t i = 0; i < _excluded_regions.size(); i++) {
		out_regions[i] = _excluded_regions[i];
	}
	return out_regions;
}

void NavigationPathQueryParameters2D::set_path_return_max_length(float in_length_arg) {
	path_return_max_length = MAX(0.0, in_length_arg);
}

float NavigationPathQueryParameters2D::get_path_return_max_length() const {
	return path_return_max_length;
}

void NavigationPathQueryParameters2D::set_path_return_max_radius(float in_radius) {
	path_return_max_radius = MAX(0.0, in_radius);
}

float NavigationPathQueryParameters2D::get_path_return_max_radius() const {
	return path_return_max_radius;
}

void NavigationPathQueryParameters2D::set_path_search_max_polygons(int in_max_polygons) {
	path_search_max_polygons = in_max_polygons;
}

int NavigationPathQueryParameters2D::get_path_search_max_polygons() const {
	return path_search_max_polygons;
}

void NavigationPathQueryParameters2D::set_path_search_max_distance(float in_distance) {
	path_search_max_distance = MAX(0.0, in_distance);
}

float NavigationPathQueryParameters2D::get_path_search_max_distance() const {
	return path_search_max_distance;
}

void NavigationPathQueryParameters2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_pathfinding_algorithm", "pathfinding_algorithm"), &NavigationPathQueryParameters2D::set_pathfinding_algorithm);
	ClassRegistry::bind_method(D_METHOD("get_pathfinding_algorithm"), &NavigationPathQueryParameters2D::get_pathfinding_algorithm);

	ClassRegistry::bind_method(D_METHOD("set_path_postprocessing", "path_postprocessing"), &NavigationPathQueryParameters2D::set_path_postprocessing);
	ClassRegistry::bind_method(D_METHOD("get_path_postprocessing"), &NavigationPathQueryParameters2D::get_path_postprocessing);

	ClassRegistry::bind_method(D_METHOD("set_map", "map"), &NavigationPathQueryParameters2D::set_map);
	ClassRegistry::bind_method(D_METHOD("get_map"), &NavigationPathQueryParameters2D::get_map);

	ClassRegistry::bind_method(D_METHOD("set_start_position", "start_position"), &NavigationPathQueryParameters2D::set_start_position);
	ClassRegistry::bind_method(D_METHOD("get_start_position"), &NavigationPathQueryParameters2D::get_start_position);

	ClassRegistry::bind_method(D_METHOD("set_target_position", "target_position"), &NavigationPathQueryParameters2D::set_target_position);
	ClassRegistry::bind_method(D_METHOD("get_target_position"), &NavigationPathQueryParameters2D::get_target_position);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layers", "navigation_layers"), &NavigationPathQueryParameters2D::set_navigation_layers);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layers"), &NavigationPathQueryParameters2D::get_navigation_layers);

	ClassRegistry::bind_method(D_METHOD("set_metadata_flags", "flags"), &NavigationPathQueryParameters2D::set_metadata_flags);
	ClassRegistry::bind_method(D_METHOD("get_metadata_flags"), &NavigationPathQueryParameters2D::get_metadata_flags);

	ClassRegistry::bind_method(D_METHOD("set_simplify_path", "enabled"), &NavigationPathQueryParameters2D::set_simplify_path);
	ClassRegistry::bind_method(D_METHOD("get_simplify_path"), &NavigationPathQueryParameters2D::get_simplify_path);

	ClassRegistry::bind_method(D_METHOD("set_simplify_epsilon", "epsilon"), &NavigationPathQueryParameters2D::set_simplify_epsilon);
	ClassRegistry::bind_method(D_METHOD("get_simplify_epsilon"), &NavigationPathQueryParameters2D::get_simplify_epsilon);

	ClassRegistry::bind_method(D_METHOD("set_included_regions", "regions"), &NavigationPathQueryParameters2D::set_included_regions);
	ClassRegistry::bind_method(D_METHOD("get_included_regions"), &NavigationPathQueryParameters2D::get_included_regions);

	ClassRegistry::bind_method(D_METHOD("set_excluded_regions", "regions"), &NavigationPathQueryParameters2D::set_excluded_regions);
	ClassRegistry::bind_method(D_METHOD("get_excluded_regions"), &NavigationPathQueryParameters2D::get_excluded_regions);

	ClassRegistry::bind_method(D_METHOD("set_path_return_max_length", "length"), &NavigationPathQueryParameters2D::set_path_return_max_length);
	ClassRegistry::bind_method(D_METHOD("get_path_return_max_length"), &NavigationPathQueryParameters2D::get_path_return_max_length);

	ClassRegistry::bind_method(D_METHOD("set_path_return_max_radius", "radius"), &NavigationPathQueryParameters2D::set_path_return_max_radius);
	ClassRegistry::bind_method(D_METHOD("get_path_return_max_radius"), &NavigationPathQueryParameters2D::get_path_return_max_radius);

	ClassRegistry::bind_method(D_METHOD("set_path_search_max_polygons", "max_polygons"), &NavigationPathQueryParameters2D::set_path_search_max_polygons);
	ClassRegistry::bind_method(D_METHOD("get_path_search_max_polygons"), &NavigationPathQueryParameters2D::get_path_search_max_polygons);

	ClassRegistry::bind_method(D_METHOD("set_path_search_max_distance", "distance"), &NavigationPathQueryParameters2D::set_path_search_max_distance);
	ClassRegistry::bind_method(D_METHOD("get_path_search_max_distance"), &NavigationPathQueryParameters2D::get_path_search_max_distance);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "map"), "set_map", "get_map");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "start_position"), "set_start_position", "get_start_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "target_position"), "set_target_position", "get_target_position");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "navigation_layers", PROPERTY_HINT_LAYERS_2D_NAVIGATION), "set_navigation_layers", "get_navigation_layers");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "pathfinding_algorithm", PROPERTY_HINT_ENUM, "AStar"), "set_pathfinding_algorithm", "get_pathfinding_algorithm");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_postprocessing", PROPERTY_HINT_ENUM, "Corridorfunnel,Edgecentered,None"), "set_path_postprocessing", "get_path_postprocessing");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "metadata_flags", PROPERTY_HINT_FLAGS, "Include Types,Include RIDs,Include Owners"), "set_metadata_flags", "get_metadata_flags");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "simplify_path"), "set_simplify_path", "get_simplify_path");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "simplify_epsilon"), "set_simplify_epsilon", "get_simplify_epsilon");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "excluded_regions", PROPERTY_HINT_ARRAY_TYPE, "RID"), "set_excluded_regions", "get_excluded_regions");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "included_regions", PROPERTY_HINT_ARRAY_TYPE, "RID"), "set_included_regions", "get_included_regions");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_return_max_length"), "set_path_return_max_length", "get_path_return_max_length");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_return_max_radius"), "set_path_return_max_radius", "get_path_return_max_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_search_max_polygons"), "set_path_search_max_polygons", "get_path_search_max_polygons");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_search_max_distance"), "set_path_search_max_distance", "get_path_search_max_distance");

	BIND_ENUM_VALUE(PATHFINDING_ALGORITHM_ASTAR);

	BIND_ENUM_VALUE(PATH_POSTPROCESSING_CORRIDORFUNNEL);
	BIND_ENUM_VALUE(PATH_POSTPROCESSING_EDGECENTERED);
	BIND_ENUM_VALUE(PATH_POSTPROCESSING_NONE);

	BIND_FLAG_VALUE(PATH_METADATA_INCLUDE_NONE);
	BIND_FLAG_VALUE(PATH_METADATA_INCLUDE_TYPES);
	BIND_FLAG_VALUE(PATH_METADATA_INCLUDE_RIDS);
	BIND_FLAG_VALUE(PATH_METADATA_INCLUDE_OWNERS);
	BIND_FLAG_VALUE(PATH_METADATA_INCLUDE_ALL);
}
