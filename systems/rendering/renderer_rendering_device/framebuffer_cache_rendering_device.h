/**************************************************************************/
/*  framebuffer_cache_rendering_device.h                                                */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "systems/rendering/rendering_device.h"

class FramebufferCacheRD : public Object {
	ORBLIT_CLASS(FramebufferCacheRD, Object)

	struct Cache {
		Cache *prev = nullptr;
		Cache *next = nullptr;
		uint32_t hash = 0;
		RID cache;
		LocalVector<RID> textures;
		LocalVector<RenderingDevice::FramebufferPass> passes;
		uint32_t views = 0;
	};

	PagedAllocator<Cache> cache_allocator;

	enum {
		HASH_TABLE_SIZE = 16381 // Prime
	};

	Cache *hash_table[HASH_TABLE_SIZE] = {};

	static _FORCE_INLINE_ uint32_t _hash_pass(const RenderingDevice::FramebufferPass &p, uint32_t h) {
		h = hash_murmur3_one_32(p.depth_attachment, h);
		h = hash_murmur3_one_32(p.depth_resolve_attachment, h);

		h = hash_murmur3_one_32(p.color_attachments.size(), h);
		for (int i = 0; i < p.color_attachments.size(); i++) {
			h = hash_murmur3_one_32(p.color_attachments[i], h);
		}

		h = hash_murmur3_one_32(p.resolve_attachments.size(), h);
		for (int i = 0; i < p.resolve_attachments.size(); i++) {
			h = hash_murmur3_one_32(p.resolve_attachments[i], h);
		}

		h = hash_murmur3_one_32(p.preserve_attachments.size(), h);
		for (int i = 0; i < p.preserve_attachments.size(); i++) {
			h = hash_murmur3_one_32(p.preserve_attachments[i], h);
		}

		return h;
	}

	static _FORCE_INLINE_ bool _compare_pass(const RenderingDevice::FramebufferPass &a, const RenderingDevice::FramebufferPass &b) {
		if (a.depth_attachment != b.depth_attachment) {
			return false;
		}

		if (a.depth_resolve_attachment != b.depth_resolve_attachment) {
			return false;
		}

		if (a.color_attachments.size() != b.color_attachments.size()) {
			return false;
		}

		for (int i = 0; i < a.color_attachments.size(); i++) {
			if (a.color_attachments[i] != b.color_attachments[i]) {
				return false;
			}
		}

		if (a.resolve_attachments.size() != b.resolve_attachments.size()) {
			return false;
		}

		for (int i = 0; i < a.resolve_attachments.size(); i++) {
			if (a.resolve_attachments[i] != b.resolve_attachments[i]) {
				return false;
			}
		}

		if (a.preserve_attachments.size() != b.preserve_attachments.size()) {
			return false;
		}

		for (int i = 0; i < a.preserve_attachments.size(); i++) {
			if (a.preserve_attachments[i] != b.preserve_attachments[i]) {
				return false;
			}
		}

		return true;
	}

	_FORCE_INLINE_ uint32_t _hash_rids(uint32_t h, const RID &arg) {
		return hash_murmur3_one_64(arg.get_id(), h);
	}

	template <typename... Args>
	uint32_t _hash_rids(uint32_t h, const RID &arg, Args... args) {
		h = hash_murmur3_one_64(arg.get_id(), h);
		return _hash_rids(h, args...);
	}

	_FORCE_INLINE_ bool _compare_args(uint32_t idx, const LocalVector<RID> &textures, const RID &arg) {
		return textures[idx] == arg;
	}

	template <typename... Args>
	_FORCE_INLINE_ bool _compare_args(uint32_t idx, const LocalVector<RID> &textures, const RID &arg, Args... args) {
		if (textures[idx] != arg) {
			return false;
		}
		return _compare_args(idx + 1, textures, args...);
	}

	static FramebufferCacheRD *singleton;

	uint32_t cache_instances_used = 0;

	void _invalidate(Cache *in_cache);
	static void _framebuffer_invalidation_callback(void *in_userdata);

	RID _allocate_from_data(uint32_t in_views, uint32_t in_hash, uint32_t in_table_idx, const Vector<RID> &in_textures, const Vector<RenderingDevice::FramebufferPass> &in_passes) {
		RID rid;
		if (in_passes.size()) {
			rid = RenderingDevice::get_singleton()->framebuffer_create_multipass(in_textures, in_passes, RenderingDevice::INVALID_ID, in_views);
		} else {
			rid = RenderingDevice::get_singleton()->framebuffer_create(in_textures, RenderingDevice::INVALID_ID, in_views);
		}

		RETURN_VALUE_IF(rid.is_null(), rid);

		Cache *c = cache_allocator.alloc();
		c->views = in_views;
		c->cache = rid;
		c->hash = in_hash;
		c->textures.resize(in_textures.size());
		for (uint32_t i = 0; i < c->textures.size(); i++) {
			c->textures[i] = in_textures[i];
		}
		c->passes.resize(in_passes.size());
		for (uint32_t i = 0; i < c->passes.size(); i++) {
			c->passes[i] = in_passes[i];
		}
		c->prev = nullptr;
		c->next = hash_table[in_table_idx];
		if (hash_table[in_table_idx]) {
			hash_table[in_table_idx]->prev = c;
		}
		hash_table[in_table_idx] = c;

		RenderingDevice::get_singleton()->framebuffer_set_invalidation_callback(rid, _framebuffer_invalidation_callback, c);

		cache_instances_used++;

		return rid;
	}

private:
	static void register_members();

public:
	template <typename... Args>
	RID get_cache(Args... args) {
		uint32_t h = hash_murmur3_one_32(1); //1 view
		h = hash_murmur3_one_32(sizeof...(Args), h);
		h = _hash_rids(h, args...);
		h = hash_murmur3_one_32(0, h); // 0 passes
		h = hash_fmix32(h);

		uint32_t table_idx = h % HASH_TABLE_SIZE;
		{
			const Cache *c = hash_table[table_idx];

			while (c) {
				if (c->hash == h && c->passes.is_empty() && c->textures.size() == sizeof...(Args) && c->views == 1 && _compare_args(0, c->textures, args...)) {
					return c->cache;
				}
				c = c->next;
			}
		}

		// Not in cache, create:

		return _allocate_from_data(1, h, table_idx, Vector<RID>{ args... }, Vector<RenderingDevice::FramebufferPass>());
	}

	template <typename... Args>
	RID get_cache_multiview(uint32_t in_views, Args... args) {
		uint32_t h = hash_murmur3_one_32(in_views);
		h = hash_murmur3_one_32(sizeof...(Args), h);
		h = _hash_rids(h, args...);
		h = hash_murmur3_one_32(0, h); // 0 passes
		h = hash_fmix32(h);

		uint32_t table_idx = h % HASH_TABLE_SIZE;
		{
			const Cache *c = hash_table[table_idx];

			while (c) {
				if (c->hash == h && c->passes.is_empty() && c->textures.size() == sizeof...(Args) && c->views == in_views && _compare_args(0, c->textures, args...)) {
					return c->cache;
				}
				c = c->next;
			}
		}

		// Not in cache, create:

		return _allocate_from_data(in_views, h, table_idx, Vector<RID>{ args... }, Vector<RenderingDevice::FramebufferPass>());
	}

	RID get_cache_multipass(const Vector<RID> &in_textures, const Vector<RenderingDevice::FramebufferPass> &in_passes, uint32_t in_views = 1) {
		uint32_t h = hash_murmur3_one_32(in_views);
		h = hash_murmur3_one_32(in_textures.size(), h);
		for (int i = 0; i < in_textures.size(); i++) {
			h = hash_murmur3_one_64(in_textures[i].get_id(), h);
		}
		h = hash_murmur3_one_32(in_passes.size(), h);
		for (int i = 0; i < in_passes.size(); i++) {
			h = _hash_pass(in_passes[i], h);
		}

		h = hash_fmix32(h);

		uint32_t table_idx = h % HASH_TABLE_SIZE;
		{
			const Cache *c = hash_table[table_idx];

			while (c) {
				if (c->hash == h && c->views == in_views && c->textures.size() == (uint32_t)in_textures.size() && c->passes.size() == (uint32_t)in_passes.size()) {
					bool all_ok = true;

					for (int i = 0; i < in_textures.size(); i++) {
						if (in_textures[i] != c->textures[i]) {
							all_ok = false;
							break;
						}
					}

					if (all_ok) {
						for (int i = 0; i < in_passes.size(); i++) {
							if (!_compare_pass(in_passes[i], c->passes[i])) {
								all_ok = false;
								break;
							}
						}
					}

					if (all_ok) {
						return c->cache;
					}
				}
				c = c->next;
			}
		}

		// Not in cache, create:
		return _allocate_from_data(in_views, h, table_idx, in_textures, in_passes);
	}

	static RID get_cache_multipass_array(const TypedArray<RID> &in_textures, const TypedArray<RDFramebufferPass> &in_passes, uint32_t in_views = 1);

	static FramebufferCacheRD *get_singleton() { return singleton; }

	FramebufferCacheRD();
	~FramebufferCacheRD();
};
