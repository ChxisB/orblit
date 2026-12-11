/**************************************************************************/
/*  rendering_device_driver_webgpu_queue.cpp                              */
/**************************************************************************/

#include "backends/webgpu/rendering_device_driver_webgpu.h"

#include <algorithm>
#include <utility>

namespace {

// The browser has one queue and runs its work in call order. These stand in for the objects of a driver
// with several queues, and any non zero id is valid.
constexpr uint64_t QUEUE_STAND_IN_ID = 1;

} //namespace

RenderingDeviceDriver::CommandQueueFamilyID RenderingDeviceDriverWebGPU::command_queue_family_get(BitField<CommandQueueFamilyBits> in_cmd_queue_family_bits, RenderingContextDriver::SurfaceID in_surface) {
	return CommandQueueFamilyID(QUEUE_STAND_IN_ID);
}

RenderingDeviceDriver::CommandQueueID RenderingDeviceDriverWebGPU::command_queue_create(CommandQueueFamilyID in_cmd_queue_family, bool in_identify_as_main_queue) {
	return CommandQueueID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::command_queue_free(CommandQueueID in_cmd_queue) {
}

Error RenderingDeviceDriverWebGPU::command_queue_execute_and_present(CommandQueueID in_cmd_queue, VectorView<SemaphoreID> in_wait_semaphores, VectorView<CommandBufferID> in_cmd_buffers, VectorView<SemaphoreID> in_cmd_semaphores, FenceID in_cmd_fence, VectorView<SwapChainID> in_swap_chains) {
	// The queue runs a write and a submit in call order, so the ring goes up before the commands that read it.
	ring->flush();
	WebGPU::CommandEncoder encoder = WebGPU::command_encoder_create();
	for (uint32_t i = 0; i < in_cmd_buffers.size(); i++) {
		CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(in_cmd_buffers[i].id);
		if (!cb->stream.is_empty()) {
			WebGPU::encode(encoder, cb->stream);
		}
		// The encoder holds the views a clear or a resolve made.
		cb->transient_views.clear();
	}
	WebGPU::queue_submit(WebGPU::command_encoder_finish(std::move(encoder)));
	// The browser shows the canvas texture when the frame callback ends, so nothing presents here.
	return OK;
}

RenderingDeviceDriver::FenceID RenderingDeviceDriverWebGPU::fence_create() {
	return FenceID(QUEUE_STAND_IN_ID);
}

Error RenderingDeviceDriverWebGPU::fence_wait(FenceID in_fence) {
	// A submit is the last call the page makes to the queue before it returns to the browser.
	return OK;
}

void RenderingDeviceDriverWebGPU::fence_free(FenceID in_fence) {
}

RenderingDeviceDriver::SemaphoreID RenderingDeviceDriverWebGPU::semaphore_create() {
	return SemaphoreID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::semaphore_free(SemaphoreID in_semaphore) {
}

bool RenderingDeviceDriverWebGPU::pipeline_cache_create(const Vector<uint8_t> &in_data_arg) {
	// The browser keeps its own pipeline cache.
	return false;
}

void RenderingDeviceDriverWebGPU::pipeline_cache_free() {
}

size_t RenderingDeviceDriverWebGPU::pipeline_cache_query_size() {
	return 0;
}

Vector<uint8_t> RenderingDeviceDriverWebGPU::pipeline_cache_serialize() {
	return Vector<uint8_t>();
}

RenderingDeviceDriver::QueryPoolID RenderingDeviceDriverWebGPU::timestamp_query_pool_create(uint32_t in_query_count) {
	return QueryPoolID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::timestamp_query_pool_free(QueryPoolID in_pool_id) {
}

void RenderingDeviceDriverWebGPU::timestamp_query_pool_get_results(QueryPoolID in_pool_id, uint32_t in_query_count, uint64_t *out_results) {
	// Timestamp queries need an optional feature the driver does not ask for, so every result is zero.
	std::fill(out_results, out_results + in_query_count, 0);
}

uint64_t RenderingDeviceDriverWebGPU::timestamp_query_result_to_time(uint64_t in_result) {
	return in_result;
}

void RenderingDeviceDriverWebGPU::command_timestamp_query_pool_reset(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_query_count) {
}

void RenderingDeviceDriverWebGPU::command_timestamp_write(CommandBufferID in_cmd_buffer, QueryPoolID in_pool_id, uint32_t in_index) {
}

void RenderingDeviceDriverWebGPU::command_begin_label(CommandBufferID in_cmd_buffer, const char *in_label_name, const Color &in_color) {
}

void RenderingDeviceDriverWebGPU::command_end_label(CommandBufferID in_cmd_buffer) {
}

void RenderingDeviceDriverWebGPU::command_insert_breadcrumb(CommandBufferID in_cmd_buffer, uint32_t in_data_arg) {
}

void RenderingDeviceDriverWebGPU::begin_segment(uint32_t in_frame_index, uint32_t in_frames_drawn) {
	ring->begin_frame();
}

void RenderingDeviceDriverWebGPU::end_segment() {
}
