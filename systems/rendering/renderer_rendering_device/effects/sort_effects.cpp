/**************************************************************************/
/*  sort_effects.cpp                                                      */

#include "sort_effects.h"
// #include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"

using namespace RendererRD;

SortEffects::SortEffects() {
	Vector<String> sort_modes;
	sort_modes.push_back("\n#define MODE_SORT_BLOCK\n");
	sort_modes.push_back("\n#define MODE_SORT_STEP\n");
	sort_modes.push_back("\n#define MODE_SORT_INNER\n");

	shader.initialize(sort_modes);

	shader_version = shader.version_create();

	for (int i = 0; i < SORT_MODE_MAX; i++) {
		pipelines[i] = RenderingDevice::get_singleton()->compute_pipeline_create(shader.version_get_shader(shader_version, i));
	}
}

SortEffects::~SortEffects() {
	shader.version_free(shader_version);
}

void SortEffects::sort_buffer(RID in_uniform_set, int in_size_arg) {
	PushConstant push_constant;
	push_constant.total_elements = in_size_arg;

	bool done = true;

	int numThreadGroups = ((in_size_arg - 1) >> 9) + 1;

	if (numThreadGroups > 1) {
		done = false;
	}

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipelines[SORT_MODE_BLOCK]);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, in_uniform_set, 1);
	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(PushConstant));
	RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, numThreadGroups, 1, 1);

	int presorted = 512;

	while (!done) {
		RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

		done = true;
		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipelines[SORT_MODE_STEP]);

		numThreadGroups = 0;

		if (in_size_arg > presorted) {
			if (in_size_arg > presorted * 2) {
				done = false;
			}

			int pow2 = presorted;
			while (pow2 < in_size_arg) {
				pow2 *= 2;
			}
			numThreadGroups = pow2 >> 9;
		}

		unsigned int nMergeSize = presorted * 2;

		for (unsigned int nMergeSubSize = nMergeSize >> 1; nMergeSubSize > 256; nMergeSubSize = nMergeSubSize >> 1) {
			push_constant.job_params[0] = nMergeSubSize;
			if (nMergeSubSize == nMergeSize >> 1) {
				push_constant.job_params[1] = (2 * nMergeSubSize - 1);
				push_constant.job_params[2] = -1;
			} else {
				push_constant.job_params[1] = nMergeSubSize;
				push_constant.job_params[2] = 1;
			}
			push_constant.job_params[3] = 0;

			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(PushConstant));
			RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, numThreadGroups, 1, 1);
			RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);
		}

		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipelines[SORT_MODE_INNER]);
		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(PushConstant));
		RenderingDevice::get_singleton()->compute_list_dispatch(compute_list, numThreadGroups, 1, 1);

		presorted *= 2;
	}

	RenderingDevice::get_singleton()->compute_list_end();
}
