/**************************************************************************/
/*  editor_resource_preview.h                                             */

#pragma once

#include "core/containers/safe_refcount.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "scene/stage/entity.h"

class ImageTexture;
class Texture2D;

class EditorResourcePreviewGenerator : public RefCounted {
	ORBLIT_CLASS(EditorResourcePreviewGenerator, RefCounted);

protected:
	static void register_members();

	ORBLIT_VIRTUAL1RC_REQUIRED(bool, _handles, String)
	ORBLIT_VIRTUAL3RC_REQUIRED(Ref<Texture2D>, _generate, Ref<Resource>, Vector2i, Dictionary)
	ORBLIT_VIRTUAL3RC(Ref<Texture2D>, _generate_from_path, String, Vector2i, Dictionary)
	ORBLIT_VIRTUAL0RC(bool, _generate_small_preview_automatically)
	ORBLIT_VIRTUAL0RC(bool, _can_generate_small_preview)

	class DrawRequester : public Object {
		Semaphore semaphore;

		void _post_semaphore();
		void _prepare_draw(RID in_viewport);

	public:
		void request_and_wait(RID in_viewport);
		void abort();
	};

public:
	virtual bool handles(const String &in_type_arg) const;
	virtual Ref<Texture2D> generate(const Ref<Resource> &in_from, const Size2 &in_size_arg, Dictionary &in_metadata) const;
	virtual Ref<Texture2D> generate_from_path(const String &in_path, const Size2 &in_size_arg, Dictionary &in_metadata) const;
	virtual void abort() {}

	virtual bool generate_small_preview_automatically() const;
	virtual bool can_generate_small_preview() const;
	void request_draw_and_wait(RID viewport) const;
};

class EditorResourcePreview : public Entity {
	ORBLIT_CLASS(EditorResourcePreview, Entity);

	static constexpr int CURRENT_METADATA_VERSION = 1; // Increment this number to invalidate all previews.
	inline static EditorResourcePreview *singleton = nullptr;

	struct QueueItem {
		Ref<Resource> resource;
		String path;
		Callable callback;
	};

	List<QueueItem> queue;

	Mutex preview_mutex;
	Semaphore preview_sem;
	Thread thread;
	SafeFlag exiting;
	SafeFlag exited;

	struct Item {
		Ref<Texture2D> preview;
		Ref<Texture2D> small_preview;
		Dictionary preview_metadata;
		uint32_t last_hash = 0;
		uint64_t modified_time = 0;
	};

	HashMap<String, Item> cache;

	void _preview_ready(const String &in_path, int in_hash, const Ref<Texture2D> &in_texture, const Ref<Texture2D> &in_small_texture, const Callable &in_callback, const Dictionary &in_metadata);
	void _generate_preview(Ref<ImageTexture> &out_texture, Ref<ImageTexture> &out_small_texture, const QueueItem &in_item, const String &cache_base, Dictionary &in_metadata);

	int small_thumbnail_size = -1;

	static void _thread_func(void *ud);
	void _thread(); // For rendering drivers supporting async texture creation.
	static void _idle_callback(); // For other rendering drivers (i.e., OpenGL).
	void _iterate();

	void _write_preview_cache(Ref<FileAccess> in_file, int in_thumbnail_size, bool in_has_small_texture, uint64_t in_modified_time, const String &in_hash, const Dictionary &in_metadata);
	void _read_preview_cache(Ref<FileAccess> in_file, int *out_thumbnail_size, bool *out_has_small_texture, uint64_t *out_modified_time, String *out_hash, Dictionary *out_metadata, bool *out_outdated);

	Vector<Ref<EditorResourcePreviewGenerator>> preview_generators;

	void _update_thumbnail_sizes();

	// TODO: These should be deprecated and the new methods exposed instead.
	void _queue_resource_preview(const String &in_path, Object *in_receiver, const StringName &in_receiver_func, const Variant &in_userdata);
	void _queue_edited_resource_preview(const Ref<Resource> &in_res, Object *in_receiver, const StringName &in_receiver_func, const Variant &in_userdata);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static EditorResourcePreview *get_singleton();

	struct PreviewItem {
		Ref<Texture2D> preview;
		Ref<Texture2D> small_preview;
	};

	void queue_resource_preview(const String &in_path, const Callable &in_callback);
	void queue_edited_resource_preview(const Ref<Resource> &in_res, const Callable &in_callback);
	const Dictionary get_preview_metadata(const String &in_path) const;

	PreviewItem get_resource_preview_if_available(const String &in_path);

	void add_preview_generator(const Ref<EditorResourcePreviewGenerator> &in_generator);
	void remove_preview_generator(const Ref<EditorResourcePreviewGenerator> &in_generator);
	void check_for_invalidation(const String &in_path);

	void start();
	void stop();
	bool is_threaded() const;

	EditorResourcePreview();
	~EditorResourcePreview();
};
