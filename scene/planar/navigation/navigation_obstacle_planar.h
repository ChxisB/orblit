/**************************************************************************/
/*  navigation_obstacle_planar.h                                              */

#pragma once

#include "scene/planar/entity_planar.h"

class NavigationPolygon;
class NavigationMeshSourceGeometryData2D;

class NavigationObstacle2D : public Entity2D {
	ORBLIT_CLASS(NavigationObstacle2D, Entity2D);

	RID obstacle;
	RID map_before_pause;
	RID map_override;
	RID map_current;

	real_t radius = 0.0;

	Vector<Vector2> vertices;
	bool vertices_are_clockwise = true;
	bool vertices_are_valid = true;

	bool avoidance_enabled = true;
	uint32_t avoidance_layers = 1;

	Transform2D previous_transform;

	Vector2 velocity;
	Vector2 previous_velocity;
	bool velocity_submitted = false;

	bool affect_navigation_mesh = false;
	bool carve_navigation_mesh = false;

#ifdef DEBUG_ENABLED
private:
	RID debug_canvas_item;
	RID debug_mesh_rid;

	void _update_fake_agent_radius_debug();
	void _update_static_obstacle_debug();
#endif // DEBUG_ENABLED

protected:
	static void register_members();
	void _notification(int in_what);

public:
	NavigationObstacle2D();
	virtual ~NavigationObstacle2D();

	RID get_rid() const { return obstacle; }

	void set_avoidance_enabled(bool in_enabled);
	bool get_avoidance_enabled() const;

	void set_navigation_map(RID in_navigation_map);
	RID get_navigation_map() const;

	void set_radius(real_t in_radius);
	real_t get_radius() const { return radius; }

	void set_vertices(const Vector<Vector2> &in_vertices);
	const Vector<Vector2> &get_vertices() const { return vertices; }

	bool are_vertices_clockwise() const { return vertices_are_clockwise; }
	bool are_vertices_valid() const { return vertices_are_valid; }

	void set_avoidance_layers(uint32_t in_layers);
	uint32_t get_avoidance_layers() const;

	void set_avoidance_mask(uint32_t in_mask_arg);
	uint32_t get_avoidance_mask() const;

	void set_avoidance_layer_value(int in_layer_number, bool in_value);
	bool get_avoidance_layer_value(int in_layer_number) const;

	void set_velocity(const Vector2 in_velocity);
	Vector2 get_velocity() const { return velocity; }

	void _avoidance_done(Vector3 in_new_velocity); // Dummy

	void set_affect_navigation_mesh(bool in_enabled);
	bool get_affect_navigation_mesh() const;

	void set_carve_navigation_mesh(bool in_enabled);
	bool get_carve_navigation_mesh() const;

	PackedStringArray get_configuration_warnings() const override;

private:
	static Callable _navmesh_source_geometry_parsing_callback;
	static RID _navmesh_source_geometry_parser;

public:
	static void navmesh_parse_init();
	static void navmesh_parse_source_geometry(const Ref<NavigationPolygon> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData2D> in_source_geometry_data, Entity *in_node_arg);

private:
	void _update_map(RID in_map);
	void _update_position(const Vector2 in_position);
	void _update_transform();
};
