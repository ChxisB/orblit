/**************************************************************************/
/*  stage_fti_tests.cpp                                                   */

#ifndef SPATIAL_DISABLED

#ifdef ORBLIT_SCENE_TREE_FTI_VERIFY
#include "stage_fti_tests.h"

#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/visual_instance_spatial.h"
#include "scene/stage/stage_fti.h"

void StageFTITests::debug_verify_failed(const Entity3D *in_node_3d, const Transform3D &in_test) {
	print_line("VERIFY FAILED\n");
	print_line("test xform : " + String(Variant(in_test)));

	bool first = true;

	while (in_node_3d) {
		int32_t depth = MAX(in_node_3d->_get_scene_tree_depth(), 0);
		String tabs;
		for (int32_t n = 0; n < depth; n++) {
			tabs += "\t";
		}

		bool interp_equal = in_node_3d->_get_cached_global_transform_interpolated() == in_test;
		bool glob_equal = in_node_3d->get_global_transform() == in_test;

		String sz = tabs + in_node_3d->get_name() + " [ " + in_node_3d->get_class_name() + " ]\n";

		if (first) {
			sz += tabs + "... " + String(Variant(in_test)) + "\n";
		}

		sz += tabs + (in_node_3d->data.fti_global_xform_interp_set ? "[I] " : "[i] ") + String(Variant(in_node_3d->_get_cached_global_transform_interpolated())) + (interp_equal ? " ***" : "") + "\n";
		sz += tabs + "[g] " + String(Variant(in_node_3d->get_global_transform())) + (glob_equal ? " ***" : "");

		print_line(sz);

		in_node_3d = in_node_3d->get_parent_entity_3d();
		first = false;
	}
}

void StageFTITests::update_dirty_nodes(Entity *in_node_arg, uint32_t in_current_half_frame, float in_interpolation_fraction, bool in_active, const Transform3D *in_parent_global_xform, int in_depth) {
	StageFTI::Data &data = _fti.data;

	// There are two runs going on here.
	// FIRST the naive entire scene tree (reference), where we are
	// setting state (i.e. writing out xforms, and other state)
	// SECOND the optimized run, where we are NOT
	// writing state, but only verifying that the xforms calculated
	// match those from the reference approach.
	bool should_verify = (data.traversal_mode == StageFTI::TM_DEBUG) && data.use_optimized_traversal_method;
	bool set_state = !should_verify;

	Entity3D *s = Object::cast_to<Entity3D>(in_node_arg);

	if (s && !s->is_visible()) {
		return;
	}

	if (!s) {
		for (int n = 0; n < in_node_arg->get_child_count(); n++) {
			update_dirty_nodes(in_node_arg->get_child(n), in_current_half_frame, in_interpolation_fraction, in_active, nullptr, in_depth + 1);
		}
		return;
	}

	if (s->_test_dirty_bits(Entity3D::DIRTY_GLOBAL_TRANSFORM)) {
		_ALLOW_DISCARD_ s->get_global_transform();
	}

	if (!in_active) {
		if (data.frame_start) {
			if (s->data.fti_on_frame_xform_list || s->data.fti_frame_xform_force_update) {
				in_active = true;
			}
		} else {
			if (s->_test_dirty_bits(Entity3D::DIRTY_GLOBAL_INTERPOLATED_TRANSFORM)) {
				in_active = true;
			}
		}
	}

	if (data.frame_start) {
		s->data.fti_global_xform_interp_set = in_active;
	}

	if (in_active) {
		Transform3D local_interp;
		if (s->is_physics_interpolated()) {
			if (s->data.fti_on_tick_xform_list) {
				TransformInterpolator::interpolate_transform_3d(s->data.local_transform_prev, s->get_transform(), local_interp, in_interpolation_fraction);
			} else {
				local_interp = s->get_transform();
			}
		} else {
			local_interp = s->get_transform();
		}

		if (!s->is_set_as_top_level()) {
			if (in_parent_global_xform) {
				if (should_verify) {
					Transform3D test = (*in_parent_global_xform) * local_interp;
					if (s->data.disable_scale) {
						test.basis.orthonormalize();
					}
					if (s->data.global_transform_interpolated != test) {
						debug_verify_failed(s, test);
						ASSERT_IN_DEV_BUILD(s->data.global_transform_interpolated == test);
					}
				} else {
					s->data.global_transform_interpolated = s->data.fti_is_identity_xform ? (*in_parent_global_xform) : (*in_parent_global_xform) * local_interp;
				}
			} else {
				const Entity3D *parent = s->get_parent_entity_3d();

				if (parent) {
					const Transform3D &parent_glob = parent->data.fti_global_xform_interp_set ? parent->data.global_transform_interpolated : parent->get_global_transform();

					if (should_verify) {
						Transform3D test = parent_glob * local_interp;
						if (s->data.disable_scale) {
							test.basis.orthonormalize();
						}
						if (s->data.global_transform_interpolated != test) {
							debug_verify_failed(s, test);
							ASSERT_IN_DEV_BUILD(s->data.global_transform_interpolated == test);
						}

					} else {
						s->data.global_transform_interpolated = s->data.fti_is_identity_xform ? parent_glob : parent_glob * local_interp;
					}
				} else {
					if (set_state) {
						s->data.global_transform_interpolated = local_interp;
					}
				}
			}
		} else {
			if (set_state) {
				s->data.global_transform_interpolated = local_interp;
			}
		}

		if (set_state) {
			if (s->data.disable_scale) {
				s->data.global_transform_interpolated.basis.orthonormalize();
			}

			s->fti_update_systems_xform();

			s->data.fti_frame_xform_force_update = false;
		}

		s->data.fti_processed = true;
	} // if active.

	if (set_state) {
		s->_clear_dirty_bits(Entity3D::DIRTY_GLOBAL_INTERPOLATED_TRANSFORM);
	}

	for (int n = 0; n < in_node_arg->get_child_count(); n++) {
		update_dirty_nodes(in_node_arg->get_child(n), in_current_half_frame, in_interpolation_fraction, in_active, s->data.fti_global_xform_interp_set ? &s->data.global_transform_interpolated : &s->data.global_transform, in_depth + 1);
	}
}

void StageFTITests::frame_update(Entity *in_root, uint32_t in_half_frame, float in_interpolation_fraction) {
	StageFTI::Data &data = _fti.data;

	// For testing, use both methods.
	// FIRST the entire tree, writing out state.
	{
		data.use_optimized_traversal_method = false;
		update_dirty_nodes(in_root, in_half_frame, in_interpolation_fraction, false);
	}

	// SECOND the optimized depth lists only,
	// no writing of state, and verifying results.
	{
		data.use_optimized_traversal_method = true;

		_fti._create_depth_lists();

		for (uint32_t d = 0; d < data.scene_tree_depth_limit; d++) {
			const LocalVector<Entity3D *> &list = data.dirty_node_depth_lists[d];

			for (uint32_t n = 0; n < list.size(); n++) {
				Entity3D *s = list[n];

				if (s->data.fti_processed) {
					continue;
				}

				if (Object::cast_to<VisualInstance3D>(s)) {
					if (!s->_is_vi_visible()) {
						continue;
					}
				} else if (!s->is_visible_in_stage()) {
					continue;
				}

				update_dirty_nodes(s, in_half_frame, in_interpolation_fraction, true);
			}
		}

		_fti._clear_depth_lists();
	}
}

StageFTITests::StageFTITests(StageFTI &in_fti) :
		_fti(in_fti) {
	print_line("StageFTI : ORBLIT_SCENE_TREE_FTI_VERIFY defined");
}

#endif // def ORBLIT_SCENE_TREE_FTI_VERIFY

#endif // ndef SPATIAL_DISABLED
