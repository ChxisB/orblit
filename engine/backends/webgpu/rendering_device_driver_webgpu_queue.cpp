/**************************************************************************/
/*  rendering_device_driver_webgpu_queue.cpp                              */
/**************************************************************************/

#include "engine/backends/webgpu/rendering_device_driver_webgpu.h"

#include <algorithm>
#include <utility>

namespace {

// The browser has one queue and runs its work in call order. These stand in for the objects of a driver
// with several queues, and any non zero id is valid.
constexpr uint64_t QUEUE_STAND_IN_ID = 1;

} //namespace

RDD::CommandQueueFamilyID RenderingDeviceDriverWebGPU::command_queue_family_get(BitField<CommandQueueFamilyBits> p_cmd_queue_family_bits, RenderingContextDriver::SurfaceID p_surface) {
	return CommandQueueFamilyID(QUEUE_STAND_IN_ID);
}

RDD::CommandQueueID RenderingDeviceDriverWebGPU::command_queue_create(CommandQueueFamilyID p_cmd_queue_family, bool p_identify_as_main_queue) {
	return CommandQueueID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::command_queue_free(CommandQueueID p_cmd_queue) {
}

Error RenderingDeviceDriverWebGPU::command_queue_execute_and_present(CommandQueueID p_cmd_queue, VectorView<SemaphoreID> p_wait_semaphores, VectorView<CommandBufferID> p_cmd_buffers, VectorView<SemaphoreID> p_cmd_semaphores, FenceID p_cmd_fence, VectorView<SwapChainID> p_swap_chains) {
	// The queue runs a write and a submit in call order, so the ring goes up before the commands that read it.
	ring->flush();
	WebGPU::CommandEncoder encoder = WebGPU::command_encoder_create();
	for (uint32_t i = 0; i < p_cmd_buffers.size(); i++) {
		CommandBufferInfo *cb = reinterpret_cast<CommandBufferInfo *>(p_cmd_buffers[i].id);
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

RDD::FenceID RenderingDeviceDriverWebGPU::fence_create() {
	return FenceID(QUEUE_STAND_IN_ID);
}

Error RenderingDeviceDriverWebGPU::fence_wait(FenceID p_fence) {
	// A submit is the last call the page makes to the queue before it returns to the browser.
	return OK;
}

void RenderingDeviceDriverWebGPU::fence_free(FenceID p_fence) {
}

RDD::SemaphoreID RenderingDeviceDriverWebGPU::semaphore_create() {
	return SemaphoreID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::semaphore_free(SemaphoreID p_semaphore) {
}

bool RenderingDeviceDriverWebGPU::pipeline_cache_create(const Vector<uint8_t> &p_data) {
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

RDD::QueryPoolID RenderingDeviceDriverWebGPU::timestamp_query_pool_create(uint32_t p_query_count) {
	return QueryPoolID(QUEUE_STAND_IN_ID);
}

void RenderingDeviceDriverWebGPU::timestamp_query_pool_free(QueryPoolID p_pool_id) {
}

void RenderingDeviceDriverWebGPU::timestamp_query_pool_get_results(QueryPoolID p_pool_id, uint32_t p_query_count, uint64_t *r_results) {
	// Timestamp queries need an optional feature the driver does not ask for, so every result is zero.
	std::fill(r_results, r_results + p_query_count, 0);
}

uint64_t RenderingDeviceDriverWebGPU::timestamp_query_result_to_time(uint64_t p_result) {
	return p_result;
}

void RenderingDeviceDriverWebGPU::command_timestamp_query_pool_reset(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_query_count) {
}

void RenderingDeviceDriverWebGPU::command_timestamp_write(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_index) {
}

void RenderingDeviceDriverWebGPU::command_begin_label(CommandBufferID p_cmd_buffer, const char *p_label_name, const Color &p_color) {
}

void RenderingDeviceDriverWebGPU::command_end_label(CommandBufferID p_cmd_buffer) {
}

void RenderingDeviceDriverWebGPU::command_insert_breadcrumb(CommandBufferID p_cmd_buffer, uint32_t p_data) {
}

void RenderingDeviceDriverWebGPU::begin_segment(uint32_t p_frame_index, uint32_t p_frames_drawn) {
	ring->begin_frame();
}

void RenderingDeviceDriverWebGPU::end_segment() {
}
