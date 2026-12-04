/**************************************************************************/
/*  metal3_objects.cpp                                                    */

/**************************************************************************/
/*                                                                        */
/* Portions of this code were derived from MoltenVK.                      */
/*                                                                        */
/* Copyright (c) 2015-2023 The Brenwill Workshop Ltd.                     */
/* (http://www.brenwill.com)                                              */
/*                                                                        */
/* Licensed under the Apache License, Version 2.0 (the "License");        */
/* you may not use this file except in compliance with the License.       */
/* You may obtain a copy of the License at                                */
/*                                                                        */
/*     http://www.apache.org/licenses/LICENSE-2.0                         */
/*                                                                        */
/* Unless required by applicable law or agreed to in writing, software    */
/* distributed under the License is distributed on an "AS IS" BASIS,      */
/* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or        */
/* implied. See the License for the specific language governing           */
/* permissions and limitations under the License.                         */
/**************************************************************************/

#include "metal3_objects.h"

#include "backends/metal/metal_utils.h"
#include "backends/metal/pixel_formats.h"
#include "backends/metal/rendering_device_driver_metal3.h"
#include "backends/metal/rendering_shader_container_metal.h"

#include <algorithm>

using namespace MTL3;

MDCommandBuffer::MDCommandBuffer(MTL::CommandQueue *in_queue_arg, ::RenderingDeviceDriverMetal *in_device_driver) :
		_scratch(in_device_driver->get_allocator()), queue(in_queue_arg) {
	device_driver = in_device_driver;
	type = MDCommandBufferStateType::None;
	sync_mode = device_driver->sync_mode;
	if (sync_mode != RDM::SyncMode::HazardTracking) {
		_create_level_fences(in_device_driver->get_device());
	}
}

void MDCommandBuffer::_encode_residency(MTL::RenderCommandEncoder *in_enc) {
	if (sync_mode == RDM::SyncMode::HazardTracking) {
		return; // ResourceTracker handles residency + hazards.
	}
	MetalAllocator *alloc = device_driver->get_allocator();
	if (alloc->get_heap_generation() != _resident_heaps_generation) {
		_resident_heaps.clear();
		_resident_heaps_generation = alloc->get_heaps(_resident_heaps);
	}
	in_enc->useHeaps(_resident_heaps.ptr(), _resident_heaps.size(), MTL::RenderStageVertex | MTL::RenderStageFragment);
	device_driver->encode_imported_resources(in_enc);
}

void MDCommandBuffer::_encode_residency(MTL::ComputeCommandEncoder *in_enc) {
	if (sync_mode == RDM::SyncMode::HazardTracking) {
		return;
	}
	MetalAllocator *alloc = device_driver->get_allocator();
	if (alloc->get_heap_generation() != _resident_heaps_generation) {
		_resident_heaps.clear();
		_resident_heaps_generation = alloc->get_heaps(_resident_heaps);
	}
	in_enc->useHeaps(_resident_heaps.ptr(), _resident_heaps.size());
	device_driver->encode_imported_resources(in_enc);
}

// Both render stages on both sides. Narrower masks (update after fragment, wait
// before vertex) would allow more overlap, but the graph does not tell us which
// stage of a pass reads or writes, so use the conservative mask.
static constexpr MTL::RenderStages RENDER_FENCE_STAGES = MTL::RenderStageVertex | MTL::RenderStageFragment;

void MDCommandBuffer::_fence_wait(MTL::RenderCommandEncoder *in_enc) {
	MTL::Fence *fence = _fence_to_wait();
	if (in_enc && fence) {
		in_enc->waitForFence(fence, RENDER_FENCE_STAGES);
	}
}

void MDCommandBuffer::_fence_wait(MTL::ComputeCommandEncoder *in_enc) {
	MTL::Fence *fence = _fence_to_wait();
	if (in_enc && fence) {
		in_enc->waitForFence(fence);
	}
}

void MDCommandBuffer::_fence_wait(MTL::BlitCommandEncoder *in_enc) {
	MTL::Fence *fence = _fence_to_wait();
	if (in_enc && fence) {
		in_enc->waitForFence(fence);
	}
}

void MDCommandBuffer::_fence_update(MTL::RenderCommandEncoder *in_enc) {
	if (!in_enc) {
		return;
	}
	if (MTL::Fence *fence = _fence_to_update()) {
		in_enc->updateFence(fence, RENDER_FENCE_STAGES);
	}
}

void MDCommandBuffer::_fence_update(MTL::ComputeCommandEncoder *in_enc) {
	if (!in_enc) {
		return;
	}
	if (MTL::Fence *fence = _fence_to_update()) {
		in_enc->updateFence(fence);
	}
}

void MDCommandBuffer::_fence_update(MTL::BlitCommandEncoder *in_enc) {
	if (!in_enc) {
		return;
	}
	if (MTL::Fence *fence = _fence_to_update()) {
		in_enc->updateFence(fence);
	}
}

void MDCommandBuffer::begin_label(const char *in_label_name, const Color &in_color) {
	NS::SharedPtr<NS::String> s = NS::TransferPtr(NS::String::alloc()->init(in_label_name, NS::UTF8StringEncoding));
	switch (type) {
		case MDCommandBufferStateType::None:
			command_buffer()->pushDebugGroup(s.get());
			break;
		case MDCommandBufferStateType::Render:
			render.encoder->pushDebugGroup(s.get());
			break;
		case MDCommandBufferStateType::InlineRender:
			inline_render.encoder->pushDebugGroup(s.get());
			break;
		case MDCommandBufferStateType::Compute:
			compute.encoder->pushDebugGroup(s.get());
			break;
		case MDCommandBufferStateType::Blit:
			blit.encoder->pushDebugGroup(s.get());
			break;
	}
	label_stack.push_back({ type, false });
}

void MDCommandBuffer::end_label() {
	if (label_stack.is_empty()) {
		return;
	}
	LabelStackEntry entry = label_stack[label_stack.size() - 1];
	label_stack.remove_at(label_stack.size() - 1);
	if (entry.stale) {
		return;
	}
	switch (entry.type) {
		case MDCommandBufferStateType::None:
			command_buffer()->popDebugGroup();
			break;
		case MDCommandBufferStateType::Render:
			render.encoder->popDebugGroup();
			break;
		case MDCommandBufferStateType::InlineRender:
			inline_render.encoder->popDebugGroup();
			break;
		case MDCommandBufferStateType::Compute:
			compute.encoder->popDebugGroup();
			break;
		case MDCommandBufferStateType::Blit:
			blit.encoder->popDebugGroup();
			break;
	}
}

void MDCommandBuffer::_pop_active_encoder_labels() {
	if (type == MDCommandBufferStateType::None) {
		return;
	}
	for (int64_t i = (int64_t)label_stack.size() - 1; i >= 0; i--) {
		LabelStackEntry &entry = label_stack[i];
		if (entry.stale || entry.type != type) {
			continue;
		}
		switch (type) {
			case MDCommandBufferStateType::Render:
				render.encoder->popDebugGroup();
				break;
			case MDCommandBufferStateType::InlineRender:
				inline_render.encoder->popDebugGroup();
				break;
			case MDCommandBufferStateType::Compute:
				compute.encoder->popDebugGroup();
				break;
			case MDCommandBufferStateType::Blit:
				blit.encoder->popDebugGroup();
				break;
			case MDCommandBufferStateType::None:
				break;
		}
		entry.stale = true;
	}
}

void MDCommandBuffer::_begin() {
	ASSERT_IN_DEV_BUILD(!commandBuffer && !state_begin);
	state_begin = true;
	binding_cache.clear();
	_scratch.reset();
	inline_render.reset();
	release_resources();
}

MDCommandBuffer::Alloc MDCommandBuffer::allocate_arg_buffer(uint32_t in_size_arg) {
	return _scratch.allocate(in_size_arg);
}

void MDCommandBuffer::_end() {
	switch (type) {
		case MDCommandBufferStateType::None:
			return;
		case MDCommandBufferStateType::Render:
			return render_end_pass();
		case MDCommandBufferStateType::InlineRender:
			return _end_inline_render();
		case MDCommandBufferStateType::Compute:
			return _end_compute_dispatch();
		case MDCommandBufferStateType::Blit:
			return _end_blit();
	}
}

void MDCommandBuffer::_commit() {
	end();
	commandBuffer->commit();
	commandBuffer.reset();
	state_begin = false;
}

MTL::CommandBuffer *MDCommandBuffer::command_buffer() {
	ASSERT_IN_DEV_BUILD(state_begin);
	if (!commandBuffer) {
		commandBuffer = NS::RetainPtr(queue->commandBuffer());
	}
	return commandBuffer.get();
}

void MDCommandBuffer::pipeline_barrier(BitField<RenderingDeviceDriver::PipelineStageBits> in_src_stages,
		BitField<RenderingDeviceDriver::PipelineStageBits> in_dst_stages,
		VectorView<RenderingDeviceDriver::MemoryAccessBarrier> in_memory_barriers,
		VectorView<RenderingDeviceDriver::BufferBarrier> in_buffer_barriers,
		VectorView<RenderingDeviceDriver::TextureBarrier> in_texture_barriers,
		VectorView<RenderingDeviceDriver::AccelerationStructureBarrier> in_acceleration_structure_barriers) {
	// Nothing to do. Ordering between levels is carried by the level fences,
	// which are driven by command_group_begin/command_group_end. The only live
	// caller for Metal is the render graph's _group_barriers_for_render_commands;
	// the transfer-worker calls in rendering_device.cpp are gated on
	// API_TRAIT_TEXTURES_REQUIRE_LAYOUT_TRANSITIONS, which Metal returns false
	// for, and RenderingDevice exposes no public barrier API.
	ASSERT_IN_DEV_BUILD(!(render.encoder || compute.encoder || blit.encoder || inline_render.encoder));
}

#pragma mark - Timestamp

// metal-cpp does not expose MTLCounterDontSample or MTLCounterErrorValue.
static constexpr NS::UInteger COUNTER_DONT_SAMPLE = NS::UIntegerMax;
static constexpr uint64_t COUNTER_ERROR_VALUE = UINT64_MAX;

QueryPool *QueryPool::create(MTL::Device *in_device_arg, uint32_t in_count) {
	MTL::CounterSet *counter_set = nullptr;
	NS::Array *counter_sets = in_device_arg->counterSets();
	for (NS::UInteger i = 0; i < counter_sets->count(); i++) {
		MTL::CounterSet *cs = counter_sets->object<MTL::CounterSet>(i);
		if (cs->name()->isEqualToString(MTL::CommonCounterSetTimestamp)) {
			counter_set = cs;
			break;
		}
	}
	if (counter_set == nullptr) {
		return nullptr;
	}

	NS::SharedPtr<MTL::CounterSampleBufferDescriptor> desc = NS::TransferPtr(MTL::CounterSampleBufferDescriptor::alloc()->init());
	desc->setCounterSet(counter_set);
	// Shared storage makes the samples resolvable on the CPU, so no blit pass is
	// needed to convert them.
	desc->setStorageMode(MTL::StorageModeShared);
	desc->setSampleCount(in_count);

	NS::Error *error = nullptr;
	NS::SharedPtr<MTL::CounterSampleBuffer> sample_buffer = NS::TransferPtr(in_device_arg->newCounterSampleBuffer(desc.get(), &error));
	RETURN_VALUE_IF_MSG(error != nullptr, nullptr, vformat("Failed to create counter sample buffer: %s", String(error->localizedDescription()->utf8String())));

	QueryPool *pool = heap_new(QueryPool);
	pool->sample_buffer = sample_buffer;
	pool->dummy_buffer = NS::TransferPtr(in_device_arg->newBuffer(1, MTL::ResourceStorageModePrivate | MTL::ResourceHazardTrackingModeUntracked));
	pool->device = in_device_arg;
	in_device_arg->sampleTimestamps(&pool->cpu_base, &pool->gpu_base);
	pool->count = in_count;
	return pool;
}

double QueryPool::_resolve_timestamp_to_nano() {
	if (timestamp_to_nano != 0.0) {
		return timestamp_to_nano;
	}

	MTL::Timestamp cpu_now = 0;
	MTL::Timestamp gpu_now = 0;
	device->sampleTimestamps(&cpu_now, &gpu_now);
	if (gpu_now <= gpu_base || cpu_now <= cpu_base) {
		return 0.0; // Too soon to correlate; try again on the next readback.
	}
	timestamp_to_nano = (double)(cpu_now - cpu_base) / (double)(gpu_now - gpu_base);
	return timestamp_to_nano;
}

void QueryPool::get_results(uint32_t in_count, uint64_t *out_results) {
	double to_nano = _resolve_timestamp_to_nano();
	if (to_nano == 0.0) {
		memset(out_results, 0, in_count * sizeof(uint64_t));
		return;
	}

	NS::Data *data = sample_buffer->resolveCounterRange(NS::Range::Make(0, in_count));
	RETURN_IF_NULL(data);
	const MTL::CounterResultTimestamp *src = (const MTL::CounterResultTimestamp *)data->bytes();
	uint64_t last = 0;
	for (uint32_t i = 0; i < in_count; i++) {
		// A slot the GPU never wrote resolves to the error value; hold the previous
		// reading so the profiler reports a zero length span rather than garbage.
		last = src[i].timestamp == COUNTER_ERROR_VALUE ? last : uint64_t((double)src[i].timestamp * to_nano);
		out_results[i] = last;
	}
}

void MDCommandBuffer::timestamp_write(QueryPool *in_pool, uint32_t in_index) {
	end();

	NS::SharedPtr<MTL::BlitPassDescriptor> desc = NS::TransferPtr(MTL::BlitPassDescriptor::alloc()->init());
	MTL::BlitPassSampleBufferAttachmentDescriptor *sba = desc->sampleBufferAttachments()->object(0);
	sba->setSampleBuffer(in_pool->get_sample_buffer());
	sba->setStartOfEncoderSampleIndex(in_index);
	sba->setEndOfEncoderSampleIndex(COUNTER_DONT_SAMPLE);

	// A self contained encoder: the state machine stays in the None state, so this
	// must not go through _ensure_blit_encoder(), which cannot take a descriptor.
	MTL::BlitCommandEncoder *enc = command_buffer()->blitCommandEncoder(desc.get());
#ifdef DEV_ENABLED
	enc->setLabel(NS::String::string(vformat("Timestamp %03d", in_index).utf8().get_data(), NS::UTF8StringEncoding));
#endif
	_fence_wait(enc);
	// An encoder with no commands may be elided, which would drop the sample.
	enc->fillBuffer(in_pool->get_dummy_buffer(), NS::Range::Make(0, 1), 0);
	_fence_update(enc);
	enc->endEncoding();
}

void MDCommandBuffer::bind_pipeline(RenderingDeviceDriver::PipelineID in_pipeline) {
	MDPipeline *p = (MDPipeline *)(in_pipeline.id);

	// End the current encoder if the new pipeline requires a new encoder type.
	if (type == MDCommandBufferStateType::InlineRender) {
		_end_inline_render();
	} else if (type == MDCommandBufferStateType::Blit) {
		_end_blit();
	}

	if (p->type == MDPipelineType::Render) {
		ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
		MDRenderPipeline *rp = (MDRenderPipeline *)p;

		if (!render.encoder) {
			// This error would happen if the render pass failed.
			RETURN_IF_NULL_MSG(render.desc.get(), "Render pass descriptor is null.");

			// This condition occurs when there are no attachments when calling render_next_subpass()
			// and is due to the SUPPORTS_FRAGMENT_SHADER_WITH_ONLY_SIDE_EFFECTS flag.
			render.desc->setDefaultRasterSampleCount(static_cast<NS::UInteger>(rp->sample_count));

			render.encoder = NS::RetainPtr(command_buffer()->renderCommandEncoder(render.desc.get()));
			render.clear_arg_buffer_cache();
			render.encoder_raster = MDRenderPipeline::RasterState();
			_encode_residency(render.encoder.get());
			_fence_wait(render.encoder.get());
		}

		if (render.pipeline != rp) {
			if (render.pipeline && render.pipeline->shader != rp->shader) {
				// Push constants belong to the previous shader; RenderingDevice requires them to be supplied again.
				render.dirty.clear_flag(RenderState::DIRTY_PUSH);
				push_constant_binding = MetalPushConstantBinding();
			}
			render.dirty.set_flag((RenderState::DirtyFlag)(RenderState::DIRTY_PIPELINE | RenderState::DIRTY_RASTER));
			// Mark all uniforms as dirty, as variants of a shader pipeline may have a different entry point ABI,
			// due to setting force_active_argument_buffer_resources = true for spirv_cross::CompilerMSL::Options.
			//
			// binding_cache is kept, so unchanged bindings are not reissued. Slots written outside the
			// cache (push constants, view mask) are invalidated at the write site in _render_set_dirty_state.
			render.mark_uniforms_dirty();
			render.pipeline = rp;
			render.raster_state = rp->raster_state;
		}
	} else if (p->type == MDPipelineType::Compute) {
		ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);

		MDComputePipeline *cp = (MDComputePipeline *)p;
		if (compute.pipeline != cp) {
			if (compute.pipeline && compute.pipeline->shader != cp->shader) {
				// Push constants belong to the previous shader; RenderingDevice requires them to be supplied again.
				compute.dirty.clear_flag(ComputeState::DIRTY_PUSH);
				push_constant_binding = MetalPushConstantBinding();
			}
			compute.dirty.set_flag(ComputeState::DIRTY_PIPELINE);
			binding_cache.clear();
			compute.mark_uniforms_dirty();
			compute.pipeline = cp;
		}
	}
}

void MDCommandBuffer::mark_push_constants_dirty() {
	switch (type) {
		case MDCommandBufferStateType::Render:
			render.dirty.set_flag(RenderState::DirtyFlag::DIRTY_PUSH);
			break;
		case MDCommandBufferStateType::Compute:
			compute.dirty.set_flag(ComputeState::DirtyFlag::DIRTY_PUSH);
			break;
		default:
			break;
	}
}

MTL::BlitCommandEncoder *MDCommandBuffer::_ensure_blit_encoder() {
	switch (type) {
		case MDCommandBufferStateType::None:
			break;
		case MDCommandBufferStateType::Render:
			render_end_pass();
			break;
		case MDCommandBufferStateType::InlineRender:
			_end_inline_render();
			break;
		case MDCommandBufferStateType::Compute:
			_end_compute_dispatch();
			break;
		case MDCommandBufferStateType::Blit:
			return blit.encoder.get();
	}

	type = MDCommandBufferStateType::Blit;
	blit.encoder = NS::RetainPtr(command_buffer()->blitCommandEncoder());
	_fence_wait(blit.encoder.get());

	return blit.encoder.get();
}

void MDCommandBuffer::resolve_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureLayout in_src_texture_layout, uint32_t in_src_layer, uint32_t in_src_mipmap, RenderingDeviceDriver::TextureID in_dst_texture, RenderingDeviceDriver::TextureLayout in_dst_texture_layout, uint32_t in_dst_layer, uint32_t in_dst_mipmap) {
	MTL::Texture *src_tex = rid::get<RDM::TextureInfo>(in_src_texture)->texture.get();
	MTL::Texture *dst_tex = rid::get<RDM::TextureInfo>(in_dst_texture)->texture.get();

	NS::SharedPtr<MTL::RenderPassDescriptor> mtlRPD = NS::TransferPtr(MTL::RenderPassDescriptor::alloc()->init());
	MTL::RenderPassColorAttachmentDescriptor *mtlColorAttDesc = mtlRPD->colorAttachments()->object(0);
	mtlColorAttDesc->setLoadAction(MTL::LoadActionLoad);
	mtlColorAttDesc->setStoreAction(MTL::StoreActionMultisampleResolve);

	mtlColorAttDesc->setTexture(src_tex);
	mtlColorAttDesc->setResolveTexture(dst_tex);
	mtlColorAttDesc->setLevel(in_src_mipmap);
	mtlColorAttDesc->setSlice(in_src_layer);
	mtlColorAttDesc->setResolveLevel(in_dst_mipmap);
	mtlColorAttDesc->setResolveSlice(in_dst_layer);
	MTL::RenderCommandEncoder *enc = get_new_render_encoder_with_descriptor(mtlRPD.get());
	enc->setLabel(MTLSTR("Resolve Image"));
	_set_inline_render_encoder(enc);
}

void MDCommandBuffer::clear_color_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, const Color &in_color, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) {
	MTL::Texture *src_tex = rid::get<RDM::TextureInfo>(in_texture)->texture.get();

	if (src_tex->parentTexture()) {
		// Clear via the parent texture rather than the view.
		src_tex = src_tex->parentTexture();
	}

	PixelFormats &pf = device_driver->get_pixel_formats();

	if (pf.isDepthFormat(src_tex->pixelFormat()) || pf.isStencilFormat(src_tex->pixelFormat())) {
		RETURN_AFTER_ERROR_MSG("invalid: depth or stencil texture format");
	}

	NS::SharedPtr<MTL::RenderPassDescriptor> desc = NS::TransferPtr(MTL::RenderPassDescriptor::alloc()->init());

	if (in_subresources.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT)) {
		MTL::RenderPassColorAttachmentDescriptor *caDesc = desc->colorAttachments()->object(0);
		caDesc->setTexture(src_tex);
		caDesc->setLoadAction(MTL::LoadActionClear);
		caDesc->setStoreAction(MTL::StoreActionStore);
		caDesc->setClearColor(MTL::ClearColor(in_color.r, in_color.g, in_color.b, in_color.a));

		// Extract the mipmap levels that are to be updated.
		uint32_t mipLvlStart = in_subresources.base_mipmap;
		uint32_t mipLvlCnt = in_subresources.mipmap_count;
		uint32_t mipLvlEnd = mipLvlStart + mipLvlCnt;

		NS::UInteger levelCount = src_tex->mipmapLevelCount();

		// Extract the cube or array layers (slices) that are to be updated.
		bool is3D = src_tex->textureType() == MTL::TextureType3D;
		uint32_t layerStart = is3D ? 0 : in_subresources.base_layer;
		uint32_t layerCnt = in_subresources.layer_count;
		uint32_t layerEnd = layerStart + layerCnt;

		const MetalFeatures &features = device_driver->get_device_properties().features;

		// Iterate across mipmap levels and layers, and perform an empty render to clear each.
		for (uint32_t mipLvl = mipLvlStart; mipLvl < mipLvlEnd; mipLvl++) {
			RETURN_IF_BAD_INDEX_MSG(mipLvl, levelCount, "mip level out of range");

			caDesc->setLevel(mipLvl);

			// If a 3D image, we need to get the depth for each level.
			if (is3D) {
				layerCnt = mipmapLevelSizeFromTexture(src_tex, mipLvl).depth;
				layerEnd = layerStart + layerCnt;
			}

			if ((features.layeredRendering && src_tex->sampleCount() == 1) || features.multisampleLayeredRendering) {
				// We can clear all layers at once.
				if (is3D) {
					caDesc->setDepthPlane(layerStart);
				} else {
					caDesc->setSlice(layerStart);
				}
				desc->setRenderTargetArrayLength(layerCnt);
				MTL::RenderCommandEncoder *enc = get_new_render_encoder_with_descriptor(desc.get());
				enc->setLabel(MTLSTR("Clear Image"));
				if (mipLvl + 1 == mipLvlEnd) {
					_set_inline_render_encoder(enc);
				} else {
					_fence_update(enc);
					enc->endEncoding();
				}
			} else {
				for (uint32_t layer = layerStart; layer < layerEnd; layer++) {
					if (is3D) {
						caDesc->setDepthPlane(layer);
					} else {
						caDesc->setSlice(layer);
					}
					MTL::RenderCommandEncoder *enc = get_new_render_encoder_with_descriptor(desc.get());
					enc->setLabel(MTLSTR("Clear Image"));
					if (mipLvl + 1 == mipLvlEnd && layer + 1 == layerEnd) {
						_set_inline_render_encoder(enc);
					} else {
						_fence_update(enc);
						enc->endEncoding();
					}
				}
			}
		}
	}
}

void MDCommandBuffer::clear_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, uint64_t in_offset_arg, uint64_t in_size_arg) {
	MTL::BlitCommandEncoder *blit_enc = _ensure_blit_encoder();
	const RDM::BufferInfo *buffer = (const RDM::BufferInfo *)in_buffer_arg.id;

	blit_enc->fillBuffer(buffer->buffer.get(), NS::Range(in_offset_arg, in_size_arg), 0);
}

void MDCommandBuffer::clear_depth_stencil_texture(RenderingDeviceDriver::TextureID in_texture, RenderingDeviceDriver::TextureLayout in_texture_layout, float in_depth, uint8_t in_stencil, const RenderingDeviceDriver::TextureSubresourceRange &in_subresources) {
	MTL::Texture *src_tex = rid::get<RDM::TextureInfo>(in_texture)->texture.get();

	if (src_tex->parentTexture()) {
		// Clear via the parent texture rather than the view.
		src_tex = src_tex->parentTexture();
	}

	PixelFormats &pf = device_driver->get_pixel_formats();

	bool is_depth_format = pf.isDepthFormat(src_tex->pixelFormat());
	bool is_stencil_format = pf.isStencilFormat(src_tex->pixelFormat());

	if (!is_depth_format && !is_stencil_format) {
		RETURN_AFTER_ERROR_MSG("invalid: color texture format");
	}

	bool clear_depth = is_depth_format && in_subresources.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT);
	bool clear_stencil = is_stencil_format && in_subresources.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT);

	if (clear_depth || clear_stencil) {
		NS::SharedPtr<MTL::RenderPassDescriptor> desc = NS::TransferPtr(MTL::RenderPassDescriptor::alloc()->init());

		MTL::RenderPassDepthAttachmentDescriptor *daDesc = desc->depthAttachment();
		if (clear_depth) {
			daDesc->setTexture(src_tex);
			daDesc->setLoadAction(MTL::LoadActionClear);
			daDesc->setStoreAction(MTL::StoreActionStore);
			daDesc->setClearDepth(in_depth);
		}

		MTL::RenderPassStencilAttachmentDescriptor *saDesc = desc->stencilAttachment();
		if (clear_stencil) {
			saDesc->setTexture(src_tex);
			saDesc->setLoadAction(MTL::LoadActionClear);
			saDesc->setStoreAction(MTL::StoreActionStore);
			saDesc->setClearStencil(in_stencil);
		}

		// Extract the mipmap levels that are to be updated.
		uint32_t mipLvlStart = in_subresources.base_mipmap;
		uint32_t mipLvlCnt = in_subresources.mipmap_count;
		uint32_t mipLvlEnd = mipLvlStart + mipLvlCnt;

		uint32_t levelCount = src_tex->mipmapLevelCount();

		// Extract the cube or array layers (slices) that are to be updated.
		bool is3D = src_tex->textureType() == MTL::TextureType3D;
		uint32_t layerStart = is3D ? 0 : in_subresources.base_layer;
		uint32_t layerCnt = in_subresources.layer_count;
		uint32_t layerEnd = layerStart + layerCnt;

		const MetalFeatures &features = device_driver->get_device_properties().features;

		// Iterate across mipmap levels and layers, and perform and empty render to clear each.
		for (uint32_t mipLvl = mipLvlStart; mipLvl < mipLvlEnd; mipLvl++) {
			RETURN_IF_BAD_INDEX_MSG(mipLvl, levelCount, "mip level out of range");

			if (clear_depth) {
				daDesc->setLevel(mipLvl);
			}
			if (clear_stencil) {
				saDesc->setLevel(mipLvl);
			}

			// If a 3D image, we need to get the depth for each level.
			if (is3D) {
				layerCnt = mipmapLevelSizeFromTexture(src_tex, mipLvl).depth;
				layerEnd = layerStart + layerCnt;
			}

			if ((features.layeredRendering && src_tex->sampleCount() == 1) || features.multisampleLayeredRendering) {
				// We can clear all layers at once.
				if (is3D) {
					if (clear_depth) {
						daDesc->setDepthPlane(layerStart);
					}
					if (clear_stencil) {
						saDesc->setDepthPlane(layerStart);
					}
				} else {
					if (clear_depth) {
						daDesc->setSlice(layerStart);
					}
					if (clear_stencil) {
						saDesc->setSlice(layerStart);
					}
				}
				desc->setRenderTargetArrayLength(layerCnt);
				MTL::RenderCommandEncoder *enc = get_new_render_encoder_with_descriptor(desc.get());
				enc->setLabel(MTLSTR("Clear Image"));
				if (mipLvl + 1 == mipLvlEnd) {
					_set_inline_render_encoder(enc);
				} else {
					_fence_update(enc);
					enc->endEncoding();
				}
			} else {
				for (uint32_t layer = layerStart; layer < layerEnd; layer++) {
					if (is3D) {
						if (clear_depth) {
							daDesc->setDepthPlane(layer);
						}
						if (clear_stencil) {
							saDesc->setDepthPlane(layer);
						}
					} else {
						if (clear_depth) {
							daDesc->setSlice(layer);
						}
						if (clear_stencil) {
							saDesc->setSlice(layer);
						}
					}
					MTL::RenderCommandEncoder *enc = get_new_render_encoder_with_descriptor(desc.get());
					enc->setLabel(MTLSTR("Clear Image"));
					if (mipLvl + 1 == mipLvlEnd && layer + 1 == layerEnd) {
						_set_inline_render_encoder(enc);
					} else {
						_fence_update(enc);
						enc->endEncoding();
					}
				}
			}
		}
	}
}

void MDCommandBuffer::copy_buffer(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferCopyRegion> in_regions) {
	const RDM::BufferInfo *src = (const RDM::BufferInfo *)in_src_buffer.id;
	const RDM::BufferInfo *dst = (const RDM::BufferInfo *)in_dst_buffer.id;

	MTL::BlitCommandEncoder *enc = _ensure_blit_encoder();

	for (uint32_t i = 0; i < in_regions.size(); i++) {
		RenderingDeviceDriver::BufferCopyRegion region = in_regions[i];
		enc->copyFromBuffer(src->buffer.get(), region.src_offset,
				dst->buffer.get(), region.dst_offset, region.size);
	}
}

void MDCommandBuffer::copy_texture(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::TextureCopyRegion> in_regions) {
	MTL::Texture *src = rid::get<RDM::TextureInfo>(in_src_texture)->texture.get();
	MTL::Texture *dst = rid::get<RDM::TextureInfo>(in_dst_texture)->texture.get();

	MTL::BlitCommandEncoder *enc = _ensure_blit_encoder();
	PixelFormats &pf = device_driver->get_pixel_formats();

	MTL::PixelFormat src_fmt = src->pixelFormat();
	bool src_is_compressed = pf.getFormatType(src_fmt) == MTLFormatType::Compressed;
	MTL::PixelFormat dst_fmt = dst->pixelFormat();
	bool dst_is_compressed = pf.getFormatType(dst_fmt) == MTLFormatType::Compressed;

	// Validate copy.
	if (src->sampleCount() != dst->sampleCount() || pf.getBytesPerBlock(src_fmt) != pf.getBytesPerBlock(dst_fmt)) {
		RETURN_AFTER_ERROR_MSG("Cannot copy between incompatible pixel formats, such as formats of different pixel sizes, or between images with different sample counts.");
	}

	// If source and destination have different formats and at least one is compressed, a temporary buffer is required.
	bool need_tmp_buffer = (src_fmt != dst_fmt) && (src_is_compressed || dst_is_compressed);
	if (need_tmp_buffer) {
		RETURN_AFTER_ERROR_MSG("not implemented: copy with intermediate buffer");
	}

	NS::SharedPtr<MTL::Texture> src_view;
	if (src_fmt != dst_fmt) {
		src_view = NS::TransferPtr(src->newTextureView(dst_fmt));
		src = src_view.get();
	}

	for (uint32_t i = 0; i < in_regions.size(); i++) {
		RenderingDeviceDriver::TextureCopyRegion region = in_regions[i];

		MTL::Size extent = MTLSizeFromVector3i(region.size);

		// If copies can be performed using direct texture-texture copying, do so.
		uint32_t src_level = region.src_subresources.mipmap;
		uint32_t src_base_layer = region.src_subresources.base_layer;
		MTL::Size src_extent = mipmapLevelSizeFromTexture(src, src_level);
		uint32_t dst_level = region.dst_subresources.mipmap;
		uint32_t dst_base_layer = region.dst_subresources.base_layer;
		MTL::Size dst_extent = mipmapLevelSizeFromTexture(dst, dst_level);

		// All layers may be copied at once, if the extent completely covers both images.
		if (src_extent == extent && dst_extent == extent) {
			enc->copyFromTexture(src, src_base_layer, src_level,
					dst, dst_base_layer, dst_level,
					region.src_subresources.layer_count, 1);
		} else {
			MTL::Origin src_origin = MTLOriginFromVector3i(region.src_offset);
			MTL::Size src_size = clampMTLSize(extent, src_origin, src_extent);
			uint32_t layer_count = 0;
			if ((src->textureType() == MTL::TextureType3D) != (dst->textureType() == MTL::TextureType3D)) {
				// In the case, the number of layers to copy is in extent.depth. Use that value,
				// then clamp the depth, so we don't try to copy more than Metal will allow.
				layer_count = extent.depth;
				src_size.depth = 1;
			} else {
				layer_count = region.src_subresources.layer_count;
			}
			MTL::Origin dst_origin = MTLOriginFromVector3i(region.dst_offset);

			for (uint32_t layer = 0; layer < layer_count; layer++) {
				// We can copy between a 3D and a 2D image easily. Just copy between
				// one slice of the 2D image and one plane of the 3D image at a time.
				if ((src->textureType() == MTL::TextureType3D) == (dst->textureType() == MTL::TextureType3D)) {
					enc->copyFromTexture(src, src_base_layer + layer, src_level, src_origin, src_size,
							dst, dst_base_layer + layer, dst_level, dst_origin);
				} else if (src->textureType() == MTL::TextureType3D) {
					enc->copyFromTexture(src, src_base_layer, src_level,
							MTL::Origin(src_origin.x, src_origin.y, src_origin.z + layer), src_size,
							dst, dst_base_layer + layer, dst_level, dst_origin);
				} else {
					ASSERT_IN_DEV_BUILD(dst->textureType() == MTL::TextureType3D);
					enc->copyFromTexture(src, src_base_layer + layer, src_level, src_origin, src_size,
							dst, dst_base_layer, dst_level,
							MTL::Origin(dst_origin.x, dst_origin.y, dst_origin.z + layer));
				}
			}
		}
	}
}

void MDCommandBuffer::copy_buffer_to_texture(RenderingDeviceDriver::BufferID in_src_buffer, RenderingDeviceDriver::TextureID in_dst_texture, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) {
	_copy_texture_buffer(CopySource::Buffer, in_dst_texture, in_src_buffer, in_regions);
}

void MDCommandBuffer::copy_texture_to_buffer(RenderingDeviceDriver::TextureID in_src_texture, RenderingDeviceDriver::BufferID in_dst_buffer, VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) {
	_copy_texture_buffer(CopySource::Texture, in_src_texture, in_dst_buffer, in_regions);
}

void MDCommandBuffer::_copy_texture_buffer(CopySource in_source,
		RenderingDeviceDriver::TextureID in_texture,
		RenderingDeviceDriver::BufferID in_buffer_arg,
		VectorView<RenderingDeviceDriver::BufferTextureCopyRegion> in_regions) {
	const RDM::BufferInfo *buffer = (const RDM::BufferInfo *)in_buffer_arg.id;
	MTL::Texture *texture = rid::get<RDM::TextureInfo>(in_texture)->texture.get();

	MTL::BlitCommandEncoder *enc = _ensure_blit_encoder();

	PixelFormats &pf = device_driver->get_pixel_formats();
	MTL::PixelFormat mtlPixFmt = texture->pixelFormat();

	MTL::BlitOption options = MTL::BlitOptionNone;
	if (pf.isPVRTCFormat(mtlPixFmt)) {
		options |= MTL::BlitOptionRowLinearPVRTC;
	}

	for (uint32_t i = 0; i < in_regions.size(); i++) {
		RenderingDeviceDriver::BufferTextureCopyRegion region = in_regions[i];

		uint32_t mip_level = region.texture_subresource.mipmap;
		MTL::Origin txt_origin = MTL::Origin(region.texture_offset.x, region.texture_offset.y, region.texture_offset.z);
		MTL::Size src_extent = mipmapLevelSizeFromTexture(texture, mip_level);
		MTL::Size txt_size = clampMTLSize(MTL::Size(region.texture_region_size.x, region.texture_region_size.y, region.texture_region_size.z),
				txt_origin,
				src_extent);

		uint32_t buffImgWd = region.texture_region_size.x;
		uint32_t buffImgHt = region.texture_region_size.y;

		NS::UInteger bytesPerRow = pf.getBytesPerRow(mtlPixFmt, buffImgWd);
		NS::UInteger bytesPerImg = pf.getBytesPerLayer(mtlPixFmt, bytesPerRow, buffImgHt);

		MTL::BlitOption blit_options = options;

		if (pf.isDepthFormat(mtlPixFmt) && pf.isStencilFormat(mtlPixFmt)) {
			// Don't reduce depths of 32-bit depth/stencil formats.
			if (region.texture_subresource.aspect == RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH) {
				if (pf.getBytesPerTexel(mtlPixFmt) != 4) {
					bytesPerRow -= buffImgWd;
					bytesPerImg -= buffImgWd * buffImgHt;
				}
				blit_options |= MTL::BlitOptionDepthFromDepthStencil;
			} else if (region.texture_subresource.aspect == RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL) {
				// The stencil component is always 1 byte per pixel.
				bytesPerRow = buffImgWd;
				bytesPerImg = buffImgWd * buffImgHt;
				blit_options |= MTL::BlitOptionStencilFromDepthStencil;
			}
		}

		if (!isArrayTexture(texture->textureType())) {
			bytesPerImg = 0;
		}

		if (in_source == CopySource::Buffer) {
			enc->copyFromBuffer(buffer->buffer.get(), region.buffer_offset,
					bytesPerRow, bytesPerImg, txt_size,
					texture, region.texture_subresource.layer, mip_level, txt_origin, blit_options);
		} else {
			enc->copyFromTexture(texture, region.texture_subresource.layer, mip_level,
					txt_origin, txt_size,
					buffer->buffer.get(), region.buffer_offset,
					bytesPerRow, bytesPerImg, blit_options);
		}
	}
}

MTL::RenderCommandEncoder *MDCommandBuffer::get_new_render_encoder_with_descriptor(MTL::RenderPassDescriptor *in_desc_arg) {
	switch (type) {
		case MDCommandBufferStateType::None:
			break;
		case MDCommandBufferStateType::Render:
			render_end_pass();
			break;
		case MDCommandBufferStateType::InlineRender:
			_end_inline_render();
			break;
		case MDCommandBufferStateType::Compute:
			_end_compute_dispatch();
			break;
		case MDCommandBufferStateType::Blit:
			_end_blit();
			break;
	}

	MTL::RenderCommandEncoder *enc = command_buffer()->renderCommandEncoder(in_desc_arg);
	_encode_residency(enc);
	_fence_wait(enc);
	return enc;
}

#pragma mark - Render Commands

void MDCommandBuffer::render_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);

	if (uint32_t new_size = in_first_set_index + in_set_count; render.uniform_sets.size() < new_size) {
		uint32_t s = render.uniform_sets.size();
		render.uniform_sets.resize(new_size);
		// Set intermediate values to null.
		std::fill(&render.uniform_sets[s], render.uniform_sets.end().operator->(), nullptr);
	}

	const MDShader *shader = (const MDShader *)in_shader.id;
	DynamicOffsetLayout layout = shader->dynamic_offset_layout;

	// Clear bits for sets being bound, then OR new values.
	for (uint32_t i = 0; i < in_set_count && render.dynamic_offsets != 0; i++) {
		uint32_t set_index = in_first_set_index + i;
		uint32_t count = layout.get_count(set_index);
		if (count > 0) {
			uint32_t shift = layout.get_offset_index_shift(set_index);
			uint32_t mask = ((1u << (count * 4u)) - 1u) << shift;
			render.dynamic_offsets &= ~mask; // Clear this set's bits
		}
	}
	render.dynamic_offsets |= in_dynamic_offsets;

	for (size_t i = 0; i < in_set_count; ++i) {
		MDUniformSet *set = (MDUniformSet *)(in_uniform_sets[i].id);

		uint32_t index = in_first_set_index + i;
		if (render.uniform_sets[index] != set || layout.get_count(index) > 0) {
			render.dirty.set_flag(RenderState::DIRTY_UNIFORMS);
			render.uniform_set_mask |= 1ULL << index;
			render.uniform_sets[index] = set;
		}
	}
}

void MDCommandBuffer::render_clear_attachments(VectorView<RenderingDeviceDriver::AttachmentClear> in_attachment_clears, VectorView<Rect2i> in_rects) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);

	const MDSubpass &subpass = render.get_subpass();

	uint32_t vertex_count = in_rects.size() * 6 * subpass.view_count;
	simd::float4 *vertices = ALLOCA_ARRAY(simd::float4, vertex_count);
	simd::float4 clear_colors[ClearAttKey::ATTACHMENT_COUNT];

	Size2i size = render.frameBuffer->size;
	Rect2i render_area = render.clip_to_render_area({ { 0, 0 }, size });
	size = Size2i(render_area.position.x + render_area.size.width, render_area.position.y + render_area.size.height);
	_populate_vertices(vertices, size, in_rects);

	ClearAttKey key;
	key.sample_count = render.pass->get_sample_count();
	if (subpass.view_count > 1) {
		key.enable_layered_rendering();
	}

	float depth_value = 0;
	uint32_t stencil_value = 0;

	for (uint32_t i = 0; i < in_attachment_clears.size(); i++) {
		const RenderingDeviceDriver::AttachmentClear &attClear = in_attachment_clears[i];
		uint32_t attachment_index;
		if (attClear.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT)) {
			attachment_index = attClear.color_attachment;
		} else {
			attachment_index = subpass.depth_stencil_reference.attachment;
		}

		const MDAttachment &mda = render.pass->attachments[attachment_index];
		if (attClear.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_COLOR_BIT)) {
			key.set_color_format(attachment_index, mda.format);

			clear_colors[attachment_index] = simd_make_float4(
					attClear.value.color.r,
					attClear.value.color.g,
					attClear.value.color.b,
					attClear.value.color.a);
		}

		if (attClear.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_DEPTH_BIT)) {
			key.set_depth_format(mda.format);
			depth_value = attClear.value.depth;
		}

		if (attClear.aspect.has_flag(RenderingDeviceDriver::TEXTURE_ASPECT_STENCIL_BIT)) {
			key.set_stencil_format(mda.format);
			stencil_value = attClear.value.stencil;
		}
	}
	clear_colors[ClearAttKey::DEPTH_INDEX] = simd_make_float4(depth_value);

	MTL::RenderCommandEncoder *enc = render.encoder.get();

	MDResourceCache &cache = device_driver->get_resource_cache();

	enc->pushDebugGroup(MTLSTR("ClearAttachments"));
	enc->setRenderPipelineState(cache.get_clear_render_pipeline_state(key, nullptr));

	MDRenderPipeline::RasterState clear_state = render.encoder_raster;
	clear_state.depth_stencil = cache.get_depth_stencil_state(key.is_depth_enabled(), key.is_stencil_enabled());
	clear_state.cull_mode = MTL::CullModeNone;
	clear_state.fill_mode = MTL::TriangleFillModeFill;
	clear_state.depth_bias = MDRenderPipeline::RasterState::DepthBias();
	clear_state.stencil.enabled = true;
	clear_state.stencil.front_reference = stencil_value;
	clear_state.stencil.back_reference = stencil_value;
	clear_state.apply(enc, render.encoder_raster);

	enc->setViewport(MTL::Viewport{ 0, 0, (double)size.width, (double)size.height, 0.0, 1.0 });
	enc->setScissorRect(MTL::ScissorRect{ 0, 0, (NS::UInteger)size.width, (NS::UInteger)size.height });

	enc->setVertexBytes(clear_colors, sizeof(clear_colors), 0);
	if (key.has_color_attachment()) {
		enc->setFragmentBytes(clear_colors, sizeof(clear_colors), 0);
	}
	enc->setVertexBytes(vertices, vertex_count * sizeof(vertices[0]), device_driver->get_metal_buffer_index_for_vertex_attribute_binding(VERT_CONTENT_BUFFER_INDEX));

	enc->drawPrimitives(MTL::PrimitiveTypeTriangle, (NS::UInteger)0, vertex_count);
	enc->popDebugGroup();

	render.dirty.set_flag((RenderState::DirtyFlag)(RenderState::DIRTY_PIPELINE | RenderState::DIRTY_RASTER));
	binding_cache.clear();
	render.clear_arg_buffer_cache();
	render.mark_uniforms_dirty({ 0 }); // Mark index 0 dirty, if there is already a binding for index 0.
	render.mark_viewport_dirty();
	render.mark_scissors_dirty();
	render.mark_vertex_dirty();
}

void MDCommandBuffer::_render_set_dirty_state() {
	_render_bind_uniform_sets();

	if (render.dirty.has_flag(RenderState::DIRTY_PUSH)) {
		uint32_t slot = push_constant_binding.get_binding();
		if (push_constant_binding.has(RenderingDeviceDriver::SHADER_STAGE_VERTEX)) {
			render.encoder->setVertexBytes(push_constant_data, push_constant_data_len, slot);
			render.arg_buffer_cache[RenderState::ARG_BUFFER_STAGE_VERTEX].invalidate_buffer(slot);
		}
		if (push_constant_binding.has(RenderingDeviceDriver::SHADER_STAGE_FRAGMENT)) {
			render.encoder->setFragmentBytes(push_constant_data, push_constant_data_len, slot);
			render.arg_buffer_cache[RenderState::ARG_BUFFER_STAGE_FRAGMENT].invalidate_buffer(slot);
		}
		binding_cache.invalidate_buffer(slot);
	}

	const MDSubpass &subpass = render.get_subpass();
	if (subpass.view_count > 1) {
		uint32_t view_range[2] = { 0, subpass.view_count };
		render.encoder->setVertexBytes(view_range, sizeof(view_range), VIEW_MASK_BUFFER_INDEX);
		render.encoder->setFragmentBytes(view_range, sizeof(view_range), VIEW_MASK_BUFFER_INDEX);
		binding_cache.invalidate_buffer(VIEW_MASK_BUFFER_INDEX);
	}

	if (render.dirty.has_flag(RenderState::DIRTY_PIPELINE)) {
		render.encoder->setRenderPipelineState(render.pipeline->state.get());
	}

	if (render.dirty.has_flag(RenderState::DIRTY_VIEWPORT)) {
		render.encoder->setViewports(reinterpret_cast<const MTL::Viewport *>(render.viewports.ptr()), render.viewports.size());
	}

	if (render.dirty.has_flag(RenderState::DIRTY_RASTER)) {
		if (render.raster_state.blend.enabled && render.blend_constants.has_value()) {
			render.raster_state.blend.set_color(*render.blend_constants);
		}
		render.raster_state.apply(render.encoder.get(), render.encoder_raster);
	}

	if (render.dirty.has_flag(RenderState::DIRTY_SCISSOR) && !render.scissors.is_empty()) {
		size_t len = render.scissors.size();
		MTL::ScissorRect *rects = ALLOCA_ARRAY(MTL::ScissorRect, len);
		for (size_t i = 0; i < len; i++) {
			rects[i] = render.clip_to_render_area(render.scissors[i]);
		}
		render.encoder->setScissorRects(rects, len);
	}

	if (render.dirty.has_flag(RenderState::DIRTY_VERTEX)) {
		uint32_t in_binding_count = render.vertex_buffers.size();
		if (in_binding_count > 0) {
			uint32_t first = device_driver->get_metal_buffer_index_for_vertex_attribute_binding(in_binding_count - 1);
			render.encoder->setVertexBuffers(render.vertex_buffers.ptr(), render.vertex_offsets.ptr(), NS::Range(first, in_binding_count));
		}
	}

	if (sync_mode == RDM::SyncMode::HazardTracking) {
		render.resource_tracker.encode(render.encoder.get());
	}

	render.dirty.clear();
}

void ResourceTracker::merge_from(const ::ResourceUsageMap &in_from) {
	for (const KeyValue<StageResourceUsage, ::ResourceVector> &keyval : in_from) {
		ResourceVector *resources = _current.getptr(keyval.key);
		if (resources == nullptr) {
			resources = &_current.insert(keyval.key, ResourceVector())->value;
		}
		resources->reserve(resources->size() + keyval.value.size());

		MTL::Resource *const *keyval_ptr = (MTL::Resource *const *)(void *)keyval.value.ptr();

		// Helper to check if a resource needs to be added based on previous usage.
		auto should_add_resource = [this, usage = keyval.key](MTL::Resource *res) -> bool {
			ResourceUsageEntry *existing = _previous.getptr(res);
			if (existing == nullptr) {
				_previous.insert(res, usage);
				return true;
			}
			if (existing->usage != usage) {
				existing->usage |= usage;
				return true;
			}
			return false;
		};

		// 2-way merge of sorted resource lists.
		uint32_t i = 0, j = 0;
		while (i < resources->size() && j < keyval.value.size()) {
			MTL::Resource *current_res = resources->ptr()[i];
			MTL::Resource *new_res = keyval_ptr[j];

			if (current_res < new_res) {
				i++;
			} else if (current_res > new_res) {
				if (should_add_resource(new_res)) {
					resources->insert(i, new_res);
					i++;
				}
				j++;
			} else {
				i++;
				j++;
			}
		}

		// Append any remaining resources from the input.
		for (; j < keyval.value.size(); j++) {
			if (should_add_resource(keyval_ptr[j])) {
				resources->push_back(keyval_ptr[j]);
			}
		}
	}
}

void ResourceTracker::encode(MTL::RenderCommandEncoder *in_enc) {
	for (const KeyValue<StageResourceUsage, ResourceVector> &keyval : _current) {
		if (keyval.value.is_empty()) {
			continue;
		}

		MTL::ResourceUsage vert_usage = (MTL::ResourceUsage)resource_usage_for_stage(keyval.key, RenderingDeviceDriver::ShaderStage::SHADER_STAGE_VERTEX);
		MTL::ResourceUsage frag_usage = (MTL::ResourceUsage)resource_usage_for_stage(keyval.key, RenderingDeviceDriver::ShaderStage::SHADER_STAGE_FRAGMENT);
		const MTL::Resource **resources = (const MTL::Resource **)(void *)keyval.value.ptr();
		NS::UInteger count = keyval.value.size();
		if (vert_usage == frag_usage) {
			in_enc->useResources(resources, count, vert_usage, MTL::RenderStageVertex | MTL::RenderStageFragment);
		} else {
			if (vert_usage != 0) {
				in_enc->useResources(resources, count, vert_usage, MTL::RenderStageVertex);
			}
			if (frag_usage != 0) {
				in_enc->useResources(resources, count, frag_usage, MTL::RenderStageFragment);
			}
		}
	}

	// Keep the keys for now and clear the vectors to reduce churn.
	for (KeyValue<StageResourceUsage, ResourceVector> &v : _current) {
		v.value.clear();
	}
}

void ResourceTracker::encode(MTL::ComputeCommandEncoder *in_enc) {
	for (const KeyValue<StageResourceUsage, ResourceVector> &keyval : _current) {
		if (keyval.value.is_empty()) {
			continue;
		}
		MTL::ResourceUsage usage = (MTL::ResourceUsage)resource_usage_for_stage(keyval.key, RenderingDeviceDriver::ShaderStage::SHADER_STAGE_COMPUTE);
		if (usage != 0) {
			const MTL::Resource **resources = (const MTL::Resource **)(void *)keyval.value.ptr();
			in_enc->useResources(resources, keyval.value.size(), usage);
		}
	}

	// Keep the keys for now and clear the vectors to reduce churn.
	for (KeyValue<StageResourceUsage, ResourceVector> &v : _current) {
		v.value.clear();
	}
}

void ResourceTracker::reset() {
	// Keep the keys for now, as they are likely to be used repeatedly.
	for (KeyValue<MTL::Resource *, ResourceUsageEntry> &v : _previous) {
		if (v.value.usage == ResourceUnused) {
			v.value.unused++;
			if (v.value.unused >= RESOURCE_UNUSED_CLEANUP_COUNT) {
				_scratch.push_back(v.key);
			}
		} else {
			v.value = ResourceUnused;
			v.value.unused = 0;
		}
	}

	// Clear up resources that weren't used for the last pass.
	for (MTL::Resource *res : _scratch) {
		_previous.erase(res);
	}
	_scratch.clear();
}

void MDCommandBuffer::_render_bind_uniform_sets() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	if (!render.dirty.has_flag(RenderState::DIRTY_UNIFORMS)) {
		return;
	}

	render.dirty.clear_flag(RenderState::DIRTY_UNIFORMS);
	uint64_t set_uniforms = render.uniform_set_mask;
	render.uniform_set_mask = 0;

	MDRenderShader *shader = render.pipeline->shader;
	const uint32_t dynamic_offsets = render.dynamic_offsets;

	while (set_uniforms != 0) {
		// Find the index of the next set bit.
		uint32_t index = (uint32_t)__builtin_ctzll(set_uniforms);
		// Clear the set bit.
		set_uniforms &= (set_uniforms - 1);
		MDUniformSet *set = render.uniform_sets[index];
		if (set == nullptr || index >= (uint32_t)shader->sets.size()) {
			continue;
		}
		if (shader->uses_argument_buffers) {
			_bind_uniforms_argument_buffers(set, shader, index, dynamic_offsets);
		} else {
			DirectEncoder de(render.encoder.get(), binding_cache, DirectEncoder::RENDER);
			_bind_uniforms_direct(set, shader, de, index, dynamic_offsets);
		}
	}
}

void MDCommandBuffer::render_begin_pass(RenderingDeviceDriver::RenderPassID in_render_pass, RenderingDeviceDriver::FramebufferID in_frameBuffer, RenderingDeviceDriver::CommandBufferType in_cmd_buffer_type, const Rect2i &in_rect_arg, VectorView<RenderingDeviceDriver::RenderPassClearValue> in_clear_values) {
	ASSERT_IN_DEV_BUILD(command_buffer());
	end();

	MDRenderPass *pass = (MDRenderPass *)(in_render_pass.id);
	MDFrameBuffer *fb = (MDFrameBuffer *)(in_frameBuffer.id);

	type = MDCommandBufferStateType::Render;
	render.pass = pass;
	render.current_subpass = nullptr;
	render.render_area = in_rect_arg;
	render.clear_values.resize(in_clear_values.size());
	for (uint32_t i = 0; i < in_clear_values.size(); i++) {
		render.clear_values[i] = in_clear_values[i];
	}
	render.is_rendering_entire_area = (in_rect_arg.position == Point2i(0, 0)) && in_rect_arg.size == fb->size;
	render.frameBuffer = fb;
	render_next_subpass();
}

void MDCommandBuffer::render_next_subpass() {
	ASSERT_IN_DEV_BUILD(command_buffer());

	MDSubpass *prev_subpass = render.current_subpass;
	if (prev_subpass != nullptr) {
		_end_render_pass();
		// The closed encoder updated F_cur, and this subpass depends on it.
		_fence_wait_current_level = true;
	}

	render.current_subpass = (prev_subpass == nullptr)
			? &render.pass->subpasses[0]
			: prev_subpass + 1;

	const MDFrameBuffer &fb = *render.frameBuffer;
	const MDRenderPass &pass = *render.pass;
	const MDSubpass &subpass = render.get_subpass();

	NS::SharedPtr<MTL::RenderPassDescriptor> desc = NS::TransferPtr(MTL::RenderPassDescriptor::alloc()->init());

	if (subpass.view_count > 1) {
		desc->setRenderTargetArrayLength(subpass.view_count);
	}

	PixelFormats &pf = device_driver->get_pixel_formats();

	uint32_t attachmentCount = 0;
	for (uint32_t i = 0; i < subpass.color_references.size(); i++) {
		uint32_t idx = subpass.color_references[i].attachment;
		if (idx == RenderingDeviceDriver::AttachmentReference::UNUSED) {
			continue;
		}

		attachmentCount += 1;
		MTL::RenderPassColorAttachmentDescriptor *ca = desc->colorAttachments()->object(i);

		uint32_t resolveIdx = subpass.resolve_references.is_empty() ? RenderingDeviceDriver::AttachmentReference::UNUSED : subpass.resolve_references[i].attachment;
		bool has_resolve = resolveIdx != RenderingDeviceDriver::AttachmentReference::UNUSED;
		bool can_resolve = true;
		if (resolveIdx != RenderingDeviceDriver::AttachmentReference::UNUSED) {
			MTL::Texture *resolve_tex = fb.get_texture(resolveIdx);
			can_resolve = flags::all(pf.getCapabilities(resolve_tex->pixelFormat()), kMTLFmtCapsResolve);
			if (can_resolve) {
				ca->setResolveTexture(resolve_tex);
			} else {
				CRASH_ALWAYS_MSG("unimplemented: using a texture format that is not supported for resolve");
			}
		}

		const MDAttachment &attachment = pass.attachments[idx];

		MTL::Texture *tex = fb.get_texture(idx);
		RETURN_IF_NULL_MSG(tex, "Frame buffer color texture is null.");

		if ((attachment.type & MDAttachmentType::Color)) {
			if (attachment.configureDescriptor(ca, pf, subpass, tex, render.is_rendering_entire_area, has_resolve, can_resolve, false)) {
				Color clearColor = render.clear_values[idx].color;
				ca->setClearColor(MTL::ClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a));
			}
		}
	}

	if (subpass.depth_stencil_reference.attachment != RenderingDeviceDriver::AttachmentReference::UNUSED) {
		attachmentCount += 1;
		uint32_t idx = subpass.depth_stencil_reference.attachment;
		const MDAttachment &attachment = pass.attachments[idx];
		MTL::Texture *tex = fb.get_texture(idx);
		RETURN_IF_NULL_MSG(tex, "Frame buffer depth / stencil texture is null.");
		if (attachment.type & MDAttachmentType::Depth) {
			MTL::RenderPassDepthAttachmentDescriptor *da = desc->depthAttachment();

			uint32_t resolveIdx = subpass.depth_resolve_reference.attachment;
			bool has_resolve = resolveIdx != RenderingDeviceDriver::AttachmentReference::UNUSED;
			bool can_resolve = true;
			if (has_resolve) {
				MTL::Texture *resolve_tex = fb.get_texture(resolveIdx);
				can_resolve = flags::all(pf.getCapabilities(resolve_tex->pixelFormat()), kMTLFmtCapsResolve);
				if (can_resolve) {
					da->setResolveTexture(resolve_tex);
				} else {
					CRASH_ALWAYS_MSG("unimplemented: using a texture format that is not supported for resolve");
				}
			}

			if (attachment.configureDescriptor(da, pf, subpass, tex, render.is_rendering_entire_area, has_resolve, can_resolve, false)) {
				da->setClearDepth(render.clear_values[idx].depth);
			}
		}

		if (attachment.type & MDAttachmentType::Stencil) {
			MTL::RenderPassStencilAttachmentDescriptor *sa = desc->stencilAttachment();
			if (attachment.configureDescriptor(sa, pf, subpass, tex, render.is_rendering_entire_area, false, false, true)) {
				sa->setClearStencil(render.clear_values[idx].stencil);
			}
		}
	}

	desc->setRasterizationRateMap(fb.rasterization_rate_map);
	desc->setRenderTargetWidth(MAX((NS::UInteger)MIN(render.render_area.position.x + render.render_area.size.width, fb.size.width), 1u));
	desc->setRenderTargetHeight(MAX((NS::UInteger)MIN(render.render_area.position.y + render.render_area.size.height, fb.size.height), 1u));

	if (attachmentCount == 0) {
		// If there are no attachments, delay the creation of the encoder,
		// so we can use a matching sample count for the pipeline, by setting
		// the defaultRasterSampleCount from the pipeline's sample count.
		render.desc = desc;
	} else {
		render.encoder = NS::RetainPtr(command_buffer()->renderCommandEncoder(desc.get()));
		render.clear_arg_buffer_cache();
		render.encoder_raster = MDRenderPipeline::RasterState();
		_encode_residency(render.encoder.get());
		_fence_wait(render.encoder.get());

		if (!render.is_rendering_entire_area) {
			_render_clear_render_area();
		}
		// With a new encoder, all state is dirty.
		render.dirty.set_flag(RenderState::DIRTY_ALL);
	}
}

void MDCommandBuffer::render_draw(uint32_t in_vertex_count,
		uint32_t in_instance_count,
		uint32_t in_base_vertex,
		uint32_t in_first_instance) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	RETURN_IF_NULL_MSG(render.pipeline, "No pipeline set for render command buffer.");

	_render_set_dirty_state();

	const MDSubpass &subpass = render.get_subpass();
	if (subpass.view_count > 1) {
		in_instance_count *= subpass.view_count;
	}

	ASSERT_IN_DEV_BUILD(render.dirty == 0);

	MTL::RenderCommandEncoder *enc = render.encoder.get();
	enc->drawPrimitives(render.pipeline->raster_state.render_primitive, in_base_vertex, in_vertex_count, in_instance_count, in_first_instance);
}

void MDCommandBuffer::render_bind_vertex_buffers(uint32_t in_binding_count, const RenderingDeviceDriver::BufferID *in_buffers, const uint64_t *in_offsets, uint64_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);

	render.vertex_buffers.resize(in_binding_count);
	render.vertex_offsets.resize(in_binding_count);

	// Are the existing buffer bindings the same?
	bool same = true;

	// Reverse the buffers, as their bindings are assigned in descending order.
	for (uint32_t i = 0; i < in_binding_count; i += 1) {
		const RenderingDeviceDriverMetal::BufferInfo *buf_info = (const RenderingDeviceDriverMetal::BufferInfo *)in_buffers[in_binding_count - i - 1].id;

		NS::UInteger dynamic_offset = 0;
		if (buf_info->is_dynamic()) {
			const MetalBufferDynamicInfo *dyn_buf = (const MetalBufferDynamicInfo *)buf_info;
			uint64_t frame_idx = in_dynamic_offsets & 0x3;
			in_dynamic_offsets >>= 2;
			dynamic_offset = frame_idx * dyn_buf->size_bytes;
		}
		if (render.vertex_buffers[i] != buf_info->buffer.get()) {
			render.vertex_buffers[i] = buf_info->buffer.get();
			same = false;
		}

		render.vertex_offsets[i] = dynamic_offset + in_offsets[in_binding_count - i - 1];
	}

	if (render.encoder) {
		uint32_t first = device_driver->get_metal_buffer_index_for_vertex_attribute_binding(in_binding_count - 1);
		if (same) {
			NS::UInteger *offset_ptr = render.vertex_offsets.ptr();
			for (uint32_t i = first; i < first + in_binding_count; i++) {
				render.encoder->setVertexBufferOffset(*offset_ptr, i);
				offset_ptr++;
			}
		} else {
			render.encoder->setVertexBuffers(render.vertex_buffers.ptr(), render.vertex_offsets.ptr(), NS::Range(first, in_binding_count));
		}
		render.dirty.clear_flag(RenderState::DIRTY_VERTEX);
	} else {
		render.dirty.set_flag(RenderState::DIRTY_VERTEX);
	}
}

void MDCommandBuffer::render_bind_index_buffer(RenderingDeviceDriver::BufferID in_buffer_arg, RenderingDeviceDriver::IndexBufferFormat in_format_arg, uint64_t in_offset_arg) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);

	const RenderingDeviceDriverMetal::BufferInfo *buffer = (const RenderingDeviceDriverMetal::BufferInfo *)in_buffer_arg.id;

	render.index_buffer = buffer->buffer.get();
	render.index_type = in_format_arg == RenderingDeviceDriver::IndexBufferFormat::INDEX_BUFFER_FORMAT_UINT16 ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32;
	render.index_offset = in_offset_arg;
}

void MDCommandBuffer::render_draw_indexed(uint32_t in_index_count,
		uint32_t in_instance_count,
		uint32_t in_first_index,
		int32_t in_vertex_offset,
		uint32_t in_first_instance) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	RETURN_IF_NULL_MSG(render.pipeline, "No pipeline set for render command buffer.");

	_render_set_dirty_state();

	const MDSubpass &subpass = render.get_subpass();
	if (subpass.view_count > 1) {
		in_instance_count *= subpass.view_count;
	}

	MTL::RenderCommandEncoder *enc = render.encoder.get();

	uint32_t index_offset = render.index_offset;
	index_offset += in_first_index * (render.index_type == MTL::IndexTypeUInt16 ? sizeof(uint16_t) : sizeof(uint32_t));

	enc->drawIndexedPrimitives(render.pipeline->raster_state.render_primitive, in_index_count, render.index_type, render.index_buffer, index_offset, in_instance_count, in_vertex_offset, in_first_instance);
}

void MDCommandBuffer::render_draw_indexed_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	RETURN_IF_NULL_MSG(render.pipeline, "No pipeline set for render command buffer.");

	_render_set_dirty_state();

	MTL::RenderCommandEncoder *enc = render.encoder.get();

	const RenderingDeviceDriverMetal::BufferInfo *indirect_buffer = (const RenderingDeviceDriverMetal::BufferInfo *)in_indirect_buffer.id;
	NS::UInteger indirect_offset = in_offset_arg;

	for (uint32_t i = 0; i < in_draw_count; i++) {
		enc->drawIndexedPrimitives(render.pipeline->raster_state.render_primitive, render.index_type, render.index_buffer, 0, indirect_buffer->buffer.get(), indirect_offset);
		indirect_offset += in_stride_arg;
	}
}

void MDCommandBuffer::render_draw_indexed_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	RETURN_AFTER_ERROR_MSG("not implemented");
}

void MDCommandBuffer::render_draw_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, uint32_t in_draw_count, uint32_t in_stride_arg) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);
	RETURN_IF_NULL_MSG(render.pipeline, "No pipeline set for render command buffer.");

	_render_set_dirty_state();

	MTL::RenderCommandEncoder *enc = render.encoder.get();

	const RenderingDeviceDriverMetal::BufferInfo *indirect_buffer = (const RenderingDeviceDriverMetal::BufferInfo *)in_indirect_buffer.id;
	NS::UInteger indirect_offset = in_offset_arg;

	for (uint32_t i = 0; i < in_draw_count; i++) {
		enc->drawPrimitives(render.pipeline->raster_state.render_primitive, indirect_buffer->buffer.get(), indirect_offset);
		indirect_offset += in_stride_arg;
	}
}

void MDCommandBuffer::render_draw_indirect_count(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg, RenderingDeviceDriver::BufferID in_count_buffer, uint64_t in_count_buffer_offset, uint32_t in_max_draw_count, uint32_t in_stride_arg) {
	RETURN_AFTER_ERROR_MSG("not implemented");
}

void MDCommandBuffer::render_end_pass() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Render);

	_pop_active_encoder_labels();
	_fence_update(render.encoder.get());
	render.end_encoding();
	render.reset();
	reset();
}

#pragma mark - RenderState

void MDCommandBuffer::RenderState::reset() {
	clear_arg_buffer_cache();
	encoder_raster = MDRenderPipeline::RasterState();
	pass = nullptr;
	frameBuffer = nullptr;
	pipeline = nullptr;
	current_subpass = nullptr;
	render_area = {};
	is_rendering_entire_area = false;
	desc.reset();
	encoder.reset();
	index_buffer = nullptr;
	index_type = MTL::IndexTypeUInt16;
	dirty = DIRTY_NONE;
	uniform_sets.clear();
	dynamic_offsets = 0;
	uniform_set_mask = 0;
	clear_values.clear();
	viewports.clear();
	scissors.clear();
	blend_constants.reset();
	bzero(vertex_buffers.ptr(), sizeof(MTL::Buffer *) * vertex_buffers.size());
	vertex_buffers.clear();
	bzero(vertex_offsets.ptr(), sizeof(NS::UInteger) * vertex_offsets.size());
	vertex_offsets.clear();
	resource_tracker.reset();
}

void MDCommandBuffer::RenderState::end_encoding() {
	if (!encoder) {
		return;
	}

	encoder->endEncoding();
	encoder.reset();
}

#pragma mark - ComputeState

void MDCommandBuffer::ComputeState::end_encoding() {
	if (!encoder) {
		return;
	}

	encoder->endEncoding();
	encoder.reset();
}

#pragma mark - Compute

void MDCommandBuffer::compute_begin_pass() {
	RETURN_IF_MSG(type == MDCommandBufferStateType::Render, "Compute pass cannot begin while a render pass is active.");

	if (type == MDCommandBufferStateType::InlineRender) {
		_end_inline_render();
	} else if (type == MDCommandBufferStateType::Blit) {
		_end_blit();
	}

	type = MDCommandBufferStateType::Compute;
	if (!compute.encoder) {
		compute.encoder = NS::RetainPtr(command_buffer()->computeCommandEncoder(MTL::DispatchTypeConcurrent));
		_encode_residency(compute.encoder.get());
		_fence_wait(compute.encoder.get());
	}
}

void MDCommandBuffer::compute_end_pass() {
	if (type == MDCommandBufferStateType::Compute) {
		_end_compute_dispatch();
	}
}

void MDCommandBuffer::_compute_set_dirty_state() {
	if (compute.dirty.has_flag(ComputeState::DIRTY_PIPELINE)) {
		if (!compute.encoder) {
			compute.encoder = NS::RetainPtr(command_buffer()->computeCommandEncoder(MTL::DispatchTypeConcurrent));
			_encode_residency(compute.encoder.get());
			_fence_wait(compute.encoder.get());
		}
		compute.encoder->setComputePipelineState(compute.pipeline->state.get());
	}

	_compute_bind_uniform_sets();

	if (compute.dirty.has_flag(ComputeState::DIRTY_PUSH)) {
		if (push_constant_binding.has(RenderingDeviceDriver::SHADER_STAGE_COMPUTE)) {
			uint32_t slot = push_constant_binding.get_binding();
			compute.encoder->setBytes(push_constant_data, push_constant_data_len, slot);
			binding_cache.invalidate_buffer(slot);
		}
	}

	if (sync_mode == RDM::SyncMode::HazardTracking) {
		compute.resource_tracker.encode(compute.encoder.get());
	}

	compute.dirty.clear();
}

void MDCommandBuffer::_compute_bind_uniform_sets() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);
	if (!compute.dirty.has_flag(ComputeState::DIRTY_UNIFORMS)) {
		return;
	}

	compute.dirty.clear_flag(ComputeState::DIRTY_UNIFORMS);
	uint64_t set_uniforms = compute.uniform_set_mask;
	compute.uniform_set_mask = 0;

	MDComputeShader *shader = compute.pipeline->shader;
	const uint32_t dynamic_offsets = compute.dynamic_offsets;

	while (set_uniforms != 0) {
		// Find the index of the next set bit.
		uint32_t index = (uint32_t)__builtin_ctzll(set_uniforms);
		// Clear the set bit.
		set_uniforms &= (set_uniforms - 1);
		MDUniformSet *set = compute.uniform_sets[index];
		if (set == nullptr || index >= (uint32_t)shader->sets.size()) {
			continue;
		}
		if (shader->uses_argument_buffers) {
			_bind_uniforms_argument_buffers_compute(set, shader, index, dynamic_offsets);
		} else {
			DirectEncoder de(compute.encoder.get(), binding_cache, DirectEncoder::COMPUTE);
			_bind_uniforms_direct(set, shader, de, index, dynamic_offsets);
		}
	}
}

void MDCommandBuffer::ComputeState::reset() {
	pipeline = nullptr;
	encoder.reset();
	dirty = DIRTY_NONE;
	uniform_sets.clear();
	dynamic_offsets = 0;
	uniform_set_mask = 0;
	resource_tracker.reset();
}

void MDCommandBuffer::compute_bind_uniform_sets(VectorView<RenderingDeviceDriver::UniformSetID> in_uniform_sets, RenderingDeviceDriver::ShaderID in_shader, uint32_t in_first_set_index, uint32_t in_set_count, uint32_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);

	if (uint32_t new_size = in_first_set_index + in_set_count; compute.uniform_sets.size() < new_size) {
		uint32_t s = compute.uniform_sets.size();
		compute.uniform_sets.resize(new_size);
		// Set intermediate values to null.
		std::fill(&compute.uniform_sets[s], compute.uniform_sets.end().operator->(), nullptr);
	}

	const MDShader *shader = (const MDShader *)in_shader.id;
	DynamicOffsetLayout layout = shader->dynamic_offset_layout;

	// Clear bits for sets being bound, then OR new values.
	for (uint32_t i = 0; i < in_set_count && compute.dynamic_offsets != 0; i++) {
		uint32_t set_index = in_first_set_index + i;
		uint32_t count = layout.get_count(set_index);
		if (count > 0) {
			uint32_t shift = layout.get_offset_index_shift(set_index);
			uint32_t mask = ((1u << (count * 4u)) - 1u) << shift;
			compute.dynamic_offsets &= ~mask; // Clear this set's bits
		}
	}
	compute.dynamic_offsets |= in_dynamic_offsets;

	for (size_t i = 0; i < in_set_count; ++i) {
		MDUniformSet *set = (MDUniformSet *)(in_uniform_sets[i].id);

		uint32_t index = in_first_set_index + i;
		if (compute.uniform_sets[index] != set || layout.get_count(index) > 0) {
			compute.dirty.set_flag(ComputeState::DIRTY_UNIFORMS);
			compute.uniform_set_mask |= 1ULL << index;
			compute.uniform_sets[index] = set;
		}
	}
}

void MDCommandBuffer::compute_dispatch(uint32_t in_x_groups, uint32_t in_y_groups, uint32_t in_z_groups) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);

	_compute_set_dirty_state();

	MTL::Size size = MTL::Size(in_x_groups, in_y_groups, in_z_groups);

	MTL::ComputeCommandEncoder *enc = compute.encoder.get();
	enc->dispatchThreadgroups(size, compute.pipeline->compute_state.local);
}

void MDCommandBuffer::compute_dispatch_indirect(RenderingDeviceDriver::BufferID in_indirect_buffer, uint64_t in_offset_arg) {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);

	_compute_set_dirty_state();

	const RenderingDeviceDriverMetal::BufferInfo *indirectBuffer = (const RenderingDeviceDriverMetal::BufferInfo *)in_indirect_buffer.id;

	MTL::ComputeCommandEncoder *enc = compute.encoder.get();
	enc->dispatchThreadgroups(indirectBuffer->buffer.get(), in_offset_arg, compute.pipeline->compute_state.local);
}

void MDCommandBuffer::reset() {
	push_constant_binding = MetalPushConstantBinding();
	push_constant_data_len = 0;
	type = MDCommandBufferStateType::None;
	binding_cache.clear();
}

void MDCommandBuffer::_end_compute_dispatch() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Compute);

	_pop_active_encoder_labels();
	_fence_update(compute.encoder.get());
	compute.end_encoding();
	compute.reset();
	reset();
}

void MDCommandBuffer::_set_inline_render_encoder(MTL::RenderCommandEncoder *in_encoder) {
	ASSERT_IN_DEV_BUILD(in_encoder != nullptr);
	ASSERT_IN_DEV_BUILD(!render.encoder);
	ASSERT_IN_DEV_BUILD(!inline_render.encoder);

	type = MDCommandBufferStateType::InlineRender;
	inline_render.encoder = NS::RetainPtr(in_encoder);
}

void MDCommandBuffer::_end_inline_render() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::InlineRender);

	_pop_active_encoder_labels();
	_fence_update(inline_render.encoder.get());
	inline_render.encoder->endEncoding();
	inline_render.reset();
	reset();
}

void MDCommandBuffer::_end_blit() {
	ASSERT_IN_DEV_BUILD(type == MDCommandBufferStateType::Blit);

	_pop_active_encoder_labels();
	_fence_update(blit.encoder.get());
	blit.encoder->endEncoding();
	blit.reset();
	reset();
}

MDComputeShader::MDComputeShader(CharString in_name_arg,
		Vector<UniformSet> in_sets,
		bool in_uses_argument_buffers,
		std::shared_ptr<MDLibrary> in_kernel) :
		MDShader(in_name_arg, in_sets, in_uses_argument_buffers), kernel(std::move(in_kernel)) {
}

MDRenderShader::MDRenderShader(CharString in_name_arg,
		Vector<UniformSet> in_sets,
		bool in_needs_view_mask_buffer,
		bool in_uses_argument_buffers,
		std::shared_ptr<MDLibrary> in_vert, std::shared_ptr<MDLibrary> in_frag) :
		MDShader(in_name_arg, in_sets, in_uses_argument_buffers),
		needs_view_mask_buffer(in_needs_view_mask_buffer),
		vert(std::move(in_vert)),
		frag(std::move(in_frag)) {
}

void DirectEncoder::set(MTL::Texture **in_textures, NS::Range in_range_arg) {
	if (cache.update(in_range_arg, in_textures)) {
		switch (mode) {
			case RENDER: {
				MTL::RenderCommandEncoder *enc = static_cast<MTL::RenderCommandEncoder *>(encoder);
				enc->setVertexTextures(in_textures, in_range_arg);
				enc->setFragmentTextures(in_textures, in_range_arg);
			} break;
			case COMPUTE: {
				MTL::ComputeCommandEncoder *enc = static_cast<MTL::ComputeCommandEncoder *>(encoder);
				enc->setTextures(in_textures, in_range_arg);
			} break;
		}
	}
}

void DirectEncoder::set(MTL::Buffer **in_buffers, const NS::UInteger *in_offsets, NS::Range in_range_arg) {
	if (cache.update(in_range_arg, in_buffers, in_offsets)) {
		switch (mode) {
			case RENDER: {
				MTL::RenderCommandEncoder *enc = static_cast<MTL::RenderCommandEncoder *>(encoder);
				enc->setVertexBuffers(in_buffers, in_offsets, in_range_arg);
				enc->setFragmentBuffers(in_buffers, in_offsets, in_range_arg);
			} break;
			case COMPUTE: {
				MTL::ComputeCommandEncoder *enc = static_cast<MTL::ComputeCommandEncoder *>(encoder);
				enc->setBuffers(in_buffers, in_offsets, in_range_arg);
			} break;
		}
	}
}

void DirectEncoder::set(MTL::Buffer *in_buffer_arg, NS::UInteger in_offset_arg, uint32_t in_index) {
	if (cache.update(in_buffer_arg, in_offset_arg, in_index)) {
		switch (mode) {
			case RENDER: {
				MTL::RenderCommandEncoder *enc = static_cast<MTL::RenderCommandEncoder *>(encoder);
				enc->setVertexBuffer(in_buffer_arg, in_offset_arg, in_index);
				enc->setFragmentBuffer(in_buffer_arg, in_offset_arg, in_index);
			} break;
			case COMPUTE: {
				MTL::ComputeCommandEncoder *enc = static_cast<MTL::ComputeCommandEncoder *>(encoder);
				enc->setBuffer(in_buffer_arg, in_offset_arg, in_index);
			} break;
		}
	}
}

void DirectEncoder::set(MTL::SamplerState **in_samplers, NS::Range in_range_arg) {
	if (cache.update(in_range_arg, in_samplers)) {
		switch (mode) {
			case RENDER: {
				MTL::RenderCommandEncoder *enc = static_cast<MTL::RenderCommandEncoder *>(encoder);
				enc->setVertexSamplerStates(in_samplers, in_range_arg);
				enc->setFragmentSamplerStates(in_samplers, in_range_arg);
			} break;
			case COMPUTE: {
				MTL::ComputeCommandEncoder *enc = static_cast<MTL::ComputeCommandEncoder *>(encoder);
				enc->setSamplerStates(in_samplers, in_range_arg);
			} break;
		}
	}
}

ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wunguarded-availability-new")

void MDCommandBuffer::_set_arg_buffer(MTL::RenderCommandEncoder *in_enc, const UniformSet &in_shader_set, MTL::Buffer *in_buffer_arg, uint32_t in_offset_arg, uint32_t in_set_index) {
	if (in_shader_set.active_stages.has_flag(RenderingDeviceDriver::SHADER_STAGE_VERTEX_BIT) &&
			render.arg_buffer_cache[RenderState::ARG_BUFFER_STAGE_VERTEX].update(in_buffer_arg, in_offset_arg, in_set_index)) {
		in_enc->setVertexBuffer(in_buffer_arg, in_offset_arg, in_set_index);
	}
	if (in_shader_set.active_stages.has_flag(RenderingDeviceDriver::SHADER_STAGE_FRAGMENT_BIT) &&
			render.arg_buffer_cache[RenderState::ARG_BUFFER_STAGE_FRAGMENT].update(in_buffer_arg, in_offset_arg, in_set_index)) {
		in_enc->setFragmentBuffer(in_buffer_arg, in_offset_arg, in_set_index);
	}
}

void MDCommandBuffer::_bind_uniforms_argument_buffers(MDUniformSet *in_set_arg, MDShader *in_shader, uint32_t in_set_index, uint32_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(in_shader->uses_argument_buffers);
	ASSERT_IN_DEV_BUILD(render.encoder.get() != nullptr);

	MTL::RenderCommandEncoder *enc = render.encoder.get();
	render.resource_tracker.merge_from(in_set_arg->usage_to_resources);

	const UniformSet &shader_set = in_shader->sets[in_set_index];

	// Check if this set has dynamic uniforms.
	if (!shader_set.dynamic_uniforms.is_empty()) {
		// Allocate from the ring buffer.
		uint32_t buffer_size = in_set_arg->arg_buffer_data.size();
		MDRingBuffer::Allocation alloc = allocate_arg_buffer(buffer_size);

		// Copy the base argument buffer data.
		memcpy(alloc.ptr, in_set_arg->arg_buffer_data.ptr(), buffer_size);

		// Update dynamic buffer GPU addresses.
		uint64_t *ptr = (uint64_t *)alloc.ptr;
		DynamicOffsetLayout layout = in_shader->dynamic_offset_layout;
		uint32_t dynamic_index = 0;

		for (uint32_t i : shader_set.dynamic_uniforms) {
			const RenderingDeviceDriver::BoundUniform &uniform = in_set_arg->uniforms[i];
			const UniformInfo &ui = shader_set.uniforms[i];
			const UniformInfo::Indexes &idx = ui.arg_buffer;

			uint32_t shift = layout.get_offset_index_shift(in_set_index, dynamic_index);
			dynamic_index++;
			uint32_t frame_idx = (in_dynamic_offsets >> shift) & 0xf;

			const MetalBufferDynamicInfo *buf_info = (const MetalBufferDynamicInfo *)uniform.ids[0].id;
			uint64_t gpu_address = buf_info->buffer.get()->gpuAddress() + frame_idx * buf_info->size_bytes;
			*(uint64_t *)(ptr + idx.buffer) = gpu_address;
		}

		_set_arg_buffer(enc, shader_set, alloc.buffer, alloc.offset, in_set_index);
	} else {
		_set_arg_buffer(enc, shader_set, in_set_arg->arg_buffer.buffer.get(), 0, in_set_index);
	}
}

void MDCommandBuffer::_bind_uniforms_direct(MDUniformSet *in_set_arg, MDShader *in_shader, DirectEncoder in_enc, uint32_t in_set_index, uint32_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(!in_shader->uses_argument_buffers);

	const UniformSet &set = in_shader->sets[in_set_index];
	DynamicOffsetLayout layout = in_shader->dynamic_offset_layout;
	uint32_t dynamic_index = 0;

	for (uint32_t i = 0; i < MIN(in_set_arg->uniforms.size(), set.uniforms.size()); i++) {
		const RenderingDeviceDriver::BoundUniform &uniform = in_set_arg->uniforms[i];
		const UniformInfo &ui = set.uniforms[i];
		const UniformInfo::Indexes &indexes = ui.slot;

		uint32_t frame_idx;
		if (uniform.is_dynamic()) {
			uint32_t shift = layout.get_offset_index_shift(in_set_index, dynamic_index);
			dynamic_index++;
			frame_idx = (in_dynamic_offsets >> shift) & 0xf;
		} else {
			frame_idx = 0;
		}

		switch (uniform.type) {
			case RenderingDeviceDriver::UNIFORM_TYPE_SAMPLER: {
				size_t count = uniform.ids.size();
				MTL::SamplerState **objects = ALLOCA_ARRAY(MTL::SamplerState *, count);
				for (size_t j = 0; j < count; j += 1) {
					objects[j] = rid::get<MTL::SamplerState>(uniform.ids[j]);
				}
				NS::Range sampler_range = { indexes.sampler, count };
				in_enc.set(objects, sampler_range);
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE: {
				size_t count = uniform.ids.size() / 2;
				MTL::Texture **textures = ALLOCA_ARRAY(MTL::Texture *, count);
				MTL::SamplerState **samplers = ALLOCA_ARRAY(MTL::SamplerState *, count);
				for (uint32_t j = 0; j < count; j += 1) {
					samplers[j] = rid::get<MTL::SamplerState>(uniform.ids[j * 2 + 0]);
					textures[j] = rid::get<RDM::TextureInfo>(uniform.ids[j * 2 + 1])->texture.get();
				}
				NS::Range sampler_range = { indexes.sampler, count };
				NS::Range texture_range = { indexes.texture, count };
				in_enc.set(samplers, sampler_range);
				in_enc.set(textures, texture_range);
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_TEXTURE: {
				size_t count = uniform.ids.size();
				MTL::Texture **objects = ALLOCA_ARRAY(MTL::Texture *, count);
				for (size_t j = 0; j < count; j += 1) {
					objects[j] = rid::get<RDM::TextureInfo>(uniform.ids[j])->texture.get();
				}
				NS::Range texture_range = { indexes.texture, count };
				in_enc.set(objects, texture_range);
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_IMAGE: {
				size_t count = uniform.ids.size();
				MTL::Texture **objects = ALLOCA_ARRAY(MTL::Texture *, count);
				for (size_t j = 0; j < count; j += 1) {
					objects[j] = rid::get<RDM::TextureInfo>(uniform.ids[j])->texture.get();
				}
				NS::Range texture_range = { indexes.texture, count };
				in_enc.set(objects, texture_range);

				if (indexes.buffer != UINT32_MAX) {
					// Emulated atomic image access.
					MTL::Buffer **bufs = ALLOCA_ARRAY(MTL::Buffer *, count);
					for (size_t j = 0; j < count; j += 1) {
						MTL::Texture *obj = objects[j];
						MTL::Texture *tex = obj->parentTexture() ? obj->parentTexture() : obj;
						bufs[j] = tex->buffer();
					}
					NS::UInteger *offs = ALLOCA_ARRAY(NS::UInteger, count);
					bzero(offs, sizeof(NS::UInteger) * count);
					NS::Range buffer_range = { indexes.buffer, count };
					in_enc.set(bufs, offs, buffer_range);
				}
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_TEXTURE_BUFFER: {
				PRINT_ERROR("not implemented: UNIFORM_TYPE_TEXTURE_BUFFER");
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER: {
				PRINT_ERROR("not implemented: UNIFORM_TYPE_SAMPLER_WITH_TEXTURE_BUFFER");
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_IMAGE_BUFFER: {
				CRASH_ALWAYS_MSG("not implemented: UNIFORM_TYPE_IMAGE_BUFFER");
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_UNIFORM_BUFFER:
			case RenderingDeviceDriver::UNIFORM_TYPE_STORAGE_BUFFER: {
				const RDM::BufferInfo *buf_info = (const RDM::BufferInfo *)uniform.ids[0].id;
				in_enc.set(buf_info->buffer.get(), 0, indexes.buffer);
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_UNIFORM_BUFFER_DYNAMIC:
			case RenderingDeviceDriver::UNIFORM_TYPE_STORAGE_BUFFER_DYNAMIC: {
				const MetalBufferDynamicInfo *buf_info = (const MetalBufferDynamicInfo *)uniform.ids[0].id;
				in_enc.set(buf_info->buffer.get(), frame_idx * buf_info->size_bytes, indexes.buffer);
			} break;
			case RenderingDeviceDriver::UNIFORM_TYPE_INPUT_ATTACHMENT: {
				size_t count = uniform.ids.size();
				MTL::Texture **objects = ALLOCA_ARRAY(MTL::Texture *, count);
				for (size_t j = 0; j < count; j += 1) {
					objects[j] = rid::get<RDM::TextureInfo>(uniform.ids[j])->texture.get();
				}
				NS::Range texture_range = { indexes.texture, count };
				in_enc.set(objects, texture_range);
			} break;
			default: {
				ASSERT_IN_DEV_BUILD(false);
			}
		}
	}
}

void MDCommandBuffer::_bind_uniforms_argument_buffers_compute(MDUniformSet *in_set_arg, MDShader *in_shader, uint32_t in_set_index, uint32_t in_dynamic_offsets) {
	ASSERT_IN_DEV_BUILD(in_shader->uses_argument_buffers);
	ASSERT_IN_DEV_BUILD(compute.encoder);

	MTL::ComputeCommandEncoder *enc = compute.encoder.get();
	compute.resource_tracker.merge_from(in_set_arg->usage_to_resources);

	const UniformSet &shader_set = in_shader->sets[in_set_index];
	if (!shader_set.active_stages.has_flag(RenderingDeviceDriver::SHADER_STAGE_COMPUTE_BIT)) {
		return;
	}

	// Check if this set has dynamic uniforms.
	if (!shader_set.dynamic_uniforms.is_empty()) {
		// Allocate from the ring buffer.
		uint32_t buffer_size = in_set_arg->arg_buffer_data.size();
		MDRingBuffer::Allocation alloc = allocate_arg_buffer(buffer_size);

		// Copy the base argument buffer data.
		memcpy(alloc.ptr, in_set_arg->arg_buffer_data.ptr(), buffer_size);

		// Update dynamic buffer GPU addresses.
		uint64_t *ptr = (uint64_t *)alloc.ptr;
		DynamicOffsetLayout layout = in_shader->dynamic_offset_layout;
		uint32_t dynamic_index = 0;

		for (uint32_t i : shader_set.dynamic_uniforms) {
			const RenderingDeviceDriver::BoundUniform &uniform = in_set_arg->uniforms[i];
			const UniformInfo &ui = shader_set.uniforms[i];
			const UniformInfo::Indexes &idx = ui.arg_buffer;

			uint32_t shift = layout.get_offset_index_shift(in_set_index, dynamic_index);
			dynamic_index++;
			uint32_t frame_idx = (in_dynamic_offsets >> shift) & 0xf;

			const MetalBufferDynamicInfo *buf_info = (const MetalBufferDynamicInfo *)uniform.ids[0].id;
			uint64_t gpu_address = buf_info->buffer.get()->gpuAddress() + frame_idx * buf_info->size_bytes;
			*(uint64_t *)(ptr + idx.buffer) = gpu_address;
		}

		enc->setBuffer(alloc.buffer, alloc.offset, in_set_index);
	} else {
		enc->setBuffer(in_set_arg->arg_buffer.buffer.get(), 0, in_set_index);
	}
}

ORBLIT_CLANG_WARNING_POP
