/**************************************************************************/
/*  game_view_launch_arguments.cpp                                        */

#include "game_view_launch_arguments.h"

#include "core/containers/hash_set.h"
#include "systems/display/display_system.h"

static bool game_view_ends_engine_arguments(const String &in_argument) {
	return in_argument == "--" || in_argument == "++";
}

void GameViewLaunch::strip_window_arguments(List<String> &r_arguments) {
	const HashSet<String> flags({ "-f", "--fullscreen", "-m", "--maximized", "-t", "-always-on-top" });
	HashSet<String> remove_args({ "--position", "--resolution", "--screen" });
#ifdef MACOS_ENABLED
	// macOS requires the embedded display driver.
	remove_args.insert("--display-driver");
#endif

#ifdef WAYLAND_ENABLED
	// Wayland requires its display driver.
	if (DisplaySystem::get_singleton()->get_name() == "Wayland") {
		remove_args.insert("--display-driver");
	}
#endif

#ifdef X11_ENABLED
	// X11 requires its display driver.
	if (DisplaySystem::get_singleton()->get_name() == "X11") {
		remove_args.insert("--display-driver");
	}
#endif

	List<String>::Element *element = r_arguments.front();
	while (element && !game_view_ends_engine_arguments(element->get())) {
		List<String>::Element *next = element->next();
		if (flags.has(element->get())) {
			r_arguments.erase(element);
		} else if (remove_args.has(element->get())) {
			r_arguments.erase(element);
			// The value follows its option and goes with it.
			if (next) {
				List<String>::Element *after_value = next->next();
				r_arguments.erase(next);
				next = after_value;
			}
		}
		element = next;
	}
}

void GameViewLaunch::insert_embed_arguments(List<String> &r_arguments, int64_t in_window_handle, const Rect2i &in_rect) {
	List<String>::Element *user_arguments = r_arguments.front();
	while (user_arguments && !game_view_ends_engine_arguments(user_arguments->get())) {
		user_arguments = user_arguments->next();
	}

	List<String>::Element *N = r_arguments.insert_before(user_arguments, "--wid");
	N = r_arguments.insert_after(N, itos(in_window_handle));

#ifdef MACOS_ENABLED
	N = r_arguments.insert_after(N, "--embedded");
#endif

#ifdef WAYLAND_ENABLED
	if (DisplaySystem::get_singleton()->get_name() == "Wayland") {
		N = r_arguments.insert_after(N, "--display-driver");
		N = r_arguments.insert_after(N, "wayland");
	}
#endif

#ifdef X11_ENABLED
	if (DisplaySystem::get_singleton()->get_name() == "X11") {
		N = r_arguments.insert_after(N, "--display-driver");
		N = r_arguments.insert_after(N, "x11");
	}
#endif

	N = r_arguments.insert_after(N, "--position");
	N = r_arguments.insert_after(N, itos(in_rect.position.x) + "," + itos(in_rect.position.y));
	N = r_arguments.insert_after(N, "--resolution");
	r_arguments.insert_after(N, itos(in_rect.size.x) + "x" + itos(in_rect.size.y));
}
