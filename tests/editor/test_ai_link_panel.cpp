/**************************************************************************/
/*  test_ai_link_panel.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_link_panel)

#ifdef TOOLS_ENABLED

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
#include "tests/ai_memory_store.h"
#include "tests/click_helpers.h"
#include "tests/test_utils.h"

namespace TestAiLinkPanel {

using TestClicks::click;
using TestClicks::find_first;

TEST_CASE("[Stage][Editor][AiLink] A click on the link switch turns the link on and off") {
	const String folder = TestUtils::get_temp_path("ai_link_panel");
	DirAccess::make_dir_recursive_absolute(folder);
	AiUndo undo([](const AiStep &) {});
	AiCatalogue catalog(undo);
	AiMemoryStore memory;
	AiLinkSetup setup;
	setup.version = "1";
	setup.record_file = folder.path_join("link.json");
	AiLinkRecord::remove(setup.record_file);
	setup.store = memory.get_store();
	setup.get_time = []() { return String("12:00:00"); };
	AiLinkService service(catalog, setup);
	AiClientConfig clients(folder.path_join("home"), folder.path_join("settings"), "orblit", folder.path_join("project"));

	AiLinkPanel *panel = heap_new(AiLinkPanel(service, clients));
	Stage::get_singleton()->get_root()->add_child(panel);
	panel->set_position(Point2(0, 0));
	panel->set_size(Size2(320, 400));
	MessageQueue::get_singleton()->flush();

	CheckButton *on_switch = find_first<CheckButton>(panel);
	REQUIRE(on_switch != nullptr);
	const Point2 switch_at = on_switch->get_global_rect().get_center();
	CHECK(panel->get_state() == AiLinkState::OFF);
	CHECK_FALSE(on_switch->is_pressed());

	SUBCASE("a click on the switch starts the link, and a second click stops it") {
		click(switch_at);
		CHECK(service.is_on());
		CHECK(on_switch->is_pressed());
		CHECK(panel->get_state() == AiLinkState::LISTENING);

		click(switch_at);
		CHECK_FALSE(service.is_on());
		CHECK_FALSE(on_switch->is_pressed());
		CHECK(panel->get_state() == AiLinkState::OFF);
	}

	SUBCASE("a call shows as work, and a link that is off ignores the glow") {
		click(switch_at);
		service.get_log().add("echo", true);
		CHECK(panel->get_state() == AiLinkState::CALLING);

		click(switch_at);
		CHECK(panel->get_state() == AiLinkState::OFF);
		click(switch_at);
		CHECK(panel->get_state() == AiLinkState::LISTENING);
	}

	SUBCASE("showing the panel catches up with what changed while it was hidden") {
		panel->hide();
		CHECK(service.set_on(true) == OK);
		CHECK_FALSE(on_switch->is_pressed());
		panel->show();
		CHECK(on_switch->is_pressed());
		CHECK(service.set_on(false) == OK);
	}

	SUBCASE("every state has its own words") {
		const AiLinkState all[] = { AiLinkState::OFF, AiLinkState::LISTENING, AiLinkState::CALLING };
		for (int i = 0; i < 3; i++) {
			CHECK_FALSE(AiLinkPanel::get_state_words(all[i]).is_empty());
			for (int j = i + 1; j < 3; j++) {
				CHECK(AiLinkPanel::get_state_words(all[i]) != AiLinkPanel::get_state_words(all[j]));
			}
		}
	}

	heap_delete(panel);
}

} // namespace TestAiLinkPanel

#endif // TOOLS_ENABLED
