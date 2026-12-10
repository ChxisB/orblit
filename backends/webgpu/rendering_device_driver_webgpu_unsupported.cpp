/**************************************************************************/
/*  rendering_device_driver_webgpu_unsupported.cpp                        */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"

// The base class declares these pure virtual, and has_feature reports none of them, so RenderingDevice never
// calls them. Each one fails loudly instead of doing nothing, which breaks the rule against an override that
// refuses, because WebGPU has no counterpart.

RenderingDeviceDriver::AccelerationStructureID RenderingDeviceDriverWebGPU::blas_create(VectorView<AccelerationStructureGeometry> in_geometries, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_AFTER_ERROR_MSG(AccelerationStructureID(), "WebGPU has no ray tracing.");
}

RenderingDeviceDriver::AccelerationStructureID RenderingDeviceDriverWebGPU::tlas_create(uint32_t in_max_instance_count, BitField<AccelerationStructureFlagBits> in_flags_arg) {
	RETURN_VALUE_AFTER_ERROR_MSG(AccelerationStructureID(), "WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::acceleration_structure_instance_write(uint8_t *out_driver_instance, const AccelerationStructureInstance &in_instance) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::acceleration_structure_free(AccelerationStructureID in_acceleration_structure) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

uint32_t RenderingDeviceDriverWebGPU::acceleration_structure_get_scratch_size_bytes(AccelerationStructureID in_acceleration_structure) {
	RETURN_VALUE_AFTER_ERROR_MSG(0, "WebGPU has no ray tracing.");
}

RenderingDeviceDriver::RaytracingPipelineID RenderingDeviceDriverWebGPU::raytracing_pipeline_create(VectorView<PipelineShader> in_shaders, VectorView<uint32_t> in_raygen_shader_indices, VectorView<uint32_t> in_miss_shader_indices, VectorView<HitGroup> in_hit_groups, uint32_t in_max_trace_recursion_depth, ShaderID in_layout_defining_shader) {
	RETURN_VALUE_AFTER_ERROR_MSG(RaytracingPipelineID(), "WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::raytracing_pipeline_free(RaytracingPipelineID in_pipeline) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

bool RenderingDeviceDriverWebGPU::raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID in_pipeline, uint32_t in_group_index_offset, VectorView<uint32_t> in_group_indices, uint8_t *out_data_arg, uint32_t in_data_stride_bytes) {
	RETURN_VALUE_AFTER_ERROR_MSG(false, "WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_build_blas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_build_tlas(CommandBufferID in_cmd_buffer, AccelerationStructureID in_acceleration_structure, BufferID in_scratch_buffer, BufferID in_instance_buffer, uint32_t in_instance_offset, uint32_t in_instance_count) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_bind_raytracing_pipeline(CommandBufferID in_cmd_buffer, RaytracingPipelineID in_pipeline) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_bind_raytracing_uniform_set(CommandBufferID in_cmd_buffer, UniformSetID in_uniform_set, ShaderID in_shader, uint32_t in_set_index) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_trace_rays(CommandBufferID in_cmd_buffer, const ShaderBindingTable &in_raygen_sbt, const ShaderBindingTable &in_miss_sbt, const ShaderBindingTable &in_hit_sbt, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_depth) {
	RETURN_AFTER_ERROR_MSG("WebGPU has no ray tracing.");
}

void RenderingDeviceDriverWebGPU::command_render_draw_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	RETURN_AFTER_ERROR_MSG("WebGPU cannot read a draw count from a buffer.");
}

void RenderingDeviceDriverWebGPU::command_render_draw_indexed_indirect_count(CommandBufferID in_cmd_buffer, BufferID in_indirect_buffer, uint64_t in_offset_arg, BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	RETURN_AFTER_ERROR_MSG("WebGPU cannot read a draw count from a buffer.");
}

void RenderingDeviceDriverWebGPU::command_render_clear_attachments(CommandBufferID in_cmd_buffer, VectorView<AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) {
	// A clear inside a pass has no WebGPU call. A load op clears at the start of a pass.
	RETURN_AFTER_ERROR_MSG("WebGPU cannot clear part of an attachment inside a pass.");
}
