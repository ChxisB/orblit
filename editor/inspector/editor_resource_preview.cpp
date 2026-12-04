/**************************************************************************/
/*  editor_resource_preview.cpp                                           */

#include "editor_resource_preview.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/variant/variant_utility.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/display/display_system.h"
#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_globals.h"

bool EditorResourcePreviewGenerator::handles(const String &in_type_arg) const {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_handles, in_type_arg, success);
	return success;
}

Ref<Texture2D> EditorResourcePreviewGenerator::generate(const Ref<Resource> &in_from, const Size2 &in_size_arg, Dictionary &in_metadata) const {
	Ref<Texture2D> preview;
	ORBLIT_VIRTUAL_CALL(_generate, in_from, in_size_arg, in_metadata, preview);
	return preview;
}

Ref<Texture2D> EditorResourcePreviewGenerator::generate_from_path(const String &in_path, const Size2 &in_size_arg, Dictionary &in_metadata) const {
	Ref<Texture2D> preview;
	if (ORBLIT_VIRTUAL_CALL(_generate_from_path, in_path, in_size_arg, in_metadata, preview)) {
		return preview;
	}

	Ref<Resource> res = ResourceLoader::load(in_path);
	if (res.is_null()) {
		return res;
	}
	return generate(res, in_size_arg, in_metadata);
}

bool EditorResourcePreviewGenerator::generate_small_preview_automatically() const {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_generate_small_preview_automatically, success);
	return success;
}

bool EditorResourcePreviewGenerator::can_generate_small_preview() const {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_can_generate_small_preview, success);
	return success;
}

void EditorResourcePreviewGenerator::register_members() {
	ORBLIT_VIRTUAL_BIND(_handles, "type");
	ORBLIT_VIRTUAL_BIND(_generate, "resource", "size", "metadata");
	ORBLIT_VIRTUAL_BIND(_generate_from_path, "path", "size", "metadata");
	ORBLIT_VIRTUAL_BIND(_generate_small_preview_automatically);
	ORBLIT_VIRTUAL_BIND(_can_generate_small_preview);

	ClassRegistry::bind_method(D_METHOD("request_draw_and_wait", "viewport"), &EditorResourcePreviewGenerator::request_draw_and_wait);
}

void EditorResourcePreviewGenerator::DrawRequester::request_and_wait(RID in_viewport) {
	if (EditorResourcePreview::get_singleton()->is_threaded()) {
		RS::get_singleton()->connect(CACHED_NAME("frame_pre_draw"), member_callable(this, &EditorResourcePreviewGenerator::DrawRequester::_prepare_draw).bind(in_viewport), Object::CONNECT_ONE_SHOT);
		semaphore.wait();
	} else {
		// Avoid the main viewport and children being redrawn.
		Stage *st = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
		RETURN_IF_NULL_MSG(st, "Editor's MainLoop is not a Stage. This is a bug.");
		RID root_vp = st->get_root()->get_viewport_rid();
		RenderingSystem::get_singleton()->viewport_set_active(root_vp, false);

		RS::get_singleton()->viewport_set_update_mode(in_viewport, RenderingSystemEnums::VIEWPORT_UPDATE_ONCE);
		RS::get_singleton()->draw(false);

		// Let main viewport and children be drawn again.
		RenderingSystem::get_singleton()->viewport_set_active(root_vp, true);
	}
}

void EditorResourcePreviewGenerator::DrawRequester::abort() {
	if (EditorResourcePreview::get_singleton()->is_threaded()) {
		semaphore.post();
	}
}

void EditorResourcePreviewGenerator::request_draw_and_wait(RID viewport) const {
	DrawRequester draw_requester;
	draw_requester.request_and_wait(viewport);
}

void EditorResourcePreviewGenerator::DrawRequester::_prepare_draw(RID in_viewport) {
	RS::get_singleton()->viewport_set_update_mode(in_viewport, RenderingSystemEnums::VIEWPORT_UPDATE_ONCE);
	RS::get_singleton()->request_frame_drawn_callback(member_callable(this, &EditorResourcePreviewGenerator::DrawRequester::_post_semaphore));
}

void EditorResourcePreviewGenerator::DrawRequester::_post_semaphore() {
	semaphore.post();
}

bool EditorResourcePreview::is_threaded() const {
	return RSG::rasterizer->can_create_resources_async();
}

void EditorResourcePreview::_thread_func(void *ud) {
	EditorResourcePreview *erp = (EditorResourcePreview *)ud;
	erp->_thread();
}

void EditorResourcePreview::_preview_ready(const String &in_path, int in_hash, const Ref<Texture2D> &in_texture, const Ref<Texture2D> &in_small_texture, const Callable &in_callback, const Dictionary &in_metadata) {
	{
		MutexLock lock(preview_mutex);

		uint64_t modified_time = 0;

		if (!in_path.begins_with("ID:")) {
			modified_time = FileAccess::get_modified_time(in_path);
			String import_path = in_path + ".import";
			if (FileAccess::exists(import_path)) {
				modified_time = MAX(modified_time, FileAccess::get_modified_time(import_path));
			}
		}

		Item item;
		item.preview = in_texture;
		item.small_preview = in_small_texture;
		item.last_hash = in_hash;
		item.modified_time = modified_time;
		item.preview_metadata = in_metadata;

		cache[in_path] = item;
	}
	in_callback.call_deferred(in_path, in_texture, in_small_texture);
}

void EditorResourcePreview::_generate_preview(Ref<ImageTexture> &out_texture, Ref<ImageTexture> &out_small_texture, const QueueItem &in_item, const String &cache_base, Dictionary &in_metadata) {
	String type;

	uint64_t started_at = OS::get_singleton()->get_ticks_usec();

	if (in_item.resource.is_valid()) {
		type = in_item.resource->get_class();
	} else {
		type = ResourceLoader::get_resource_type(in_item.path);
	}

	if (type.is_empty()) {
		out_texture = Ref<ImageTexture>();
		out_small_texture = Ref<ImageTexture>();

		if (is_print_verbose_enabled()) {
			print_line(vformat("Generated '%s' preview in %d usec", in_item.path, OS::get_singleton()->get_ticks_usec() - started_at));
		}
		return; //could not guess type
	}

	int thumbnail_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
	thumbnail_size *= EDSCALE;

	out_texture = Ref<ImageTexture>();
	out_small_texture = Ref<ImageTexture>();

	for (int i = 0; i < preview_generators.size(); i++) {
		if (!preview_generators[i]->handles(type)) {
			continue;
		}

		Ref<Texture2D> generated;
		if (in_item.resource.is_valid()) {
			generated = preview_generators.write[i]->generate(in_item.resource, Vector2(thumbnail_size, thumbnail_size), in_metadata);
		} else {
			generated = preview_generators.write[i]->generate_from_path(in_item.path, Vector2(thumbnail_size, thumbnail_size), in_metadata);
		}
		out_texture = generated;

		if (preview_generators[i]->can_generate_small_preview()) {
			Ref<Texture2D> generated_small;
			Dictionary d;
			if (in_item.resource.is_valid()) {
				generated_small = preview_generators.write[i]->generate(in_item.resource, Vector2(small_thumbnail_size, small_thumbnail_size), d);
			} else {
				generated_small = preview_generators.write[i]->generate_from_path(in_item.path, Vector2(small_thumbnail_size, small_thumbnail_size), d);
			}
			out_small_texture = generated_small;
		}

		if (out_small_texture.is_null() && out_texture.is_valid() && preview_generators[i]->generate_small_preview_automatically()) {
			Ref<Image> small_image = out_texture->get_image()->duplicate();
			Vector2i new_size = Vector2i(1, 1) * small_thumbnail_size;
			const real_t aspect = small_image->get_size().aspect();
			if (aspect > 1.0) {
				new_size.y = MAX(1, new_size.y / aspect);
			} else if (aspect < 1.0) {
				new_size.x = MAX(1, new_size.x * aspect);
			}
			small_image->resize(new_size.x, new_size.y, Image::INTERPOLATE_CUBIC);

			// Make sure the image is always square.
			if (aspect != 1.0) {
				Ref<Image> rect = small_image;
				const Vector2i rect_size = rect->get_size();
				small_image = Image::create_empty(small_thumbnail_size, small_thumbnail_size, false, rect->get_format());
				// Blit the rectangle in the center of the square.
				small_image->blit_rect(rect, Rect2i(Vector2i(), rect_size), (Vector2i(1, 1) * small_thumbnail_size - rect_size) / 2);
			}

			out_small_texture.instantiate();
			out_small_texture->set_image(small_image);
		}

		if (generated.is_valid()) {
			break;
		}
	}

	if (in_item.resource.is_null()) {
		// Cache the preview in case it's a resource on disk.
		if (out_texture.is_valid()) {
			// Wow it generated a preview... save cache.
			bool has_small_texture = out_small_texture.is_valid();
			ResourceSaver::save(out_texture, cache_base + ".png");
			if (has_small_texture) {
				ResourceSaver::save(out_small_texture, cache_base + "_small.png");
			}
			Ref<FileAccess> f = FileAccess::open(cache_base + ".txt", FileAccess::WRITE);
			RETURN_IF_MSG(f.is_null(), "Cannot create file '" + cache_base + ".txt'. Check user write permissions.");

			uint64_t modtime = FileAccess::get_modified_time(in_item.path);
			String import_path = in_item.path + ".import";
			if (FileAccess::exists(import_path)) {
				modtime = MAX(modtime, FileAccess::get_modified_time(import_path));
			}

			_write_preview_cache(f, thumbnail_size, has_small_texture, modtime, FileAccess::get_md5(in_item.path), in_metadata);
		}
	}

	if (is_print_verbose_enabled()) {
		print_line(vformat("Generated '%s' preview in %d usec", in_item.path, OS::get_singleton()->get_ticks_usec() - started_at));
	}
}

const Dictionary EditorResourcePreview::get_preview_metadata(const String &in_path) const {
	RETURN_VALUE_IF(!cache.has(in_path), Dictionary());
	return cache[in_path].preview_metadata;
}

void EditorResourcePreview::_iterate() {
	preview_mutex.lock();

	if (queue.is_empty()) {
		preview_mutex.unlock();
		return;
	}

	QueueItem item = queue.front()->get();
	queue.pop_front();

	if (cache.has(item.path)) {
		Item cached_item = cache[item.path];
		// Already has it because someone loaded it, just let it know it's ready.
		_preview_ready(item.path, cached_item.last_hash, cached_item.preview, cached_item.small_preview, item.callback, cached_item.preview_metadata);
		preview_mutex.unlock();
		return;
	}
	preview_mutex.unlock();

	Ref<ImageTexture> texture;
	Ref<ImageTexture> small_texture;

	int thumbnail_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
	thumbnail_size *= EDSCALE;

	if (item.resource.is_valid()) {
		Dictionary preview_metadata;
		_generate_preview(texture, small_texture, item, String(), preview_metadata);
		_preview_ready(item.path, item.resource->hash_edited_version_for_preview(), texture, small_texture, item.callback, preview_metadata);
		return;
	}

	Dictionary preview_metadata;
	String temp_path = EditorPaths::get_singleton()->get_cache_dir();
	String cache_base = ProjectSettings::get_singleton()->globalize_path(item.path).md5_text();
	cache_base = temp_path.path_join("resthumb-" + cache_base);

	// Does not have it, try to load a cached thumbnail.

	String file = cache_base + ".txt";
	Ref<FileAccess> f = FileAccess::open(file, FileAccess::READ);
	if (f.is_null()) {
		// No cache found, generate.
		_generate_preview(texture, small_texture, item, cache_base, preview_metadata);
	} else {
		uint64_t modtime = FileAccess::get_modified_time(item.path);
		String import_path = item.path + ".import";
		if (FileAccess::exists(import_path)) {
			modtime = MAX(modtime, FileAccess::get_modified_time(import_path));
		}

		int tsize;
		bool has_small_texture;
		uint64_t last_modtime;
		String hash;
		bool outdated;
		_read_preview_cache(f, &tsize, &has_small_texture, &last_modtime, &hash, &preview_metadata, &outdated);

		bool cache_valid = true;

		if (tsize != thumbnail_size) {
			cache_valid = false;
			f.unref();
		} else if (outdated) {
			cache_valid = false;
			f.unref();
		} else if (last_modtime != modtime) {
			String last_md5 = f->get_line();
			String md5 = FileAccess::get_md5(item.path);
			f.unref();

			if (last_md5 != md5) {
				cache_valid = false;
			} else {
				// Update modified time.

				Ref<FileAccess> f2 = FileAccess::open(file, FileAccess::WRITE);
				if (f2.is_null()) {
					// Not returning as this would leave the thread hanging and would require
					// some proper cleanup/disabling of resource preview generation.
					PRINT_ERROR("Cannot create file '" + file + "'. Check user write permissions.");
				} else {
					_write_preview_cache(f2, thumbnail_size, has_small_texture, modtime, md5, preview_metadata);
				}
			}
		} else {
			f.unref();
		}

		if (cache_valid) {
			Ref<Image> img;
			img.instantiate();
			Ref<Image> small_img;
			small_img.instantiate();

			if (img->load(cache_base + ".png") != OK) {
				cache_valid = false;
			} else {
				texture.instantiate();
				texture->set_image(img);

				if (has_small_texture) {
					if (small_img->load(cache_base + "_small.png") != OK) {
						cache_valid = false;
					} else {
						small_texture.instantiate();
						small_texture->set_image(small_img);
					}
				}
			}
		}

		if (!cache_valid) {
			_generate_preview(texture, small_texture, item, cache_base, preview_metadata);
		}
	}
	_preview_ready(item.path, 0, texture, small_texture, item.callback, preview_metadata);
}

void EditorResourcePreview::_write_preview_cache(Ref<FileAccess> in_file, int in_thumbnail_size, bool in_has_small_texture, uint64_t in_modified_time, const String &in_hash, const Dictionary &in_metadata) {
	in_file->store_line(itos(in_thumbnail_size));
	in_file->store_line(itos(in_has_small_texture));
	in_file->store_line(itos(in_modified_time));
	in_file->store_line(in_hash);
	in_file->store_line(VariantUtilityFunctions::var_to_str(in_metadata).replace_char('\n', ' '));
	in_file->store_line(itos(CURRENT_METADATA_VERSION));
}

void EditorResourcePreview::_read_preview_cache(Ref<FileAccess> in_file, int *out_thumbnail_size, bool *out_has_small_texture, uint64_t *out_modified_time, String *out_hash, Dictionary *out_metadata, bool *out_outdated) {
	*out_thumbnail_size = in_file->get_line().to_int();
	*out_has_small_texture = in_file->get_line().to_int();
	*out_modified_time = in_file->get_line().to_int();
	*out_hash = in_file->get_line();
	*out_metadata = VariantUtilityFunctions::str_to_var(in_file->get_line());
	*out_outdated = in_file->get_line().to_int() < CURRENT_METADATA_VERSION;
}

void EditorResourcePreview::_thread() {
	exited.clear();
	while (!exiting.is_set()) {
		preview_sem.wait();
		_iterate();
	}
	exited.set();
}

void EditorResourcePreview::_idle_callback() {
	if (!singleton) {
		// Just in case the shutdown of the editor involves the deletion of the singleton
		// happening while additional idle callbacks can happen.
		return;
	}

	static uint64_t prev_process_frame = 0;
	static uint64_t spent_frame_msec = 0;

	uint64_t current_process_frame = Engine::get_singleton()->get_process_frames();
	if (current_process_frame != prev_process_frame) {
		prev_process_frame = current_process_frame;
		spent_frame_msec = 0;
	}

	// Process preview tasks, trying to leave a little bit of responsiveness worst case.
	while (!singleton->queue.is_empty() && spent_frame_msec < 100) {
		uint64_t start_msec = OS::get_singleton()->get_ticks_msec();
		singleton->_iterate();
		uint64_t end_msec = OS::get_singleton()->get_ticks_msec();
		spent_frame_msec += end_msec - start_msec;
	}
}

void EditorResourcePreview::_update_thumbnail_sizes() {
	if (small_thumbnail_size == -1) {
		// Kind of a workaround to retrieve the default icon size.
		small_thumbnail_size = EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Object"), EditorStringName(EditorIcons))->get_width();
	}
}

EditorResourcePreview::PreviewItem EditorResourcePreview::get_resource_preview_if_available(const String &in_path) {
	PreviewItem item;
	{
		MutexLock lock(preview_mutex);

		HashMap<String, EditorResourcePreview::Item>::Iterator I = cache.find(in_path);
		if (!I) {
			return item;
		}

		EditorResourcePreview::Item &cached_item = I->value;
		item.preview = cached_item.preview;
		item.small_preview = cached_item.small_preview;
	}
	preview_sem.post();
	return item;
}

void EditorResourcePreview::_queue_edited_resource_preview(const Ref<Resource> &in_res, Object *in_receiver, const StringName &in_receiver_func, const Variant &in_userdata) {
	RETURN_IF_NULL(in_receiver);
	queue_edited_resource_preview(in_res, Callable(in_receiver, in_receiver_func).bind(in_userdata));
}

void EditorResourcePreview::queue_edited_resource_preview(const Ref<Resource> &in_res, const Callable &in_callback) {
	RETURN_IF(in_res.is_null());
	_update_thumbnail_sizes();

	{
		MutexLock lock(preview_mutex);

		String path_id = "ID:" + itos(in_res->get_instance_id());
		HashMap<String, EditorResourcePreview::Item>::Iterator I = cache.find(path_id);

		if (I && I->value.last_hash == in_res->hash_edited_version_for_preview()) {
			in_callback.call(path_id, I->value.preview, I->value.small_preview);
			return;
		}

		if (I) {
			cache.remove(I); // Erase if exists, since it will be regen.
		}

		QueueItem item;
		item.resource = in_res;
		item.path = path_id;
		item.callback = in_callback;
		queue.push_back(item);
	}
	preview_sem.post();
}

void EditorResourcePreview::_queue_resource_preview(const String &in_path, Object *in_receiver, const StringName &in_receiver_func, const Variant &in_userdata) {
	RETURN_IF_NULL(in_receiver);
	queue_resource_preview(in_path, Callable(in_receiver, in_receiver_func).bind(in_userdata));
}

void EditorResourcePreview::queue_resource_preview(const String &in_path, const Callable &in_callback) {
	_update_thumbnail_sizes();

	{
		MutexLock lock(preview_mutex);

		const Item *cached_item = cache.getptr(in_path);
		if (cached_item) {
			in_callback.call(in_path, cached_item->preview, cached_item->small_preview);
			return;
		}

		QueueItem item;
		item.path = in_path;
		item.callback = in_callback;
		queue.push_back(item);
	}
	preview_sem.post();
}

void EditorResourcePreview::add_preview_generator(const Ref<EditorResourcePreviewGenerator> &in_generator) {
	preview_generators.push_back(in_generator);
}

void EditorResourcePreview::remove_preview_generator(const Ref<EditorResourcePreviewGenerator> &in_generator) {
	preview_generators.erase(in_generator);
}

EditorResourcePreview *EditorResourcePreview::get_singleton() {
	return singleton;
}

void EditorResourcePreview::register_members() {
	ClassRegistry::bind_method(D_METHOD("queue_resource_preview", "path", "receiver", "receiver_func", "userdata"), &EditorResourcePreview::_queue_resource_preview);
	ClassRegistry::bind_method(D_METHOD("queue_edited_resource_preview", "resource", "receiver", "receiver_func", "userdata"), &EditorResourcePreview::_queue_edited_resource_preview);
	ClassRegistry::bind_method(D_METHOD("add_preview_generator", "generator"), &EditorResourcePreview::add_preview_generator);
	ClassRegistry::bind_method(D_METHOD("remove_preview_generator", "generator"), &EditorResourcePreview::remove_preview_generator);
	ClassRegistry::bind_method(D_METHOD("check_for_invalidation", "path"), &EditorResourcePreview::check_for_invalidation);

	ADD_SIGNAL(MethodInfo("preview_invalidated", PropertyInfo(Variant::STRING, "path")));
}

void EditorResourcePreview::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE: {
			stop();
		} break;
	}
}

void EditorResourcePreview::check_for_invalidation(const String &in_path) {
	bool call_invalidated = false;
	{
		MutexLock lock(preview_mutex);

		if (cache.has(in_path)) {
			uint64_t modified_time = FileAccess::get_modified_time(in_path);
			String import_path = in_path + ".import";
			if (FileAccess::exists(import_path)) {
				modified_time = MAX(modified_time, FileAccess::get_modified_time(import_path));
			}

			if (modified_time != cache[in_path].modified_time) {
				cache.erase(in_path);
				call_invalidated = true;
			}
		}
	}

	if (call_invalidated) { //do outside mutex
		call_deferred(CACHED_NAME("emit_signal"), "preview_invalidated", in_path);
	}
}

void EditorResourcePreview::start() {
	if (DisplaySystem::get_singleton()->get_name() == "headless") {
		return;
	}

	if (is_threaded()) {
		RETURN_IF_MSG(thread.is_started(), "Thread already started.");
		thread.start(_thread_func, this);
	} else {
		Stage *st = Object::cast_to<Stage>(OS::get_singleton()->get_main_loop());
		RETURN_IF_NULL_MSG(st, "Editor's MainLoop is not a Stage. This is a bug.");
		st->add_idle_callback(&_idle_callback);
	}
}

void EditorResourcePreview::stop() {
	if (is_threaded()) {
		if (thread.is_started()) {
			exiting.set();
			preview_sem.post();

			for (int i = 0; i < preview_generators.size(); i++) {
				preview_generators.write[i]->abort();
			}

			while (!exited.is_set()) {
				// Sync pending work.
				OS::get_singleton()->delay_usec(10000);
				RenderingSystem::get_singleton()->sync();
				MessageQueue::get_singleton()->flush();
			}

			thread.wait_to_finish();
		}
	}
}

EditorResourcePreview::EditorResourcePreview() {
	singleton = this;
}

EditorResourcePreview::~EditorResourcePreview() {
	stop();
}
