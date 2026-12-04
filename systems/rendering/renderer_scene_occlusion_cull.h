/**************************************************************************/
/*  renderer_scene_occlusion_cull.h                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "core/io/image.h"
#include "core/math/projection.h"
#include "systems/rendering/rendering_system_enums.h"

#include <cfloat> // FLT_MIN, FLT_MAX

class RendererSceneOcclusionCull {
protected:
	static RendererSceneOcclusionCull *singleton;

public:
	class HZBuffer {
	protected:
		LocalVector<float> data;
		LocalVector<Size2i> sizes;
		LocalVector<float *> mips;

		RID debug_texture;
		Ref<Image> debug_image;
		PackedByteArray debug_data;
		float debug_tex_range = 0.0f;

		uint64_t occlusion_frame = 0;
		Size2i occlusion_buffer_size;

		_FORCE_INLINE_ bool _is_occluded(const real_t in_bounds_arg[6], const Vector3 &in_cam_position, const Transform3D &in_cam_inv_transform, const Projection &in_cam_projection, real_t in_near, bool in_is_orthogonal) const {
			if (is_empty()) {
				return false;
			}

			Vector3 closest_point = in_cam_position.clamp(Vector3(in_bounds_arg[0], in_bounds_arg[1], in_bounds_arg[2]), Vector3(in_bounds_arg[3], in_bounds_arg[4], in_bounds_arg[5]));

			if (closest_point == in_cam_position) {
				return false;
			}

			Vector3 closest_point_view = in_cam_inv_transform.xform(closest_point);
			if (closest_point_view.z > -in_near) {
				return false;
			}

			// Force distance calculation to use double precision to avoid floating-point overflow for distant objects.
			closest_point = closest_point - in_cam_position;
			float min_depth = Math::sqrt((double)closest_point.x * (double)closest_point.x + (double)closest_point.y * (double)closest_point.y + (double)closest_point.z * (double)closest_point.z);

			Vector2 rect_min = Vector2(FLT_MAX, FLT_MAX);
			Vector2 rect_max = Vector2(FLT_MIN, FLT_MIN);

			for (int j = 0; j < 8; j++) {
				// Bitmask to cycle through the corners of the AABB.
				Vector3 corner = Vector3(
						j & 4 ? in_bounds_arg[0] : in_bounds_arg[3],
						j & 2 ? in_bounds_arg[1] : in_bounds_arg[4],
						j & 1 ? in_bounds_arg[2] : in_bounds_arg[5]);
				Vector3 view = in_cam_inv_transform.xform(corner);

				// When using an orthogonal camera, the closest point of an AABB to the camera is guaranteed to be a corner.
				if (in_is_orthogonal) {
					min_depth = MIN(min_depth, -view.z);
				}

				Vector3 projected = in_cam_projection.xform(view);

				if (-view.z < 0.0) {
					rect_min = Vector2(0.0f, 0.0f);
					rect_max = Vector2(1.0f, 1.0f);
					break;
				}

				Vector2 normalized = Vector2(projected.x * 0.5f + 0.5f, projected.y * 0.5f + 0.5f);
				rect_min = rect_min.min(normalized);
				rect_max = rect_max.max(normalized);
			}

			rect_max = rect_max.minf(1);
			rect_min = rect_min.maxf(0);

			int mip_count = mips.size();

			Vector2 screen_diagonal = (rect_max - rect_min) * sizes[0];
			float size = MAX(screen_diagonal.x, screen_diagonal.y);
			float l = Math::ceil(Math::log2(size));
			int lod = CLAMP(l, 0, mip_count - 1);

			const int max_samples = 512;
			int sample_count = 0;
			bool visible = true;

			for (; lod >= 0; lod--) {
				int w = sizes[lod].x;
				int h = sizes[lod].y;

				int minx = CLAMP(rect_min.x * w - 1, 0, w - 1);
				int maxx = CLAMP(rect_max.x * w + 1, 0, w - 1);

				int miny = CLAMP(rect_min.y * h - 1, 0, h - 1);
				int maxy = CLAMP(rect_max.y * h + 1, 0, h - 1);

				sample_count += (maxx - minx + 1) * (maxy - miny + 1);

				if (sample_count > max_samples) {
					return false;
				}

				visible = false;
				for (int y = miny; y <= maxy; y++) {
					for (int x = minx; x <= maxx; x++) {
						float depth = mips[lod][y * w + x];
						if (depth > min_depth) {
							visible = true;
							break;
						}
					}
					if (visible) {
						break;
					}
				}

				if (!visible) {
					return true;
				}
			}

			return !visible;
		}

	public:
		static bool occlusion_jitter_enabled;

		_FORCE_INLINE_ bool is_empty() const {
			return sizes.is_empty();
		}

		virtual void clear();
		virtual void resize(const Size2i &in_size_arg);

		void update_mips();

		// Thin wrapper around _is_occluded(),
		// allowing occlusion timers to delay the disappearance
		// of objects to prevent flickering when using jittering.
		_FORCE_INLINE_ bool is_occluded(const real_t in_bounds_arg[6], const Vector3 &in_cam_position, const Transform3D &in_cam_inv_transform, const Projection &in_cam_projection, real_t in_near, bool in_is_orthogonal, uint64_t &out_occlusion_timeout) const {
			bool occluded = _is_occluded(in_bounds_arg, in_cam_position, in_cam_inv_transform, in_cam_projection, in_near, in_is_orthogonal);

			// Special case, temporal jitter disabled,
			// so we don't use occlusion timers.
			if (!occlusion_jitter_enabled) {
				return occluded;
			}

			if (!occluded) {
//#define DEBUG_RASTER_OCCLUSION_JITTER
#ifdef DEBUG_RASTER_OCCLUSION_JITTER
				out_occlusion_timeout = occlusion_frame + 1;
#else
				out_occlusion_timeout = occlusion_frame + 9;
#endif
			} else if (out_occlusion_timeout) {
				// Regular timeout, allow occlusion culling
				// to proceed as normal after the delay.
				if (occlusion_frame >= out_occlusion_timeout) {
					out_occlusion_timeout = 0;
				}
			}

			return occluded && !out_occlusion_timeout;
		}

		RID get_debug_texture();
		const Size2i &get_occlusion_buffer_size() const { return occlusion_buffer_size; }

		virtual ~HZBuffer() {}
	};

	static RendererSceneOcclusionCull *get_singleton() { return singleton; }

	void _print_warning() {
		PRINT_WARNING_ONCE("Occlusion culling is disabled at build-time.");
	}

	virtual bool is_occluder(RID in_rid) { return false; }
	virtual RID occluder_allocate() { return RID(); }
	virtual void occluder_initialize(RID in_occluder) {}
	virtual void free_occluder(RID in_occluder) { _print_warning(); }
	virtual void occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) { _print_warning(); }

	virtual void add_scenario(RID in_scenario) {}
	virtual void remove_scenario(RID in_scenario) {}
	virtual void scenario_set_instance(RID in_scenario, RID in_instance, RID in_occluder, const Transform3D &in_xform, bool in_enabled) { _print_warning(); }
	virtual void scenario_remove_instance(RID in_scenario, RID in_instance) { _print_warning(); }

	virtual void add_buffer(RID in_buffer_arg) { _print_warning(); }
	virtual void remove_buffer(RID in_buffer_arg) { _print_warning(); }
	virtual HZBuffer *buffer_get_ptr(RID in_buffer_arg) {
		return nullptr;
	}
	virtual void buffer_set_scenario(RID in_buffer_arg, RID in_scenario) { _print_warning(); }
	virtual void buffer_set_size(RID in_buffer_arg, const Vector2i &in_size_arg) { _print_warning(); }
	virtual void buffer_update(RID in_buffer_arg, const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal) {}

	virtual RID buffer_get_debug_texture(RID in_buffer_arg) {
		_print_warning();
		return RID();
	}

	virtual void set_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality) {}

	RendererSceneOcclusionCull() {
		singleton = this;
	}

	virtual ~RendererSceneOcclusionCull() {
		singleton = nullptr;
	}
};
