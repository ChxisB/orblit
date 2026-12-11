/**************************************************************************/
/*  library_webgpu.js                                                     */

// The wasm side holds integer handles. This file keeps the objects in one
// table. Work the browser finishes later is a future, and the engine polls it.
// A handle is released by its owner, or by the call that consumes it.
// Sizes and offsets are 32 bit, which is the whole wasm32 address space.
const OrblitWebGPU = {
	$OrblitWebGPU__deps: ['$UTF8ToString', '$stringToUTF8', '$lengthBytesUTF8'],
	$OrblitWebGPU__postset: 'Module["openWebGPU"] = OrblitWebGPU.prepare;',
	$OrblitWebGPU: {
		SLOT_MASK: 0xfffff,
		objects: [null],
		kinds: [''],
		generations: [0],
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
			'r8snorm', 'r8uint', 'r8sint', 'rg8snorm', 'rg8uint', 'rg8sint', 'rgba8snorm', 'rgba8uint', 'rgba8sint',
			'r16uint', 'r16sint', 'rg16uint', 'rg16sint', 'rgba16uint', 'rgba16sint', 'r32sint', 'rg32uint', 'rg32sint', 'rgba32sint',
			'rgb10a2uint', 'rgb9e5ufloat', 'stencil8', 'depth32float-stencil8',
			'r16unorm', 'r16snorm', 'rg16unorm', 'rg16snorm', 'rgba16unorm', 'rgba16snorm',
			'bc1-rgba-unorm', 'bc1-rgba-unorm-srgb', 'bc2-rgba-unorm', 'bc2-rgba-unorm-srgb', 'bc3-rgba-unorm', 'bc3-rgba-unorm-srgb',
			'bc4-r-unorm', 'bc4-r-snorm', 'bc5-rg-unorm', 'bc5-rg-snorm', 'bc6h-rgb-ufloat', 'bc6h-rgb-float', 'bc7-rgba-unorm', 'bc7-rgba-unorm-srgb',
			'etc2-rgb8unorm', 'etc2-rgb8unorm-srgb', 'etc2-rgb8a1unorm', 'etc2-rgb8a1unorm-srgb', 'etc2-rgba8unorm', 'etc2-rgba8unorm-srgb',
			'eac-r11unorm', 'eac-r11snorm', 'eac-rg11unorm', 'eac-rg11snorm',
			'astc-4x4-unorm', 'astc-4x4-unorm-srgb',
			'astc-5x4-unorm', 'astc-5x4-unorm-srgb',
			'astc-5x5-unorm', 'astc-5x5-unorm-srgb',
			'astc-6x5-unorm', 'astc-6x5-unorm-srgb',
			'astc-6x6-unorm', 'astc-6x6-unorm-srgb',
			'astc-8x5-unorm', 'astc-8x5-unorm-srgb',
			'astc-8x6-unorm', 'astc-8x6-unorm-srgb',
			'astc-8x8-unorm', 'astc-8x8-unorm-srgb',
			'astc-10x5-unorm', 'astc-10x5-unorm-srgb',
			'astc-10x6-unorm', 'astc-10x6-unorm-srgb',
			'astc-10x8-unorm', 'astc-10x8-unorm-srgb',
			'astc-10x10-unorm', 'astc-10x10-unorm-srgb',
			'astc-12x10-unorm', 'astc-12x10-unorm-srgb',
			'astc-12x12-unorm', 'astc-12x12-unorm-srgb',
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
		topologies: ['point-list', 'line-list', 'line-strip', 'triangle-list', 'triangle-strip'],
		index_formats: ['uint16', 'uint32'],
		front_faces: ['ccw', 'cw'],
		cull_modes: ['none', 'front', 'back'],
		stencil_ops: ['keep', 'zero', 'replace', 'invert', 'increment-clamp', 'decrement-clamp', 'increment-wrap', 'decrement-wrap'],
		blend_ops: ['add', 'subtract', 'reverse-subtract', 'min', 'max'],
		blend_factors: [
			'zero', 'one', 'src', 'one-minus-src', 'src-alpha', 'one-minus-src-alpha', 'dst', 'one-minus-dst',
			'dst-alpha', 'one-minus-dst-alpha', 'src-alpha-saturated', 'constant', 'one-minus-constant',
		],
		step_modes: ['vertex', 'instance'],
		aspects: ['all', 'depth-only', 'stencil-only'],
		load_ops: ['load', 'clear'],
		store_ops: ['store', 'discard'],
		// Index order matches WebGPU::VertexFormat in webgpu_binding.h.
		vertex_formats: [
			'uint8x2', 'uint8x4', 'sint8x2', 'sint8x4', 'unorm8x2', 'unorm8x4', 'snorm8x2', 'snorm8x4',
			'uint16x2', 'uint16x4', 'sint16x2', 'sint16x4', 'unorm16x2', 'unorm16x4', 'snorm16x2', 'snorm16x4',
			'float16x2', 'float16x4', 'float32', 'float32x2', 'float32x3', 'float32x4',
			'uint32', 'uint32x2', 'uint32x3', 'uint32x4', 'sint32', 'sint32x2', 'sint32x3', 'sint32x4', 'unorm10-10-10-2',
		],

		// An id is the table slot in the low 20 bits and the slot's generation above them. A slot that
		// is freed and reused gets a new id, so a cache keyed by ids never matches a resource that is gone.
		add: function (kind, obj) {
			const w = OrblitWebGPU;
			const slot = w.free.length ? w.free.pop() : w.objects.length;
			if (slot > w.SLOT_MASK) {
				throw new Error('The WebGPU handle table is full.');
			}
			w.objects[slot] = obj;
			w.kinds[slot] = kind;
			w.generations[slot] ||= 0;
			w.live++;
			return (w.generations[slot] << 20) | slot;
		},

		// A stale id answers undefined, which the callers fail on at once.
		get: function (id) {
			const w = OrblitWebGPU;
			const slot = id & w.SLOT_MASK;
			return w.generations[slot] === id >>> 20 ? w.objects[slot] : undefined;
		},

		// A shader slot holds its WGSL text until a pipeline first takes the module. Most variants a
		// shader makes are never drawn, and the compile of each one blocks the page.
		shader_module: function (id) {
			const w = OrblitWebGPU;
			const entry = w.get(id);
			if (typeof entry !== 'string') {
				return entry;
			}
			const module = w.device.createShaderModule({ code: entry });
			w.objects[id & w.SLOT_MASK] = module;
			return module;
		},

		release: function (id) {
			const w = OrblitWebGPU;
			const obj = w.get(id);
			if (!obj) {
				return;
			}
			const slot = id & w.SLOT_MASK;
			const kind = w.kinds[slot];
			if (kind === 'buffer' || kind === 'texture') {
				obj.destroy();
			}
			w.objects[slot] = null;
			w.kinds[slot] = '';
			w.generations[slot] = (w.generations[slot] + 1) & 0x7ff;
			w.free.push(slot);
			w.live--;
		},

		// A future holds a promise's outcome. state is 0 pending, 1 ready, 2 failed.
		future: function (promise, kind) {
			const f = { state: 0, result: 0, message: '' };
			const id = OrblitWebGPU.add('future', f);
			const fail = function (e) {
				f.message = String(e && e.message ? e.message : e);
				f.state = 2;
			};
			promise.then(function (value) {
				try {
					// A future the engine released before it settled has nobody to take the result.
					f.result = kind && value && OrblitWebGPU.get(id) === f ? OrblitWebGPU.add(kind, value) : 0;
					f.state = 1;
				} catch (e) {
					// A full handle table must fail the future, not leave it pending.
					fail(e);
				}
			}, fail);
			return id;
		},

		optional_features: [
			'texture-compression-bc',
			'texture-compression-bc-sliced-3d',
			'texture-compression-etc2',
			'texture-compression-astc',
			'depth32float-stencil8',
			'float32-filterable',
			'rg11b10ufloat-renderable',
			'bgra8unorm-storage',
			'texture-formats-tier1',
			'indirect-first-instance',
			'shader-f16',
			'dual-source-blending',
			'clip-distances',
			'subgroups',
			'timestamp-query',
		],

		// The engine reads descriptors as arrays of 32 bit values in the wasm heap.
		words: function (ptr, count) {
			return HEAPU32.subarray(ptr >> 2, (ptr >> 2) + count);
		},

		// The floor every adapter must meet. Raise an entry when the renderer needs more.
		required_limits: {
			maxTextureDimension2D: 8192,
			maxBindGroups: 4,
			maxUniformBuffersPerShaderStage: 12,
			maxStorageBuffersPerShaderStage: 8,
			maxSampledTexturesPerShaderStage: 16,
			maxSamplersPerShaderStage: 16,
			maxUniformBufferBindingSize: 65536,
			maxStorageBufferBindingSize: 134217728,
			maxBufferSize: 268435456,
			maxVertexBuffers: 8,
			maxVertexAttributes: 16,
			maxColorAttachments: 8,
			maxComputeInvocationsPerWorkgroup: 256,
		},

		// What the engine shaders use when the adapter allows it. A weaker adapter keeps the floor above.
		wanted_limits: {
			maxStorageBuffersPerShaderStage: 16,
			maxSampledTexturesPerShaderStage: 48,
		},

		// The loader calls this before main, because the engine cannot wait for a promise once it runs.
		// It resolves to true when the page has a device. Otherwise it prints why and resolves to false,
		// and the loader falls back to WebGL 2.
		prepare: function () {
			return OrblitWebGPU.request(null).then(function () {
				return true;
			}, function (e) {
				console.warn(e.message); // eslint-disable-line no-console
				return false;
			});
		},

		// One device serves the page. A second request gets the first one, so handles made from it stay valid.
		// A failed request is forgotten, so a later one can try again. No limits means the floor above.
		request: function (limits) {
			const w = OrblitWebGPU;
			if (!w.opening) {
				w.opening = w.open(limits || w.required_limits, w.optional_features);
				w.opening.catch(function () {
					w.opening = null;
				});
			}
			return w.opening;
		},

		open: async function (limits, optional) {
			if (typeof navigator === 'undefined' || !navigator.gpu) {
				throw new Error('This browser has no WebGPU.');
			}
			const adapter = await navigator.gpu.requestAdapter();
			if (!adapter) {
				throw new Error('WebGPU found no adapter on this device.');
			}
			for (const name of Object.keys(limits)) {
				const have = adapter.limits[name];
				if (have < limits[name]) {
					throw new Error(`The adapter limit ${name} is ${have} and the renderer needs ${limits[name]}.`);
				}
			}
			// Every optional feature the adapter has is switched on. A format or an operation then works wherever the hardware allows it.
			const requiredFeatures = optional.filter(function (f) {
				return adapter.features.has(f);
			});
			const requiredLimits = { ...limits };
			for (const name of Object.keys(OrblitWebGPU.wanted_limits)) {
				requiredLimits[name] = Math.max(requiredLimits[name] ?? 0, Math.min(adapter.limits[name], OrblitWebGPU.wanted_limits[name]));
			}
			const device = await adapter.requestDevice({ requiredLimits, requiredFeatures });
			device.onuncapturederror = function (e) {
				OrblitWebGPU.errors++;
				OrblitWebGPU.last_error = e.error.message;
			};
			device.lost.then(function (info) {
				OrblitWebGPU.errors++;
				OrblitWebGPU.last_error = `The WebGPU device was lost (${info.reason}). ${info.message}`;
			});
			// request() hands out one opening at a time, so no other call can interleave here.
			Object.assign(OrblitWebGPU, { device, queue: device.queue });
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

		// The override constants of one stage, as WebGPU::constant_words writes them: a count, then an id, the
		// value bits and a float flag for each. A null pointer is no constants.
		constants: function (ptr, at) {
			const out = {};
			if (!ptr) {
				return out;
			}
			const index = (ptr >> 2) + at;
			for (let k = 0; k < HEAPU32[index]; k++) {
				const e = index + 1 + k * 3;
				out[HEAPU32[e]] = HEAPU32[e + 2] ? HEAPF32[e + 1] : HEAPU32[e + 1] | 0;
			}
			return out;
		},

		compute_pipeline_desc: function (p_layout, p_module, p_entry, p_constants) {
			return {
				layout: OrblitWebGPU.get(p_layout),
				compute: { module: OrblitWebGPU.shader_module(p_module), entryPoint: UTF8ToString(p_entry), constants: OrblitWebGPU.constants(p_constants, 0) },
			};
		},

		// Fields of the render pipeline descriptor, in the order WebGPU::render_pipeline_words writes them.
		stencil_face: function (bits) {
			const o = OrblitWebGPU;
			return {
				compare: o.compare[bits & 15],
				failOp: o.stencil_ops[(bits >> 4) & 15],
				depthFailOp: o.stencil_ops[(bits >> 8) & 15],
				passOp: o.stencil_ops[(bits >> 12) & 15],
			};
		},

		color_target: function (w, i) {
			const o = OrblitWebGPU;
			if (!w[i]) {
				return null;
			}
			const target = { format: o.formats[w[i] - 1], writeMask: w[i + 8] };
			if (w[i + 1]) {
				target.blend = {
					color: { operation: o.blend_ops[w[i + 2]], srcFactor: o.blend_factors[w[i + 3]], dstFactor: o.blend_factors[w[i + 4]] },
					alpha: { operation: o.blend_ops[w[i + 5]], srcFactor: o.blend_factors[w[i + 6]], dstFactor: o.blend_factors[w[i + 7]] },
				};
			}
			return target;
		},

		vertex_buffer: function (w, at) {
			const o = OrblitWebGPU;
			const count = w[at + 2];
			const attributes = [];
			for (let k = 0; k < count; k++) {
				const a = at + 3 + k * 3;
				attributes.push({ format: o.vertex_formats[w[a]], offset: w[a + 1], shaderLocation: w[a + 2] });
			}
			return { arrayStride: w[at], stepMode: o.step_modes[w[at + 1]], attributes: attributes };
		},

		render_pipeline_desc: function (p_desc, p_count) {
			const o = OrblitWebGPU;
			// 23 fixed words, then the color targets of 9 words each, then the vertex buffers.
			const w = o.words(p_desc, p_count);
			const colors = [];
			let at = 23;
			for (let k = 0; k < w[21]; k++, at += 9) {
				colors.push(o.color_target(w, at));
			}
			const buffers = [];
			for (let k = 0; k < w[22]; k++) {
				buffers.push(o.vertex_buffer(w, at));
				at += 3 + w[at + 2] * 3;
			}
			// The constants of the vertex stage follow the buffers, then those of the fragment stage.
			const vertex_constants = o.constants(p_desc, at);
			at += 1 + w[at] * 3;
			const desc = {
				layout: o.get(w[0]),
				vertex: { module: o.shader_module(w[1]), entryPoint: UTF8ToString(w[2]), buffers: buffers, constants: vertex_constants },
				primitive: { topology: o.topologies[w[5]], frontFace: o.front_faces[w[7]], cullMode: o.cull_modes[w[8]] },
				multisample: { count: w[19], alphaToCoverageEnabled: w[20] !== 0 },
			};
			if (w[6]) {
				desc.primitive.stripIndexFormat = o.index_formats[w[6] - 1];
			}
			if (w[3]) {
				desc.fragment = { module: o.shader_module(w[3]), entryPoint: UTF8ToString(w[4]), targets: colors, constants: o.constants(p_desc, at) };
			}
			if (w[9]) {
				desc.depthStencil = {
					format: o.formats[w[9] - 1],
					depthWriteEnabled: w[10] !== 0,
					depthCompare: o.compare[w[11]],
					stencilFront: o.stencil_face(w[12]),
					stencilBack: o.stencil_face(w[13]),
					stencilReadMask: w[14],
					stencilWriteMask: w[15],
					depthBias: w[16] | 0,
					depthBiasSlopeScale: HEAPF32[(p_desc >> 2) + 17],
					depthBiasClamp: HEAPF32[(p_desc >> 2) + 18],
				};
			}
			return desc;
		},

		// Ops that only a render pass takes. Returns the index after the op, or 0 when the op is not one of them.
		// Word 0 of every op is its number. The numbers match WebGPU::Op in webgpu_commands.h.
		draw_op: function (pass, base, i) {
			const o = OrblitWebGPU;
			const u = HEAPU32;
			const f = HEAPF32;
			const a = base + i;
			switch (u[a]) {
			case 3:
				pass.setPipeline(o.get(u[a + 1]));
				return i + 2;
			case 4:
				pass.setBindGroup(u[a + 1], o.get(u[a + 2]), u, a + 4, u[a + 3]);
				return i + 4 + u[a + 3];
			case 5:
				pass.setVertexBuffer(u[a + 1], o.get(u[a + 2]), u[a + 3], u[a + 4] || undefined);
				return i + 5;
			case 6:
				pass.setIndexBuffer(o.get(u[a + 1]), o.index_formats[u[a + 2]], u[a + 3], u[a + 4] || undefined);
				return i + 5;
			case 7:
				pass.draw(u[a + 1], u[a + 2], u[a + 3], u[a + 4]);
				return i + 5;
			case 8:
				pass.drawIndexed(u[a + 1], u[a + 2], u[a + 3], u[a + 4] | 0, u[a + 5]);
				return i + 6;
			case 9:
				pass.drawIndirect(o.get(u[a + 1]), u[a + 2]);
				return i + 3;
			case 10:
				pass.drawIndexedIndirect(o.get(u[a + 1]), u[a + 2]);
				return i + 3;
			case 11:
				pass.setViewport(f[a + 1], f[a + 2], f[a + 3], f[a + 4], f[a + 5], f[a + 6]);
				return i + 7;
			case 12:
				pass.setScissorRect(u[a + 1], u[a + 2], u[a + 3], u[a + 4]);
				return i + 5;
			case 13:
				pass.setBlendConstant([f[a + 1], f[a + 2], f[a + 3], f[a + 4]]);
				return i + 5;
			case 14:
				pass.setStencilReference(u[a + 1]);
				return i + 2;
			default:
				return 0;
			}
		},

		attachment: function (u, f, a) {
			const o = OrblitWebGPU;
			if (!u[a]) {
				// A hole lets the fragment shader skip an output.
				return null;
			}
			const att = { view: o.get(u[a]), loadOp: o.load_ops[u[a + 2]], storeOp: o.store_ops[u[a + 3]], clearValue: [f[a + 4], f[a + 5], f[a + 6], f[a + 7]] };
			if (u[a + 1]) {
				att.resolveTarget = o.get(u[a + 1]);
			}
			return att;
		},

		render_pass_desc: function (base, i) {
			const o = OrblitWebGPU;
			const u = HEAPU32;
			const f = HEAPF32;
			const a = base + i;
			const desc = { colorAttachments: [] };
			for (let k = 0; k < u[a + 1]; k++) {
				desc.colorAttachments.push(o.attachment(u, f, a + 3 + k * 8));
			}
			let end = a + 3 + u[a + 1] * 8;
			if (u[a + 2]) {
				// view, depth load, depth store, depth clear, depth read only, stencil load, stencil store, stencil clear, stencil read only
				const d = { view: o.get(u[end]) };
				if (u[end + 4]) {
					d.depthReadOnly = true;
				} else {
					d.depthLoadOp = o.load_ops[u[end + 1]];
					d.depthStoreOp = o.store_ops[u[end + 2]];
					d.depthClearValue = f[end + 3];
				}
				if (u[end + 9] && u[end + 8]) {
					d.stencilReadOnly = true;
				} else if (u[end + 9]) {
					d.stencilLoadOp = o.load_ops[u[end + 5]];
					d.stencilStoreOp = o.store_ops[u[end + 6]];
					d.stencilClearValue = u[end + 7];
				}
				desc.depthStencilAttachment = d;
				end += 10;
			}
			return { desc: desc, next: end - base };
		},

		texel_copy: function (u, a) {
			// texture, mip, x, y, z, aspect
			const o = OrblitWebGPU;
			return { texture: o.get(u[a]), mipLevel: u[a + 1], origin: [u[a + 2], u[a + 3], u[a + 4]], aspect: o.aspects[u[a + 5]] };
		},

		// Ops 2 to 14 draw or end a render pass. Ops 17 to 19 end or dispatch a compute pass.
		needs_pass: function (op) {
			return (op >= 2 && op <= 14) || (op >= 17 && op <= 19);
		},

		// Runs the ops of one command buffer against the encoder. Pass state lives in this call.
		encode: function (encoder, base, count) {
			const o = OrblitWebGPU;
			const u = HEAPU32;
			let pass = null;
			let i = 0;
			while (i < count) {
				const a = base + i;
				const op = u[a];
				if (pass) {
					const next = o.draw_op(pass, base, i);
					if (next) {
						i = next;
						continue;
					}
				} else if (o.needs_pass(op)) {
					throw new Error(`WebGPU command op ${op} at word ${i} needs an open pass.`);
				}
				switch (op) {
				case 1: {
					const r = o.render_pass_desc(base, i);
					pass = encoder.beginRenderPass(r.desc);
					i = r.next;
					break;
				}
				case 2:
				case 17:
					pass.end();
					pass = null;
					i += 1;
					break;
				case 16:
					pass = encoder.beginComputePass();
					i += 1;
					break;
				case 18:
					pass.dispatchWorkgroups(u[a + 1], u[a + 2], u[a + 3]);
					i += 4;
					break;
				case 19:
					pass.dispatchWorkgroupsIndirect(o.get(u[a + 1]), u[a + 2]);
					i += 3;
					break;
				case 20:
					encoder.copyBufferToBuffer(o.get(u[a + 1]), u[a + 2], o.get(u[a + 3]), u[a + 4], u[a + 5]);
					i += 6;
					break;
				case 21:
					// buffer, offset, bytes per row, rows per image, texel copy (6), width, height, depth
					encoder.copyBufferToTexture({ buffer: o.get(u[a + 1]), offset: u[a + 2], bytesPerRow: u[a + 3], rowsPerImage: u[a + 4] },
						o.texel_copy(u, a + 5), [u[a + 11], u[a + 12], u[a + 13]]);
					i += 14;
					break;
				case 22:
					encoder.copyTextureToBuffer(o.texel_copy(u, a + 5),
						{ buffer: o.get(u[a + 1]), offset: u[a + 2], bytesPerRow: u[a + 3], rowsPerImage: u[a + 4] }, [u[a + 11], u[a + 12], u[a + 13]]);
					i += 14;
					break;
				case 23:
					encoder.copyTextureToTexture(o.texel_copy(u, a + 1), o.texel_copy(u, a + 7), [u[a + 13], u[a + 14], u[a + 15]]);
					i += 16;
					break;
				case 24:
					encoder.clearBuffer(o.get(u[a + 1]), u[a + 2], u[a + 3] || undefined);
					i += 4;
					break;
				default:
					throw new Error(`WebGPU command op ${op} at word ${i} is unknown.`);
				}
			}
		},
	},

	orblit_js_gpu_request_device__proxy: 'sync',
	orblit_js_gpu_request_device__sig: 'ippi',
	orblit_js_gpu_request_device: function (p_names, p_mins, p_count) {
		let limits = null;
		if (p_count > 0) {
			limits = {};
			for (let i = 0; i < p_count; i++) {
				limits[UTF8ToString(HEAPU32[(p_names >> 2) + i])] = HEAPU32[(p_mins >> 2) + i];
			}
		}
		return OrblitWebGPU.future(OrblitWebGPU.request(limits), '');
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

	// A limit above what a 32 bit result holds is cut to the largest value that fits.
	orblit_js_gpu_device_limit__proxy: 'sync',
	orblit_js_gpu_device_limit__sig: 'ip',
	orblit_js_gpu_device_limit: function (p_name) {
		return Math.min(OrblitWebGPU.device.limits[UTF8ToString(p_name)] ?? 0, 0xffffffff) | 0;
	},

	orblit_js_gpu_device_has_feature__proxy: 'sync',
	orblit_js_gpu_device_has_feature__sig: 'ip',
	orblit_js_gpu_device_has_feature: function (p_name) {
		return OrblitWebGPU.device.features.has(UTF8ToString(p_name)) ? 1 : 0;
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
		// width, height, depth or layers, mips, samples, dimension, format, usage, view format (the format count for none)
		const w = OrblitWebGPU.words(p_desc, 9);
		const desc = {
			size: [w[0], w[1], w[2]],
			mipLevelCount: w[3],
			sampleCount: w[4],
			dimension: OrblitWebGPU.dimensions[w[5]],
			format: OrblitWebGPU.formats[w[6]],
			usage: w[7],
		};
		if (w[8] < OrblitWebGPU.formats.length) {
			desc.viewFormats = [OrblitWebGPU.formats[w[8]]];
		}
		return OrblitWebGPU.add('texture', OrblitWebGPU.device.createTexture(desc));
	},

	orblit_js_gpu_texture_view_create__proxy: 'sync',
	orblit_js_gpu_texture_view_create__sig: 'iip',
	orblit_js_gpu_texture_view_create: function (p_texture, p_desc) {
		// format, view dimension, base mip, mip count, base layer, layer count, aspect
		const w = OrblitWebGPU.words(p_desc, 7);
		const texture = OrblitWebGPU.get(p_texture);
		// A depth only view takes the format of its aspect, so it leaves the format to the browser.
		const format = w[6] ? undefined : OrblitWebGPU.formats[w[0]];
		// An sRGB format cannot be a storage binding, so a view in one leaves that usage out.
		const storage_binding = 0x8;
		const view = texture.createView({
			format,
			usage: format?.endsWith('-srgb') ? texture.usage & ~storage_binding : texture.usage,
			dimension: OrblitWebGPU.view_dimensions[w[1]],
			baseMipLevel: w[2],
			mipLevelCount: w[3],
			baseArrayLayer: w[4],
			arrayLayerCount: w[5],
			aspect: OrblitWebGPU.aspects[w[6]],
		});
		return OrblitWebGPU.add('view', view);
	},

	// The page's canvas as a WebGPU context. Zero when the page has no canvas or the browser has no WebGPU.
	orblit_js_gpu_canvas_create__proxy: 'sync',
	orblit_js_gpu_canvas_create__sig: 'i',
	orblit_js_gpu_canvas_create: function () {
		const context = Module['canvas']?.getContext('webgpu');
		return context ? OrblitWebGPU.add('canvas', context) : 0;
	},

	orblit_js_gpu_canvas_preferred_format__proxy: 'sync',
	orblit_js_gpu_canvas_preferred_format__sig: 'i',
	orblit_js_gpu_canvas_preferred_format: function () {
		return OrblitWebGPU.formats.indexOf(navigator.gpu.getPreferredCanvasFormat());
	},

	// Sizing the canvas and configuring the context are one step, because a configure follows every resize.
	orblit_js_gpu_canvas_configure__proxy: 'sync',
	orblit_js_gpu_canvas_configure__sig: 'viiii',
	orblit_js_gpu_canvas_configure: function (p_canvas, p_width, p_height, p_format) {
		const context = OrblitWebGPU.get(p_canvas);
		context.canvas.width = p_width;
		context.canvas.height = p_height;
		// 0x10 is GPUTextureUsage.RENDER_ATTACHMENT. A plain attachment lets the browser present the texture directly.
		context.configure({ device: OrblitWebGPU.device, format: OrblitWebGPU.formats[p_format], usage: 0x10, alphaMode: 'opaque' });
	},

	// The page owns this texture and replaces it every frame, so releasing the entry never destroys it.
	orblit_js_gpu_canvas_acquire__proxy: 'sync',
	orblit_js_gpu_canvas_acquire__sig: 'ii',
	orblit_js_gpu_canvas_acquire: function (p_canvas) {
		return OrblitWebGPU.add('canvas_texture', OrblitWebGPU.get(p_canvas).getCurrentTexture());
	},

	orblit_js_gpu_sampler_create__proxy: 'sync',
	orblit_js_gpu_sampler_create__sig: 'ip',
	orblit_js_gpu_sampler_create: function (p_desc) {
		// min filter, mag filter, mip filter, address u, v, w, compare (0 none, else 1 + function), anisotropy, lod min, lod max
		const w = OrblitWebGPU.words(p_desc, 10);
		const o = OrblitWebGPU;
		const desc = {
			minFilter: o.filters[w[0]],
			magFilter: o.filters[w[1]],
			mipmapFilter: o.filters[w[2]],
			addressModeU: o.address_modes[w[3]],
			addressModeV: o.address_modes[w[4]],
			addressModeW: o.address_modes[w[5]],
			maxAnisotropy: w[7],
			lodMinClamp: HEAPF32[(p_desc >> 2) + 8],
			lodMaxClamp: HEAPF32[(p_desc >> 2) + 9],
		};
		if (w[6]) {
			desc.compare = o.compare[w[6] - 1];
		}
		return o.add('sampler', o.device.createSampler(desc));
	},

	orblit_js_gpu_shader_module_create__proxy: 'sync',
	orblit_js_gpu_shader_module_create__sig: 'ip',
	orblit_js_gpu_shader_module_create: function (p_wgsl) {
		return OrblitWebGPU.add('shader', UTF8ToString(p_wgsl));
	},

	// The future ends ready when there is no error. Otherwise it fails and its message holds the count and the first error.
	orblit_js_gpu_shader_module_check__proxy: 'sync',
	orblit_js_gpu_shader_module_check__sig: 'ii',
	orblit_js_gpu_shader_module_check: function (p_module) {
		const check = OrblitWebGPU.shader_module(p_module).getCompilationInfo().then(function (info) {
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
	orblit_js_gpu_compute_pipeline_create__sig: 'iiipp',
	orblit_js_gpu_compute_pipeline_create: function (p_layout, p_module, p_entry, p_constants) {
		return OrblitWebGPU.add('compute_pipeline', OrblitWebGPU.device.createComputePipeline(OrblitWebGPU.compute_pipeline_desc(p_layout, p_module, p_entry, p_constants)));
	},

	orblit_js_gpu_compute_pipeline_create_async__proxy: 'sync',
	orblit_js_gpu_compute_pipeline_create_async__sig: 'iiipp',
	orblit_js_gpu_compute_pipeline_create_async: function (p_layout, p_module, p_entry, p_constants) {
		return OrblitWebGPU.future(OrblitWebGPU.device.createComputePipelineAsync(OrblitWebGPU.compute_pipeline_desc(p_layout, p_module, p_entry, p_constants)), 'compute_pipeline');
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

	orblit_js_gpu_render_pipeline_create__proxy: 'sync',
	orblit_js_gpu_render_pipeline_create__sig: 'ipi',
	orblit_js_gpu_render_pipeline_create: function (p_desc, p_count) {
		return OrblitWebGPU.add('render_pipeline', OrblitWebGPU.device.createRenderPipeline(OrblitWebGPU.render_pipeline_desc(p_desc, p_count)));
	},

	// Compiles off the calling path. The future holds the pipeline when it is ready.
	orblit_js_gpu_render_pipeline_create_async__proxy: 'sync',
	orblit_js_gpu_render_pipeline_create_async__sig: 'ipi',
	orblit_js_gpu_render_pipeline_create_async: function (p_desc, p_count) {
		return OrblitWebGPU.future(OrblitWebGPU.device.createRenderPipelineAsync(OrblitWebGPU.render_pipeline_desc(p_desc, p_count)), 'render_pipeline');
	},

	// One call runs a whole command buffer of ops, so the cost of leaving wasm is paid once.
	orblit_js_gpu_encode__proxy: 'sync',
	orblit_js_gpu_encode__sig: 'vipi',
	orblit_js_gpu_encode: function (p_encoder, p_words, p_count) {
		OrblitWebGPU.encode(OrblitWebGPU.get(p_encoder), p_words >> 2, p_count);
	},

	orblit_js_gpu_queue_on_done__proxy: 'sync',
	orblit_js_gpu_queue_on_done__sig: 'i',
	orblit_js_gpu_queue_on_done: function () {
		return OrblitWebGPU.future(OrblitWebGPU.queue.onSubmittedWorkDone(), '');
	},
};

autoAddDeps(OrblitWebGPU, '$OrblitWebGPU');
mergeInto(LibraryManager.library, OrblitWebGPU);
