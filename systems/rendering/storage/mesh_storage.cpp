/**************************************************************************/
/*  mesh_storage.cpp                                                      */

#include "mesh_storage.h"

#include "core/config/engine.h"
#include "core/math/transform_interpolator.h"

RID RendererMeshStorage::multimesh_allocate() {
	return _multimesh_allocate();
}

void RendererMeshStorage::multimesh_initialize(RID in_rid) {
	_multimesh_initialize(in_rid);
}

void RendererMeshStorage::multimesh_free(RID in_rid) {
	_multimesh_free(in_rid);
}

void RendererMeshStorage::multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors, bool in_use_custom_data, bool in_use_indirect) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi) {
		mmi->_transform_format = in_transform_format;
		mmi->_use_colors = in_use_colors;
		mmi->_use_custom_data = in_use_custom_data;
		mmi->_num_instances = in_instances;

		mmi->_vf_size_xform = in_transform_format == RenderingSystemEnums::MULTIMESH_TRANSFORM_2D ? 8 : 12;
		mmi->_vf_size_color = in_use_colors ? 4 : 0;
		mmi->_vf_size_data = in_use_custom_data ? 4 : 0;

		mmi->_stride = mmi->_vf_size_xform + mmi->_vf_size_color + mmi->_vf_size_data;

		int size_in_floats = in_instances * mmi->_stride;
		mmi->_data_curr.resize_initialized(size_in_floats);
		mmi->_data_prev.resize_initialized(size_in_floats);
		mmi->_data_interpolated.resize_initialized(size_in_floats);
	}

	_multimesh_allocate_data(in_multimesh, in_instances, in_transform_format, in_use_colors, in_use_custom_data, in_use_indirect);
}

int RendererMeshStorage::multimesh_get_instance_count(RID in_multimesh) const {
	return _multimesh_get_instance_count(in_multimesh);
}

void RendererMeshStorage::multimesh_set_mesh(RID in_multimesh, RID in_mesh) {
	_multimesh_set_mesh(in_multimesh, in_mesh);
}

void RendererMeshStorage::multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->interpolated) {
		RETURN_IF(in_index >= mmi->_num_instances);
		RETURN_IF(mmi->_vf_size_xform != 12);

		int start = in_index * mmi->_stride;
		float *ptr = mmi->_data_curr.ptrw();
		ptr += start;

		const Transform3D &t = in_transform;
		ptr[0] = t.basis.rows[0][0];
		ptr[1] = t.basis.rows[0][1];
		ptr[2] = t.basis.rows[0][2];
		ptr[3] = t.origin.x;
		ptr[4] = t.basis.rows[1][0];
		ptr[5] = t.basis.rows[1][1];
		ptr[6] = t.basis.rows[1][2];
		ptr[7] = t.origin.y;
		ptr[8] = t.basis.rows[2][0];
		ptr[9] = t.basis.rows[2][1];
		ptr[10] = t.basis.rows[2][2];
		ptr[11] = t.origin.z;

		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
		if (!Engine::get_singleton()->is_in_physics_frame()) {
			PHYSICS_INTERPOLATION_WARNING("MultiMesh interpolation is being triggered from outside physics process, this might lead to issues");
		}
#endif

		return;
	}

	_multimesh_instance_set_transform(in_multimesh, in_index, in_transform);
}

void RendererMeshStorage::multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->interpolated) {
		RETURN_IF(in_index >= mmi->_num_instances);
		RETURN_IF(mmi->_vf_size_xform != 8);

		int start = in_index * mmi->_stride;
		float *ptr = mmi->_data_curr.ptrw();
		ptr += start;

		const Transform2D &t = in_transform;

		ptr[0] = t.columns[0][0];
		ptr[1] = t.columns[1][0];
		ptr[2] = 0;
		ptr[3] = t.columns[2][0];
		ptr[4] = t.columns[0][1];
		ptr[5] = t.columns[1][1];
		ptr[6] = 0;
		ptr[7] = t.columns[2][1];

		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
		if (!Engine::get_singleton()->is_in_physics_frame()) {
			PHYSICS_INTERPOLATION_WARNING("MultiMesh interpolation is being triggered from outside physics process, this might lead to issues");
		}
#endif

		return;
	}

	_multimesh_instance_set_transform_2d(in_multimesh, in_index, in_transform);
}

void RendererMeshStorage::multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->interpolated) {
		RETURN_IF(in_index >= mmi->_num_instances);
		RETURN_IF(mmi->_vf_size_color == 0);

		int start = (in_index * mmi->_stride) + mmi->_vf_size_xform;
		float *ptr = mmi->_data_curr.ptrw();
		ptr += start;

		if (mmi->_vf_size_color == 4) {
			for (int n = 0; n < 4; n++) {
				ptr[n] = in_color[n];
			}
		} else {
#ifdef DEV_ENABLED
			// The options are currently 4 or zero, but just in case this changes in future...
			RETURN_IF(mmi->_vf_size_color != 0);
#endif
		}
		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);
		return;
	}

	_multimesh_instance_set_color(in_multimesh, in_index, in_color);
}

void RendererMeshStorage::multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->interpolated) {
		RETURN_IF(in_index >= mmi->_num_instances);
		RETURN_IF(mmi->_vf_size_data == 0);

		int start = (in_index * mmi->_stride) + mmi->_vf_size_xform + mmi->_vf_size_color;
		float *ptr = mmi->_data_curr.ptrw();
		ptr += start;

		if (mmi->_vf_size_data == 4) {
			for (int n = 0; n < 4; n++) {
				ptr[n] = in_color[n];
			}
		} else {
#ifdef DEV_ENABLED
			// The options are currently 4 or zero, but just in case this changes in future...
			RETURN_IF(mmi->_vf_size_data != 0);
#endif
		}
		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);
		return;
	}

	_multimesh_instance_set_custom_data(in_multimesh, in_index, in_color);
}

void RendererMeshStorage::multimesh_set_custom_aabb(RID in_multimesh, const AABB &in_aabb_arg) {
	_multimesh_set_custom_aabb(in_multimesh, in_aabb_arg);
}

AABB RendererMeshStorage::multimesh_get_custom_aabb(RID in_multimesh) const {
	return _multimesh_get_custom_aabb(in_multimesh);
}

RID RendererMeshStorage::multimesh_get_mesh(RID in_multimesh) const {
	return _multimesh_get_mesh(in_multimesh);
}

Transform3D RendererMeshStorage::multimesh_instance_get_transform(RID in_multimesh, int in_index) const {
	return _multimesh_instance_get_transform(in_multimesh, in_index);
}

Transform2D RendererMeshStorage::multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const {
	return _multimesh_instance_get_transform_2d(in_multimesh, in_index);
}

Color RendererMeshStorage::multimesh_instance_get_color(RID in_multimesh, int in_index) const {
	return _multimesh_instance_get_color(in_multimesh, in_index);
}

Color RendererMeshStorage::multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const {
	return _multimesh_instance_get_custom_data(in_multimesh, in_index);
}

void RendererMeshStorage::multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->interpolated) {
		RETURN_IF_MSG(in_buffer_arg.size() != mmi->_data_curr.size(), "Buffer should have " + itos(mmi->_data_curr.size()) + " elements, got " + itos(in_buffer_arg.size()) + " instead.");

		mmi->_data_curr = in_buffer_arg;
		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
		if (!Engine::get_singleton()->is_in_physics_frame()) {
			PHYSICS_INTERPOLATION_WARNING("MultiMesh interpolation is being triggered from outside physics process, this might lead to issues");
		}
#endif

		return;
	}

	_multimesh_set_buffer(in_multimesh, in_buffer_arg);
}

RID RendererMeshStorage::multimesh_get_command_buffer_rd_rid(RID in_multimesh) const {
	return _multimesh_get_command_buffer_rd_rid(in_multimesh);
}

RID RendererMeshStorage::multimesh_get_buffer_rd_rid(RID in_multimesh) const {
	return _multimesh_get_buffer_rd_rid(in_multimesh);
}

Vector<float> RendererMeshStorage::multimesh_get_buffer(RID in_multimesh) const {
	return _multimesh_get_buffer(in_multimesh);
}

void RendererMeshStorage::multimesh_set_buffer_interpolated(RID in_multimesh, const Vector<float> &in_buffer_arg, const Vector<float> &in_buffer_prev) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi) {
		RETURN_IF_MSG(in_buffer_arg.size() != mmi->_data_curr.size(), "Buffer for current frame should have " + itos(mmi->_data_curr.size()) + " elements, got " + itos(in_buffer_arg.size()) + " instead.");
		RETURN_IF_MSG(in_buffer_prev.size() != mmi->_data_prev.size(), "Buffer for previous frame should have " + itos(mmi->_data_prev.size()) + " elements, got " + itos(in_buffer_prev.size()) + " instead.");

		// We are assuming that mmi->interpolated is the case. (Can possibly assert this?)
		// Even if this flag hasn't been set - just calling this function suggests interpolation is desired.
		mmi->_data_prev = in_buffer_prev;
		mmi->_data_curr = in_buffer_arg;
		_multimesh_add_to_interpolation_lists(in_multimesh, *mmi);

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
		if (!Engine::get_singleton()->is_in_physics_frame()) {
			PHYSICS_INTERPOLATION_WARNING("MultiMesh interpolation is being triggered from outside physics process, this might lead to issues");
		}
#endif
	}
}

void RendererMeshStorage::multimesh_set_physics_interpolated(RID in_multimesh, bool in_interpolated) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi) {
		if (in_interpolated == mmi->interpolated) {
			return;
		}

		mmi->interpolated = in_interpolated;

		// If we are turning on physics interpolation, as a convenience,
		// we want to get the current buffer data from the backend,
		// and reset all the instances.
		if (in_interpolated) {
			mmi->_data_curr = _multimesh_get_buffer(in_multimesh);
			mmi->_data_prev = mmi->_data_curr;
			mmi->_data_interpolated = mmi->_data_curr;
		}
	}
}

void RendererMeshStorage::multimesh_set_physics_interpolation_quality(RID in_multimesh, RenderingSystemEnums::MultimeshPhysicsInterpolationQuality in_quality) {
	RETURN_IF((in_quality < 0) || (in_quality > 1));
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi) {
		mmi->quality = (int)in_quality;
	}
}

void RendererMeshStorage::multimesh_instance_reset_physics_interpolation(RID in_multimesh, int in_index) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi) {
		RETURN_IF_BAD_INDEX(in_index, mmi->_num_instances);

		float *w = mmi->_data_prev.ptrw();
		const float *r = mmi->_data_curr.ptr();
		int start = in_index * mmi->_stride;

		for (int n = 0; n < mmi->_stride; n++) {
			w[start + n] = r[start + n];
		}
	}
}

void RendererMeshStorage::multimesh_instances_reset_physics_interpolation(RID in_multimesh) {
	MultiMeshInterpolator *mmi = _multimesh_get_interpolator(in_multimesh);
	if (mmi && mmi->_data_curr.size()) {
		// We don't want to invoke COW here, so copy the data directly.
		RETURN_IF(mmi->_data_prev.size() != mmi->_data_curr.size());
		float *w = mmi->_data_prev.ptrw();
		const float *r = mmi->_data_curr.ptr();
		memcpy(w, r, sizeof(float) * mmi->_data_curr.size());
	}
}

void RendererMeshStorage::multimesh_set_visible_instances(RID in_multimesh, int in_visible) {
	return _multimesh_set_visible_instances(in_multimesh, in_visible);
}

int RendererMeshStorage::multimesh_get_visible_instances(RID in_multimesh) const {
	return _multimesh_get_visible_instances(in_multimesh);
}

AABB RendererMeshStorage::multimesh_get_aabb(RID in_multimesh) {
	return _multimesh_get_aabb(in_multimesh);
}

void RendererMeshStorage::_multimesh_add_to_interpolation_lists(RID in_multimesh, MultiMeshInterpolator &out_mmi) {
	if (!out_mmi.on_interpolate_update_list) {
		out_mmi.on_interpolate_update_list = true;
		_interpolation_data.multimesh_interpolate_update_list.push_back(in_multimesh);
	}

	if (!out_mmi.on_transform_update_list) {
		out_mmi.on_transform_update_list = true;
		_interpolation_data.multimesh_transform_update_list_curr->push_back(in_multimesh);
	}
}

void RendererMeshStorage::InterpolationData::notify_free_multimesh(RID in_rid) {
	// If the instance was on any of the lists, remove.
	multimesh_interpolate_update_list.erase_multiple_unordered(in_rid);
	multimesh_transform_update_lists[0].erase_multiple_unordered(in_rid);
	multimesh_transform_update_lists[1].erase_multiple_unordered(in_rid);
}

void RendererMeshStorage::update_interpolation_tick(bool in_process) {
	// Detect any that were on the previous transform list that are no longer active,
	// we should remove them from the interpolate list.

	for (unsigned int n = 0; n < _interpolation_data.multimesh_transform_update_list_prev->size(); n++) {
		const RID &rid = (*_interpolation_data.multimesh_transform_update_list_prev)[n];

		bool active = true;

		// No longer active? (Either the instance deleted or no longer being transformed.)

		MultiMeshInterpolator *mmi = _multimesh_get_interpolator(rid);
		if (mmi && !mmi->on_transform_update_list) {
			active = false;
			mmi->on_interpolate_update_list = false;

			// Make sure the most recent transform is set...
			mmi->_data_interpolated = mmi->_data_curr; // TODO: Copy data rather than use Packed = function?

			// ... and that both prev and current are the same, just in case of any interpolations.
			mmi->_data_prev = mmi->_data_curr;

			// Update the actual stable buffer to the backend.
			_multimesh_set_buffer(rid, mmi->_data_interpolated);
		}

		if (!mmi) {
			active = false;
		}

		if (!active) {
			_interpolation_data.multimesh_interpolate_update_list.erase(rid);
		}
	}

	if (in_process) {
		for (unsigned int i = 0; i < _interpolation_data.multimesh_transform_update_list_curr->size(); i++) {
			const RID &rid = (*_interpolation_data.multimesh_transform_update_list_curr)[i];

			MultiMeshInterpolator *mmi = _multimesh_get_interpolator(rid);
			if (mmi) {
				// Reset for next tick.
				mmi->on_transform_update_list = false;
				mmi->_data_prev = mmi->_data_curr;
			}
		}
	}

	// If any have left the transform list, remove from the interpolate list.

	// We maintain a mirror list for the transform updates, so we can detect when an instance
	// is no longer being transformed, and remove it from the interpolate list.
	SWAP(_interpolation_data.multimesh_transform_update_list_curr, _interpolation_data.multimesh_transform_update_list_prev);

	// Prepare for the next iteration.
	_interpolation_data.multimesh_transform_update_list_curr->clear();
}

void RendererMeshStorage::update_interpolation_frame(bool in_process) {
	if (in_process) {
		// Only need 32 bits for interpolation, don't use real_t.
		float f = Engine::get_singleton()->get_physics_interpolation_fraction();

		for (unsigned int c = 0; c < _interpolation_data.multimesh_interpolate_update_list.size(); c++) {
			const RID &rid = _interpolation_data.multimesh_interpolate_update_list[c];

			// We could use the TransformInterpolator here to slerp transforms, but that might be too expensive,
			// so just using a Basis lerp for now.
			MultiMeshInterpolator *mmi = _multimesh_get_interpolator(rid);
			if (mmi) {
				// Make sure arrays are the correct size.
				ASSERT_IN_DEV_BUILD(mmi->_data_prev.size() == mmi->_data_curr.size());

				if (mmi->_data_interpolated.size() < mmi->_data_curr.size()) {
					mmi->_data_interpolated.resize(mmi->_data_curr.size());
				}
				ASSERT_IN_DEV_BUILD(mmi->_data_interpolated.size() >= mmi->_data_curr.size());

				ASSERT_IN_DEV_BUILD((mmi->_data_curr.size() % mmi->_stride) == 0);
				int num = mmi->_data_curr.size() / mmi->_stride;

				const float *pf_prev = mmi->_data_prev.ptr();
				const float *pf_curr = mmi->_data_curr.ptr();
				float *pf_int = mmi->_data_interpolated.ptrw();

				bool use_lerp = mmi->quality == 0;

				// Temporary transform (needed for swizzling).
				Transform3D tp, tc, tr; // (transform prev, curr and result)

				// Test for cache friendliness versus doing branchless.
				for (int n = 0; n < num; n++) {
					// Transform.
					if (use_lerp) {
						for (int i = 0; i < mmi->_vf_size_xform; i++) {
							pf_int[i] = Math::lerp(pf_prev[i], pf_curr[i], f);
						}
					} else {
						// Silly swizzling, this will slow things down.
						// No idea why it is using this format...
						// ... maybe due to the shader.
						tp.basis.rows[0][0] = pf_prev[0];
						tp.basis.rows[0][1] = pf_prev[1];
						tp.basis.rows[0][2] = pf_prev[2];
						tp.basis.rows[1][0] = pf_prev[4];
						tp.basis.rows[1][1] = pf_prev[5];
						tp.basis.rows[1][2] = pf_prev[6];
						tp.basis.rows[2][0] = pf_prev[8];
						tp.basis.rows[2][1] = pf_prev[9];
						tp.basis.rows[2][2] = pf_prev[10];
						tp.origin.x = pf_prev[3];
						tp.origin.y = pf_prev[7];
						tp.origin.z = pf_prev[11];

						tc.basis.rows[0][0] = pf_curr[0];
						tc.basis.rows[0][1] = pf_curr[1];
						tc.basis.rows[0][2] = pf_curr[2];
						tc.basis.rows[1][0] = pf_curr[4];
						tc.basis.rows[1][1] = pf_curr[5];
						tc.basis.rows[1][2] = pf_curr[6];
						tc.basis.rows[2][0] = pf_curr[8];
						tc.basis.rows[2][1] = pf_curr[9];
						tc.basis.rows[2][2] = pf_curr[10];
						tc.origin.x = pf_curr[3];
						tc.origin.y = pf_curr[7];
						tc.origin.z = pf_curr[11];

						TransformInterpolator::interpolate_transform_3d(tp, tc, tr, f);

						pf_int[0] = tr.basis.rows[0][0];
						pf_int[1] = tr.basis.rows[0][1];
						pf_int[2] = tr.basis.rows[0][2];
						pf_int[4] = tr.basis.rows[1][0];
						pf_int[5] = tr.basis.rows[1][1];
						pf_int[6] = tr.basis.rows[1][2];
						pf_int[8] = tr.basis.rows[2][0];
						pf_int[9] = tr.basis.rows[2][1];
						pf_int[10] = tr.basis.rows[2][2];
						pf_int[3] = tr.origin.x;
						pf_int[7] = tr.origin.y;
						pf_int[11] = tr.origin.z;
					}

					pf_prev += mmi->_vf_size_xform;
					pf_curr += mmi->_vf_size_xform;
					pf_int += mmi->_vf_size_xform;

					// Color.
					if (mmi->_vf_size_color == 4) {
						for (int i = 0; i < 4; i++) {
							pf_int[i] = Math::lerp(pf_prev[i], pf_curr[i], f);
						}

						pf_prev += 4;
						pf_curr += 4;
						pf_int += 4;
					}

					// Custom data.
					if (mmi->_vf_size_data == 4) {
						for (int i = 0; i < 4; i++) {
							pf_int[i] = Math::lerp(pf_prev[i], pf_curr[i], f);
						}

						pf_prev += 4;
						pf_curr += 4;
						pf_int += 4;
					}
				}

				_multimesh_set_buffer(rid, mmi->_data_interpolated);

				// TODO: Make sure AABBs are constantly up to date through the interpolation?
				// NYI.
			}
		}
	}
}
