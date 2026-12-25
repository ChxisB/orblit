/**************************************************************************/
/*  multimesh_cull.h                                                      */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/math/aabb.h"
#include "core/math/plane.h"
#include "core/math/transform_spatial.h"
#include "systems/rendering/renderer_rendering_device/shaders/effects/multimesh_cull.glsl.gen.h"

namespace RendererRD {

// Culls the instances of a multimesh on the GPU, once for each view that draws
// it. A view keeps the list of instances it sees and the indirect draws that
// read that list.
class MultiMeshCull final {
public:
	// The camera and eight directional shadow splits.
	static constexpr uint32_t MAX_VIEWS = 9;
	// Below this the dispatch costs more than the instances it saves.
	static constexpr uint32_t MIN_INSTANCES = 1024;
	static constexpr uint32_t COMMAND_WORDS = 5;

	// shortcut: buffers stay until the instance is freed, even once it stops being
	// culled. Free idle views if that memory matters.
	struct View {
		RID source;
		RID params;
		RID blocks;
		RID visible;
		RID commands;
		RID cull_set;
		// Set 2 of the scene shader: the transforms and the visible list.
		RID draw_set;
		uint32_t capacity = 0;
		// The dispatch the draws of this view belong to.
		uint64_t run = 0;
		LocalVector<uint32_t> command_data;

		[[nodiscard]] uint32_t get_draw_count(uint32_t p_command) const { return command_data[p_command * COMMAND_WORDS]; }
		void set_draw_count(uint32_t p_command, uint32_t p_count) { command_data[p_command * COMMAND_WORDS] = p_count; }
	};

	struct Views {
		View views[MAX_VIEWS];
	};

	// The sides of the camera or shadow split that a list draws for.
	struct CullView {
		uint32_t slot = 0;
		const Plane *planes = nullptr;
		uint32_t plane_count = 0;
	};

	// What one view needs to cull one multimesh.
	struct Request {
		RID source;
		uint32_t instance_count = 0;
		uint32_t command_count = 0;
		uint32_t stride = 0; // In vec4.
		uint32_t first_instance = 0;
		AABB mesh_aabb;
		Transform3D transform;
		float margin = 0;
		const Plane *planes = nullptr;
		uint32_t plane_count = 0;
		RID draw_shader;
		uint32_t draw_set_index = 0;
	};

private:
	// Matches the Params buffer of the shader.
	struct Params {
		float planes[6][4];
		float model[3][4];
		float sphere[4];
		float margin;
		uint32_t plane_count;
		uint32_t instance_count;
		uint32_t stride;
		uint32_t first_instance;
		uint32_t command_count;
		uint32_t pad[2];
	};

	struct Job {
		View *view = nullptr;
		Params params = {};
	};

	enum Pass {
		PASS_COUNT,
		PASS_SCAN,
		PASS_WRITE,
	};

	MultimeshCullShaderRD shader;
	RID shader_version;
	RID pipeline;
	LocalVector<Job> jobs;
	uint64_t next_run = 1;

	[[nodiscard]] static Params _pack_params(const Request &p_request);
	static void _free_view(View &p_view);
	void _fit_view(View &p_view, const Request &p_request);
	void _dispatch_pass(RenderingDevice::ComputeListID p_list, Pass p_pass) const;

public:
	MultiMeshCull();
	~MultiMeshCull();
	// It frees its shader and pipeline, so it has one owner.
	MultiMeshCull(const MultiMeshCull &) = delete;
	MultiMeshCull &operator=(const MultiMeshCull &) = delete;

	// Null when the project turns culling off, or the build uses doubles.
	[[nodiscard]] static MultiMeshCull *create_if_enabled();

	// The parts of a request that the multimesh knows. The renderer adds the
	// instance, the view and the scene shader.
	[[nodiscard]] static Request request_for(RID p_multimesh);

	// Whether a shader keeps its vertices where the cull test expects them.
	template <class ShaderData>
	[[nodiscard]] static bool can_cull_with(const ShaderData &p_shader, float p_cull_margin, bool p_emulates_point_size) {
		// The cull bounds the mesh where the instance transform puts it. A shader
		// that replaces that transform or the projection can draw it anywhere.
		if (p_shader.uses_position || p_shader.writes_modelview_or_projection) {
			return false;
		}
		// One that moves vertices needs a cull margin to say how far.
		if ((p_shader.uses_vertex || p_shader.skips_vertex_transform) && p_cull_margin <= 0) {
			return false;
		}
		return !(p_shader.uses_point_size && p_emulates_point_size);
	}

	// Adds the view to the next dispatch. Set its draw counts before then.
	void queue(View &p_view, const Request &p_request);
	[[nodiscard]] bool is_queued(const View &p_view) const { return p_view.run == next_run; }
	// Culls the queued views. Returns the run their draws check, or 0.
	uint64_t dispatch();

	static void free_views(Views *p_views);
};

} // namespace RendererRD
