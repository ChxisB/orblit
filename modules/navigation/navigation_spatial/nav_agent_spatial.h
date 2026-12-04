/**************************************************************************/
/*  nav_agent_spatial.h                                                        */

#pragma once

#include "nav_rid_spatial.h"

#include "core/containers/self_list.h"
#include "core/math/vector3.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "systems/navigation_spatial/navigation_constants_spatial.h"

#include <Agent2d.h>
#include <Agent3d.h>

class NavMap3D;

class NavAgent3D : public NavRid3D {
	Vector3 position;
	Vector3 target_position;
	Vector3 velocity;
	Vector3 velocity_forced;
	real_t height = NavigationDefaults3D::AVOIDANCE_AGENT_HEIGHT;
	real_t radius = NavigationDefaults3D::AVOIDANCE_AGENT_RADIUS;
	real_t max_speed = NavigationDefaults3D::AVOIDANCE_AGENT_MAX_SPEED;
	real_t time_horizon_agents = NavigationDefaults3D::AVOIDANCE_AGENT_TIME_HORIZON_AGENTS;
	real_t time_horizon_obstacles = NavigationDefaults3D::AVOIDANCE_AGENT_TIME_HORIZON_OBSTACLES;
	int max_neighbors = NavigationDefaults3D::AVOIDANCE_AGENT_MAX_NEIGHBORS;
	real_t neighbor_distance = NavigationDefaults3D::AVOIDANCE_AGENT_NEIGHBOR_DISTANCE;
	Vector3 safe_velocity;
	bool clamp_speed = true; // Experimental, clamps velocity to max_speed.

	NavMap3D *map = nullptr;

	RVO2D::Agent2D rvo_agent_2d;
	RVO3D::Agent3D rvo_agent_3d;
	bool use_3d_avoidance = false;
	bool avoidance_enabled = false;

	uint32_t avoidance_layers = 1;
	uint32_t avoidance_mask = 1;
	real_t avoidance_priority = 1.0;

	Callable avoidance_callback;

	bool agent_dirty = true;

	uint32_t last_map_iteration_id = 0;
	bool paused = false;

	SelfList<NavAgent3D> sync_dirty_request_list_element;

public:
	NavAgent3D();
	~NavAgent3D();

	void set_avoidance_enabled(bool in_enabled);
	bool is_avoidance_enabled() { return avoidance_enabled; }

	void set_use_3d_avoidance(bool in_enabled);
	bool get_use_3d_avoidance() { return use_3d_avoidance; }

	void set_map(NavMap3D *in_map);
	NavMap3D *get_map() { return map; }

	bool is_map_changed();

	RVO2D::Agent2D *get_rvo_agent_2d() { return &rvo_agent_2d; }
	RVO3D::Agent3D *get_rvo_agent_3d() { return &rvo_agent_3d; }

	void set_avoidance_callback(Callable in_callback);
	bool has_avoidance_callback() const;

	void dispatch_avoidance_callback();

	void set_neighbor_distance(real_t in_neighbor_distance);
	real_t get_neighbor_distance() const { return neighbor_distance; }

	void set_max_neighbors(int in_max_neighbors);
	int get_max_neighbors() const { return max_neighbors; }

	void set_time_horizon_agents(real_t in_time_horizon);
	real_t get_time_horizon_agents() const { return time_horizon_agents; }

	void set_time_horizon_obstacles(real_t in_time_horizon);
	real_t get_time_horizon_obstacles() const { return time_horizon_obstacles; }

	void set_radius(real_t in_radius);
	real_t get_radius() const { return radius; }

	void set_height(real_t in_height_arg);
	real_t get_height() const { return height; }

	void set_max_speed(real_t in_max_speed);
	real_t get_max_speed() const { return max_speed; }

	void set_position(const Vector3 in_position);
	const Vector3 &get_position() const { return position; }

	void set_target_position(const Vector3 in_target_position);
	const Vector3 &get_target_position() const { return target_position; }

	void set_velocity(const Vector3 in_velocity);
	const Vector3 &get_velocity() const { return velocity; }

	void set_velocity_forced(const Vector3 in_velocity);
	const Vector3 &get_velocity_forced() const { return velocity_forced; }

	void set_avoidance_layers(uint32_t in_layers);
	uint32_t get_avoidance_layers() const { return avoidance_layers; }

	void set_avoidance_mask(uint32_t in_mask_arg);
	uint32_t get_avoidance_mask() const { return avoidance_mask; }

	void set_avoidance_priority(real_t in_priority);
	real_t get_avoidance_priority() const { return avoidance_priority; }

	void set_paused(bool in_paused);
	bool get_paused() const;

	bool is_dirty() const;
	void sync();
	void request_sync();
	void cancel_sync_request();

	// Updates this agent with rvo data after the rvo simulation avoidance step.
	void update();

	// RVO debug data from the last frame update.
	const Dictionary get_avoidance_data() const;

private:
	void _update_rvo_agent_properties();
};
