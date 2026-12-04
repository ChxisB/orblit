/**************************************************************************/
/*  nav_agent_planar.h                                                        */

#pragma once

#include "nav_rid_planar.h"

#include "core/containers/self_list.h"
#include "core/math/vector2.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "systems/navigation_planar/navigation_constants_planar.h"

#include <Agent2d.h>

class NavMap2D;

class NavAgent2D : public NavRid2D {
	Vector2 position;
	Vector2 target_position;
	Vector2 velocity;
	Vector2 velocity_forced;
	real_t radius = NavigationDefaults2D::AVOIDANCE_AGENT_RADIUS;
	real_t max_speed = NavigationDefaults2D::AVOIDANCE_AGENT_MAX_SPEED;
	real_t time_horizon_agents = NavigationDefaults2D::AVOIDANCE_AGENT_TIME_HORIZON_AGENTS;
	real_t time_horizon_obstacles = NavigationDefaults2D::AVOIDANCE_AGENT_TIME_HORIZON_OBSTACLES;
	int max_neighbors = NavigationDefaults2D::AVOIDANCE_AGENT_MAX_NEIGHBORS;
	real_t neighbor_distance = NavigationDefaults2D::AVOIDANCE_AGENT_NEIGHBOR_DISTANCE;
	Vector2 safe_velocity;
	bool clamp_speed = true; // Experimental, clamps velocity to max_speed.

	NavMap2D *map = nullptr;

	RVO2D::Agent2D rvo_agent;
	bool avoidance_enabled = false;

	uint32_t avoidance_layers = 1;
	uint32_t avoidance_mask = 1;
	real_t avoidance_priority = 1.0;

	Callable avoidance_callback;

	bool agent_dirty = true;

	uint32_t last_map_iteration_id = 0;
	bool paused = false;

	SelfList<NavAgent2D> sync_dirty_request_list_element;

public:
	NavAgent2D();
	~NavAgent2D();

	void set_avoidance_enabled(bool in_enabled);
	bool is_avoidance_enabled() { return avoidance_enabled; }

	void set_map(NavMap2D *in_map);
	NavMap2D *get_map() { return map; }

	bool is_map_changed();

	RVO2D::Agent2D *get_rvo_agent() { return &rvo_agent; }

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

	void set_max_speed(real_t in_max_speed);
	real_t get_max_speed() const { return max_speed; }

	void set_position(const Vector2 &in_position);
	Vector2 get_position() const { return position; }

	void set_target_position(const Vector2 &in_target_position);
	Vector2 get_target_position() const { return target_position; }

	void set_velocity(const Vector2 &in_velocity);
	Vector2 get_velocity() const { return velocity; }

	void set_velocity_forced(const Vector2 &in_velocity);
	Vector2 get_velocity_forced() const { return velocity_forced; }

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
