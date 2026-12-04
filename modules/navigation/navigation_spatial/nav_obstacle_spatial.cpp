/**************************************************************************/
/*  nav_obstacle_spatial.cpp                                                   */

#include "nav_obstacle_spatial.h"

#include "nav_agent_spatial.h"
#include "nav_map_spatial.h"

void NavObstacle3D::set_agent(NavAgent3D *in_agent) {
	if (agent == in_agent) {
		return;
	}

	agent = in_agent;

	internal_update_agent();

	request_sync();
}

void NavObstacle3D::set_avoidance_enabled(bool in_enabled) {
	if (avoidance_enabled == in_enabled) {
		return;
	}

	avoidance_enabled = in_enabled;
	obstacle_dirty = true;

	internal_update_agent();

	request_sync();
}

void NavObstacle3D::set_use_3d_avoidance(bool in_enabled) {
	if (use_3d_avoidance == in_enabled) {
		return;
	}

	use_3d_avoidance = in_enabled;
	obstacle_dirty = true;

	if (agent) {
		agent->set_use_3d_avoidance(use_3d_avoidance);
	}

	request_sync();
}

void NavObstacle3D::set_map(NavMap3D *in_map) {
	if (map == in_map) {
		return;
	}

	cancel_sync_request();

	if (map) {
		map->remove_obstacle(this);
		if (agent) {
			agent->set_map(nullptr);
		}
	}

	map = in_map;
	obstacle_dirty = true;

	if (map) {
		map->add_obstacle(this);
		internal_update_agent();

		request_sync();
	}
}

void NavObstacle3D::set_position(const Vector3 in_position) {
	if (position == in_position) {
		return;
	}

	position = in_position;
	obstacle_dirty = true;

	if (agent) {
		agent->set_position(position);
	}

	request_sync();
}

void NavObstacle3D::set_radius(real_t in_radius) {
	if (radius == in_radius) {
		return;
	}

	radius = in_radius;

	if (agent) {
		agent->set_radius(radius);
	}
}

void NavObstacle3D::set_height(const real_t in_height_arg) {
	if (height == in_height_arg) {
		return;
	}

	height = in_height_arg;
	obstacle_dirty = true;

	if (agent) {
		agent->set_height(height);
	}

	request_sync();
}

void NavObstacle3D::set_velocity(const Vector3 in_velocity) {
	velocity = in_velocity;

	if (agent) {
		agent->set_velocity(velocity);
	}
}

void NavObstacle3D::set_vertices(const Vector<Vector3> &in_vertices) {
	if (vertices == in_vertices) {
		return;
	}

	vertices = in_vertices;
	obstacle_dirty = true;

	request_sync();
}

bool NavObstacle3D::is_map_changed() {
	if (map) {
		bool is_changed = map->get_iteration_id() != last_map_iteration_id;
		last_map_iteration_id = map->get_iteration_id();
		return is_changed;
	} else {
		return false;
	}
}

void NavObstacle3D::set_avoidance_layers(uint32_t in_layers) {
	if (avoidance_layers == in_layers) {
		return;
	}

	avoidance_layers = in_layers;
	obstacle_dirty = true;

	if (agent) {
		agent->set_avoidance_layers(avoidance_layers);
	}

	request_sync();
}

bool NavObstacle3D::is_dirty() const {
	return obstacle_dirty;
}

void NavObstacle3D::sync() {
	obstacle_dirty = false;
}

void NavObstacle3D::internal_update_agent() {
	if (agent) {
		agent->set_neighbor_distance(0.0);
		agent->set_max_neighbors(0.0);
		agent->set_time_horizon_agents(0.0);
		agent->set_time_horizon_obstacles(0.0);
		agent->set_avoidance_mask(0.0);
		agent->set_neighbor_distance(0.0);
		agent->set_avoidance_priority(1.0);
		agent->set_map(map);
		agent->set_paused(paused);
		agent->set_radius(radius);
		agent->set_height(height);
		agent->set_position(position);
		agent->set_avoidance_layers(avoidance_layers);
		agent->set_avoidance_enabled(avoidance_enabled);
		agent->set_use_3d_avoidance(use_3d_avoidance);
	}
}

void NavObstacle3D::set_paused(bool in_paused) {
	if (paused == in_paused) {
		return;
	}

	paused = in_paused;

	if (map) {
		if (paused) {
			map->remove_obstacle(this);
		} else {
			map->add_obstacle(this);
		}
	}
	internal_update_agent();
}

bool NavObstacle3D::get_paused() const {
	return paused;
}

void NavObstacle3D::request_sync() {
	if (map && !sync_dirty_request_list_element.in_list()) {
		map->add_obstacle_sync_dirty_request(&sync_dirty_request_list_element);
	}
}

void NavObstacle3D::cancel_sync_request() {
	if (map && sync_dirty_request_list_element.in_list()) {
		map->remove_obstacle_sync_dirty_request(&sync_dirty_request_list_element);
	}
}

NavObstacle3D::NavObstacle3D() :
		sync_dirty_request_list_element(this) {
}

NavObstacle3D::~NavObstacle3D() {
	cancel_sync_request();
}
