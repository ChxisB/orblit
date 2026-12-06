/**************************************************************************/
/*  test_ai_link_panel.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_link_panel)

#ifdef TOOLS_ENABLED

#include "core/containers/hash_map.h"
#include "core/io/dir_access.h"
#include "core/object/message_queue.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_link_panel.h"
#include "editor/ai/ai_link_record.h"
#include "editor/ai/ai_link_service.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_button.h"
#include "tests/display_system_mock.h"
#include "tests/test_utils.h"

namespace TestAiLinkPanel {

static CheckButton *find_switch(const Entity *in_from) {
	CheckButton *self = const_cast<CheckButton *>(Object::cast_to<CheckButton>(in_from));
	if (self != nullptr) {
		return self;
	}
	for (int i = 0; i < in_from->get_child_count(); i++) {
		CheckButton *found = find_switch(in_from->get_child(i));
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

static void click(const Point2 &in_at) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_at, MouseButtonMask::NONE, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_EVENT(in_at, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_at, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

TEST_CASE("[Stage][Editor][AiLink] A click on the link switch turns the link on and off") {
	const String folder = TestUtils::get_temp_path("ai_link_panel");
	DirAccess::make_dir_recursive_absolute(folder);
	AiUndo undo([](const AiStep &) {});
	AiCatalogue catalog(undo);
	HashMap<String, String> values;
	AiLinkSetup setup;
	setup.version = "1";
	setup.record_file = folder.path_join("link.json");
	AiLinkRecord::remove(setup.record_file);
	setup.store.get = [&values](const String &in_key) { return values.has(in_key) ? values[in_key] : String(); };
	setup.store.set = [&values](const String &in_key, const String &in_value) {
		values[in_key] = in_value;
		return OK;
	};
	setup.get_time = []() { return String("12:00:00"); };
	AiLinkService service(catalog, setup);
	AiClientConfig clients(folder.path_join("home"), folder.path_join("settings"), "orblit", folder.path_join("project"));

	AiLinkPanel *panel = heap_new(AiLinkPanel(service, clients));
	int changes = 0;
	panel->set_on_changed([&changes]() { changes++; });
	Stage::get_singleton()->get_root()->add_child(panel);
	panel->set_position(Point2(0, 0));
	panel->set_size(Size2(320, 400));
	MessageQueue::get_singleton()->flush();

	CheckButton *on_switch = find_switch(panel);
	REQUIRE(on_switch != nullptr);
	const Point2 switch_at = on_switch->get_global_rect().get_center();
	CHECK(panel->get_state() == AiLinkState::OFF);
	CHECK_FALSE(on_switch->is_pressed());

	SUBCASE("a click on the switch starts the link, and a second click stops it") {
		click(switch_at);
		CHECK(service.is_on());
		CHECK(on_switch->is_pressed());
		CHECK(panel->get_state() == AiLinkState::LISTENING);
		CHECK(changes > 0);

		click(switch_at);
		CHECK_FALSE(service.is_on());
		CHECK_FALSE(on_switch->is_pressed());
		CHECK(panel->get_state() == AiLinkState::OFF);
	}

	SUBCASE("a call lights the dot, and a link that is off ignores the glow") {
		click(switch_at);
		service.get_log().add("echo", true);
		CHECK(panel->get_state() == AiLinkState::CALLING);

		click(switch_at);
		CHECK(panel->get_state() == AiLinkState::OFF);
		click(switch_at);
		CHECK(panel->get_state() == AiLinkState::LISTENING);
	}

	SUBCASE("every state has its own words") {
		const AiLinkState all[] = { AiLinkState::OFF, AiLinkState::LISTENING, AiLinkState::CALLING, AiLinkState::WAITING };
		for (int i = 0; i < 4; i++) {
			CHECK_FALSE(AiLinkPanel::get_state_words(all[i]).is_empty());
			for (int j = i + 1; j < 4; j++) {
				CHECK(AiLinkPanel::get_state_words(all[i]) != AiLinkPanel::get_state_words(all[j]));
			}
		}
	}

	heap_delete(panel);
}

} // namespace TestAiLinkPanel

#endif // TOOLS_ENABLED
