/**************************************************************************/
/*  test_csg_shape.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/
/* Copyright (c) 2026-present Chris Beckett and Orblit Engine             */
/* contributors.                                                          */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_csg_shape)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_CSG_ENABLED

#include "core/object/message_queue.h"
#include "scene/spatial/path_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_tools.h"

#include "modules/world/csg/csg_shape.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

namespace TestCSGShape {

// Runs the rebuild that a change to a shape leaves queued.
static void rebuild() {
	MessageQueue::get_singleton()->flush();
}

#ifndef PHYSICS_SPATIAL_DISABLED
TEST_CASE("[Stage][CSG] A moved shape takes its collision body with it") {
	CSGBox3D *box = heap_new(CSGBox3D);
	box->set_use_collision(true);
	Stage::get_singleton()->get_root()->add_child(box);
	rebuild();

	box->set_position(Vector3(5, 0, 0));
	Stage::get_singleton()->flush_transform_notifications();

	const RID body = box->_get_root_collision_instance();
	const Transform3D at = PhysicsSystem3D::get_singleton()->body_get_state(body, PS3DE::BODY_STATE_TRANSFORM);
	CHECK(at.origin == Vector3(5, 0, 0));

	heap_delete(box);
}
#endif // PHYSICS_SPATIAL_DISABLED

TEST_CASE("[Stage][CSG] A child changed while hidden still builds once it leaves") {
	Window *root = Stage::get_singleton()->get_root();
	CSGCombiner3D *combiner = heap_new(CSGCombiner3D);
	CSGBox3D *box = heap_new(CSGBox3D);
	combiner->add_child(box);
	root->add_child(combiner);
	rebuild();

	box->set_visible(false);
	box->set_size(Vector3(2, 2, 2));
	rebuild();
	combiner->remove_child(box);
	root->add_child(box);
	rebuild();

	CHECK(box->bake_static_mesh().is_valid());

	heap_delete(box);
	heap_delete(combiner);
}

TEST_CASE("[Stage][CSG] A path can leave the stage and come back") {
	CSGPolygon3D *polygon = heap_new(CSGPolygon3D);
	Path3D *path = heap_new(Path3D);
	Ref<Curve3D> curve;
	curve.instantiate();
	curve->add_point(Vector3(0, 0, 0));
	curve->add_point(Vector3(0, 0, 4));
	path->set_curve(curve);

	polygon->add_child(path);
	polygon->set_mode(CSGPolygon3D::MODE_PATH);
	polygon->set_path_node(EntityPath(String(path->get_name())));
	Stage::get_singleton()->get_root()->add_child(polygon);
	polygon->set_path_node(polygon->get_path_to(path));
	rebuild();

	ErrorDetector errors;
	polygon->remove_child(path);
	polygon->add_child(path);
	polygon->set_path_interval(0.5);
	rebuild();

	CHECK_FALSE(errors.has_error);

	heap_delete(polygon);
}

} // namespace TestCSGShape

#endif // MODULE_CSG_ENABLED
