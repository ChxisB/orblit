/**************************************************************************/
/*  wayland_embedder.cpp                                                  */

#include "wayland_embedder.h"

#ifdef WAYLAND_ENABLED

#ifdef TOOLS_ENABLED

#include <sys/stat.h>

#ifdef __FreeBSD__
#include <dev/evdev/input-event-codes.h>
#else
// Assume Linux.
#include <linux/input-event-codes.h>
#endif

#include "core/os/os.h"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#define WAYLAND_EMBED_ID_MAX 1000

static bool debug_print_enabled = false;

#define DEBUG_LOG_WAYLAND_EMBED(...) \
	if (debug_print_enabled) { \
		fprintf(stderr, "[PROXY] %s\n", vformat(__VA_ARGS__).utf8().ptr()); \
	} else \
		((void)0)

//#define WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
#define DEBUG_LOG_WAYLAND_EMBED_VERBOSE(...) \
	if (1) { \
		fprintf(stderr, "[PROXY] %s\n", vformat(__VA_ARGS__).utf8().ptr()); \
		fflush(stdout); \
	} else \
		((void)0)

#else
#define DEBUG_LOG_WAYLAND_EMBED_VERBOSE(...)
#endif

// Wayland messages are structured with 32-bit words.
#define WL_WORD_SIZE (sizeof(uint32_t))

// Event opcodes. Request opcodes are defined in the generated client headers.
// We could generate server headers but they would clash (without modifications)
// and we use just a few constants anyways.

#define WL_DISPLAY_ERROR 0
#define WL_DISPLAY_DELETE_ID 1

#define WL_REGISTRY_GLOBAL 0
#define WL_REGISTRY_GLOBAL_REMOVE 1

#define WL_CALLBACK_DONE 0

#define WL_KEYBOARD_ENTER 1
#define WL_KEYBOARD_LEAVE 2
#define WL_KEYBOARD_KEY 3
#define WL_KEYBOARD_MODIFIERS 4

#define WL_POINTER_ENTER 0
#define WL_POINTER_LEAVE 1
#define WL_POINTER_BUTTON 3

#define WL_TOUCH_DOWN 0
#define WL_TOUCH_UP 1
#define WL_TOUCH_MOTION 2
#define WL_TOUCH_FRAME 3
#define WL_TOUCH_CANCEL 4
#define WL_TOUCH_SHAPE 5
#define WL_TOUCH_ORIENTATION 6

#define WL_SHM_FORMAT 0

#define WL_DRM_DEVICE 0
#define WL_DRM_FORMAT 1
#define WL_DRM_AUTHENTICATED 2
#define WL_DRM_CAPABILITIES 3

#define XDG_POPUP_CONFIGURE 0
#define XDG_SURFACE_CONFIGURE 0

#define XDG_TOPLEVEL_CONFIGURE 0
#define XDG_TOPLEVEL_CLOSE 1

#define ZWP_TABLET_SEAT_V2_TABLET_ADDED 0
#define ZWP_TABLET_SEAT_V2_TOOL_ADDED 1
#define ZWP_TABLET_SEAT_V2_PAD_ADDED 2

#define ZWP_TABLET_V2_REMOVED 4

#define ZWP_TABLET_TOOL_V2_PROXIMITY_IN 6
#define ZWP_TABLET_TOOL_V2_PROXIMITY_OUT 7
#define ZWP_TABLET_TOOL_V2_DOWN 8

#define ORBLIT_EMBEDDED_CLIENT_DISCONNECTED 0
#define ORBLIT_EMBEDDED_CLIENT_WINDOW_EMBEDDED 1
#define ORBLIT_EMBEDDED_CLIENT_WINDOW_FOCUS_IN 2
#define ORBLIT_EMBEDDED_CLIENT_WINDOW_FOCUS_OUT 3

#define ORBLIT_EMBEDDING_COMPOSITOR_CLIENT 0

size_t WaylandEmbedder::wl_array_word_offset(uint32_t in_size_arg) {
	uint32_t pad = (WL_WORD_SIZE - (in_size_arg % WL_WORD_SIZE)) % WL_WORD_SIZE;
	return (in_size_arg + pad) / WL_WORD_SIZE;
}

const struct wl_interface *WaylandEmbedder::wl_interface_from_string(const char *name, size_t size) {
	for (size_t i = 0; i < (sizeof interfaces / sizeof *interfaces); ++i) {
		if (strncmp(name, interfaces[i]->name, size) == 0) {
			return interfaces[i];
		}
	}

	return nullptr;
}

int WaylandEmbedder::wl_interface_get_destructor_opcode(const struct wl_interface *in_iface, uint32_t version) {
	RETURN_VALUE_IF_NULL(in_iface, -1);

	// FIXME: Figure out how to extract the destructor from the XML files. This
	// value is not currently exposed by wayland-scanner.
	for (int i = 0; i < in_iface->method_count; ++i) {
		const struct wl_message &m = in_iface->methods[i];
		uint32_t destructor_version = String::to_int(m.signature);
		if (destructor_version <= version && (strcmp(m.name, "destroy") == 0 || strcmp(m.name, "release") == 0)) {
			return i;
		}
	}

	return -1;
}

struct WaylandEmbedder::WaylandObject *WaylandEmbedder::get_object(uint32_t in_global_id) {
	if (in_global_id == 0) {
		return nullptr;
	}

	// Server-allocated stuff starts at 0xff000000.
	bool is_server = in_global_id & 0xff000000;
	if (is_server) {
		in_global_id &= ~(0xff000000);
	}

#ifdef DEV_ENABLED
	if (in_global_id >= WAYLAND_EMBED_ID_MAX) {
		// Oh no. Time for debug info!

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
		for (uint32_t id = 1; id < objects.reserved_size(); ++id) {
			WaylandObject &object = objects[id];
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat(" - g0x%x (#%d): %s version %d, data 0x%x", id, id, object.interface->name, object.version, (uintptr_t)object.data));
		}
#endif // WAYLAND_EMBED_VERBOSE_LOGS_ENABLED

		CRASH_ALWAYS_MSG(vformat("Tried to access ID bigger than debug cap (%d > %d).", in_global_id, WAYLAND_EMBED_ID_MAX));
	}
#endif // DEV_ENABLED

	if (is_server) {
		if (server_objects.size() <= in_global_id) {
			return nullptr;
		}

		return &server_objects[in_global_id];
	} else {
		if (objects.reserved_size() <= in_global_id) {
			return nullptr;
		}

		return &objects[in_global_id];
	}
}

Error WaylandEmbedder::delete_object(uint32_t in_global_id) {
	WaylandObject *object = get_object(in_global_id);
	RETURN_VALUE_IF_NULL(object, ERR_DOES_NOT_EXIST);

	if (object->shared) {
		RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("Tried to delete shared object g0x%x.", in_global_id));
	}

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Deleting object %s g0x%x", object->interface ? object->interface->name : "UNKNOWN", in_global_id));

	if (object->data) {
		heap_delete(object->data);
		object->data = nullptr;
	}

	bool is_server = in_global_id & 0xff000000;
	if (is_server) {
		server_objects[in_global_id & ~(0xff000000)] = WaylandObject();
	} else {
		objects.free(in_global_id);
	}

	registry_globals_names.erase(in_global_id);

	return OK;
}

uint32_t WaylandEmbedder::Client::allocate_server_id() {
	uint32_t new_id = INVALID_ID;

	if (free_server_ids.size() > 0) {
		int new_size = free_server_ids.size() - 1;
		new_id = free_server_ids[new_size] | 0xff000000;
		free_server_ids.resize_uninitialized(new_size);
	} else {
		new_id = allocated_server_ids | 0xff000000;

		++allocated_server_ids;
#ifdef DEV_ENABLED
		CRASH_IF_MSG(allocated_server_ids > WAYLAND_EMBED_ID_MAX, "Max server ID reached. This might indicate a leak.");
#endif // DEV_ENABLED
	}

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Allocated server-side id 0x%x.", new_id));

	return new_id;
}

struct WaylandEmbedder::WaylandObject *WaylandEmbedder::Client::get_object(uint32_t in_local_id) {
	if (in_local_id == INVALID_ID) {
		return nullptr;
	}

	if (global_instances.has(in_local_id)) {
		return &global_instances[in_local_id];
	}

	if (fake_objects.has(in_local_id)) {
		return &fake_objects[in_local_id];
	}

	if (!global_ids.has(in_local_id)) {
		return nullptr;
	}

	RETURN_VALUE_IF_NULL(embedder, nullptr);
	return embedder->get_object(get_global_id(in_local_id));
}

Error WaylandEmbedder::Client::bind_global_id(uint32_t in_global_id, uint32_t in_local_id) {
	RETURN_VALUE_IF(local_ids.has(in_global_id), ERR_ALREADY_EXISTS);
	RETURN_VALUE_IF(global_ids.has(in_local_id), ERR_ALREADY_EXISTS);

	GlobalIdInfo gid_info;
	gid_info.id = in_global_id;
	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Pushing g0x%x in the global id history", in_global_id));
	gid_info.history_elem = global_id_history.push_back(in_global_id);
	global_ids[in_local_id] = gid_info;

	local_ids[in_global_id] = in_local_id;

	return OK;
}

Error WaylandEmbedder::Client::delete_object(uint32_t in_local_id) {
	if (fake_objects.has(in_local_id)) {
#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
		WaylandObject *object = &fake_objects[in_local_id];
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Deleting fake object %s l0x%x", object->interface ? object->interface->name : "UNKNOWN", in_local_id));
#endif

		if (!(in_local_id & 0xff000000)) {
			send_wl_display_delete_id(DISPLAY_ID, in_local_id);
		}

		fake_objects.erase(in_local_id);

		// We can skip everything else below, as fake objects don't have a global id.
		return OK;
	}

	RETURN_VALUE_IF(!global_ids.has(in_local_id), ERR_DOES_NOT_EXIST);
	GlobalIdInfo gid_info = global_ids[in_local_id];
	uint32_t global_id = gid_info.id;

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Erasing g0x%x from the global id history", global_id));
	global_id_history.erase(gid_info.history_elem);

	if (global_instances.has(in_local_id)) {
#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
		WaylandObject *object = &global_instances[in_local_id];
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Deleting global instance %s l0x%x", object->interface ? object->interface->name : "UNKNOWN", in_local_id));
#endif

		send_wl_display_delete_id(DISPLAY_ID, in_local_id);

		// We don't want to delete the global object tied to this instance, so we'll only get rid of the local stuff.
		global_instances.erase(in_local_id);
		global_ids.erase(in_local_id);

		if (global_id != INVALID_ID) {
			local_ids.erase(global_id);
		}

		// We're done here.
		return OK;
	}

	if (wl_registry_instances.has(in_local_id)) {
		wl_registry_instances.erase(in_local_id);
	}

	WaylandObject *object = embedder->get_object(global_id);
	RETURN_VALUE_IF_NULL(object, ERR_DOES_NOT_EXIST);

	RETURN_VALUE_IF_MSG(object->shared, ERR_INVALID_PARAMETER, vformat("Tried to delete shared object g0x%x.", global_id));

	global_ids.erase(in_local_id);
	local_ids.erase(global_id);

	if (in_local_id & 0xff000000) {
		free_server_ids.push_back(in_local_id & ~(0xff000000));
	}

	uint32_t *global_name = embedder->registry_globals_names.getptr(global_id);
	if (global_name) {
		{
			RegistryGlobalInfo &info = embedder->registry_globals[*global_name];
			RETURN_VALUE_IF_MSG(info.instance_counter == 0, ERR_BUG, "Instance counter inconsistency.");
			--info.instance_counter;

			if (info.destroyed && info.instance_counter == 0) {
				embedder->registry_globals.erase(*global_name);
			}
		}

		registry_globals_instances[*global_name].erase(in_local_id);
	}

	return embedder->delete_object(global_id);
}

String WaylandEmbedder::stringify_message_body(ProxyDirection in_direction, const struct wl_interface *in_interface, const struct wl_message *in_message, const uint32_t *body, const size_t body_bytes, bool normalized) {
	RETURN_VALUE_IF_NULL(in_interface, "[ERROR]");
	RETURN_VALUE_IF_NULL(in_message, "[ERROR]");

	const struct wl_interface &iface = *in_interface;
	const struct wl_message &msg = *in_message;
	const struct wl_message *message = in_message;

	String out = vformat("%s::%s(", iface.name, msg.name);

	size_t arg_idx = 0;
	size_t buf_idx = 0;
	size_t last_str_buf_idx = -1;
	uint32_t last_str_len = 0;
	for (size_t i = 0; i < strlen(message->signature); ++i) {
		RETURN_VALUE_IF(buf_idx > (body_bytes / WL_WORD_SIZE), out + "[ERROR]");

		char sym = message->signature[i];
		if (sym >= '0' && sym <= '?') {
			// We don't care about version notices and nullability symbols. We can skip
			// those.
			continue;
		}

		switch (sym) {
			case 'i': {
				out += String::num_int64((int64_t)body[buf_idx]);
			} break;

			case 'u': {
				out += String::num_uint64(body[buf_idx]);
			} break;

			case 'f': {
				out += String::num(wl_fixed_to_double(body[buf_idx]));
			} break;

			case 'a': {
				uint32_t array_len = body[buf_idx];

				out += vformat("array[%s]", array_len);

				// We can't obviously go forward by just one byte. Let's skip to the end of
				// the array.
				buf_idx += wl_array_word_offset(array_len);
			} break;

			case 's': {
				uint32_t string_len = body[buf_idx];

				last_str_buf_idx = buf_idx;
				last_str_len = string_len;

				out += '"';
				out += String::utf8((const char *)(body + buf_idx + 1), string_len);
				out += '"';

				// Same as the array.
				buf_idx += wl_array_word_offset(string_len);
			} break;

			case 'n': {
				const wl_interface *new_interface = message->types[arg_idx];

				String new_interface_name = "[ERROR]";

				//uint32_t new_version = in_object->version;

				if (new_interface) {
					new_interface_name = new_interface->name;
				} else if (last_str_len != 0) {
					// When the protocol definition does not define an interface it reports a
					// string and an unsigned integer representing the interface and the
					// version requested.
					new_interface_name = String::utf8((char *)(body + last_str_buf_idx + 1), last_str_len);
					//new_version = body[arg_idx - 1];
				}

				bool is_local = false;

				// See below.
				if (in_direction == ProxyDirection::COMPOSITOR) {
					// From client. If not normalized (raw), is local, else global.
					is_local = !normalized;
				} else if (in_direction == ProxyDirection::CLIENT) {
					// From compositor. If not normalized (raw), is global, else local.
					is_local = normalized;
				}

				if (is_local) {
					out += vformat("new %s l0x%x", new_interface_name, body[buf_idx]);
				} else {
					out += vformat("new %s g0x%x", new_interface_name, body[buf_idx]);
				}
			} break;

			case 'o': {
				bool is_local = false;

				// This is technically an XNOR operation. I'd rather keep it "explicit" for
				// readability sake.
				//
				// In simple words, we're considering the possibility that a message is
				// "raw" from the client (and thus "untranslated"), or ready to be sent
				// as-is. We *could* only invoke this before sending, but doing it earlier
				// will allow us to catch weird behavior earlier, hopefully.
				if (in_direction == ProxyDirection::COMPOSITOR) {
					// From client. If not normalized (raw), is local, else global.
					is_local = !normalized;
				} else if (in_direction == ProxyDirection::CLIENT) {
					// From compositor. If not normalized (raw), is global, else local.
					is_local = normalized;
				}

				if (is_local) {
					out += vformat("l0x%x", body[buf_idx]);
				} else {
					out += vformat("g0x%x", body[buf_idx]);
				}
			} break;

			case 'h': {
				out += "fd";
			} break;
		}

		if (i != (strlen(message->signature) - 1)) {
			out += ",";
		}

		++arg_idx;
		++buf_idx;
	}

	out += ")";

	return out;
}

// Returns INVALID_ID if the creation fails. In that case, the user can assume
// that the client got kicked out.
uint32_t WaylandEmbedder::Client::new_object(uint32_t in_local_id, const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	if (embedder == nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, "No embedder set.");
		RETURN_VALUE_AFTER_ERROR(INVALID_ID);
	}

	if (get_object(in_local_id) != nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, vformat("Tried to create %s l0x%x but it already exists as %s", in_interface->name, in_local_id, get_object(in_local_id)->interface->name));
		RETURN_VALUE_AFTER_ERROR(INVALID_ID);
	}

	uint32_t new_global_id = embedder->new_object(in_interface, in_version_arg, in_data_arg);

	bind_global_id(new_global_id, in_local_id);

	return new_global_id;
}

uint32_t WaylandEmbedder::Client::new_server_object(uint32_t in_global_id, const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	if (embedder == nullptr) {
		socket_error(socket, get_local_id(in_global_id), WL_DISPLAY_ERROR_IMPLEMENTATION, "No embedder set.");
		RETURN_VALUE_AFTER_ERROR(INVALID_ID);
	}

	uint32_t new_local_id = allocate_server_id();

	embedder->new_server_object(in_global_id, in_interface, in_version_arg, in_data_arg);

	bind_global_id(in_global_id, new_local_id);

	return new_local_id;
}

WaylandEmbedder::WaylandObject *WaylandEmbedder::Client::new_fake_object(uint32_t in_local_id, const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	if (embedder == nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, "No embedder set.");
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	if (get_object(in_local_id) != nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, vformat("Object l0x%x already exists", in_local_id));
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	WaylandObject &new_object = fake_objects[in_local_id];
	new_object.interface = in_interface;
	new_object.version = in_version_arg;
	new_object.data = in_data_arg;

	return &new_object;
}

WaylandEmbedder::WaylandObject *WaylandEmbedder::Client::new_global_instance(uint32_t in_local_id, uint32_t in_global_id, const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	if (embedder == nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, "No embedder set.");
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	if (get_object(in_local_id) != nullptr) {
		socket_error(socket, in_local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, vformat("Object l0x%x already exists", in_local_id));
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	WaylandObject &new_object = global_instances[in_local_id];
	new_object.interface = in_interface;
	new_object.version = in_version_arg;
	new_object.data = in_data_arg;

	// FIXME: Track each instance properly. Global instances (the compatibility
	// mechanism) are particular as they're the only case where a global ID might
	// map to multiple local objects. In that case we need to mirror each event
	// which passes a registry object as an argument for each instance.
	GlobalIdInfo gid_info;
	gid_info.id = in_global_id;
	gid_info.history_elem = global_id_history.push_back(in_global_id);
	global_ids[in_local_id] = gid_info;

	// NOTE: Normally, for each client, there's a single local object per global
	// object, but global instances break this expectation. This is technically
	// wrong but should work fine, as we have special logic whenever needed.
	//
	// TODO: it might be nice to enforce that this table is never looked up for
	// global instances or even just log attempts.
	local_ids[in_global_id] = in_local_id;

	return &new_object;
}

Error WaylandEmbedder::Client::handle_wl_drm_bind(uint32_t in_id_arg, WaylandDrmGlobalData *in_state_arg) {
	RETURN_VALUE_IF_NULL(in_state_arg, ERR_INVALID_PARAMETER);

	if (in_state_arg->device.is_empty()) {
		// Not yet initialized.
		return OK;
	}

	send_wl_drm_device(in_id_arg, in_state_arg->device);

	for (uint32_t format : in_state_arg->formats) {
		Error err = send_wl_drm_format(in_id_arg, format);
		RETURN_VALUE_IF(err != OK, err);
	}

	if (in_state_arg->authenticated) {
		Error err = send_wl_drm_authenticated(in_id_arg);
		RETURN_VALUE_IF(err != OK, err);
	}

	Error err = send_wl_drm_capabilities(in_id_arg, in_state_arg->capabilities);
	RETURN_VALUE_IF(err != OK, err);

	return OK;
}

Error WaylandEmbedder::Client::send_wl_display_delete_id(uint32_t wl_display, uint32_t id) {
	return send_wayland_event(socket, wl_display, wl_display_interface, WL_DISPLAY_DELETE_ID, { wl_arg_uint(id) });
}

Error WaylandEmbedder::Client::send_wl_display_error(uint32_t wl_display, uint32_t object_id, uint32_t code, String &message) {
	return send_wayland_event(socket, wl_display, wl_display_interface, WL_DISPLAY_ERROR, { wl_arg_object(object_id), wl_arg_uint(code), wl_arg_string(message) });
}

Error WaylandEmbedder::Client::send_wl_registry_global(uint32_t wl_registry, uint32_t name, const char *interface, uint32_t version) {
	return send_wayland_event(socket, wl_registry, wl_registry_interface, WL_REGISTRY_GLOBAL, { wl_arg_uint(name), wl_arg_string(interface), wl_arg_uint(version) });
}

Error WaylandEmbedder::Client::send_wl_registry_global_remove(uint32_t wl_registry, uint32_t name) {
	return send_wayland_event(socket, wl_registry, wl_registry_interface, WL_REGISTRY_GLOBAL_REMOVE, { wl_arg_uint(name) });
}

Error WaylandEmbedder::Client::send_wl_keyboard_enter(uint32_t wl_keyboard, uint32_t serial, uint32_t surface, struct wl_array *keys) {
	return send_wayland_event(socket, wl_keyboard, wl_keyboard_interface, WL_KEYBOARD_ENTER, { wl_arg_uint(serial), wl_arg_object(surface), wl_arg_array(keys) });
}

Error WaylandEmbedder::Client::send_wl_keyboard_leave(uint32_t wl_keyboard, uint32_t serial, uint32_t surface) {
	return send_wayland_event(socket, wl_keyboard, wl_keyboard_interface, WL_KEYBOARD_LEAVE, { wl_arg_uint(serial), wl_arg_object(surface) });
}

// FIXME: If I format this "properly" (not that this matters as it's gonna be
// autogenerated), clang-format blasts this initializer list into space with a
// ton of indents. Just add a comma on the last element, you'll see.
Error WaylandEmbedder::Client::send_wl_keyboard_modifiers(uint32_t wl_keyboard, uint32_t serial, uint32_t mods_depressed, uint32_t mods_latched, uint32_t mods_locked, uint32_t group) {
	return send_wayland_event(socket, wl_keyboard, wl_keyboard_interface, WL_KEYBOARD_MODIFIERS, { wl_arg_uint(serial), wl_arg_uint(mods_depressed), wl_arg_uint(mods_latched), wl_arg_uint(mods_locked), wl_arg_uint(group) });
}

Error WaylandEmbedder::Client::send_wl_shm_format(uint32_t wl_shm, uint32_t format) {
	return send_wayland_event(socket, wl_shm, wl_shm_interface, WL_SHM_FORMAT, { wl_arg_uint(format) });
}

Error WaylandEmbedder::Client::send_zwp_tablet_seat_v2_tablet_added(uint32_t zwp_tablet_seat_v2, uint32_t id) {
	return send_wayland_event(socket, zwp_tablet_seat_v2, zwp_tablet_seat_v2_interface, ZWP_TABLET_SEAT_V2_TABLET_ADDED, { wl_arg_new_id(id) });
}

Error WaylandEmbedder::Client::send_zwp_tablet_seat_v2_tool_added(uint32_t zwp_tablet_seat_v2, uint32_t id) {
	return send_wayland_event(socket, zwp_tablet_seat_v2, zwp_tablet_seat_v2_interface, ZWP_TABLET_SEAT_V2_TOOL_ADDED, { wl_arg_new_id(id) });
}

Error WaylandEmbedder::Client::send_zwp_tablet_tool_v2_proximity_in(uint32_t zwp_tablet_tool_v2, uint32_t serial, uint32_t tablet, uint32_t surface) {
	return send_wayland_event(socket, zwp_tablet_tool_v2, zwp_tablet_tool_v2_interface, ZWP_TABLET_TOOL_V2_PROXIMITY_IN, { wl_arg_uint(serial), wl_arg_object(tablet), wl_arg_object(surface) });
}

Error WaylandEmbedder::Client::send_xdg_surface_configure(uint32_t xdg_surface, uint32_t serial) {
	return send_wayland_event(socket, xdg_surface, xdg_surface_interface, XDG_SURFACE_CONFIGURE, { wl_arg_uint(serial) });
}

Error WaylandEmbedder::Client::send_xdg_toplevel_configure(uint32_t xdg_toplevel, uint32_t width, uint32_t height, struct wl_array *states) {
	return send_wayland_event(socket, xdg_toplevel, xdg_toplevel_interface, XDG_TOPLEVEL_CONFIGURE, { { wl_arg_uint(width), wl_arg_uint(height), wl_arg_array(states) } });
}

Error WaylandEmbedder::Client::send_xdg_toplevel_close(uint32_t xdg_toplevel) {
	return send_wayland_event(socket, xdg_toplevel, xdg_toplevel_interface, XDG_TOPLEVEL_CLOSE, {});
}

Error WaylandEmbedder::Client::send_xdg_popup_configure(uint32_t xdg_popup, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	return send_wayland_event(socket, xdg_popup, xdg_popup_interface, XDG_POPUP_CONFIGURE, { wl_arg_uint(x), wl_arg_uint(y), wl_arg_uint(width), wl_arg_uint(height) });
}

Error WaylandEmbedder::Client::send_wl_drm_device(uint32_t wl_drm, String &device) {
	return send_wayland_event(socket, wl_drm, wl_drm_interface, WL_DRM_DEVICE, { wl_arg_string(device) });
}

Error WaylandEmbedder::Client::send_wl_drm_format(uint32_t wl_drm, uint32_t format) {
	return send_wayland_event(socket, wl_drm, wl_drm_interface, WL_DRM_FORMAT, { wl_arg_uint(format) });
}

Error WaylandEmbedder::Client::send_wl_drm_authenticated(uint32_t wl_drm) {
	return send_wayland_event(socket, wl_drm, wl_drm_interface, WL_DRM_AUTHENTICATED, {});
}

Error WaylandEmbedder::Client::send_wl_drm_capabilities(uint32_t wl_drm, uint32_t capabilities) {
	return send_wayland_event(socket, wl_drm, wl_drm_interface, WL_DRM_CAPABILITIES, { wl_arg_uint(capabilities) });
}

// NOTE: Had to add `p_` prefix to `pid` due to shadowing issues. We'll likely
// have to generate static *functions* that accept a LocalObjectHandle instead
// of doing a Client *method*.
Error WaylandEmbedder::Client::send_orblit_embedding_compositor_client(uint32_t orblit_embedding_compositor, uint32_t client, uint32_t in_pid) {
	return send_wayland_event(socket, orblit_embedding_compositor, orblit_embedding_compositor_interface, ORBLIT_EMBEDDING_COMPOSITOR_CLIENT, { wl_arg_uint(client), wl_arg_uint(in_pid) });
}

Error WaylandEmbedder::Client::send_orblit_embedded_client_disconnected(uint32_t orblit_embedded_client) {
	return send_wayland_event(socket, orblit_embedded_client, orblit_embedded_client_interface, ORBLIT_EMBEDDED_CLIENT_DISCONNECTED, {});
}

Error WaylandEmbedder::Client::send_orblit_embedded_client_window_embedded(uint32_t orblit_embedded_client) {
	return send_wayland_event(socket, orblit_embedded_client, orblit_embedded_client_interface, ORBLIT_EMBEDDED_CLIENT_WINDOW_EMBEDDED, {});
}

Error WaylandEmbedder::Client::send_orblit_embedded_client_window_focus_in(uint32_t orblit_embedded_client) {
	return send_wayland_event(socket, orblit_embedded_client, orblit_embedded_client_interface, ORBLIT_EMBEDDED_CLIENT_WINDOW_FOCUS_IN, {});
}

Error WaylandEmbedder::Client::send_orblit_embedded_client_window_focus_out(uint32_t orblit_embedded_client) {
	return send_wayland_event(socket, orblit_embedded_client, orblit_embedded_client_interface, ORBLIT_EMBEDDED_CLIENT_WINDOW_FOCUS_OUT, {});
}

void WaylandEmbedder::cleanup_socket(int in_socket) {
	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Cleaning up socket %d.", in_socket));

	close(in_socket);

	for (size_t i = 0; i < pollfds.size(); ++i) {
		if (pollfds[i].fd == in_socket) {
			pollfds.remove_at_unordered(i);
			break;
		}
	}

	RETURN_IF(!clients.has(in_socket));

	Client &client = clients[in_socket];

	for (KeyValue<uint32_t, WaylandObject> &pair : client.fake_objects) {
		WaylandObject &object = pair.value;

		if (object.interface == &xdg_toplevel_interface) {
			XdgToplevelData *data = (XdgToplevelData *)object.data;
			CRASH_IF(data == nullptr);

			if (data->wl_subsurface_id != INVALID_ID) {
				// `xdg_toplevel`s are mapped to subsurfaces.
				send_wl_subsurface_destroy(data->wl_subsurface_id);
			}

			if (!data->xdg_surface_handle.get()) {
				continue;
			}

			XdgSurfaceData *xdg_surf_data = (XdgSurfaceData *)data->xdg_surface_handle.get()->data;
			if (xdg_surf_data == nullptr) {
				continue;
			}

			if (!data->parent_handle.get()) {
				continue;
			}

			XdgToplevelData *parent_data = (XdgToplevelData *)data->parent_handle.get()->data;
			if (parent_data == nullptr) {
				continue;
			}

			if (!parent_data->xdg_surface_handle.get()) {
				continue;
			}

			XdgSurfaceData *parent_xdg_surf_data = (XdgSurfaceData *)parent_data->xdg_surface_handle.get()->data;
			if (parent_xdg_surf_data == nullptr) {
				continue;
			}

			for (uint32_t wl_seat_name : wl_seat_names) {
				WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)registry_globals[wl_seat_name].data;
				if (global_seat_data == nullptr) {
					continue;
				}

				if (global_seat_data->focused_surface_id == xdg_surf_data->wl_surface_id) {
					seat_name_leave_surface(wl_seat_name, xdg_surf_data->wl_surface_id);
					seat_name_enter_surface(wl_seat_name, parent_xdg_surf_data->wl_surface_id);
				}
			}
		}
	}

	for (List<uint32_t>::Element *E = client.global_id_history.back(); E;) {
		uint32_t global_id = E->get();
		E = E->prev();

		WaylandObject *object = get_object(global_id);
		if (object == nullptr) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Skipping deletability check of object g0x%x as it's null.", global_id));
			continue;
		}

		if (object->interface == nullptr) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Skipping deletability check of object g0x%x as it's invalid.", global_id));
			continue;
		}

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Checking deletability of %s#g0x%x version %s", object->interface->name, global_id, object->version));

		if (object->shared) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Shared, skipping.");
			continue;
		}

		if (object->interface == &wl_callback_interface) {
			// Those things self-destruct.
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("wl_callback self destructs.");
			continue;
		}

		if (object->destroyed) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Already destroyed, skipping.");
			continue;
		}

		int destructor = wl_interface_get_destructor_opcode(object->interface, object->version);
		if (destructor >= 0) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Destroying %s#g0x%x", object->interface->name, global_id));

			if (object->interface == &wl_surface_interface) {
				for (uint32_t wl_seat_name : wl_seat_names) {
					WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)registry_globals[wl_seat_name].data;
					if (global_seat_data) {
						if (global_seat_data->pointed_surface_id == global_id) {
							global_seat_data->pointed_surface_id = INVALID_ID;
						}

						if (global_seat_data->focused_surface_id == global_id) {
							global_seat_data->focused_surface_id = INVALID_ID;
						}
					}
				}
			}

			send_wayland_method(compositor_socket, global_id, *object->interface, destructor, {});
			object->destroyed = true;

			if (global_id & 0xff000000) {
				delete_object(global_id);
				object = nullptr;
			}
		}

		if (object && !object->destroyed) {
			PRINT_ERROR(vformat("Unreferenced object %s g0x%x (leak!)", object->interface->name, global_id));
		}
	}

	uint32_t eclient_id = client.embedded_client_id;

	clients.erase(client.socket);

	WaylandObject *eclient = main_client->get_object(eclient_id);

	if (eclient) {
		EmbeddedClientData *eclient_data = (EmbeddedClientData *)eclient->data;
		RETURN_IF_NULL(eclient_data);

		if (!eclient_data->disconnected) {
			main_client->send_orblit_embedded_client_disconnected(eclient_id);
		}

		eclient_data->disconnected = true;
	}
}

void WaylandEmbedder::socket_error(int in_socket, uint32_t in_object_id, uint32_t in_code_arg, const String &in_message) {
	const char *err_name = "unknown";
	switch (in_code_arg) {
		case WL_DISPLAY_ERROR_INVALID_OBJECT: {
			err_name = "invalid_object";
		} break;

		case WL_DISPLAY_ERROR_INVALID_METHOD: {
			err_name = "invalid_method";
		} break;

		case WL_DISPLAY_ERROR_NO_MEMORY: {
			err_name = "no_memory";
		} break;

		case WL_DISPLAY_ERROR_IMPLEMENTATION: {
			err_name = "implementation";
		} break;
	}

	PRINT_ERROR(vformat("Socket %d %s error: %s", in_socket, err_name, in_message));

	LocalVector<union wl_argument> args;
	args.push_back(wl_arg_object(in_object_id));
	args.push_back(wl_arg_uint(in_code_arg));
	args.push_back(wl_arg_string(vformat("[Orblit Embedder] %s", in_message).utf8().get_data()));

	send_wayland_event(in_socket, DISPLAY_ID, wl_display_interface, WL_DISPLAY_ERROR, args);

	// So, here's the deal: from some extensive research I did, there are
	// absolutely zero safeguards for ensuring that the error message ends to the
	// client. It's absolutely tiny and takes _nothing_ to get there (less than
	// 4µs with a debug build on my machine), but still enough to get truncated in
	// the distance between `send_wayland_event` and `close`.
	//
	// Because of this we're going to give the client some slack: we're going to
	// wait for its socket to close (or whatever) or 1s, whichever happens first.
	//
	// Hopefully it's good enough for <1000 bytes :P
	struct pollfd pollfd = {};
	pollfd.fd = in_socket;

	int ret = poll(&pollfd, 1, 1'000);
	if (ret == 0) {
		PRINT_ERROR("Client timeout while disconnecting.");
	}
	if (ret < 0) {
		PRINT_ERROR(vformat("Client error while disconnecting: %s", strerror(errno)));
	}

	close(in_socket);
}

void WaylandEmbedder::poll_sockets() {
	if (poll(pollfds.ptr(), pollfds.size(), -1) == -1) {
		CRASH_ALWAYS_MSG(vformat("poll() failed, errno %d.", errno));
	}

	// First handle everything but the listening socket (which is always the first
	// element), so that we can cleanup closed sockets before accidentally reusing
	// them (and breaking everything).
	for (size_t i = 1; i < pollfds.size(); ++i) {
		handle_fd(pollfds[i].fd, pollfds[i].revents);
	}

	handle_fd(pollfds[0].fd, pollfds[0].revents);
}

Error WaylandEmbedder::send_raw_message(int in_socket, std::initializer_list<struct iovec> in_vecs, const LocalVector<int> &in_fds_arg) {
	struct msghdr msg = {};
	msg.msg_iov = (struct iovec *)in_vecs.begin();
	msg.msg_iovlen = in_vecs.size();

	if (!in_fds_arg.is_empty()) {
		size_t data_size = in_fds_arg.size() * sizeof(int);

		msg.msg_control = Memory::alloc_aligned_static(CMSG_SPACE(data_size), CMSG_ALIGN(1));
		msg.msg_controllen = CMSG_SPACE(data_size);

		struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
		cmsg->cmsg_level = SOL_SOCKET;
		cmsg->cmsg_type = SCM_RIGHTS;
		cmsg->cmsg_len = CMSG_LEN(data_size);

		// NOTE: According to the linux man page cmsg(5), we shall not access the
		// pointer returned CMSG_DATA directly, due to alignment concerns. We should
		// copy data from a suitably aligned object instead.
		memcpy(CMSG_DATA(cmsg), in_fds_arg.ptr(), data_size);
	}

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
	printf("[PROXY] Sending: ");

	for (const struct iovec &vec : in_vecs) {
		for (size_t i = 0; i < vec.iov_len; ++i) {
			printf("%.2x", ((const uint8_t *)vec.iov_base)[i]);
		}
	}
	printf("\n");
#endif

	sendmsg(in_socket, &msg, MSG_NOSIGNAL);

	if (msg.msg_control) {
		Memory::free_aligned_static(msg.msg_control);
	}

	return OK;
}

Error WaylandEmbedder::send_raw_wayland_message(int in_socket, uint32_t in_id_arg, uint32_t in_opcode, const uint32_t *in_args, const size_t in_args_words, bool in_log) {
	RETURN_VALUE_IF(in_socket < 0, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_id_arg == INVALID_ID, ERR_INVALID_PARAMETER);

	uint32_t args_size = in_args_words * sizeof *in_args;

	// Header is always 8 bytes long.
	uint32_t total_size = 8 + (args_size);

	uint32_t header[2] = { in_id_arg, (total_size << 16) + in_opcode };

	struct iovec vecs[2] = {
		{ header, 8 },
		// According to the sendmsg manual, these buffers should never be written to,
		// so this cast should be safe.
		{ (void *)in_args, args_size },
	};

	struct msghdr msg = {};
	msg.msg_iov = vecs;
	msg.msg_iovlen = std_size(vecs);

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
	if (in_log) {
		printf("[PROXY] Sending: ");

		for (struct iovec &vec : vecs) {
			for (size_t i = 0; i < vec.iov_len; ++i) {
				printf("%.2x", ((const uint8_t *)vec.iov_base)[i]);
			}
		}
		printf("\n");
	}
#endif

	if (sendmsg(in_socket, &msg, MSG_NOSIGNAL) < 0) {
		return FAILED;
	}

	return OK;
}

Error WaylandEmbedder::send_wayland_message(ProxyDirection in_direction, int in_socket, uint32_t in_id_arg, const struct wl_interface &in_interface, uint32_t in_opcode, const LocalVector<union wl_argument> &in_args) {
	RETURN_VALUE_IF(in_direction == ProxyDirection::CLIENT && in_opcode >= (uint32_t)in_interface.event_count, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_direction == ProxyDirection::COMPOSITOR && in_opcode >= (uint32_t)in_interface.method_count, ERR_INVALID_PARAMETER);

	const struct wl_message &msg = in_direction == ProxyDirection::CLIENT ? in_interface.events[in_opcode] : in_interface.methods[in_opcode];

	LocalVector<uint32_t> arg_buf;

	size_t arg_idx = 0;
	for (size_t sig_idx = 0; sig_idx < strlen(msg.signature); ++sig_idx) {
		char sym = msg.signature[sig_idx];
		if (sym >= '0' && sym <= '?') {
			// We don't care about version notices and nullability symbols. We can skip
			// those.
			continue;
		}

		if (arg_idx >= in_args.size()) {
			String err_msg = vformat("Not enough arguments for r0x%d %s.%s(%s). Only got %d.", in_id_arg, in_interface.name, msg.name, msg.signature, in_args.size());
			RETURN_VALUE_IF_MSG(arg_idx >= in_args.size(), ERR_INVALID_PARAMETER, err_msg);
		}

		const union wl_argument &arg = in_args[arg_idx];

		switch (sym) {
			case 'i': {
				arg_buf.push_back((uint32_t)arg.i);
			} break;

			case 'u': {
				arg_buf.push_back(arg.u);
			} break;

			case 'f': {
				arg_buf.push_back((uint32_t)arg.f);
			} break;

			case 'o': {
				// We're encoding object arguments as uints because I don't think we can
				// reuse the whole opaque struct thing.
				arg_buf.push_back(arg.u);
			} break;

			case 'n': {
				arg_buf.push_back(arg.n);
			} break;

			case 's': {
				const char *str = in_args[arg_idx].s;
				// Wayland requires the string length to include the null terminator.
				uint32_t str_len = strlen(str) + 1;

				arg_buf.push_back(str_len);

				size_t data_begin_idx = arg_buf.size();

				uint32_t str_words = wl_array_word_offset(str_len);

				arg_buf.resize(arg_buf.size() + str_words);
				strcpy((char *)(arg_buf.ptr() + data_begin_idx), str);
			} break;

			case 'a': {
				const wl_array *arr = in_args[arg_idx].a;

				arg_buf.push_back(arr->size);

				size_t data_begin_idx = arg_buf.size();

				uint32_t words = wl_array_word_offset(arr->size);

				arg_buf.resize(arg_buf.size() + words);
				memcpy(arg_buf.ptr() + data_begin_idx, arr->data, arr->size);
			} break;

				// FDs (h) are encoded out-of-band.
		}

		++arg_idx;
	}

	DEBUG_LOG_WAYLAND_EMBED(vformat("Embedder -> #%s %s", in_socket, stringify_message_body(in_direction, &in_interface, &msg, arg_buf.ptr(), arg_buf.size() * WL_WORD_SIZE, true)));

	send_raw_wayland_message(in_socket, in_id_arg, in_opcode, arg_buf.ptr(), arg_buf.size(), false);

	return OK;
}

uint32_t WaylandEmbedder::new_object(const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	uint32_t new_global_id = allocate_global_id();

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("New object g0x%x %s", new_global_id, in_interface->name));

	WaylandObject *new_object = get_object(new_global_id);
	new_object->interface = in_interface;
	new_object->version = in_version_arg;
	new_object->data = in_data_arg;

	return new_global_id;
}

WaylandEmbedder::WaylandObject *WaylandEmbedder::new_server_object(uint32_t in_global_id, const struct wl_interface *in_interface, int in_version_arg, WaylandObjectData *in_data_arg) {
	// The max ID will never increment more than one at a time, due to the
	// packed nature of IDs. libwayland already does similar assertions so it
	// just makes sense to double-check to avoid messing memory up or
	// allocating a huge buffer for nothing.
	uint32_t stripped_id = in_global_id & ~(0xff000000);

	RETURN_VALUE_IF_MSG(stripped_id > server_objects.size(), nullptr, "Invalid new server id requested.");
	RETURN_VALUE_IF_MSG(get_object(in_global_id) && get_object(in_global_id)->interface, nullptr, vformat("Tried to create %s g0x%x but it already exists as %s.", in_interface->name, in_global_id, get_object(in_global_id)->interface->name));

	if (stripped_id == server_objects.size()) {
		server_objects.resize(server_objects.size() + 1);
	}

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("New server object %s g0x%x", in_interface->name, in_global_id));

	WaylandObject *new_object = get_object(in_global_id);
	new_object->interface = in_interface;
	new_object->version = in_version_arg;
	new_object->data = in_data_arg;

	return new_object;
}

void WaylandEmbedder::sync() {
	CRASH_IF_MSG(sync_callback_id, "Sync already in progress.");

	sync_callback_id = allocate_global_id();
	get_object(sync_callback_id)->interface = &wl_callback_interface;
	get_object(sync_callback_id)->version = 1;
	send_wayland_method(compositor_socket, DISPLAY_ID, wl_display_interface, WL_DISPLAY_SYNC, { wl_arg_object(sync_callback_id) });

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Synchronizing");

	while (true) {
		poll_sockets();

		if (!sync_callback_id) {
			// Obj got deleted - sync is done.
			return;
		}
	}
}

// Returns the gid for the newly bound object, or an existing shared object if
// necessary.
uint32_t WaylandEmbedder::wl_registry_bind(uint32_t in_registry_id, uint32_t in_name_arg, int in_version_arg) {
	RegistryGlobalInfo &info = registry_globals[in_name_arg];

	uint32_t id = INVALID_ID;

	if (wl_interface_get_destructor_opcode(info.interface, in_version_arg) < 0) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Binding instanced global %s %d", info.interface->name, in_version_arg));

		// Reusable object.
		if (info.reusable_objects.has(in_version_arg) && info.reusable_objects[in_version_arg] != INVALID_ID) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Already bound.");
			return info.reusable_objects[in_version_arg];
		}

		id = new_object(info.interface, in_version_arg);
		RETURN_VALUE_IF(id == INVALID_ID, INVALID_ID);

		info.reusable_objects[in_version_arg] = id;
		get_object(id)->shared = true;
	} else {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Binding global %s as g0x%x version %d", info.interface->name, id, in_version_arg));
		id = new_object(info.interface, in_version_arg);
	}

	RETURN_VALUE_IF(id == INVALID_ID, INVALID_ID);

	registry_globals_names[id] = in_name_arg;

	LocalVector<union wl_argument> args;
	args.push_back(wl_arg_uint(info.compositor_name));
	args.push_back(wl_arg_string(info.interface->name));
	args.push_back(wl_arg_int(in_version_arg));
	args.push_back(wl_arg_new_id(id));

	Error err = send_wayland_method(compositor_socket, in_registry_id, wl_registry_interface, WL_REGISTRY_BIND, args);
	RETURN_VALUE_IF_MSG(err != OK, INVALID_ID, "Error while sending bind request.");

	return id;
}

void WaylandEmbedder::seat_name_enter_surface(uint32_t in_seat_name, uint32_t in_wl_surface_id) {
	WaylandSurfaceData *surf_data = (WaylandSurfaceData *)get_object(in_wl_surface_id)->data;
	CRASH_IF(surf_data == nullptr);

	Client *client = surf_data->client;
	CRASH_IF(client == nullptr);

	if (!client->local_ids.has(in_wl_surface_id)) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Called seat_name_enter_surface with an unknown surface");
		return;
	}

	uint32_t local_surface_id = client->get_local_id(in_wl_surface_id);

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("KB: Entering surface g0x%x", in_wl_surface_id));

	WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)registry_globals[in_seat_name].data;
	RETURN_IF_NULL(global_seat_data);

	for (uint32_t local_seat_id : client->registry_globals_instances[in_seat_name]) {
		WaylandSeatInstanceData *seat_data = (WaylandSeatInstanceData *)client->get_object(local_seat_id)->data;
		CRASH_IF(seat_data == nullptr);

		uint32_t local_keyboard_id = client->get_local_id(seat_data->wl_keyboard_id);

		if (local_keyboard_id != INVALID_ID) {
			// TODO: track keys. Not super important at the time of writing, since we
			// don't use that in the engine, although we should.
			// TODO: Accept nullptr for empty array.
			struct wl_array keys;
			wl_array_init(&keys);
			client->send_wl_keyboard_enter(local_keyboard_id, serial_counter++, local_surface_id, &keys);
			wl_array_release(&keys);

			// wl_keyboard::modifiers
			client->send_wl_keyboard_modifiers(local_keyboard_id, serial_counter++, global_seat_data->mods_depressed, global_seat_data->mods_latched, global_seat_data->mods_locked, global_seat_data->group);
		}
	}

	if (client->socket != main_client->socket) {
		main_client->send_orblit_embedded_client_window_focus_in(client->embedded_client_id);
	}
}

void WaylandEmbedder::seat_name_leave_surface(uint32_t in_seat_name, uint32_t in_wl_surface_id) {
	WaylandSurfaceData *surf_data = (WaylandSurfaceData *)get_object(in_wl_surface_id)->data;
	CRASH_IF(surf_data == nullptr);

	Client *client = surf_data->client;
	CRASH_IF(client == nullptr);

	if (!client->local_ids.has(in_wl_surface_id)) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Called seat_name_leave_surface with an unknown surface!");
		return;
	}

	uint32_t local_surface_id = client->get_local_id(in_wl_surface_id);

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("KB: Leaving surface g0x%x", in_wl_surface_id));

	for (uint32_t local_seat_id : client->registry_globals_instances[in_seat_name]) {
		WaylandSeatInstanceData *seat_data = (WaylandSeatInstanceData *)client->get_object(local_seat_id)->data;
		CRASH_IF(seat_data == nullptr);

		uint32_t local_keyboard_id = client->get_local_id(seat_data->wl_keyboard_id);

		if (local_keyboard_id != INVALID_ID) {
			client->send_wl_keyboard_leave(local_keyboard_id, serial_counter++, local_surface_id);
		}
	}

	if (client != main_client) {
		main_client->send_orblit_embedded_client_window_focus_out(client->embedded_client_id);
	}
}

int WaylandEmbedder::allocate_global_id() {
	uint32_t id = INVALID_ID;
	objects.request(id);
	objects[id] = WaylandObject();

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Allocated new global id g0x%x", id));

#ifdef DEV_ENABLED
	if (id > WAYLAND_EMBED_ID_MAX) {
		// Oh no. Time for debug info!

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
		for (uint32_t i = 1; i < objects.reserved_size(); ++i) {
			WaylandObject &object = objects[id];
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat(" - g0x%x (#%d): %s version %d, data 0x%x", i, i, object.interface->name, object.version, (uintptr_t)object.data));
		}
#endif // WAYLAND_EMBED_VERBOSE_LOGS_ENABLED

		CRASH_ALWAYS_MSG("Max ID reached. This might indicate a leak.");
	}
#endif // DEV_ENABLED

	return id;
}

bool WaylandEmbedder::global_surface_is_window(uint32_t in_wl_surface_id) {
	WaylandObject *surface_object = get_object(in_wl_surface_id);
	RETURN_VALUE_IF_NULL(surface_object, false);
	if (surface_object->interface != &wl_surface_interface || surface_object->data == nullptr) {
		return false;
	}

	WaylandSurfaceData *surface_data = (WaylandSurfaceData *)surface_object->data;
	if (!surface_data->role_object_handle.get()) {
		return false;
	}

	WaylandObject *role_object = surface_data->role_object_handle.get();

	return (role_object && role_object->interface == &xdg_toplevel_interface);
}

bool WaylandEmbedder::handle_generic_msg(Client *client, const WaylandObject *in_object, const struct wl_message *message, const struct msg_info *info, uint32_t *buf, uint32_t instance_id) {
	// We allow client-less events.
	CRASH_IF(client == nullptr && info->direction == ProxyDirection::COMPOSITOR);

	RETURN_VALUE_IF_NULL(in_object, false);

	bool valid = true;

	// Let's strip the header.
	uint32_t *body = buf + 2;

	size_t arg_idx = 0;
	size_t buf_idx = 0;
	size_t last_str_buf_idx = -1;
	uint32_t last_str_len = 0;
	for (size_t i = 0; i < strlen(message->signature); ++i) {
		RETURN_VALUE_IF(buf_idx > (info->size / sizeof *body), false);

		char sym = message->signature[i];
		if (sym >= '0' && sym <= '?') {
			// We don't care about version notices and nullability symbols. We can skip
			// those.
			continue;
		}

		switch (sym) {
			case 'a': {
				uint32_t array_len = body[buf_idx];

				// We can't obviously go forward by just one byte. Let's skip to the end of
				// the array.
				buf_idx += wl_array_word_offset(array_len);
			} break;

			case 's': {
				uint32_t string_len = body[buf_idx];

				last_str_buf_idx = buf_idx;
				last_str_len = string_len;

				// Same as the array.
				buf_idx += wl_array_word_offset(string_len);
			} break;

			case 'n': {
				uint32_t arg = body[buf_idx];

				const struct wl_interface *new_interface = message->types[arg_idx];
				uint32_t new_version = in_object->version;

				if (!new_interface && last_str_len != 0) {
					// When the protocol definition does not define an interface it reports a
					// string and an unsigned integer representing the interface and the
					// version requested.
					new_interface = wl_interface_from_string((char *)(body + last_str_buf_idx + 1), last_str_len);
					new_version = body[arg_idx - 1];
				}

				if (new_interface == nullptr) {
#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
					if (last_str_len > 0) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Unknown interface %s, marking packet as invalid.", (char *)(body + last_str_buf_idx + 1)));
					} else {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Unknown interface, marking packet as invalid.");
					}
#endif
					valid = false;
					break;
				}

				if (info->direction == ProxyDirection::COMPOSITOR) {
					// FIXME: Create objects only if the packet is valid.
					uint32_t new_local_id = arg;
					body[buf_idx] = client->new_object(new_local_id, new_interface, new_version);

					if (body[buf_idx] == INVALID_ID) {
						valid = false;
						break;
					}

				} else if (info->direction == ProxyDirection::CLIENT) {
					uint32_t new_global_id = arg;

					if (client) {
						body[buf_idx] = client->new_server_object(new_global_id, new_interface, new_version);
					} else {
						new_server_object(new_global_id, new_interface, new_version);
					}

					if (body[buf_idx] == INVALID_ID) {
						valid = false;
						break;
					}
				}
			} break;

			case 'o': {
				if (!client) {
					break;
				}

				uint32_t obj_id = body[buf_idx];
				if (obj_id == 0) {
					// Object arguments can be nil.
					break;
				}

				if (info->direction == ProxyDirection::CLIENT) {
					if (!client->local_ids.has(obj_id)) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Object argument g0x%x not found, marking packet as invalid.", obj_id));
						valid = false;
						break;
					}
					body[buf_idx] = instance_id != INVALID_ID ? instance_id : client->get_local_id(obj_id);
				} else if (info->direction == ProxyDirection::COMPOSITOR) {
					if (!client->global_ids.has(obj_id)) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Object argument l0x%x not found, marking packet as invalid.", obj_id));
						valid = false;
						break;
					}
					body[buf_idx] = client->get_global_id(obj_id);
				}
			} break;
		}

		++arg_idx;
		++buf_idx;
	}

	return valid;
}

WaylandEmbedder::MessageStatus WaylandEmbedder::handle_request(LocalObjectHandle in_object, uint32_t in_opcode, const uint32_t *msg_data, size_t msg_len) {
	RETURN_VALUE_IF(!in_object.is_valid(), MessageStatus::HANDLED);

	WaylandObject *object = in_object.get();
	Client *client = in_object.get_client();

	RETURN_VALUE_IF_NULL(object, MessageStatus::HANDLED);

	// NOTE: Global ID may be null.
	uint32_t global_id = in_object.get_global_id();
	uint32_t local_id = in_object.get_local_id();

	RETURN_VALUE_IF_NULL(object->interface, MessageStatus::ERROR);
	const struct wl_interface *interface = object->interface;

	RETURN_VALUE_IF((int)in_opcode >= interface->method_count, MessageStatus::ERROR);
	const struct wl_message message = interface->methods[in_opcode];

	const uint32_t *body = msg_data + 2;
	size_t body_len = msg_len - (WL_WORD_SIZE * 2);

	DEBUG_LOG_WAYLAND_EMBED(vformat("Client #%d -> %s l0x%x g0x%x", client->socket, stringify_message_body(ProxyDirection::COMPOSITOR, interface, &message, body, body_len), local_id, global_id));

	if (registry_globals_names.has(global_id)) {
		int global_name = registry_globals_names[global_id];
		RETURN_VALUE_IF(!registry_globals.has(global_name), MessageStatus::ERROR);
		RegistryGlobalInfo &global_info = registry_globals[global_name];

		if (global_info.destroyed) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Skipping request for destroyed global object");
			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &wl_display_interface && in_opcode == WL_DISPLAY_GET_REGISTRY) {
		// The gist of this is that the registry is a global and the compositor can
		// quite simply take for granted that a single client can access any global
		// bound from any registry. Let's remove all doubts by using a single
		// registry (also for efficiency) and doing fancy remaps.
		uint32_t local_registry_id = body[0];

		// Note that the registry has already been allocated in the initialization
		// routine.

		for (KeyValue<uint32_t, RegistryGlobalInfo> &pair : registry_globals) {
			uint32_t global_name = pair.key;
			RegistryGlobalInfo &global_info = pair.value;

			if (global_info.destroyed) {
				continue;
			}

			const struct wl_interface *global_interface = global_info.interface;

			if (client != main_client && embedded_interface_deny_list.has(global_interface)) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Skipped global announcement %s for embedded client.", global_interface->name));
				continue;
			}

			client->send_wl_registry_global(local_registry_id, global_name, global_interface->name, global_info.version);
		}

		client->wl_registry_instances.insert(local_registry_id);
		client->new_global_instance(local_registry_id, REGISTRY_ID, &wl_registry_interface, 1);

		return MessageStatus::HANDLED;
	}

	if (object->interface == &wl_registry_interface) {
		if (in_opcode == WL_REGISTRY_BIND) {
			// [Request] wl_registry::bind(usun)
			uint32_t global_name = body[0];
			uint32_t interface_name_len = body[1];
			//const char *interface_name = (const char *)(body + 2);
			uint32_t version = body[2 + wl_array_word_offset(interface_name_len)];
			uint32_t new_local_id_idx = 2 + wl_array_word_offset(interface_name_len) + 1;
			uint32_t new_local_id = body[new_local_id_idx];

			if (!registry_globals.has(global_name)) {
				socket_error(client->socket, local_id, WL_DISPLAY_ERROR_INVALID_METHOD, vformat("Invalid global object #%d", global_name));
				return MessageStatus::HANDLED;
			}

			RegistryGlobalInfo &global_info = registry_globals[global_name];
			RETURN_VALUE_IF_NULL(global_info.interface, MessageStatus::ERROR);

			version = MIN(global_info.version, version);

			if (global_info.interface == &orblit_embedding_compositor_interface) {
				if (!client->registry_globals_instances.has(global_name)) {
					client->registry_globals_instances[global_name] = {};
				}

				client->registry_globals_instances[global_name].insert(new_local_id);
				++global_info.instance_counter;
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Bound embedded compositor interface.");
				client->new_fake_object(new_local_id, &orblit_embedding_compositor_interface, 1);
				return MessageStatus::HANDLED;
			}

			WaylandObject *instance = nullptr;

			client->registry_globals_instances[global_name].insert(new_local_id);
			++global_info.instance_counter;

			if (!client->registry_globals_instances.has(global_name)) {
				client->registry_globals_instances[global_name] = {};
			}

			uint32_t bind_gid = wl_registry_bind(REGISTRY_ID, global_name, version);
			if (bind_gid == INVALID_ID) {
				socket_error(client->socket, local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, "Bind failed.");
				return MessageStatus::HANDLED;
			}

			WaylandObject *bind_obj = get_object(bind_gid);
			if (bind_obj == nullptr) {
				socket_error(client->socket, local_id, WL_DISPLAY_ERROR_IMPLEMENTATION, "Bind failed.");
				return MessageStatus::HANDLED;
			}

			if (!bind_obj->shared) {
				client->bind_global_id(bind_gid, new_local_id);
				instance = bind_obj;
			} else {
				instance = client->new_global_instance(new_local_id, global_info.reusable_objects[version], global_info.interface, version);
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Instancing global #%d iface %s ver %d new id l0x%x g0x%x", global_name, global_info.interface->name, version, new_local_id, global_info.reusable_objects[version]));

				// Some interfaces report their state as soon as they're bound. Since
				// instances are handled by us, we need to track and report the relevant
				// data ourselves.
				if (global_info.interface == &wl_drm_interface) {
					Error err = client->handle_wl_drm_bind(new_local_id, (WaylandDrmGlobalData *)global_info.data);
					if (err != OK) {
						return MessageStatus::ERROR;
					}
				} else if (global_info.interface == &wl_shm_interface) {
					WaylandShmGlobalData *global_data = (WaylandShmGlobalData *)global_info.data;
					RETURN_VALUE_IF_NULL(global_data, MessageStatus::ERROR);

					for (uint32_t format : global_data->formats) {
						client->send_wl_shm_format(new_local_id, format);
					}
				}
			}

			RETURN_VALUE_IF_NULL(instance, MessageStatus::UNHANDLED);

			if (global_info.interface == &wl_seat_interface) {
				WaylandSeatInstanceData *new_data = heap_new(WaylandSeatInstanceData);
				instance->data = new_data;
			}

			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &wl_compositor_interface && in_opcode == WL_COMPOSITOR_CREATE_SURFACE) {
		uint32_t new_local_id = body[0];

		WaylandSurfaceData *data = heap_new(WaylandSurfaceData);
		data->client = client;

		uint32_t new_global_id = client->new_object(new_local_id, &wl_surface_interface, object->version, data);
		RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Keeping track of surface l0x%x g0x%x.", new_local_id, new_global_id));

		send_wayland_method(compositor_socket, global_id, wl_compositor_interface, WL_COMPOSITOR_CREATE_SURFACE, { wl_arg_object(new_global_id) });
		return MessageStatus::HANDLED;
	}

	if (object->interface == &wl_surface_interface) {
		WaylandSurfaceData *surface_data = (WaylandSurfaceData *)object->data;
		RETURN_VALUE_IF_NULL(surface_data, MessageStatus::ERROR);

		if (in_opcode == WL_SURFACE_DESTROY) {
			for (uint32_t wl_seat_name : wl_seat_names) {
				WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)registry_globals[wl_seat_name].data;
				RETURN_VALUE_IF_NULL(global_seat_data, MessageStatus::ERROR);

				if (global_seat_data->pointed_surface_id == global_id) {
					global_seat_data->pointed_surface_id = INVALID_ID;
				}

				if (global_seat_data->focused_surface_id == global_id) {
					global_seat_data->focused_surface_id = INVALID_ID;
				}
			}
		} else if (in_opcode == WL_SURFACE_COMMIT) {
			if (surface_data->role_object_handle.is_valid()) {
				WaylandObject *role_object = surface_data->role_object_handle.get();
				if (role_object && role_object->interface) {
					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("!!!!! Committed surface g0x%x with role object %s id l0x%x", global_id, role_object->interface->name, surface_data->role_object_handle.get_local_id()));
				}

				if (role_object && role_object->interface == &xdg_toplevel_interface) {
					XdgToplevelData *toplevel_data = (XdgToplevelData *)role_object->data;
					RETURN_VALUE_IF_NULL(toplevel_data, MessageStatus::ERROR);
					// xdg shell spec requires clients to first send data and then commit the
					// surface.

					if (toplevel_data->is_embedded() && !toplevel_data->configured) {
						toplevel_data->configured = true;
						client->send_xdg_surface_configure(toplevel_data->xdg_surface_handle.get_local_id(), serial_counter++);
					}
				}
			}

			send_wayland_method(compositor_socket, global_id, wl_surface_interface, WL_SURFACE_COMMIT, {});
			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &wl_seat_interface) {
		uint32_t global_seat_name = registry_globals_names[global_id];

		RegistryGlobalInfo &seat_global_info = registry_globals[global_seat_name];
		WaylandSeatGlobalData *global_data = (WaylandSeatGlobalData *)seat_global_info.data;
		RETURN_VALUE_IF_NULL(global_data, MessageStatus::ERROR);

		WaylandSeatInstanceData *instance_data = (WaylandSeatInstanceData *)object->data;
		RETURN_VALUE_IF_NULL(instance_data, MessageStatus::ERROR);

		if (in_opcode == WL_SEAT_GET_POINTER) {
			RETURN_VALUE_IF(global_id == INVALID_ID, MessageStatus::ERROR);
			// [Request] wl_seat::get_pointer(n);
			uint32_t new_local_id = body[0];

			WaylandPointerData *new_data = heap_new(WaylandPointerData);
			new_data->wl_seat_id = global_id;

			uint32_t new_global_id = client->new_object(new_local_id, &wl_pointer_interface, object->version, new_data);
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

			instance_data->wl_pointer_id = new_global_id;

			send_wayland_method(compositor_socket, global_id, wl_seat_interface, WL_SEAT_GET_POINTER, { wl_arg_new_id(new_global_id) });

			return MessageStatus::HANDLED;
		}

		if (in_opcode == WL_SEAT_GET_KEYBOARD) {
			RETURN_VALUE_IF(global_id == INVALID_ID, MessageStatus::ERROR);
			// [Request] wl_seat::get_keyboard(n);
			uint32_t new_local_id = body[0];

			WaylandKeyboardData *new_data = heap_new(WaylandKeyboardData);
			new_data->wl_seat_id = global_id;

			uint32_t new_global_id = client->new_object(new_local_id, &wl_keyboard_interface, object->version, new_data);
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

			instance_data->wl_keyboard_id = new_global_id;

			send_wayland_method(compositor_socket, global_id, wl_seat_interface, WL_SEAT_GET_KEYBOARD, { wl_arg_new_id(new_global_id) });

			return MessageStatus::HANDLED;
		}

		if (in_opcode == WL_SEAT_GET_TOUCH) {
			RETURN_VALUE_IF(global_id == INVALID_ID, MessageStatus::ERROR);
			// [Request] wl_seat::get_touch(n);
			uint32_t new_local_id = body[0];

			WaylandTouchData *new_data = heap_new(WaylandTouchData);
			new_data->wl_seat_id = global_id;

			uint32_t new_global_id = client->new_object(new_local_id, &wl_touch_interface, object->version, new_data);
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

			instance_data->wl_touch_id = new_global_id;

			send_wayland_method(compositor_socket, global_id, wl_seat_interface, WL_SEAT_GET_TOUCH, { wl_arg_new_id(new_global_id) });

			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &xdg_wm_base_interface) {
		if (in_opcode == XDG_WM_BASE_CREATE_POSITIONER) {
			uint32_t new_local_id = body[0];
			uint32_t new_global_id = client->new_object(new_local_id, &xdg_positioner_interface, object->version, heap_new(XdgPositionerData));
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

			send_wayland_method(compositor_socket, global_id, xdg_wm_base_interface, XDG_WM_BASE_CREATE_POSITIONER, { wl_arg_new_id(new_global_id) });
			return MessageStatus::HANDLED;
		}

		if (in_opcode == XDG_WM_BASE_GET_XDG_SURFACE) {
			// [Request] xdg_wm_base::get_xdg_surface(no).
			uint32_t new_local_id = body[0];
			uint32_t surface_id = body[1];

			uint32_t global_surface_id = client->get_global_id(surface_id);

			bool fake = (client != main_client);

			XdgSurfaceData *data = heap_new(XdgSurfaceData);
			data->wl_surface_id = global_surface_id;

			if (fake) {
				client->new_fake_object(new_local_id, &xdg_surface_interface, object->version, data);
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Created fake xdg_surface l0x%x for surface l0x%x", new_local_id, surface_id));
			} else {
				uint32_t new_global_id = client->new_object(new_local_id, &xdg_surface_interface, object->version, data);
				RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Created real xdg_surface l0x%x g0x%x for surface l0x%x", new_local_id, new_global_id, surface_id));

				send_wayland_method(compositor_socket, global_id, xdg_wm_base_interface, XDG_WM_BASE_GET_XDG_SURFACE, { wl_arg_new_id(new_global_id), wl_arg_object(global_surface_id) });
			}

			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &xdg_surface_interface) {
		XdgSurfaceData *xdg_surf_data = (XdgSurfaceData *)object->data;
		RETURN_VALUE_IF_NULL(xdg_surf_data, MessageStatus::ERROR);

		WaylandSurfaceData *surface_data = (WaylandSurfaceData *)get_object(xdg_surf_data->wl_surface_id)->data;
		RETURN_VALUE_IF_NULL(surface_data, MessageStatus::ERROR);

		bool is_embedded = client->fake_objects.has(local_id);

		if (in_opcode == XDG_SURFACE_GET_POPUP) {
			// [Request] xdg_surface::get_popup(no?o).

			uint32_t new_local_id = body[0];
			uint32_t local_parent_id = body[1];
			uint32_t local_positioner_id = body[2];

			surface_data->role_object_handle = LocalObjectHandle(client, new_local_id);

			XdgPopupData *popup_data = heap_new(XdgPopupData);
			popup_data->parent_handle = LocalObjectHandle(client, local_parent_id);

			if (!is_embedded) {
				uint32_t new_global_id = client->new_object(new_local_id, &xdg_popup_interface, object->version, popup_data);
				RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

				uint32_t global_parent_id = client->get_global_id(local_parent_id);
				uint32_t global_positioner_id = client->get_global_id(local_positioner_id);
				send_wayland_method(compositor_socket, global_id, xdg_surface_interface, XDG_SURFACE_GET_POPUP, { wl_arg_new_id(new_global_id), wl_arg_object(global_parent_id), wl_arg_object(global_positioner_id) });

				return MessageStatus::HANDLED;
			}

			{
				// Popups are real, time to actually instantiate an xdg_surface.
				WaylandObject copy = *object;
				client->fake_objects.erase(local_id);

				global_id = client->new_object(local_id, copy.interface, copy.version, copy.data);
				RETURN_VALUE_IF(global_id == INVALID_ID, MessageStatus::HANDLED);
				object = get_object(global_id);

				// xdg_wm_base::get_xdg_surface(no);
				send_wayland_method(compositor_socket, xdg_wm_base_id, xdg_wm_base_interface, XDG_WM_BASE_GET_XDG_SURFACE, { wl_arg_new_id(global_id), wl_arg_object(xdg_surf_data->wl_surface_id) });
			}

			uint32_t new_global_id = client->new_object(new_local_id, &xdg_popup_interface, object->version, popup_data);
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

			uint32_t global_parent_id = INVALID_ID;
			if (local_parent_id != INVALID_ID) {
				XdgSurfaceData *parent_xdg_surf_data = (XdgSurfaceData *)client->get_object(local_parent_id)->data;
				RETURN_VALUE_IF_NULL(parent_xdg_surf_data, MessageStatus::ERROR);

				WaylandSurfaceData *parent_surface_data = (WaylandSurfaceData *)get_object(parent_xdg_surf_data->wl_surface_id)->data;
				RETURN_VALUE_IF_NULL(parent_surface_data, MessageStatus::ERROR);

				WaylandObject *parent_role_obj = parent_surface_data->role_object_handle.get();
				RETURN_VALUE_IF_NULL(parent_role_obj, MessageStatus::ERROR);

				XdgPositionerData *pos_data = (XdgPositionerData *)client->get_object(local_positioner_id)->data;
				RETURN_VALUE_IF_NULL(pos_data, MessageStatus::ERROR);

				if (parent_role_obj->interface == &xdg_toplevel_interface) {
					XdgToplevelData *parent_toplevel_data = (XdgToplevelData *)parent_role_obj->data;
					RETURN_VALUE_IF_NULL(parent_toplevel_data, MessageStatus::ERROR);

					if (parent_toplevel_data->is_embedded()) {
						// Embedded windows are subsurfaces of a parent window. We need to
						// "redirect" the popup request on the parent window and adjust the
						// positioner properly if needed.

						XdgToplevelData *main_parent_toplevel_data = (XdgToplevelData *)parent_toplevel_data->parent_handle.get()->data;
						RETURN_VALUE_IF_NULL(main_parent_toplevel_data, MessageStatus::ERROR);

						global_parent_id = main_parent_toplevel_data->xdg_surface_handle.get_global_id();

						WaylandSubsurfaceData *subsurf_data = (WaylandSubsurfaceData *)get_object(parent_toplevel_data->wl_subsurface_id)->data;
						RETURN_VALUE_IF_NULL(subsurf_data, MessageStatus::ERROR);

						Point2i adj_pos = subsurf_data->position + pos_data->anchor_rect.position;

						// xdg_positioner::set_anchor_rect
						send_wayland_method(compositor_socket, client->get_global_id(local_positioner_id), xdg_positioner_interface, XDG_POSITIONER_SET_ANCHOR_RECT, { wl_arg_uint(adj_pos.x), wl_arg_uint(adj_pos.y), wl_arg_uint(pos_data->anchor_rect.size.width), wl_arg_uint(pos_data->anchor_rect.size.height) });
					}
				} else {
					global_parent_id = client->get_global_id(local_parent_id);
				}
			}

			send_wayland_method(compositor_socket, global_id, xdg_surface_interface, XDG_SURFACE_GET_POPUP, { wl_arg_new_id(new_global_id), wl_arg_object(global_parent_id), wl_arg_object(client->get_global_id(local_positioner_id)) });
			return MessageStatus::HANDLED;
		}

		if (in_opcode == XDG_SURFACE_GET_TOPLEVEL) {
			// [Request] xdg_surface::get_toplevel(n).
			uint32_t new_local_id = body[0];

			surface_data->role_object_handle = LocalObjectHandle(client, new_local_id);

			XdgToplevelData *data = heap_new(XdgToplevelData);
			data->xdg_surface_handle = LocalObjectHandle(client, local_id);

			if (is_embedded) {
				client->new_fake_object(new_local_id, &xdg_toplevel_interface, object->version, data);
				client->embedded_window_id = new_local_id;

				main_client->send_orblit_embedded_client_window_embedded(client->embedded_client_id);
			} else {
				uint32_t new_global_id = client->new_object(new_local_id, &xdg_toplevel_interface, object->version, data);
				RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::HANDLED);

				if (main_toplevel_id == 0) {
					main_toplevel_id = new_global_id;
					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("main toplevel set to gx0%x.", main_toplevel_id));
				}

				send_wayland_method(compositor_socket, global_id, xdg_surface_interface, XDG_SURFACE_GET_TOPLEVEL, { wl_arg_new_id(new_global_id) });
			}

			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &xdg_positioner_interface) {
		XdgPositionerData *pos_data = (XdgPositionerData *)object->data;
		RETURN_VALUE_IF_NULL(pos_data, MessageStatus::ERROR);

		if (in_opcode == XDG_POSITIONER_SET_ANCHOR_RECT) {
			// Args: int x, int y, int width, int height.
			pos_data->anchor_rect = Rect2i(body[0], body[1], body[2], body[3]);

			send_wayland_method(compositor_socket, global_id, xdg_positioner_interface, XDG_POSITIONER_SET_ANCHOR_RECT, { wl_arg_int(body[0]), wl_arg_int(body[1]), wl_arg_int(body[2]), wl_arg_int(body[3]) });
			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &xdg_toplevel_interface && in_opcode == XDG_TOPLEVEL_DESTROY) {
		if (client->fake_objects.has(local_id)) {
			XdgToplevelData *data = (XdgToplevelData *)object->data;
			RETURN_VALUE_IF_NULL(data, MessageStatus::ERROR);

			XdgSurfaceData *xdg_surf_data = nullptr;
			if (data->xdg_surface_handle.is_valid()) {
				xdg_surf_data = (XdgSurfaceData *)data->xdg_surface_handle.get()->data;
				RETURN_VALUE_IF_NULL(xdg_surf_data, MessageStatus::ERROR);
			}
			RETURN_VALUE_IF_NULL(xdg_surf_data, MessageStatus::ERROR);

			XdgSurfaceData *parent_xdg_surf_data = nullptr;
			{
				XdgToplevelData *parent_data = nullptr;
				if (data->parent_handle.get()) {
					parent_data = (XdgToplevelData *)data->parent_handle.get()->data;
					RETURN_VALUE_IF_NULL(parent_data, MessageStatus::ERROR);
				}

				if (parent_data && parent_data->xdg_surface_handle.get()) {
					parent_xdg_surf_data = (XdgSurfaceData *)parent_data->xdg_surface_handle.get()->data;
					RETURN_VALUE_IF_NULL(parent_xdg_surf_data, MessageStatus::ERROR);
				}
			}

			for (uint32_t wl_seat_name : wl_seat_names) {
				WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)registry_globals[wl_seat_name].data;
				RETURN_VALUE_IF_NULL(global_seat_data, MessageStatus::ERROR);

				if (global_seat_data->focused_surface_id == xdg_surf_data->wl_surface_id) {
					if (xdg_surf_data) {
						seat_name_leave_surface(wl_seat_name, xdg_surf_data->wl_surface_id);
					}

					if (parent_xdg_surf_data) {
						seat_name_enter_surface(wl_seat_name, parent_xdg_surf_data->wl_surface_id);
					}
				}
			}

			// FIXME: ??????
			send_wayland_method(client->socket, local_id, xdg_toplevel_interface, XDG_TOPLEVEL_DESTROY, {});

			if (local_id == client->embedded_window_id) {
				client->embedded_window_id = 0;
			}

			if (data->wl_subsurface_id != INVALID_ID) {
				send_wayland_method(compositor_socket, data->wl_subsurface_id, wl_subsurface_interface, WL_SUBSURFACE_DESTROY, {});
			}

			client->delete_object(local_id);

			return MessageStatus::HANDLED;
		}
	}

	if (interface == &zwp_tablet_manager_v2_interface) {
		if (in_opcode == ZWP_TABLET_MANAGER_V2_GET_TABLET_SEAT) {
			uint32_t new_local_id = body[0];
			LocalObjectHandle seat = LocalObjectHandle(client, body[1]);

			TabletSeatData *seat_data = heap_new(TabletSeatData);
			seat_data->wl_seat_name = registry_globals_names[seat.get_global_id()];

			uint32_t new_global_id = client->new_object(new_local_id, &zwp_tablet_seat_v2_interface, object->version, seat_data);
			RETURN_VALUE_IF(new_global_id == INVALID_ID, MessageStatus::ERROR);

			send_wayland_method(compositor_socket, global_id, zwp_tablet_manager_v2_interface, ZWP_TABLET_MANAGER_V2_GET_TABLET_SEAT, { wl_arg_new_id(new_global_id), wl_arg_object(seat.get_global_id()) });
			return MessageStatus::HANDLED;
		}
	}

	if (interface == &orblit_embedded_client_interface) {
		EmbeddedClientData *eclient_data = (EmbeddedClientData *)object->data;
		RETURN_VALUE_IF_NULL(eclient_data, MessageStatus::ERROR);

		Client *eclient = eclient_data->client;
		RETURN_VALUE_IF_NULL(eclient, MessageStatus::ERROR);

		if (in_opcode == ORBLIT_EMBEDDED_CLIENT_DESTROY) {
			if (!eclient_data->disconnected) {
				close(eclient->socket);
			}

			client->delete_object(local_id);

			return MessageStatus::HANDLED;
		}

		if (eclient_data->disconnected) {
			// Object is inert.
			return MessageStatus::HANDLED;
		}

		RETURN_VALUE_IF(eclient->embedded_window_id == 0, MessageStatus::ERROR);

		XdgToplevelData *toplevel_data = (XdgToplevelData *)eclient->get_object(eclient->embedded_window_id)->data;
		RETURN_VALUE_IF_NULL(toplevel_data, MessageStatus::ERROR);

		if (in_opcode == ORBLIT_EMBEDDED_CLIENT_SET_EMBEDDED_WINDOW_RECT && toplevel_data->wl_subsurface_id != INVALID_ID) {
			uint32_t x = body[0];
			uint32_t y = body[1];
			uint32_t width = body[2];
			uint32_t height = body[3];

			WaylandSubsurfaceData *subsurf_data = (WaylandSubsurfaceData *)get_object(toplevel_data->wl_subsurface_id)->data;
			RETURN_VALUE_IF_NULL(subsurf_data, MessageStatus::ERROR);

			toplevel_data->size.width = width;
			toplevel_data->size.height = height;

			subsurf_data->position.x = x;
			subsurf_data->position.y = y;

			send_wayland_method(compositor_socket, toplevel_data->wl_subsurface_id, wl_subsurface_interface, WL_SUBSURFACE_SET_POSITION, { wl_arg_int(x), wl_arg_int(y) });

			// TODO: Accept nullptr for empty array.
			struct wl_array states;
			wl_array_init(&states);
			eclient->send_xdg_toplevel_configure(eclient->embedded_window_id, width, height, &states);
			wl_array_release(&states);

			eclient->send_xdg_surface_configure(toplevel_data->xdg_surface_handle.get_local_id(), configure_serial_counter++);

			return MessageStatus::HANDLED;
		} else if (in_opcode == ORBLIT_EMBEDDED_CLIENT_SET_EMBEDDED_WINDOW_PARENT) {
			uint32_t main_client_parent_id = body[0];

			if (toplevel_data->parent_handle.get_local_id() == main_client_parent_id) {
				return MessageStatus::HANDLED;
			}

			if (main_client_parent_id == INVALID_ID && toplevel_data->wl_subsurface_id != INVALID_ID) {
				// Window hiding logic.

				send_wayland_method(compositor_socket, toplevel_data->wl_subsurface_id, wl_subsurface_interface, WL_SUBSURFACE_DESTROY, {});

				toplevel_data->parent_handle.invalidate();
				toplevel_data->wl_subsurface_id = INVALID_ID;

				return MessageStatus::HANDLED;
			}

			XdgToplevelData *parent_toplevel_data = (XdgToplevelData *)client->get_object(main_client_parent_id)->data;
			RETURN_VALUE_IF_NULL(parent_toplevel_data, MessageStatus::ERROR);
			XdgSurfaceData *parent_xdg_surf_data = (XdgSurfaceData *)parent_toplevel_data->xdg_surface_handle.get()->data;
			RETURN_VALUE_IF_NULL(parent_xdg_surf_data, MessageStatus::ERROR);

			XdgSurfaceData *xdg_surf_data = (XdgSurfaceData *)toplevel_data->xdg_surface_handle.get()->data;
			RETURN_VALUE_IF_NULL(xdg_surf_data, MessageStatus::ERROR);

			if (toplevel_data->wl_subsurface_id != INVALID_ID) {
				send_wayland_method(compositor_socket, toplevel_data->wl_subsurface_id, wl_subsurface_interface, WL_SUBSURFACE_DESTROY, {});
			}

			uint32_t new_sub_id = allocate_global_id();
			WaylandObject *new_sub_object = get_object(new_sub_id);
			new_sub_object->interface = &wl_subsurface_interface;
			new_sub_object->data = heap_new(WaylandSubsurfaceData);
			new_sub_object->version = get_object(wl_subcompositor_id)->version;

			toplevel_data->wl_subsurface_id = new_sub_id;
			toplevel_data->parent_handle = LocalObjectHandle(main_client, main_client_parent_id);

			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Binding subsurface g0x%x.", new_sub_id));

			send_wayland_method(compositor_socket, wl_subcompositor_id, wl_subcompositor_interface, WL_SUBCOMPOSITOR_GET_SUBSURFACE, { wl_arg_new_id(new_sub_id), wl_arg_object(xdg_surf_data->wl_surface_id), wl_arg_object(parent_xdg_surf_data->wl_surface_id) });

			send_wayland_method(compositor_socket, new_sub_id, wl_subsurface_interface, WL_SUBSURFACE_SET_DESYNC, {});

			return MessageStatus::HANDLED;
		} else if (in_opcode == ORBLIT_EMBEDDED_CLIENT_FOCUS_WINDOW) {
			XdgSurfaceData *xdg_surf_data = (XdgSurfaceData *)toplevel_data->xdg_surface_handle.get()->data;
			RETURN_VALUE_IF_NULL(xdg_surf_data, MessageStatus::ERROR);

			for (uint32_t wl_seat_name : wl_seat_names) {
				RegistryGlobalInfo &global_seat_info = registry_globals[wl_seat_name];
				WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)global_seat_info.data;

				if (global_seat_data->focused_surface_id != INVALID_ID) {
					seat_name_leave_surface(wl_seat_name, global_seat_data->focused_surface_id);
				}
				global_seat_data->focused_surface_id = xdg_surf_data->wl_surface_id;

				seat_name_enter_surface(wl_seat_name, xdg_surf_data->wl_surface_id);
			}
		} else if (in_opcode == ORBLIT_EMBEDDED_CLIENT_EMBEDDED_WINDOW_REQUEST_CLOSE) {
			eclient->send_xdg_toplevel_close(eclient->embedded_window_id);
			return MessageStatus::HANDLED;
		}
	}

	// Server-allocated objects are a bit annoying to handle for us. Right now we
	// use a heuristic. See: https://ppaalanen.blogspot.com/2014/07/wayland-protocol-design-object-lifespan.html
	if (strcmp(message.name, "destroy") == 0 || strcmp(message.name, "release") == 0) {
		if (object->shared) {
			// We must not delete shared objects.
			client->delete_object(local_id);
			return MessageStatus::HANDLED;
		}

		if (global_id != INVALID_ID) {
			send_wayland_method(compositor_socket, global_id, *object->interface, in_opcode, {});
			object->destroyed = true;
		}

		if (local_id & 0xff000000) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("!!!!!! Deallocating server object l0x%x", local_id));
			client->delete_object(local_id);
		}

		return MessageStatus::HANDLED;
	}

	if (client->fake_objects.has(local_id)) {
		// Object is fake, we're done.
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Dropping unhandled request for fake object.");
		return MessageStatus::HANDLED;
	}

	if (global_id == INVALID_ID) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Dropping request with invalid global object id");
		return MessageStatus::HANDLED;
	}

	return MessageStatus::UNHANDLED;
}

WaylandEmbedder::MessageStatus WaylandEmbedder::handle_event(uint32_t in_global_id, LocalObjectHandle in_local_handle, uint32_t in_opcode, const uint32_t *msg_data, size_t msg_len) {
	WaylandObject *global_object = get_object(in_global_id);
	RETURN_VALUE_IF_NULL_MSG(global_object, MessageStatus::ERROR, "Compositor messages must always have a global object.");

	const uint32_t *body = msg_data + 2;
	size_t body_len = msg_len - (WL_WORD_SIZE * 2);

	if (debug_print_enabled) {
		RETURN_VALUE_IF_NULL(global_object->interface, MessageStatus::ERROR);
		const struct wl_interface *interface = global_object->interface;

		RETURN_VALUE_IF((int)in_opcode >= interface->event_count, MessageStatus::ERROR);
		const struct wl_message message = interface->events[in_opcode];

		if (in_local_handle.is_valid()) {
			int socket = in_local_handle.get_client()->socket;
			DEBUG_LOG_WAYLAND_EMBED(vformat("Client #%d <- %s g0x%x", socket, stringify_message_body(ProxyDirection::CLIENT, interface, &message, body, body_len), in_global_id));
		} else {
			DEBUG_LOG_WAYLAND_EMBED(vformat("Client N/A <- %s g0x%x", stringify_message_body(ProxyDirection::CLIENT, interface, &message, body, body_len), in_global_id));
		}
	}

	// FIXME: Make sure that it makes sense to track this protocol. Not only is it
	// old and getting deprecated, but I can't even get this code branch to hit
	// probably because, at the time of writing, we only get the "main" display
	// through the proxy.
	if (global_object->interface == &wl_drm_interface) {
		// wl_drm can't ever be destroyed, so we need to track its state as it's going
		// to be instanced at least few times.
		uint32_t global_name = registry_globals_names[in_global_id];
		WaylandDrmGlobalData *global_data = (WaylandDrmGlobalData *)registry_globals[global_name].data;
		RETURN_VALUE_IF_NULL(global_data, MessageStatus::ERROR);

		if (in_opcode == WL_DRM_DEVICE) {
			// signature: s
			uint32_t name_len = body[0];
			uint8_t *name = (uint8_t *)(body + 1);
			global_data->device = String::utf8((const char *)name, name_len);

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == WL_DRM_FORMAT) {
			// signature: u
			uint32_t format = body[0];
			global_data->formats.push_back(format);

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == WL_DRM_AUTHENTICATED) {
			// signature: N/A
			global_data->authenticated = true;

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == WL_DRM_CAPABILITIES) {
			// signature: u
			uint32_t capabilities = body[0];
			global_data->capabilities = capabilities;
		}

		return MessageStatus::UNHANDLED;
	}

	if (global_object->interface == &wl_shm_interface) {
		uint32_t global_name = registry_globals_names[in_global_id];
		WaylandShmGlobalData *global_data = (WaylandShmGlobalData *)registry_globals[global_name].data;
		RETURN_VALUE_IF_NULL(global_data, MessageStatus::ERROR);

		if (in_opcode == WL_SHM_FORMAT) {
			// Signature: u
			uint32_t format = body[0];
			global_data->formats.push_back(format);
		}
	}

	if (!in_local_handle.is_valid()) {
		// Some requests might not have a valid local object handle for various
		// reasons, such as when certain events are directed to this proxy or when the
		// destination client of a message disconnected in the meantime.

		if (global_object->interface == &wl_display_interface) {
			if (in_opcode == WL_DISPLAY_DELETE_ID) {
				// [Event] wl_display::delete_id(u)
				uint32_t global_delete_id = body[0];
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Compositor requested deletion of g0x%x (no client)", global_delete_id));

				delete_object(global_delete_id);

				return MessageStatus::HANDLED;
			} else if (in_opcode == WL_DISPLAY_ERROR) {
				// [Event] wl_display::error(ous)
				uint32_t obj_id = body[0];
				uint32_t err_code = body[1];

				CRASH_ALWAYS_MSG(vformat("Error obj g0x%x code %d: %s", obj_id, err_code, (const char *)(body + 3)));
			}
		}

		if (global_object->interface == &wl_callback_interface && in_opcode == WL_CALLBACK_DONE) {
			if (sync_callback_id != INVALID_ID && in_global_id == sync_callback_id) {
				sync_callback_id = 0;
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Sync response received");
				return MessageStatus::HANDLED;
			}
		}

		if (global_object->interface == &wl_registry_interface) {
			if (in_opcode == WL_REGISTRY_GLOBAL) {
				// [Event] wl_registry::global(usu).

				uint32_t global_name = body[0];
				uint32_t interface_name_len = body[1];
				const char *interface_name = (const char *)(body + 2);
				uint32_t global_version = body[2 + wl_array_word_offset(interface_name_len)];

				DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Global c#%d %s %d", global_name, interface_name, global_version);

				const struct wl_interface *global_interface = wl_interface_from_string(interface_name, interface_name_len);
				if (global_interface) {
					RegistryGlobalInfo global_info = {};
					global_info.interface = global_interface;
					global_info.version = MIN(global_version, (uint32_t)global_interface->version);
					DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Clamped global %s to version %d.", interface_name, global_info.version);
					global_info.compositor_name = global_name;

					int new_global_name = registry_globals_counter++;

					if (global_info.interface == &wl_shm_interface) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Allocating global wl_shm data.");
						global_info.data = heap_new(WaylandShmGlobalData);
					}

					if (global_info.interface == &wl_seat_interface) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Allocating global wl_seat data.");
						global_info.data = heap_new(WaylandSeatGlobalData);
						wl_seat_names.push_back(new_global_name);
					}

					if (global_info.interface == &wl_drm_interface) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Allocating global wl_drm data.");
						global_info.data = heap_new(WaylandDrmGlobalData);
					}

					registry_globals[new_global_name] = global_info;

					// We need some interfaces directly. It's better to bind a "copy" ourselves
					// than to wait for the client to ask one.
					if (global_interface == &xdg_wm_base_interface && xdg_wm_base_id == 0) {
						xdg_wm_base_id = wl_registry_bind(in_global_id, new_global_name, global_info.version);
						RETURN_VALUE_IF(xdg_wm_base_id == INVALID_ID, MessageStatus::ERROR);
					} else if (global_interface == &wl_compositor_interface && wl_compositor_id == 0) {
						wl_compositor_id = wl_registry_bind(in_global_id, new_global_name, global_info.version);
						RETURN_VALUE_IF(wl_compositor_id == INVALID_ID, MessageStatus::ERROR);
					} else if (global_interface == &wl_subcompositor_interface && wl_subcompositor_id == 0) {
						wl_subcompositor_id = wl_registry_bind(in_global_id, new_global_name, global_info.version);
						RETURN_VALUE_IF(wl_subcompositor_id == INVALID_ID, MessageStatus::ERROR);
					}

					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Local registry object name: l#%d", new_global_name));

					if (clients.is_empty()) {
						// Let's not waste time.
						return MessageStatus::HANDLED;
					}

					// Notify all clients.
					LocalVector<wl_argument> args;
					args.push_back(wl_arg_uint(new_global_name));
					args.push_back(wl_arg_string(interface_name));
					args.push_back(wl_arg_uint(global_info.version));
					for (KeyValue<int, Client> &pair : clients) {
						Client &client = pair.value;
						for (uint32_t local_registry_id : client.wl_registry_instances) {
							client.send_wl_registry_global(local_registry_id, new_global_name, interface_name, global_info.version);
						}
					}

					return MessageStatus::HANDLED;
				} else {
					DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Skipping unknown global %s version %d.", interface_name, global_version);

					return MessageStatus::HANDLED;
				}
			} else if (in_opcode == WL_REGISTRY_GLOBAL_REMOVE) {
				uint32_t compositor_name = body[0];
				uint32_t local_name = 0;
				RegistryGlobalInfo *global_info = nullptr;

				// FIXME: Use a map or something.
				for (KeyValue<uint32_t, RegistryGlobalInfo> &pair : registry_globals) {
					uint32_t name = pair.key;
					RegistryGlobalInfo &info = pair.value;

					if (info.compositor_name == compositor_name) {
						local_name = name;
						global_info = &info;
						break;
					}
				}

				RETURN_VALUE_IF_NULL(global_info, MessageStatus::ERROR);

				if (global_info->instance_counter == 0) {
					heap_delete(global_info->data);
					registry_globals.erase(local_name);
				} else {
					global_info->destroyed = true;
				}

				// Notify all clients.
				LocalVector<wl_argument> args;
				args.push_back(wl_arg_uint(local_name));
				for (KeyValue<int, Client> &pair : clients) {
					Client &client = pair.value;
					for (uint32_t local_registry_id : client.wl_registry_instances) {
						client.send_wl_registry_global_remove(local_registry_id, local_name);
					}
				}

				return MessageStatus::HANDLED;
			}
		}

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("No valid local object handle, falling back to generic handler.");
		return MessageStatus::UNHANDLED;
	}

	Client *client = in_local_handle.get_client();

	RETURN_VALUE_IF_NULL(client, MessageStatus::ERROR);

	WaylandObject *object = in_local_handle.get();
	uint32_t local_id = in_local_handle.get_local_id();

	if (global_object->interface == &wl_display_interface) {
		if (in_opcode == WL_DISPLAY_DELETE_ID) {
			// [Event] wl_display::delete_id(u)
			uint32_t global_delete_id = body[0];
			uint32_t local_delete_id = client->get_local_id(global_delete_id);
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Compositor requested delete of g0x%x l0x%x", global_delete_id, local_delete_id));
			if (local_delete_id == INVALID_ID) {
				// No idea what this object is, might be of the other client. This
				// definitely does not make sense to us, so we're done.
				return MessageStatus::INVALID;
			}

			client->delete_object(local_delete_id);

			// DOC: Why not in delete_object?
			client->send_wl_display_delete_id(DISPLAY_ID, local_delete_id);

			return MessageStatus::HANDLED;
		}

		return MessageStatus::UNHANDLED;
	}

	if (object->interface == &wl_keyboard_interface) {
		WaylandKeyboardData *data = (WaylandKeyboardData *)object->data;
		RETURN_VALUE_IF_NULL(data, MessageStatus::ERROR);

		uint32_t global_seat_name = registry_globals_names[data->wl_seat_id];
		RegistryGlobalInfo &global_seat_info = registry_globals[global_seat_name];
		WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)global_seat_info.data;
		RETURN_VALUE_IF_NULL(global_seat_data, MessageStatus::ERROR);

		if (in_opcode == WL_KEYBOARD_ENTER) {
			// [Event] wl_keyboard::enter(uoa)
			uint32_t surface = body[1];

			if (global_seat_data->focused_surface_id != surface) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Focused g0x%x", surface));
				global_seat_data->focused_surface_id = surface;
			}
		} else if (in_opcode == WL_KEYBOARD_LEAVE) {
			// [Event] wl_keyboard::leave(uo)
			uint32_t surface = body[1];

			if (global_seat_data->focused_surface_id == surface) {
				global_seat_data->focused_surface_id = INVALID_ID;
			}

			global_seat_data->mods_depressed = 0;
			global_seat_data->mods_latched = 0;
			global_seat_data->mods_locked = 0;
			global_seat_data->group = 0;
		} else if (in_opcode == WL_KEYBOARD_KEY) {
			// NOTE: modifiers event can be sent even without focus, according to the
			// spec, so there's no need to skip it.
			if (global_seat_data->focused_surface_id != INVALID_ID && !client->local_ids.has(global_seat_data->focused_surface_id)) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Skipped wl_keyboard event due to unfocused surface 0x%x", global_seat_data->focused_surface_id));
				return MessageStatus::HANDLED;
			}
		} else if (in_opcode == WL_KEYBOARD_MODIFIERS) {
			// uint32_t serial = body[0];
			global_seat_data->mods_depressed = body[1];
			global_seat_data->mods_latched = body[2];
			global_seat_data->mods_locked = body[3];
			global_seat_data->group = body[4];
		}

		return MessageStatus::UNHANDLED;
	}

	if (object->interface == &wl_pointer_interface) {
		WaylandPointerData *data = (WaylandPointerData *)object->data;
		RETURN_VALUE_IF_NULL(data, MessageStatus::ERROR);

		uint32_t global_seat_name = registry_globals_names[data->wl_seat_id];
		RegistryGlobalInfo &global_seat_info = registry_globals[global_seat_name];
		WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)global_seat_info.data;
		RETURN_VALUE_IF_NULL(global_seat_data, MessageStatus::ERROR);

		WaylandSeatInstanceData *seat_data = (WaylandSeatInstanceData *)object->data;
		RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

		if (in_opcode == WL_POINTER_BUTTON && global_seat_data->pointed_surface_id != INVALID_ID) {
			// [Event] wl_pointer::button(uuuu);
			uint32_t button = body[2];
			uint32_t state = body[3];

			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Button %d state %d on surface g0x%x (focused g0x%x)", button, state, global_seat_data->pointed_surface_id, global_seat_data->focused_surface_id));

			bool client_pointed = client->local_ids.has(global_seat_data->pointed_surface_id);

			if (button != BTN_LEFT || state != WL_POINTER_BUTTON_STATE_RELEASED) {
				return client_pointed ? MessageStatus::UNHANDLED : MessageStatus::HANDLED;
			}

			if (global_seat_data->focused_surface_id == global_seat_data->pointed_surface_id) {
				return client_pointed ? MessageStatus::UNHANDLED : MessageStatus::HANDLED;
			}

			if (!global_surface_is_window(global_seat_data->pointed_surface_id)) {
				return client_pointed ? MessageStatus::UNHANDLED : MessageStatus::HANDLED;
			}

			if (global_seat_data->focused_surface_id != INVALID_ID) {
				seat_name_leave_surface(global_seat_name, global_seat_data->focused_surface_id);
			}

			global_seat_data->focused_surface_id = global_seat_data->pointed_surface_id;
			seat_name_enter_surface(global_seat_name, global_seat_data->focused_surface_id);
		} else if (in_opcode == WL_POINTER_ENTER) {
			// [Event] wl_pointer::enter(uoff).
			uint32_t surface = body[1];
			WaylandSurfaceData *surface_data = (WaylandSurfaceData *)get_object(surface)->data;
			RETURN_VALUE_IF_NULL(surface_data, MessageStatus::ERROR);

			if (global_seat_data->pointed_surface_id != surface) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Pointer (g0x%x seat g0x%x): pointed surface old g0x%x new g0x%x", in_global_id, data->wl_seat_id, global_seat_data->pointed_surface_id, surface));

				global_seat_data->pointed_surface_id = surface;
			}
		} else if (in_opcode == WL_POINTER_LEAVE) {
			// [Event] wl_pointer::leave(uo).
			uint32_t surface = body[1];
			WaylandSurfaceData *surface_data = (WaylandSurfaceData *)get_object(surface)->data;
			RETURN_VALUE_IF_NULL(surface_data, MessageStatus::ERROR);

			if (global_seat_data->pointed_surface_id == surface) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Pointer (g0x%x seat g0x%x): g0x%x -> g0x%x", in_global_id, data->wl_seat_id, global_seat_data->pointed_surface_id, INVALID_ID));
				global_seat_data->pointed_surface_id = INVALID_ID;
			}
		}

		return MessageStatus::UNHANDLED;
	}

	if (object->interface == &wl_touch_interface) {
		WaylandTouchData *data = (WaylandTouchData *)object->data;
		RETURN_VALUE_IF_NULL(data, MessageStatus::ERROR);

		uint32_t global_seat_name = registry_globals_names[data->wl_seat_id];
		RegistryGlobalInfo &global_seat_info = registry_globals[global_seat_name];
		WaylandSeatGlobalData *global_seat_data = (WaylandSeatGlobalData *)global_seat_info.data;
		RETURN_VALUE_IF_NULL(global_seat_data, MessageStatus::ERROR);

		WaylandSeatInstanceData *seat_data = (WaylandSeatInstanceData *)object->data;
		RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

		if (in_opcode == WL_TOUCH_DOWN) {
			// uint32_t serial = body[0];
			// uint32_t time = body[1];
			uint32_t surface = body[2];
			// uint32_t id = body[3];
			// uint32_t x = body[4];
			// uint32_t y = body[5];

			++data->touch_point_count;

			if (data->touch_point_count == 1) {
				if (global_seat_data->focused_surface_id == surface) {
					return MessageStatus::UNHANDLED;
				}

				if (!global_surface_is_window(surface)) {
					return MessageStatus::UNHANDLED;
				}

				if (global_seat_data->focused_surface_id != INVALID_ID) {
					seat_name_leave_surface(global_seat_name, global_seat_data->focused_surface_id);
				}

				global_seat_data->focused_surface_id = surface;
				seat_name_enter_surface(global_seat_name, surface);
			}

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == WL_TOUCH_UP) {
			--data->touch_point_count;

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == WL_TOUCH_CANCEL) {
			data->touch_point_count = 0;

			return MessageStatus::UNHANDLED;
		}

		return MessageStatus::UNHANDLED;
	}

	if (object->interface == &xdg_popup_interface) {
		if (in_opcode == XDG_POPUP_CONFIGURE) {
			// [Event] xdg_popup::configure(iiii);
			int32_t x = body[0];
			int32_t y = body[1];
			int32_t width = body[2];
			int32_t height = body[3];

			XdgPopupData *data = (XdgPopupData *)object->data;
			RETURN_VALUE_IF_NULL(data, MessageStatus::ERROR);

			XdgSurfaceData *parent_xdg_surf_data = (XdgSurfaceData *)data->parent_handle.get()->data;
			RETURN_VALUE_IF_NULL(parent_xdg_surf_data, MessageStatus::ERROR);

			WaylandSurfaceData *parent_surface_data = (WaylandSurfaceData *)get_object(parent_xdg_surf_data->wl_surface_id)->data;
			RETURN_VALUE_IF_NULL(parent_surface_data, MessageStatus::ERROR);

			WaylandObject *parent_role_obj = parent_surface_data->role_object_handle.get();
			RETURN_VALUE_IF_NULL(parent_role_obj, MessageStatus::ERROR);

			if (parent_role_obj->interface == &xdg_toplevel_interface) {
				XdgToplevelData *parent_toplevel_data = (XdgToplevelData *)parent_role_obj->data;
				RETURN_VALUE_IF_NULL(parent_toplevel_data, MessageStatus::ERROR);

				if (parent_toplevel_data->is_embedded()) {
					WaylandSubsurfaceData *subsurf_data = (WaylandSubsurfaceData *)get_object(parent_toplevel_data->wl_subsurface_id)->data;
					RETURN_VALUE_IF_NULL(subsurf_data, MessageStatus::ERROR);

					// The coordinates passed will be shifted by the embedded window position,
					// so we need to fix them back.
					Point2i fixed_position = Point2i(x, y) - subsurf_data->position;

					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Correcting popup configure position to %s", fixed_position));

					client->send_xdg_popup_configure(local_id, fixed_position.x, fixed_position.y, width, height);

					return MessageStatus::HANDLED;
				}
			}
		}
	}

	if (object->interface == &zwp_tablet_seat_v2_interface) {
		if (in_opcode == ZWP_TABLET_SEAT_V2_TABLET_ADDED) {
			uint32_t new_id = body[0];

			TabletSeatData *seat_data = (TabletSeatData *)object->data;
			RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

			seat_data->tablets.insert(new_id);

			TabletData *tablet_data = heap_new(TabletData);
			RETURN_VALUE_IF_NULL(tablet_data, MessageStatus::ERROR);

			tablet_data->seat_id = in_global_id;

			uint32_t new_local_id = client->new_server_object(new_id, &zwp_tablet_v2_interface, object->version, tablet_data);

			client->send_zwp_tablet_seat_v2_tablet_added(local_id, new_local_id);

			return MessageStatus::HANDLED;
		}

		if (in_opcode == ZWP_TABLET_SEAT_V2_TOOL_ADDED) {
			uint32_t new_id = body[0];

			TabletSeatData *seat_data = (TabletSeatData *)object->data;
			RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

			TabletToolData *tool_data = heap_new(TabletToolData);
			RETURN_VALUE_IF_NULL(tool_data, MessageStatus::ERROR);

			tool_data->seat_id = in_global_id;

			uint32_t new_local_id = client->new_server_object(new_id, &zwp_tablet_tool_v2_interface, object->version, tool_data);

			client->send_zwp_tablet_seat_v2_tool_added(local_id, new_local_id);

			return MessageStatus::HANDLED;
		}
	}

	if (object->interface == &zwp_tablet_v2_interface) {
		if (in_opcode == ZWP_TABLET_V2_REMOVED) {
			TabletData *tablet_data = (TabletData *)object->data;
			RETURN_VALUE_IF_NULL(tablet_data, MessageStatus::ERROR);

			WaylandObject *seat_object = get_object(tablet_data->seat_id);
			RETURN_VALUE_IF_NULL(seat_object, MessageStatus::ERROR);

			TabletSeatData *seat_data = (TabletSeatData *)seat_object->data;
			RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

			seat_data->tablets.erase(in_global_id);

			return MessageStatus::UNHANDLED;
		}
	}

	if (object->interface == &zwp_tablet_tool_v2_interface) {
		TabletToolData *tool_data = (TabletToolData *)object->data;
		RETURN_VALUE_IF_NULL(tool_data, MessageStatus::ERROR);

		WaylandObject *seat_object = get_object(tool_data->seat_id);
		RETURN_VALUE_IF_NULL(seat_object, MessageStatus::ERROR);

		TabletSeatData *seat_data = (TabletSeatData *)seat_object->data;
		RETURN_VALUE_IF_NULL(seat_data, MessageStatus::ERROR);

		if (in_opcode == ZWP_TABLET_TOOL_V2_PROXIMITY_IN) {
			uint32_t serial = body[0];
			uint32_t tablet = body[1];
			uint32_t surface = body[2];

			uint32_t local_tablet_id = client->get_local_id(tablet);

			if (local_tablet_id == INVALID_ID && seat_data->tablets.begin()) {
				// Client has no idea what this tablet is, likely because the compositor is
				// reporting an object from another tablet seat (a common implementation
				// mistake[1]). We can somewhat workaround by reporting a random tablet
				// instead. This isn't ideal as it might not represent the same thing, but
				// AFAICS there's no reliable way to 100% identify a tablet from its
				// description, and Orblit does not do anything fancy in the first place.
				// [1]: https://oftc.catirclogs.org/wayland/2026-07-02#1782988779-1782991085
				tablet = *seat_data->tablets.begin();
			}

			local_tablet_id = client->get_local_id(tablet);
			uint32_t local_surface_id = client->get_local_id(surface);
			if (local_tablet_id == INVALID_ID || local_surface_id == INVALID_ID) {
				// We usually error, but in this case this can actually happen, if the
				// surface or tablet isn't known by the client (e.g. embedded).
				return MessageStatus::HANDLED;
			}

			seat_data->proximal_surface = LocalObjectHandle(client, local_surface_id);

			client->send_zwp_tablet_tool_v2_proximity_in(local_id, serial, local_tablet_id, local_surface_id);

			return MessageStatus::HANDLED;
		}

		if (in_opcode == ZWP_TABLET_TOOL_V2_PROXIMITY_OUT) {
			seat_data->proximal_surface.invalidate();

			return MessageStatus::UNHANDLED;
		}

		if (in_opcode == ZWP_TABLET_TOOL_V2_DOWN) {
			// FIXME: Gracefully handle deleted seats (here and in other seat logic).
			RegistryGlobalInfo &global_seat_info = registry_globals[seat_data->wl_seat_name];
			WaylandSeatGlobalData *global_wl_seat_data = (WaylandSeatGlobalData *)global_seat_info.data;
			RETURN_VALUE_IF_NULL(global_wl_seat_data, MessageStatus::ERROR);

			if (seat_data->proximal_surface.get_global_id() != INVALID_ID) {
				seat_name_leave_surface(seat_data->wl_seat_name, global_wl_seat_data->focused_surface_id);
				seat_name_enter_surface(seat_data->wl_seat_name, seat_data->proximal_surface.get_global_id());

				global_wl_seat_data->focused_surface_id = seat_data->proximal_surface.get_global_id();
			}

			return MessageStatus::UNHANDLED;
		}
	}

	return MessageStatus::UNHANDLED;
}

void WaylandEmbedder::shutdown() {
	thread_done.set();

	{
		// First making a list of all clients so that we can iteratively delete them.
		LocalVector<int> sockets;
		for (KeyValue<int, Client> &pair : clients) {
			sockets.push_back(pair.key);
		}

		for (int socket : sockets) {
			cleanup_socket(socket);
		}
	}

	close(compositor_socket);
	compositor_socket = -1;

	for (KeyValue<uint32_t, RegistryGlobalInfo> &pair : registry_globals) {
		RegistryGlobalInfo &info = pair.value;
		if (info.data) {
			heap_delete(info.data);
			info.data = nullptr;
		}
	}
}

Error WaylandEmbedder::handle_msg_info(Client *client, const struct msg_info *info, uint32_t *buf, LocalVector<int> &out_sent_fds) {
	RETURN_VALUE_IF_NULL(info, ERR_BUG);
	RETURN_VALUE_IF_NULL_MSG(info->direction == ProxyDirection::COMPOSITOR && client, ERR_BUG, "Wait, where did this message come from?");

	WaylandObject *object = nullptr;

	uint32_t global_id = INVALID_ID;
	if (info->direction == ProxyDirection::CLIENT) {
		global_id = info->raw_id;
	} else if (info->direction == ProxyDirection::COMPOSITOR) {
		global_id = client->get_global_id(info->raw_id);
	}

	if (global_id != INVALID_ID) {
		object = get_object(global_id);
	} else if (client) {
		object = client->get_object(info->raw_id);
	}

	if (object == nullptr) {
		if (info->direction == ProxyDirection::COMPOSITOR) {
			uint32_t local_id = info->raw_id;
			PRINT_ERROR(vformat("Couldn't find requested object l0x%x for client %d, disconnecting.", local_id, client->socket));

			socket_error(client->socket, local_id, WL_DISPLAY_ERROR_INVALID_OBJECT, vformat("Object l0x%x not found.", local_id));
			return OK;
		} else {
			CRASH_ALWAYS_MSG(vformat("No object found for r0x%x", info->raw_id));
		}
	}

	const struct wl_interface *interface = nullptr;
	interface = object->interface;

	if (interface == nullptr && info->raw_id & 0xff000000) {
		// Regular clients have no confirmation about deleted server objects (why
		// should they?) but since we share connections there's the risk of receiving
		// messages about deleted server objects. The simplest solution is to ignore
		// unknown server-side objects. Not the safest thing, I know, but it should do
		// the job.
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Ignoring unknown server-side object r0x%x", info->raw_id));
		return OK;
	}

	RETURN_VALUE_IF_NULL_MSG(interface, ERR_BUG, vformat("Object r0x%x has no interface", info->raw_id));

	const struct wl_message *message = nullptr;
	if (info->direction == ProxyDirection::CLIENT) {
		RETURN_VALUE_IF(info->opcode >= interface->event_count, ERR_BUG);
		message = &interface->events[info->opcode];
	} else {
		RETURN_VALUE_IF(info->opcode >= interface->method_count, ERR_BUG);
		message = &interface->methods[info->opcode];
	}
	RETURN_VALUE_IF_NULL(message, ERR_BUG);

	int fds_requested = String(message->signature).count("h");
	if (fds_requested > 0) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Requested %d FDs.", fds_requested));

		List<int> &fd_queue = info->direction == ProxyDirection::COMPOSITOR ? client->fds : compositor_fds;
		for (int i = 0; i < fds_requested; ++i) {
			RETURN_VALUE_IF_MSG(fd_queue.is_empty(), ERR_BUG, "Out of FDs.");
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Fetching FD %d.", fd_queue.front()->get()));
			out_sent_fds.push_back(fd_queue.front()->get());
			fd_queue.pop_front();
		}

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Remaining FDs: %d.", fd_queue.size()));
	}

	if (object->destroyed) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Ignoring message for inert object.");

		// Inert object.
		return OK;
	}

	if (info->direction == ProxyDirection::COMPOSITOR) {
		MessageStatus request_status = handle_request(LocalObjectHandle(client, info->raw_id), info->opcode, buf, info->size);
		if (request_status == MessageStatus::ERROR) {
			return ERR_BUG;
		}

		if (request_status == MessageStatus::HANDLED) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Custom handler success.");
			return OK;
		}

		if (global_id != INVALID_ID) {
			buf[0] = global_id;
		}

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Falling back to generic handler.");

		if (handle_generic_msg(client, object, message, info, buf)) {
			send_raw_message(compositor_socket, { { buf, info->size } }, out_sent_fds);
		}
	} else {
		uint32_t global_name = 0;

		bool is_global = false;
		if (registry_globals_names.has(global_id)) {
			global_name = registry_globals_names[global_id];
			is_global = true;
		}

		// FIXME: For compatibility, mirror events with instanced registry globals as
		// object arguments. For example, `wl_surface.enter` returns a `wl_output`. If
		// said `wl_output` has been instanced multiple times, we need to resend the
		// same event with each instance as the argument, or the client might miss the
		// event by looking for the "wrong" instance.
		//
		// Note that this missing behavior is exclusively a compatibility mechanism
		// for old compositors which only implement undestroyable globals. We
		// otherwise passthrough every bind request and then the compositor takes care
		// of everything.
		// See: https://lore.freedesktop.org/wayland-devel/20190326121421.06732fd2@eldfell.localdomain/
		if (object->shared) {
			bool handled = false;

			for (KeyValue<int, Client> &pair : clients) {
				Client &c = pair.value;
				if (c.socket < 0) {
					continue;
				}

				if (!c.local_ids.has(global_id)) {
					DEBUG_LOG_WAYLAND_EMBED_VERBOSE("!!!!!!!!!!! Instance missing?");
					continue;
				}

				if (is_global) {
					if (!c.registry_globals_instances.has(global_name)) {
						continue;
					}

					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Broadcasting to all global instances for client %d (socket %d)", c.pid, c.socket));
					for (uint32_t instance_id : c.registry_globals_instances[global_name]) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Global instance l0x%x", instance_id));

						LocalObjectHandle local_obj = LocalObjectHandle(&c, instance_id);
						if (!local_obj.is_valid()) {
							continue;
						}

						MessageStatus event_status = handle_event(global_id, local_obj, info->opcode, buf, info->size);

						if (event_status == MessageStatus::ERROR) {
							return ERR_BUG;
						}

						if (event_status == MessageStatus::HANDLED) {
							DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Custom handler success.");
							handled = true;
							continue;
						}

						if (event_status == MessageStatus::INVALID) {
							continue;
						}

						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Falling back to generic handler.");

						buf[0] = instance_id;

						if (handle_generic_msg(&c, local_obj.get(), message, info, buf, instance_id)) {
							send_raw_message(c.socket, { { buf, info->size } }, out_sent_fds);
						}

						handled = true;
					}
				} else if (interface == &wl_display_interface) {
					// NOTE: The only shared non-global objects are `wl_display` and
					// `wl_registry`, both of which require custom handlers. Additionally, of
					// those only `wl_display` has client-specific handlers, which is what this
					// branch manages.

					LocalObjectHandle local_obj = LocalObjectHandle(&c, c.get_local_id(global_id));
					if (!local_obj.is_valid()) {
						continue;
					}

					DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Shared non-global l0x%x g0x%x", c.get_local_id(global_id), global_id));

					MessageStatus event_status = handle_event(global_id, local_obj, info->opcode, buf, info->size);
					if (event_status == MessageStatus::ERROR) {
						return ERR_BUG;
					}

					if (event_status == MessageStatus::HANDLED) {
						DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Custom handler success.");
						handled = true;
						continue;
					}

					if (event_status == MessageStatus::INVALID) {
						continue;
					}

					DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Falling back to generic handler.");

					if (handle_generic_msg(&c, local_obj.get(), message, info, buf)) {
						send_raw_message(c.socket, { { buf, info->size } }, out_sent_fds);
					}

					handled = true;
				}
			}

			if (!handled) {
				// No client handled this, it's going to be handled as a client-less event.
				// We do this only at the end to avoid handling certain events (e.g.
				// deletion) twice.
				handle_event(global_id, LocalObjectHandle(nullptr, INVALID_ID), info->opcode, buf, info->size);
			}
		} else {
			LocalObjectHandle local_obj = LocalObjectHandle(client, client ? client->get_local_id(global_id) : INVALID_ID);

			MessageStatus event_status = handle_event(global_id, local_obj, info->opcode, buf, info->size);
			if (event_status == MessageStatus::ERROR) {
				return ERR_BUG;
			}

			if (event_status == MessageStatus::HANDLED || event_status == MessageStatus::INVALID) {
				// We're done.
				return OK;
			}

			// Generic passthrough.

			if (client) {
				uint32_t local_id = client->get_local_id(global_id);
				RETURN_VALUE_IF(local_id == INVALID_ID, OK);

				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("%s::%s(%s) g0x%x -> l0x%x", interface->name, message->name, message->signature, global_id, local_id));
				buf[0] = local_id;

				if (handle_generic_msg(client, local_obj.get(), message, info, buf)) {
					send_raw_message(client->socket, { { buf, info->size } }, out_sent_fds);
				}
			} else {
				PRINT_WARNING_ONCE(vformat("[Wayland Embedder] Unexpected client-less event from %s#g0x%x. Object has probably leaked.", object->interface->name, global_id));
				handle_generic_msg(nullptr, object, message, info, buf);
			}
		}
	}

	return OK;
}

Error WaylandEmbedder::handle_sock(int in_fd) {
	RETURN_VALUE_IF(in_fd < 0, ERR_INVALID_PARAMETER);

	struct msg_info info = {};

	{
		struct msghdr head_msg = {};
		uint32_t header[2];
		struct iovec vec = { header, sizeof header };

		head_msg.msg_iov = &vec;
		head_msg.msg_iovlen = 1;

		ssize_t head_rec = recvmsg(in_fd, &head_msg, MSG_PEEK);

		if (head_rec == 0) {
			// Client disconnected.
			return ERR_CONNECTION_ERROR;
		}

		if (head_rec == -1) {
			if (errno == ECONNRESET) {
				// No need to print the error, the client forcefully disconnected, that's
				// fine.
				return ERR_CONNECTION_ERROR;
			}

			RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("Can't read message header: %s", strerror(errno)));
		}

		RETURN_VALUE_IF_MSG(((size_t)head_rec) != vec.iov_len, ERR_CONNECTION_ERROR, vformat("Should've received %d bytes, instead got %d bytes", vec.iov_len, head_rec));

		// Header is two 32-bit words: first is ID, second has size in most significant
		// half and opcode in the other half.
		info.raw_id = header[0];
		info.size = header[1] >> 16;
		info.opcode = header[1] & 0xFFFF;
		info.direction = in_fd != compositor_socket ? ProxyDirection::COMPOSITOR : ProxyDirection::CLIENT;
	}

	if (msg_buf.size() < info.words()) {
		msg_buf.resize(info.words());
	}

	RETURN_VALUE_IF_MSG(info.size % WL_WORD_SIZE != 0, ERR_CONNECTION_ERROR, "Invalid message length.");

	struct msghdr full_msg = {};
	struct iovec vec = { msg_buf.ptr(), info.size };
	{
		full_msg.msg_iov = &vec;
		full_msg.msg_iovlen = 1;
		full_msg.msg_control = ancillary_buf.ptr();
		full_msg.msg_controllen = ancillary_buf.size();

		ssize_t full_rec = recvmsg(in_fd, &full_msg, 0);

		if (full_rec == -1) {
			if (errno == ECONNRESET) {
				// No need to print the error, the client forcefully disconnected, that's
				// fine.
				return ERR_CONNECTION_ERROR;
			}

			RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat("Can't read message: %s", strerror(errno)));
		}

		RETURN_VALUE_IF_MSG(((size_t)full_rec) != info.size, ERR_CONNECTION_ERROR, "Invalid message length.");

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(" === START PACKET === ");

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
		printf("[PROXY] Received bytes: ");
		for (ssize_t i = 0; i < full_rec; ++i) {
			printf("%.2x", ((const uint8_t *)msg_buf.ptr())[i]);
		}
		printf("\n");
#endif
	}

	if (full_msg.msg_controllen > 0) {
		struct cmsghdr *cmsg = CMSG_FIRSTHDR(&full_msg);
		while (cmsg) {
			// TODO: Check for validity of message fields.
			size_t data_len = cmsg->cmsg_len - sizeof *cmsg;

			if (cmsg->cmsg_type == SCM_RIGHTS) {
				// NOTE: Linux docs say that we can't just cast data to pointer type because
				// of alignment concerns. So we have to memcpy into a new buffer.
				int *cmsg_fds = (int *)malloc(data_len);
				memcpy(cmsg_fds, CMSG_DATA(cmsg), data_len);

				size_t cmsg_fds_count = data_len / sizeof *cmsg_fds;
				for (size_t i = 0; i < cmsg_fds_count; ++i) {
					int fd = cmsg_fds[i];

					if (info.direction == ProxyDirection::COMPOSITOR) {
						clients[in_fd].fds.push_back(fd);
					} else {
						compositor_fds.push_back(fd);
					}
				}

#ifdef WAYLAND_EMBED_VERBOSE_LOGS_ENABLED
				printf("[PROXY] Received %ld file descriptors: ", cmsg_fds_count);
				for (size_t i = 0; i < cmsg_fds_count; ++i) {
					printf("%d ", cmsg_fds[i]);
				}
				printf("\n");
#endif

				free(cmsg_fds);
			}

			cmsg = CMSG_NXTHDR(&full_msg, cmsg);
		}
	}
	full_msg.msg_control = nullptr;
	full_msg.msg_controllen = 0;

	Client *client = nullptr;
	if (in_fd == compositor_socket) {
		// Let's figure out the recipient of the message.
		for (KeyValue<int, Client> &pair : clients) {
			Client &c = pair.value;

			if (c.local_ids.has(info.raw_id)) {
				client = &c;
			}
		}
	} else {
		CRASH_IF(!clients.has(in_fd));
		client = &clients[in_fd];
	}

	LocalVector<int> sent_fds;
	Error err = handle_msg_info(client, &info, msg_buf.ptr(), sent_fds);

	for (int fd : sent_fds) {
		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Closing fd %d.", fd));
		close(fd);
	}

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE(" === END PACKET === ");

	if (err != OK) {
		return ERR_BUG;
	}

	return OK;
}

void WaylandEmbedder::_thread_loop(void *in_data_arg) {
	Thread::set_name("Wayland Embed");

	RETURN_IF_NULL(in_data_arg);
	WaylandEmbedder *proxy = (WaylandEmbedder *)in_data_arg;

	DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Proxy thread started");

	while (!proxy->thread_done.is_set()) {
		proxy->poll_sockets();
	}
}

// TODO: Detect missing subcompositor.
Error WaylandEmbedder::init(bool debug) {
	debug_print_enabled = debug;

	ancillary_buf.resize(EMBED_ANCILLARY_BUF_SIZE);

	proxy_socket = socket(AF_UNIX, SOCK_STREAM, 0);

	struct sockaddr_un addr = {};
	addr.sun_family = AF_UNIX;

	String runtime_dir_path = OS::get_singleton()->get_environment("XDG_RUNTIME_DIR");
	RETURN_VALUE_IF_MSG(runtime_dir_path.is_empty(), ERR_DOES_NOT_EXIST, "XDG_RUNTIME_DIR is not set or empty.");

	runtime_dir = DirAccess::create_for_path(runtime_dir_path);
	RETURN_VALUE_IF(!runtime_dir.is_valid(), ERR_BUG);
	RETURN_VALUE_IF_MSG(!runtime_dir->is_writable(runtime_dir_path), ERR_FILE_CANT_WRITE, "XDG_RUNTIME_DIR points to an invalid directory.");

	int socket_id = 0;
	while (socket_path.is_empty()) {
		String test_socket_path = runtime_dir_path + "/orblit-wayland-" + itos(socket_id);
		String test_socket_lock_path = test_socket_path + ".lock";

		print_verbose(vformat("Trying to get socket %s", test_socket_path));
		print_verbose(vformat("Opening lock %s", test_socket_lock_path));
		int test_lock_fd = open(test_socket_lock_path.utf8().get_data(), O_RDWR | O_CREAT, S_IRUSR | S_IWUSR);

		if (flock(test_lock_fd, LOCK_EX | LOCK_NB) == -1) {
			print_verbose(vformat("Can't lock %s", test_socket_lock_path));
			close(test_lock_fd);
			++socket_id;
			continue;
		} else {
			lock_fd = test_lock_fd;
			socket_path = test_socket_path;
			socket_lock_path = test_socket_lock_path;

			break;
		}
	}

	DirAccess::remove_absolute(socket_path);
	strncpy(addr.sun_path, socket_path.utf8().get_data(), sizeof(addr.sun_path) - 1);

	if (bind(proxy_socket, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "Can't bind embedding socket.");
	}

	if (listen(proxy_socket, 1) == -1) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_OPEN, "Can't listen embedding socket.");
	}

	struct wl_display *display = wl_display_connect(nullptr);
	RETURN_VALUE_IF_NULL(display, ERR_CANT_OPEN);
	compositor_socket = wl_display_get_fd(display);

	pollfds.push_back({ proxy_socket, POLLIN, 0 });
	pollfds.push_back({ compositor_socket, POLLIN, 0 });

	RegistryGlobalInfo control_global_info = {};
	control_global_info.interface = &orblit_embedding_compositor_interface;
	control_global_info.version = orblit_embedding_compositor_interface.version;

	orblit_embedding_compositor_name = registry_globals_counter++;
	registry_globals[orblit_embedding_compositor_name] = control_global_info;

	{
		uint32_t invalid_id = INVALID_ID;
		objects.request(invalid_id);

		CRASH_IF(invalid_id != INVALID_ID);
	}

	{
		uint32_t display_id = new_object(&wl_display_interface);
		CRASH_IF(display_id != DISPLAY_ID);

		get_object(DISPLAY_ID)->shared = true;
	}

	{
		uint32_t registry_id = new_object(&wl_registry_interface);
		CRASH_IF(registry_id != REGISTRY_ID);

		get_object(REGISTRY_ID)->shared = true;
	}

	send_wayland_method(compositor_socket, DISPLAY_ID, wl_display_interface, WL_DISPLAY_GET_REGISTRY, { wl_arg_new_id(REGISTRY_ID) });

	sync();

	proxy_thread.start(_thread_loop, this);

	return OK;
}

void WaylandEmbedder::handle_fd(int in_fd, int in_revents) {
	if (in_fd == proxy_socket && in_revents & POLLIN) {
		// Client init.
		int new_fd = accept(proxy_socket, nullptr, nullptr);
		RETURN_IF_MSG(new_fd == -1, "Failed to accept client.");

		struct ucred cred = {};
		socklen_t cred_size = sizeof cred;
		getsockopt(new_fd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_size);

		Client &client = clients.insert_new(new_fd, {})->value;

		client.embedder = this;
		client.socket = new_fd;
		client.pid = cred.pid;

		client.global_ids[DISPLAY_ID] = Client::GlobalIdInfo(DISPLAY_ID, nullptr);
		client.local_ids[DISPLAY_ID] = DISPLAY_ID;

		pollfds.push_back({ new_fd, POLLIN, 0 });

		if (main_client == nullptr) {
			main_client = &client;
		}

		if (new_fd != main_client->socket && main_client->registry_globals_instances.has(orblit_embedding_compositor_name)) {
			uint32_t new_local_id = main_client->allocate_server_id();

			client.embedded_client_id = new_local_id;

			for (uint32_t local_id : main_client->registry_globals_instances[orblit_embedding_compositor_name]) {
				EmbeddedClientData *eclient_data = heap_new(EmbeddedClientData);
				eclient_data->client = &client;

				main_client->new_fake_object(new_local_id, &orblit_embedded_client_interface, 1, eclient_data);

				main_client->send_orblit_embedding_compositor_client(local_id, new_local_id, cred.pid);
			}
		}

		DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("New client %d (pid %d) initialized.", client.socket, cred.pid));
		return;
	}

	if (in_fd == compositor_socket && in_revents & POLLIN) {
		Error err = handle_sock(in_fd);

		if (err == ERR_BUG) {
			PRINT_ERROR("Unexpected error while handling socket, shutting down.");
			shutdown();
			return;
		}

		return;
	}

	const Client *client = clients.getptr(in_fd);
	if (client) {
		if (main_client && client == main_client && in_revents & (POLLHUP | POLLERR)) {
			DEBUG_LOG_WAYLAND_EMBED_VERBOSE("Main client disconnected, shutting down.");
			shutdown();
			return;
		}

		if (in_revents & POLLIN) {
			Error err = handle_sock(in_fd);
			if (err == ERR_BUG) {
				PRINT_ERROR("Unexpected error while handling socket, shutting down.");
				shutdown();
				return;
			}

			if (err != OK) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE("disconnecting");
				cleanup_socket(in_fd);
				return;
			}

			return;
		} else if (in_revents & (POLLHUP | POLLERR | POLLNVAL)) {
			if (in_revents & POLLHUP) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Socket %d hangup.", in_fd));
			}
			if (in_revents & POLLERR) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Socket %d error.", in_fd));
			}
			if (in_revents & POLLNVAL) {
				DEBUG_LOG_WAYLAND_EMBED_VERBOSE(vformat("Socket %d invalid FD.", in_fd));
			}

			cleanup_socket(in_fd);

			return;
		}
	}
}

WaylandEmbedder::~WaylandEmbedder() {
	shutdown();
	if (proxy_thread.is_started()) {
		proxy_thread.wait_to_finish();
	}
}

#endif // TOOLS_ENABLED

#endif // WAYLAND_ENABLED
