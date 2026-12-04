/**************************************************************************/
/*  stage_fti.cpp                                                         */

#ifndef SPATIAL_DISABLED

#include "stage_fti.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/transform_interpolator.h"
#include "core/os/os.h"
#include "scene/spatial/visual_instance_spatial.h"

#ifdef ORBLIT_SCENE_TREE_FTI_VERIFY
#include "scene/stage/stage_fti_tests.h"
#endif

#ifdef DEV_ENABLED

// Uncomment this to enable some slow extra DEV_ENABLED
// checks to ensure there aren't more than one object added to the lists.
// #define ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS

// Uncomment this to regularly print the tree that is being interpolated.
// #define ORBLIT_SCENE_TREE_FTI_PRINT_TREE

#endif

void StageFTI::_reset_node3d_flags(Entity3D &out_node) {
	out_node.data.fti_on_tick_xform_list = false;
	out_node.data.fti_on_tick_property_list = false;
	out_node.data.fti_on_frame_xform_list = false;
	out_node.data.fti_on_frame_property_list = false;
	out_node.data.fti_global_xform_interp_set = false;
	out_node.data.fti_frame_xform_force_update = false;
	out_node.data.fti_processed = false;
}

void StageFTI::_reset_flags(Entity *in_node_arg) {
	Entity3D *s = Object::cast_to<Entity3D>(in_node_arg);

	if (s) {
		_reset_node3d_flags(*s);

		// In most cases the later  NOTIFICATION_RESET_PHYSICS_INTERPOLATION
		// will reset this, but this should help cover hidden nodes.
		s->data.local_transform_prev = s->get_transform();
	}

	for (int n = 0; n < in_node_arg->get_child_count(); n++) {
		_reset_flags(in_node_arg->get_child(n));
	}
}

void StageFTI::set_enabled(Entity *in_root, bool in_enabled) {
	if (data.enabled == in_enabled) {
		return;
	}
	MutexLock lock(data.mutex);

	data.tick_xform_list[0].clear();
	data.tick_xform_list[1].clear();

	data.frame_xform_list.clear();
	data.frame_xform_list_forced.clear();

	data.tick_property_list[0].clear();
	data.tick_property_list[1].clear();

	data.frame_property_list.clear();
	data.request_reset_list.clear();

	_clear_depth_lists();

	// Entity3D flags must be reset.
	if (in_root) {
		_reset_flags(in_root);
	}

	data.enabled = in_enabled;
}

void StageFTI::tick_update() {
	if (!data.enabled) {
		return;
	}
	MutexLock lock(data.mutex);

	_update_request_resets();

	uint32_t curr_mirror = data.mirror;
	uint32_t prev_mirror = curr_mirror ? 0 : 1;

	LocalVector<Entity3D *> &curr = data.tick_xform_list[curr_mirror];
	LocalVector<Entity3D *> &prev = data.tick_xform_list[prev_mirror];

	// First detect on the previous list but not on this tick list.
	for (uint32_t n = 0; n < prev.size(); n++) {
		Entity3D *s = prev[n];
		if (!s->data.fti_on_tick_xform_list) {
			// Needs a reset so jittering will stop.
			s->fti_pump_xform();

			// Optimization - detect whether we have rested at identity xform.
			s->data.fti_is_identity_xform = s->data.local_transform == Transform3D();

			// This may not get updated so set it to the same as global xform.
			// TODO: double check this is the best value.
			s->data.global_transform_interpolated = s->get_global_transform();

			// Remove from interpolation list.
			if (s->data.fti_on_frame_xform_list) {
				_node_remove_from_frame_list(*s, false);
			}

			// Ensure that the node gets at least ONE further
			// update in the resting position in the next frame update.
			if (!s->data.fti_frame_xform_force_update) {
				_node_add_to_frame_list(*s, true);
			}
		}
	}

	LocalVector<Entity3D *> &curr_prop = data.tick_property_list[curr_mirror];
	LocalVector<Entity3D *> &prev_prop = data.tick_property_list[prev_mirror];

	// Detect on the previous property list but not on this tick list.
	for (uint32_t n = 0; n < prev_prop.size(); n++) {
		Entity3D *s = prev_prop[n];

		if (!s->data.fti_on_tick_property_list) {
			// Needs a reset so jittering will stop.
			s->fti_pump_xform();

			// Ensure the servers are up to date with the final resting value.
			s->fti_update_systems_property();

			// Remove from interpolation list.
			if (s->data.fti_on_frame_property_list) {
				s->data.fti_on_frame_property_list = false;
				data.frame_property_list.erase_unordered(s);

#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
				CHECK_ONCE_IN_DEV_BUILD(data.frame_property_list.find(s) == -1);
#endif
			}
		}
	}

	// Pump all on the property list that are NOT on the tick list.
	for (uint32_t n = 0; n < curr_prop.size(); n++) {
		Entity3D *s = curr_prop[n];

		// Reset, needs to be marked each tick.
		s->data.fti_on_tick_property_list = false;
		s->fti_pump_property();
	}

	// Now pump all on the current list.
	for (uint32_t n = 0; n < curr.size(); n++) {
		Entity3D *s = curr[n];

		// Reset, needs to be marked each tick.
		s->data.fti_on_tick_xform_list = false;

		// Pump.
		s->fti_pump_xform();
	}

	// Clear previous list and flip.
	prev.clear();
	prev_prop.clear();
	data.mirror = prev_mirror;
}

void StageFTI::_update_request_resets() {
	// For instance when first adding to the tree, when the previous transform is
	// unset, to prevent streaking from the origin.
	for (uint32_t n = 0; n < data.request_reset_list.size(); n++) {
		Entity3D *s = data.request_reset_list[n];
		if (s->_is_physics_interpolation_reset_requested()) {
			if (s->_is_vi_visible() && !s->_is_using_identity_transform()) {
				s->notification(Entity3D::NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
			}

			s->_set_physics_interpolation_reset_requested(false);
		}
	}

	data.request_reset_list.clear();
}

void StageFTI::node_3d_request_reset(Entity3D *in_node_arg) {
	CHECK_ONCE_IN_DEV_BUILD(data.enabled);
	ASSERT_IN_DEV_BUILD(in_node_arg);

	MutexLock lock(data.mutex);

	if (!in_node_arg->_is_physics_interpolation_reset_requested()) {
		in_node_arg->_set_physics_interpolation_reset_requested(true);
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		CHECK_ONCE_IN_DEV_BUILD(data.request_reset_list.find(in_node_arg) == -1);
#endif
		data.request_reset_list.push_back(in_node_arg);
	}
}

void StageFTI::_node_3d_notify_set_property(Entity3D &out_node) {
	if (!out_node.is_physics_interpolated()) {
		return;
	}

	CHECK_ONCE_IN_DEV_BUILD(data.enabled);

	// Note that a Entity3D can be on BOTH the transform list and the property list.
	if (!out_node.data.fti_on_tick_property_list) {
		out_node.data.fti_on_tick_property_list = true;

		// Should only appear once in the property list.
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		CHECK_ONCE_IN_DEV_BUILD(data.tick_property_list[data.mirror].find(&out_node) == -1);
#endif
		data.tick_property_list[data.mirror].push_back(&out_node);
	}

	if (!out_node.data.fti_on_frame_property_list) {
		out_node.data.fti_on_frame_property_list = true;

		// Should only appear once in the property frame list.
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		CHECK_ONCE_IN_DEV_BUILD(data.frame_property_list.find(&out_node) == -1);
#endif
		data.frame_property_list.push_back(&out_node);
	}
}

void StageFTI::_create_depth_lists() {
	uint32_t first_list = data.frame_start ? 0 : 1;

	for (uint32_t l = first_list; l < 2; l++) {
		LocalVector<Entity3D *> &source_list = l == 0 ? data.frame_xform_list : data.frame_xform_list_forced;

#ifdef DEBUG_ENABLED
		bool log_nodes_moved_on_frame = (data.traversal_mode == TM_DEBUG) && !data.frame_start && data.periodic_debug_log;
		if (log_nodes_moved_on_frame) {
			if (source_list.size()) {
				print_line(String("\n") + itos(source_list.size()) + " nodes moved during frame:");
			} else {
				print_line("0 nodes moved during frame.");
			}
		}
#endif

		for (uint32_t n = 0; n < source_list.size(); n++) {
			Entity3D *s = source_list[n];
			s->data.fti_processed = false;

			int32_t depth = s->_get_scene_tree_depth();

			// This shouldn't happen, but wouldn't be terrible if it did.
			ASSERT_IN_DEV_BUILD(depth >= 0);
			depth = MIN(depth, (int32_t)data.scene_tree_depth_limit - 1);

			LocalVector<Entity3D *> &dest_list = data.dirty_node_depth_lists[depth];
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
			// Shouldn't really happen, but duplicates don't really matter that much.
			if (dest_list.find(s) != -1) {
				RETURN_IF(dest_list.find(s) != -1);
			}
#endif

#ifdef DEBUG_ENABLED
			if (log_nodes_moved_on_frame) {
				print_line("\t" + s->get_name());
			}
#endif

			// Prevent being added to the dest_list twice when on
			// the frame_xform_list AND the frame_xform_list_forced.
			if ((l == 0) && s->data.fti_frame_xform_force_update) {
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
				ASSERT_IN_DEV_BUILD(data.frame_xform_list_forced.find(s) != -1);
#endif
				continue;
			}

			dest_list.push_back(s);
		}
	}
}

void StageFTI::_clear_depth_lists() {
	for (uint32_t d = 0; d < data.scene_tree_depth_limit; d++) {
		data.dirty_node_depth_lists[d].clear();
	}
}

void StageFTI::_node_add_to_frame_list(Entity3D &out_node, bool in_forced) {
	if (in_forced) {
		ASSERT_IN_DEV_BUILD(!out_node.data.fti_frame_xform_force_update);
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		int64_t found = data.frame_xform_list_forced.find(&out_node);
		if (found != -1) {
			RETURN_IF(found != -1);
		}
#endif
		data.frame_xform_list_forced.push_back(&out_node);
		out_node.data.fti_frame_xform_force_update = true;
	} else {
		ASSERT_IN_DEV_BUILD(!out_node.data.fti_on_frame_xform_list);
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		int64_t found = data.frame_xform_list.find(&out_node);
		if (found != -1) {
			RETURN_IF(found != -1);
		}
#endif
		data.frame_xform_list.push_back(&out_node);
		out_node.data.fti_on_frame_xform_list = true;
	}
}

void StageFTI::_node_remove_from_frame_list(Entity3D &out_node, bool in_forced) {
	if (in_forced) {
		ASSERT_IN_DEV_BUILD(out_node.data.fti_frame_xform_force_update);
		data.frame_xform_list_forced.erase_unordered(&out_node);
		out_node.data.fti_frame_xform_force_update = false;
	} else {
		ASSERT_IN_DEV_BUILD(out_node.data.fti_on_frame_xform_list);
		data.frame_xform_list.erase_unordered(&out_node);
		out_node.data.fti_on_frame_xform_list = false;
	}
}

void StageFTI::_node_3d_notify_set_xform(Entity3D &out_node) {
	CHECK_ONCE_IN_DEV_BUILD(data.enabled);

	if (!out_node.is_physics_interpolated()) {
		// Force an update of non-interpolated to servers
		// on the next traversal.
		if (!out_node.data.fti_frame_xform_force_update) {
			_node_add_to_frame_list(out_node, true);
		}

		// ToDo: Double check this is a win,
		// non-interpolated nodes we always check for identity,
		// *just in case*.
		out_node.data.fti_is_identity_xform = out_node.get_transform() == Transform3D();
		return;
	}

	out_node.data.fti_is_identity_xform = false;

	if (!out_node.data.fti_on_tick_xform_list) {
		out_node.data.fti_on_tick_xform_list = true;

		// Should only appear once in the xform list.
#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
		CHECK_ONCE_IN_DEV_BUILD(data.tick_xform_list[data.mirror].find(&out_node) == -1);
#endif
		data.tick_xform_list[data.mirror].push_back(&out_node);

		// The following flag could have been previously set
		// (for removal from the tick list).
		// We no longer need this guarantee,
		// however there is probably no downside to leaving it set
		// as it will be cleared on the next frame anyway.
		// This line is left for reference.
		// out_node.data.fti_frame_xform_force_update = false;
	}

	if (!out_node.data.fti_on_frame_xform_list) {
		_node_add_to_frame_list(out_node, false);
	}

	// If we are in the second half of a frame, always add to the force update list,
	// because we ignore the tick update list during the second update.
	if (data.in_frame) {
		if (!out_node.data.fti_frame_xform_force_update) {
			_node_add_to_frame_list(out_node, true);
		}
	}
}

void StageFTI::node_3d_notify_delete(Entity3D *in_node_arg) {
	if (!data.enabled) {
		return;
	}

	RETURN_IF_NULL(in_node_arg);

	MutexLock lock(data.mutex);

	// Remove from frame lists.
	if (in_node_arg->data.fti_on_frame_xform_list) {
		_node_remove_from_frame_list(*in_node_arg, false);
	}
	if (in_node_arg->data.fti_frame_xform_force_update) {
		_node_remove_from_frame_list(*in_node_arg, true);
	}

	// Ensure this is kept in sync with the lists, in case a node
	// is removed and re-added to the scene tree multiple times
	// on the same frame / tick.
	in_node_arg->_set_physics_interpolation_reset_requested(false);

	// Keep flags consistent for the same as a new node,
	// because this node may re-enter the scene tree.
	_reset_node3d_flags(*in_node_arg);

	// This can potentially be optimized for large scenes with large churn,
	// as it will be doing a linear search through the lists.
	data.tick_xform_list[0].erase_unordered(in_node_arg);
	data.tick_xform_list[1].erase_unordered(in_node_arg);

	data.tick_property_list[0].erase_unordered(in_node_arg);
	data.tick_property_list[1].erase_unordered(in_node_arg);

	data.frame_property_list.erase_unordered(in_node_arg);
	data.request_reset_list.erase_unordered(in_node_arg);

#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
	// There should only be one occurrence on the lists.
	// Check this in DEV_ENABLED builds.
	CHECK_ONCE_IN_DEV_BUILD(data.tick_xform_list[0].find(in_node_arg) == -1);
	CHECK_ONCE_IN_DEV_BUILD(data.tick_xform_list[1].find(in_node_arg) == -1);

	CHECK_ONCE_IN_DEV_BUILD(data.tick_property_list[0].find(in_node_arg) == -1);
	CHECK_ONCE_IN_DEV_BUILD(data.tick_property_list[1].find(in_node_arg) == -1);

	CHECK_ONCE_IN_DEV_BUILD(data.frame_property_list.find(in_node_arg) == -1);
	CHECK_ONCE_IN_DEV_BUILD(data.request_reset_list.find(in_node_arg) == -1);

	CHECK_ONCE_IN_DEV_BUILD(data.frame_xform_list.find(in_node_arg) == -1);
	CHECK_ONCE_IN_DEV_BUILD(data.frame_xform_list_forced.find(in_node_arg) == -1);
#endif
}

void StageFTI::_update_dirty_nodes(Entity *in_node_arg, uint32_t in_current_half_frame, float in_interpolation_fraction, bool in_active, const Transform3D *in_parent_global_xform, int in_depth) {
	Entity3D *s = Object::cast_to<Entity3D>(in_node_arg);

#ifdef DEBUG_ENABLED
	data.debug_node_count++;
#endif

	// Don't recurse into hidden branches.
	if (s && !s->data.visible) {
		// NOTE : If we change from recursing entire tree, we should do an is_visible_in_stage()
		// check for the first of the branch.
		return;
	}

	// Not a Entity3D.
	// Could be e.g. a viewport or something
	// so we should still recurse to children.
	if (!s) {
		for (Entity *node : in_node_arg->iterate_children()) {
			_update_dirty_nodes(node, in_current_half_frame, in_interpolation_fraction, in_active, nullptr, in_depth + 1);
		}
		return;
	}

	// We are going to be using data.global_transform, so
	// we need to ensure data.global_transform is not dirty!
	if (s->_test_dirty_bits(Entity3D::DIRTY_GLOBAL_TRANSFORM)) {
		_ALLOW_DISCARD_ s->get_global_transform();
	}

	// Start the active interpolation chain from here onwards
	// as we recurse further into the Stage.
	// Once we hit an active (interpolated) node, we have to fully
	// process all ancestors because their xform will also change.
	// Anything not moving (inactive) higher in the tree need not be processed.
	if (!in_active) {
		if (data.frame_start) {
			// On the frame start, activate whenever we hit something that requests interpolation.
			if (s->data.fti_on_frame_xform_list || s->data.fti_frame_xform_force_update) {
				in_active = true;
			}
		} else {
			// On the frame end, we want to re-interpolate *anything* that has moved
			// since the frame start.
			if (s->_test_dirty_bits(Entity3D::DIRTY_GLOBAL_INTERPOLATED_TRANSFORM)) {
				in_active = true;

#if 0
				if (data.periodic_debug_log) {
					print_line("activating on : " + s->get_name());
				}
#endif
			}
		}
	}

	// ToDo : Check global_xform_interp is up to date for nodes
	// that are not traversed by the depth lists.
	if (data.frame_start) {
		// Mark on the Entity3D whether we have set global_transform_interp.
		// This can later be used when calling `get_global_transform_interpolated()`
		// to know which xform to return.
		s->data.fti_global_xform_interp_set = in_active;
	}

	if (in_active) {
#ifdef ORBLIT_SCENE_TREE_FTI_PRINT_TREE
		bool dirty = s->_test_dirty_bits(Entity3D::DIRTY_GLOBAL_INTERPOLATED_TRANSFORM);

		if (data.periodic_debug_log && !data.use_optimized_traversal_method && !data.frame_start) {
			String sz;
			for (int n = 0; n < in_depth; n++) {
				sz += "\t";
			}
			print_line(sz + in_node_arg->get_name() + (dirty ? " DIRTY" : "") + (s->get_transform() == Transform3D() ? "\t[IDENTITY]" : ""));
		}
#endif

		// First calculate our local xform.
		// This will either use interpolation, or just use the current local if not interpolated.
		Transform3D local_interp;
		if (s->is_physics_interpolated()) {
			// There may be no need to interpolate if the node has not been moved recently
			// and is therefore not on the tick list...
			if (s->data.fti_on_tick_xform_list) {
				// Make sure to call `get_transform()` rather than using local_transform directly, because
				// local_transform may be dirty and need updating from rotation / scale.
				TransformInterpolator::interpolate_transform_3d(s->data.local_transform_prev, s->get_transform(), local_interp, in_interpolation_fraction);
			} else {
				local_interp = s->get_transform();
			}
		} else {
			local_interp = s->get_transform();
		}

		// Concatenate parent xform.
		if (!s->is_set_as_top_level()) {
			if (in_parent_global_xform) {
				s->data.global_transform_interpolated = s->data.fti_is_identity_xform ? *in_parent_global_xform : ((*in_parent_global_xform) * local_interp);
			} else {
				const Entity3D *parent = s->get_parent_entity_3d();

				if (parent) {
					const Transform3D &parent_glob = parent->data.fti_global_xform_interp_set ? parent->data.global_transform_interpolated : parent->get_global_transform();
					s->data.global_transform_interpolated = s->data.fti_is_identity_xform ? parent_glob : parent_glob * local_interp;
				} else {
					s->data.global_transform_interpolated = local_interp;
				}
			}
		} else {
			s->data.global_transform_interpolated = local_interp;
		}

		// Watch for this, disable_scale can cause incredibly confusing bugs
		// and must be checked for when calculating global xforms.
		if (s->data.disable_scale) {
			s->data.global_transform_interpolated.basis.orthonormalize();
		}

		// Upload to RenderingSystem the interpolated global xform.
		s->fti_update_systems_xform();

		// Ensure branches are only processed once on each traversal.
		s->data.fti_processed = true;

#ifdef DEBUG_ENABLED
		data.debug_nodes_processed++;
#endif
	} // if active.

	// Remove the dirty interp flag from EVERYTHING as we go.
	s->_clear_dirty_bits(Entity3D::DIRTY_GLOBAL_INTERPOLATED_TRANSFORM);

	// Recurse to children.
	for (Entity *node : in_node_arg->iterate_children()) {
		_update_dirty_nodes(node, in_current_half_frame, in_interpolation_fraction, in_active, s->data.fti_global_xform_interp_set ? &s->data.global_transform_interpolated : &s->data.global_transform, in_depth + 1);
	}
}

void StageFTI::frame_update(Entity *in_root, bool in_frame_start) {
	if (!data.enabled || !in_root) {
		return;
	}
	MutexLock lock(data.mutex);

	data.frame_start = in_frame_start;
	data.in_frame = true;

	_update_request_resets();

	float interpolation_fraction = Engine::get_singleton()->get_physics_interpolation_fraction();
	uint32_t frame = Engine::get_singleton()->get_frames_drawn();

	uint64_t before = 0;
#ifdef DEBUG_ENABLED
	if (data.traversal_mode == TM_DEBUG) {
		before = OS::get_singleton()->get_ticks_usec();

		if (in_frame_start && ((frame % ((60 * 15) - 3)) == 0)) {
			data.periodic_debug_log = true;
		}
	}

#ifdef ORBLIT_SCENE_TREE_FTI_PRINT_TREE
	if (data.periodic_debug_log) {
		print_line(String("\nScene: ") + (data.frame_start ? "start" : "end") + "\n");
	}
#endif
#endif

	data.debug_node_count = 0;
	data.debug_nodes_processed = 0;

	uint32_t half_frame = in_frame_start ? (frame * 2) : ((frame * 2) + 1);

	bool print_debug_stats = false;
	switch (data.traversal_mode) {
		case TM_LEGACY: {
			data.use_optimized_traversal_method = false;
		} break;
		case TM_DEBUG: {
			// Switch on alternate frames between the two methods.
			data.use_optimized_traversal_method = (frame % 2) == 1;

			// Odd number ensures we debug stats for both methods.
			print_debug_stats = (frame % ((60 * 8) - 1)) == 0;
		} break;
		default: {
			data.use_optimized_traversal_method = true;
		} break;
	}

#ifdef ORBLIT_SCENE_TREE_FTI_VERIFY
	_tests->frame_update(in_root, half_frame, interpolation_fraction);
#else

	uint32_t skipped = 0;

	if (!data.use_optimized_traversal_method) {
		// Reference approach.
		// Traverse the entire scene tree.
		// Slow, but robust.
		_update_dirty_nodes(in_root, half_frame, interpolation_fraction, false);
	} else {
		// Optimized approach.
		// Traverse from depth lists.
		// Be sure to check against the reference
		// implementation when making changes.
		_create_depth_lists();

		for (uint32_t d = 0; d < data.scene_tree_depth_limit; d++) {
			const LocalVector<Entity3D *> &list = data.dirty_node_depth_lists[d];

#if 0
			if (list.size() > 0) {
				print_line("depth " + itos(d) + ", contains " + itos(list.size()));
			}
#endif

			for (uint32_t n = 0; n < list.size(); n++) {
				// Already processed this frame?
				Entity3D *s = list[n];

				if (s->data.fti_processed) {
#ifdef DEBUG_ENABLED
					skipped++;
#endif
					continue;
				}

				// The first node requires a recursive visibility check
				// up the tree, because `is_visible()` only returns the node
				// local flag.
				if (Object::cast_to<VisualInstance3D>(s)) {
					if (!s->_is_vi_visible()) {
#ifdef DEBUG_ENABLED
						skipped++;
#endif
						continue;
					}
				} else if (!s->is_visible_in_stage()) {
#ifdef DEBUG_ENABLED
					skipped++;
#endif
					continue;
				}

				_update_dirty_nodes(s, half_frame, interpolation_fraction, true);
			}
		}

		_clear_depth_lists();
	}

	if (print_debug_stats) {
		uint64_t after = OS::get_singleton()->get_ticks_usec();
		print_line(String(data.use_optimized_traversal_method ? "FTI optimized" : "FTI reference") + " nodes traversed : " + itos(data.debug_node_count) + (skipped == 0 ? "" : ", skipped " + itos(skipped)) + ", processed : " + itos(data.debug_nodes_processed) + ", took " + itos(after - before) + " usec " + (data.frame_start ? "(start)" : "(end)"));
	}

#endif //  not ORBLIT_SCENE_TREE_FTI_VERIFY

	// In theory we could clear the `force_update` flags from the nodes in the traversal.
	// The problem is that hidden nodes are not recursed into, therefore the flags would
	// never get cleared and could get out of sync with the forced list.
	// So instead we are clearing them here manually.
	// This is not ideal in terms of cache coherence so perhaps another method can be
	// explored in future.
	uint32_t forced_list_size = data.frame_xform_list_forced.size();
	for (uint32_t n = 0; n < forced_list_size; n++) {
		Entity3D *s = data.frame_xform_list_forced[n];
		s->data.fti_frame_xform_force_update = false;
	}
	data.frame_xform_list_forced.clear();

	if (!in_frame_start && data.periodic_debug_log) {
		data.periodic_debug_log = false;
	}

	// Update the properties once off at the end of the frame.
	// No need for two passes for properties.
	if (!in_frame_start) {
		for (uint32_t n = 0; n < data.frame_property_list.size(); n++) {
			Entity3D *s = data.frame_property_list[n];
			s->fti_update_systems_property();
		}
	}

	// Marks the end of the frame.
	// Enables us to recognize when change notifications
	// come in _during_ a frame (they get treated differently).
	if (!data.frame_start) {
		data.in_frame = false;
	}
}

StageFTI::StageFTI() {
#ifdef ORBLIT_SCENE_TREE_FTI_VERIFY
	_tests = heap_new(StageFTITests(*this));
#endif

	Variant traversal_mode_string = DEFINE_PROJECT_SETTING("physics/spatial/physics_interpolation/scene_traversal", "DEFAULT");
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "physics/spatial/physics_interpolation/scene_traversal", PROPERTY_HINT_ENUM, "DEFAULT,Legacy,Debug"));

	data.traversal_mode = TM_DEFAULT;

	if (traversal_mode_string == "Legacy") {
		data.traversal_mode = TM_LEGACY;
	} else if (traversal_mode_string == "Debug") {
		// Don't allow debug mode in final exports,
		// it will almost certainly be a mistake.
#ifdef DEBUG_ENABLED
		data.traversal_mode = TM_DEBUG;
#else
		data.traversal_mode = TM_DEFAULT;
#endif
	}

	switch (data.traversal_mode) {
		default: {
			print_verbose("StageFTI: traversal method DEFAULT");
		} break;
		case TM_LEGACY: {
			print_verbose("StageFTI: traversal method Legacy");
		} break;
		case TM_DEBUG: {
			print_verbose("StageFTI: traversal method Debug");
		} break;
	}

#ifdef ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS
	print_line("StageFTI : ORBLIT_SCENE_TREE_FTI_EXTRA_CHECKS defined");
#endif
#ifdef ORBLIT_SCENE_TREE_FTI_PRINT_TREE
	print_line("StageFTI : ORBLIT_SCENE_TREE_FTI_PRINT_TREE defined");
#endif
}

StageFTI::~StageFTI() {
#ifdef ORBLIT_SCENE_TREE_FTI_VERIFY
	if (_tests) {
		heap_free(_tests);
		_tests = nullptr;
	}
#endif
}

#endif // ndef SPATIAL_DISABLED
