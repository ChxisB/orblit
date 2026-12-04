/**************************************************************************/
/*  stage_fti_tests.h                                                     */

#pragma once

#include <cstdint>

class Entity3D;
class Entity;
struct Transform3D;
class StageFTI;

class StageFTITests {
	StageFTI &_fti;

	void debug_verify_failed(const Entity3D *in_node_arg, const Transform3D &in_test);

public:
	void update_dirty_nodes(Entity *in_node_arg, uint32_t in_current_half_frame, float in_interpolation_fraction, bool in_active, const Transform3D *in_parent_global_xform = nullptr, int in_depth = 0);
	void frame_update(Entity *in_root, uint32_t in_half_frame, float in_interpolation_fraction);

	StageFTITests(StageFTI &in_fti);
};
