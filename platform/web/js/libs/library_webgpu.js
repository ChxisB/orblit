/**************************************************************************/
/*  library_webgpu.js                                                     */

// The wasm side holds integer handles. This file keeps the objects in one
// table. Work the browser finishes later is a future, and the engine polls it.
// A handle is released by its owner, or by the call that consumes it.
// Sizes and offsets are 32 bit, which is the whole wasm32 address space.
const OrblitWebGPU = {
	$OrblitWebGPU__deps: ['$UTF8ToString', '$stringToUTF8', '$lengthBytesUTF8'],
	$OrblitWebGPU: {
		objects: [null],
		kinds: [''],
		free: [],
		live: 0,
		device: null,
		opening: null,
		queue: null,
		errors: 0,
		last_error: '',

		// Index order matches WebGPUTextureFormat in webgpu_binding.h.
		formats: [
			'rgba8unorm', 'rgba8unorm-srgb', 'bgra8unorm', 'bgra8unorm-srgb', 'r8unorm', 'rg8unorm',
			'r16float', 'rg16float', 'rgba16float', 'r32float', 'rg32float', 'rgba32float', 'r32uint', 'rgba32uint',
			'depth16unorm', 'depth24plus', 'depth24plus-stencil8', 'depth32float', 'rgb10a2unorm', 'rg11b10ufloat',
		],
		dimensions: ['1d', '2d', '3d'],
		view_dimensions: ['1d', '2d', '2d-array', 'cube', 'cube-array', '3d'],
		buffer_types: ['uniform', 'storage', 'read-only-storage'],
		sampler_types: ['filtering', 'non-filtering', 'comparison'],
		sample_types: ['float', 'unfilterable-float', 'depth', 'sint', 'uint'],
		storage_access: ['write-only', 'read-only', 'read-write'],
		filters: ['nearest', 'linear'],
		address_modes: ['clamp-to-edge', 'repeat', 'mirror-repeat'],
		compare: ['never', 'less', 'equal', 'less-equal', 'greater', 'not-equal', 'greater-equal', 'always'],

		add: function (kind, obj) {
			const w = OrblitWebGPU;
			const id = w.free.length ? w.free.pop() : w.objects.length;
			w.objects[id] = obj;
			w.kinds[id] = kind;
			w.live++;
			return id;
		},

		get: function (id) {
			return OrblitWebGPU.objects[id];
		},

		release: function (id) {
			const w = OrblitWebGPU;
			const obj = w.objects[id];
			if (!obj) {
				return;
			}
			const kind = w.kinds[id];
			if (kind === 'buffer' || kind === 'texture') {
				obj.destroy();
			}
			w.objects[id] = null;
			w.kinds[id] = '';
			w.free.push(id);
			w.live--;
		},

		// A future holds a promise's outcome. state is 0 pending, 1 ready, 2 failed.
		future: function (promise, kind) {
			const f = { state: 0, result: 0, message: '' };
			const id = OrblitWebGPU.add('future', f);
			promise.then(function (value) {
				// A future the engine released before it settled has nobody to take the result.
				f.result = kind && value && OrblitWebGPU.objects[id] === f ? OrblitWebGPU.add(kind, value) : 0;
				f.state = 1;
			}, function (e) {
				f.message = String(e && e.message ? e.message : e);
				f.state = 2;
			});
			return id;
		},

		fail: function (message) {
			return OrblitWebGPU.future(Promise.reject(new Error(message)), '');
		},

		// The engine reads descriptors as arrays of 32 bit values in the wasm heap.
		words: function (ptr, count) {
			return HEAPU32.subarray(ptr >> 2, (ptr >> 2) + count);
		},

		// One device serves the page. A second request gets the first one, so handles made from it stay valid.
		// A failed request is forgotten, so a later one can try again.
		request: function (names, mins) {
			const w = OrblitWebGPU;
			if (!w.opening) {
				w.opening = w.open(names, mins);
				w.opening.catch(function () {
					w.opening = null;
				});
			}
			return w.opening;
		},

		open: async function (names, mins) {
			if (typeof navigator === 'undefined' || !navigator.gpu) {
				throw new Error('This browser has no WebGPU.');
			}
			const adapter = await navigator.gpu.requestAdapter();
			if (!adapter) {
				throw new Error('WebGPU found no adapter on this device.');
			}
			const required = {};
			for (let i = 0; i < names.length; i++) {
				const have = adapter.limits[names[i]];
				if (have < mins[i]) {
					throw new Error(`The adapter limit ${names[i]} is ${have} and the renderer needs ${mins[i]}.`);
				}
				required[names[i]] = mins[i];
			}
			const device = await adapter.requestDevice({ requiredLimits: required });
			device.onuncapturederror = function (e) {
				OrblitWebGPU.errors++;
				OrblitWebGPU.last_error = e.error.message;
			};
			OrblitWebGPU.device = device;
			OrblitWebGPU.queue = device.queue;
			return device;
		},

		entry_layout: function (w, i) {
			const e = { binding: w[i], visibility: w[i + 1] };
			const a = w[i + 3], b = w[i + 4], c = w[i + 5];
			switch (w[i + 2]) {
			case 0:
				e.buffer = { type: OrblitWebGPU.buffer_types[a], hasDynamicOffset: b !== 0, minBindingSize: c };
				break;
			case 1:
				e.sampler = { type: OrblitWebGPU.sampler_types[a] };
				break;
			case 2:
				e.texture = { sampleType: OrblitWebGPU.sample_types[a], viewDimension: OrblitWebGPU.view_dimensions[b], multisampled: c !== 0 };
				break;
			default:
				e.storageTexture = { access: OrblitWebGPU.storage_access[a], format: OrblitWebGPU.formats[b], viewDimension: OrblitWebGPU.view_dimensions[c] };
				break;
			}
			return e;
		},

		entry_resource: function (w, i) {
			const o = OrblitWebGPU;
			const res = o.get(w[i + 2]);
			switch (w[i + 1]) {
			case 0:
				return { binding: w[i], resource: { buffer: res, offset: w[i + 3], size: w[i + 4] || undefined } };
			default:
				return { binding: w[i], resource: res };
			}
		},
	},

	orblit_js_gpu_request_device__proxy: 'sync',
	orblit_js_gpu_request_device__sig: 'ippi',
	orblit_js_gpu_request_device: function (p_names, p_mins, p_count) {
		const names = [];
		const mins = [];
		for (let i = 0; i < p_count; i++) {
			names.push(UTF8ToString(HEAPU32[(p_names >> 2) + i]));
			mins.push(HEAPU32[(p_mins >> 2) + i]);
		}
		return OrblitWebGPU.future(OrblitWebGPU.request(names, mins), '');
	},

	orblit_js_gpu_future_state__proxy: 'sync',
	orblit_js_gpu_future_state__sig: 'ii',
	orblit_js_gpu_future_state: function (p_future) {
		return OrblitWebGPU.get(p_future).state;
	},

	orblit_js_gpu_future_result__proxy: 'sync',
	orblit_js_gpu_future_result__sig: 'ii',
	orblit_js_gpu_future_result: function (p_future) {
		const f = OrblitWebGPU.get(p_future);
		const id = f.result;
		f.result = 0;
		return id;
	},

	orblit_js_gpu_future_message__proxy: 'sync',
	orblit_js_gpu_future_message__sig: 'iipi',
	orblit_js_gpu_future_message: function (p_future, p_buf, p_cap) {
		return stringToUTF8(OrblitWebGPU.get(p_future).message, p_buf, p_cap);
	},

	orblit_js_gpu_release__proxy: 'sync',
	orblit_js_gpu_release__sig: 'vi',
	orblit_js_gpu_release: function (p_id) {
		OrblitWebGPU.release(p_id);
	},

	orblit_js_gpu_live_count__proxy: 'sync',
	orblit_js_gpu_live_count__sig: 'i',
	orblit_js_gpu_live_count: function () {
		return OrblitWebGPU.live;
	},

	orblit_js_gpu_error_count__proxy: 'sync',
	orblit_js_gpu_error_count__sig: 'i',
	orblit_js_gpu_error_count: function () {
		return OrblitWebGPU.errors;
	},

	orblit_js_gpu_last_error__proxy: 'sync',
	orblit_js_gpu_last_error__sig: 'ipi',
	orblit_js_gpu_last_error: function (p_buf, p_cap) {
		return stringToUTF8(OrblitWebGPU.last_error, p_buf, p_cap);
	},

	orblit_js_gpu_buffer_create__proxy: 'sync',
	orblit_js_gpu_buffer_create__sig: 'iiii',
	orblit_js_gpu_buffer_create: function (p_size, p_usage, p_mapped) {
		const buffer = OrblitWebGPU.device.createBuffer({ size: p_size >>> 0, usage: p_usage, mappedAtCreation: p_mapped !== 0 });
		return OrblitWebGPU.add('buffer', buffer);
	},

	orblit_js_gpu_buffer_write__proxy: 'sync',
	orblit_js_gpu_buffer_write__sig: 'viipi',
	orblit_js_gpu_buffer_write: function (p_buffer, p_offset, p_src, p_size) {
		OrblitWebGPU.queue.writeBuffer(OrblitWebGPU.get(p_buffer), p_offset, HEAPU8, p_src, p_size);
	},

	orblit_js_gpu_buffer_map_async__proxy: 'sync',
	orblit_js_gpu_buffer_map_async__sig: 'iiiii',
	orblit_js_gpu_buffer_map_async: function (p_buffer, p_mode, p_offset, p_size) {
		return OrblitWebGPU.future(OrblitWebGPU.get(p_buffer).mapAsync(p_mode, p_offset, p_size), '');
	},

	orblit_js_gpu_buffer_mapped_read__proxy: 'sync',
	orblit_js_gpu_buffer_mapped_read__sig: 'viiip',
	orblit_js_gpu_buffer_mapped_read: function (p_buffer, p_offset, p_size, p_dst) {
		const range = OrblitWebGPU.get(p_buffer).getMappedRange(p_offset, p_size);
		HEAPU8.set(new Uint8Array(range), p_dst);
	},

	orblit_js_gpu_buffer_unmap__proxy: 'sync',
	orblit_js_gpu_buffer_unmap__sig: 'vi',
	orblit_js_gpu_buffer_unmap: function (p_buffer) {
		OrblitWebGPU.get(p_buffer).unmap();
	},

	orblit_js_gpu_texture_create__proxy: 'sync',
	orblit_js_gpu_texture_create__sig: 'ip',
	orblit_js_gpu_texture_create: function (p_desc) {
		// width, height, depth or layers, mips, samples, dimension, format, usage
		const w = OrblitWebGPU.words(p_desc, 8);
		const texture = OrblitWebGPU.device.createTexture({
			size: [w[0], w[1], w[2]],
			mipLevelCount: w[3],
			sampleCount: w[4],
			dimension: OrblitWebGPU.dimensions[w[5]],
			format: OrblitWebGPU.formats[w[6]],
			usage: w[7],
		});
		return OrblitWebGPU.add('texture', texture);
	},

	orblit_js_gpu_texture_view_create__proxy: 'sync',
	orblit_js_gpu_texture_view_create__sig: 'iip',
	orblit_js_gpu_texture_view_create: function (p_texture, p_desc) {
		// format, view dimension, base mip, mip count, base layer, layer count
		const w = OrblitWebGPU.words(p_desc, 6);
		const view = OrblitWebGPU.get(p_texture).createView({
			format: OrblitWebGPU.formats[w[0]],
			dimension: OrblitWebGPU.view_dimensions[w[1]],
			baseMipLevel: w[2],
			mipLevelCount: w[3],
			baseArrayLayer: w[4],
			arrayLayerCount: w[5],
		});
		return OrblitWebGPU.add('view', view);
	},

	orblit_js_gpu_sampler_create__proxy: 'sync',
	orblit_js_gpu_sampler_create__sig: 'ip',
	orblit_js_gpu_sampler_create: function (p_desc) {
		// min filter, mag filter, mip filter, address u, v, w, compare (0 none, else 1 + function)
		const w = OrblitWebGPU.words(p_desc, 7);
		const o = OrblitWebGPU;
		const desc = {
			minFilter: o.filters[w[0]],
			magFilter: o.filters[w[1]],
			mipmapFilter: o.filters[w[2]],
			addressModeU: o.address_modes[w[3]],
			addressModeV: o.address_modes[w[4]],
			addressModeW: o.address_modes[w[5]],
		};
		if (w[6]) {
			desc.compare = o.compare[w[6] - 1];
		}
		return o.add('sampler', o.device.createSampler(desc));
	},

	orblit_js_gpu_shader_module_create__proxy: 'sync',
	orblit_js_gpu_shader_module_create__sig: 'ip',
	orblit_js_gpu_shader_module_create: function (p_wgsl) {
		return OrblitWebGPU.add('shader', OrblitWebGPU.device.createShaderModule({ code: UTF8ToString(p_wgsl) }));
	},

	// The future ends ready when there is no error. Otherwise it fails and its message holds the count and the first error.
	orblit_js_gpu_shader_module_check__proxy: 'sync',
	orblit_js_gpu_shader_module_check__sig: 'ii',
	orblit_js_gpu_shader_module_check: function (p_module) {
		const check = OrblitWebGPU.get(p_module).getCompilationInfo().then(function (info) {
			const errors = info.messages.filter(function (m) {
				return m.type === 'error';
			});
			if (errors.length) {
				throw new Error(`${errors.length} errors, first at ${errors[0].lineNum}:${errors[0].linePos} ${errors[0].message}`);
			}
			return null;
		});
		return OrblitWebGPU.future(check, '');
	},

	orblit_js_gpu_bind_group_layout_create__proxy: 'sync',
	orblit_js_gpu_bind_group_layout_create__sig: 'ipi',
	orblit_js_gpu_bind_group_layout_create: function (p_entries, p_count) {
		// Six values an entry: binding, visibility, kind, then three that depend on the kind.
		const w = OrblitWebGPU.words(p_entries, p_count * 6);
		const entries = [];
		for (let i = 0; i < p_count; i++) {
			entries.push(OrblitWebGPU.entry_layout(w, i * 6));
		}
		return OrblitWebGPU.add('layout', OrblitWebGPU.device.createBindGroupLayout({ entries: entries }));
	},

	orblit_js_gpu_pipeline_layout_create__proxy: 'sync',
	orblit_js_gpu_pipeline_layout_create__sig: 'ipi',
	orblit_js_gpu_pipeline_layout_create: function (p_layouts, p_count) {
		const w = OrblitWebGPU.words(p_layouts, p_count);
		const layouts = Array.from(w, function (id) {
			return OrblitWebGPU.get(id);
		});
		return OrblitWebGPU.add('pipeline_layout', OrblitWebGPU.device.createPipelineLayout({ bindGroupLayouts: layouts }));
	},

	orblit_js_gpu_bind_group_create__proxy: 'sync',
	orblit_js_gpu_bind_group_create__sig: 'iipi',
	orblit_js_gpu_bind_group_create: function (p_layout, p_entries, p_count) {
		// Six values an entry: binding, kind (0 buffer, else a sampler or view), handle, offset, size, unused.
		const w = OrblitWebGPU.words(p_entries, p_count * 6);
		const entries = [];
		for (let i = 0; i < p_count; i++) {
			entries.push(OrblitWebGPU.entry_resource(w, i * 6));
		}
		return OrblitWebGPU.add('bind_group', OrblitWebGPU.device.createBindGroup({ layout: OrblitWebGPU.get(p_layout), entries: entries }));
	},

	orblit_js_gpu_compute_pipeline_create__proxy: 'sync',
	orblit_js_gpu_compute_pipeline_create__sig: 'iiip',
	orblit_js_gpu_compute_pipeline_create: function (p_layout, p_module, p_entry) {
		const promise = OrblitWebGPU.device.createComputePipelineAsync({
			layout: OrblitWebGPU.get(p_layout),
			compute: { module: OrblitWebGPU.get(p_module), entryPoint: UTF8ToString(p_entry) },
		});
		return OrblitWebGPU.future(promise, 'compute_pipeline');
	},

	orblit_js_gpu_command_encoder_create__proxy: 'sync',
	orblit_js_gpu_command_encoder_create__sig: 'i',
	orblit_js_gpu_command_encoder_create: function () {
		return OrblitWebGPU.add('encoder', OrblitWebGPU.device.createCommandEncoder());
	},

	orblit_js_gpu_compute_pass_begin__proxy: 'sync',
	orblit_js_gpu_compute_pass_begin__sig: 'ii',
	orblit_js_gpu_compute_pass_begin: function (p_encoder) {
		return OrblitWebGPU.add('compute_pass', OrblitWebGPU.get(p_encoder).beginComputePass());
	},

	orblit_js_gpu_compute_pass_set_pipeline__proxy: 'sync',
	orblit_js_gpu_compute_pass_set_pipeline__sig: 'vii',
	orblit_js_gpu_compute_pass_set_pipeline: function (p_pass, p_pipeline) {
		OrblitWebGPU.get(p_pass).setPipeline(OrblitWebGPU.get(p_pipeline));
	},

	orblit_js_gpu_compute_pass_set_bind_group__proxy: 'sync',
	orblit_js_gpu_compute_pass_set_bind_group__sig: 'viii',
	orblit_js_gpu_compute_pass_set_bind_group: function (p_pass, p_index, p_group) {
		OrblitWebGPU.get(p_pass).setBindGroup(p_index, OrblitWebGPU.get(p_group));
	},

	orblit_js_gpu_compute_pass_dispatch__proxy: 'sync',
	orblit_js_gpu_compute_pass_dispatch__sig: 'viiii',
	orblit_js_gpu_compute_pass_dispatch: function (p_pass, p_x, p_y, p_z) {
		OrblitWebGPU.get(p_pass).dispatchWorkgroups(p_x, p_y, p_z);
	},

	// Ending a pass consumes its handle.
	orblit_js_gpu_compute_pass_end__proxy: 'sync',
	orblit_js_gpu_compute_pass_end__sig: 'vi',
	orblit_js_gpu_compute_pass_end: function (p_pass) {
		OrblitWebGPU.get(p_pass).end();
		OrblitWebGPU.release(p_pass);
	},

	orblit_js_gpu_copy_buffer_to_buffer__proxy: 'sync',
	orblit_js_gpu_copy_buffer_to_buffer__sig: 'viiip',
	orblit_js_gpu_copy_buffer_to_buffer: function (p_encoder, p_src, p_dst, p_copy) {
		// source offset, destination offset, size
		const w = OrblitWebGPU.words(p_copy, 3);
		OrblitWebGPU.get(p_encoder).copyBufferToBuffer(OrblitWebGPU.get(p_src), w[0], OrblitWebGPU.get(p_dst), w[1], w[2]);
	},

	// Finishing consumes the encoder and returns a command buffer.
	orblit_js_gpu_command_encoder_finish__proxy: 'sync',
	orblit_js_gpu_command_encoder_finish__sig: 'ii',
	orblit_js_gpu_command_encoder_finish: function (p_encoder) {
		const commands = OrblitWebGPU.get(p_encoder).finish();
		OrblitWebGPU.release(p_encoder);
		return OrblitWebGPU.add('commands', commands);
	},

	// Submitting consumes the command buffers.
	orblit_js_gpu_queue_submit__proxy: 'sync',
	orblit_js_gpu_queue_submit__sig: 'vpi',
	orblit_js_gpu_queue_submit: function (p_commands, p_count) {
		const ids = Array.from(OrblitWebGPU.words(p_commands, p_count));
		OrblitWebGPU.queue.submit(ids.map(function (id) {
			return OrblitWebGPU.get(id);
		}));
		ids.forEach(OrblitWebGPU.release);
	},

	orblit_js_gpu_queue_on_done__proxy: 'sync',
	orblit_js_gpu_queue_on_done__sig: 'i',
	orblit_js_gpu_queue_on_done: function () {
		return OrblitWebGPU.future(OrblitWebGPU.queue.onSubmittedWorkDone(), '');
	},
};

autoAddDeps(OrblitWebGPU, '$OrblitWebGPU');
mergeInto(LibraryManager.library, OrblitWebGPU);
