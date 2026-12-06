/**************************************************************************/
/*  test_ai_chat_dock.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_chat_dock)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/object/message_queue.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_chat_dock.h"
#include "editor/ai/ai_client_config.h"
#include "editor/ai/ai_link_panel.h"
#include "editor/ai/ai_link_record.h"
#include "editor/ai/ai_link_service.h"
#include "editor/ai/ai_status_dot.h"
#include "editor/settings/editor_command_palette.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/text_edit.h"
#include "tests/ai_memory_store.h"
#include "tests/click_helpers.h"
#include "tests/test_utils.h"

namespace TestAiChatDock {

using TestClicks::click;
using TestClicks::find_button;
using TestClicks::find_first;
using TestClicks::find_where;

static Label *find_label(const Entity *in_from, const String &in_start) {
	return find_where<Label>(in_from, [&in_start](const Label *in_label) { return in_label->get_text().begins_with(in_start); });
}

// The dock with real keys, choice and link panel over an in-memory store, shown at the size of a side dock.
struct Chat {
	AiMemoryStore memory;
	AiUndo undo;
	AiCatalogue catalog;
	AiKeys keys;
	AiChoice choice;
	AiLinkService link;
	AiClientConfig clients;
	AiChatDock *dock;
	Button *gear;

	static AiLinkSetup make_setup(AiMemoryStore &in_memory_arg, const String &in_folder) {
		AiLinkSetup setup;
		setup.version = "1";
		setup.record_file = in_folder.path_join("link.json");
		AiLinkRecord::remove(setup.record_file);
		setup.store = in_memory_arg.get_store();
		setup.get_time = []() { return String("12:00:00"); };
		return setup;
	}

	explicit Chat(const String &in_folder) :
			undo([](const AiStep &) {}),
			catalog(undo),
			keys(memory.get_store(), [](const String &) { return String(); }),
			choice(memory.get_store()),
			link(catalog, make_setup(memory, in_folder)),
			clients(in_folder.path_join("home"), in_folder.path_join("settings"), "orblit", in_folder.path_join("project")) {
		DirAccess::make_dir_recursive_absolute(in_folder);
		dock = heap_new(AiChatDock(catalog, keys, choice, heap_new(AiLinkPanel(link, clients))));
		Stage::get_singleton()->get_root()->add_child(dock);
		dock->set_position(Point2(0, 0));
		dock->set_size(Size2(360, 600));
		MessageQueue::get_singleton()->flush();
		gear = find_where<Button>(dock, [](const Button *in_button) { return in_button->get_tooltip_text() == "Chat settings"; });
	}

	~Chat() {
		heap_delete(dock);
		// The dock registers its shortcut as a command, which makes the palette. Nothing else frees it here.
		heap_delete(EditorCommandPalette::get_singleton());
	}
};

TEST_CASE("[Stage][Editor][AiChat] A click on Send without a key says so and keeps the words") {
	Chat chat(TestUtils::get_temp_path("ai_chat_dock_send"));
	REQUIRE(chat.gear != nullptr);
	TextEdit *input = find_first<TextEdit>(chat.dock);
	REQUIRE(input != nullptr);
	input->set_text("Add a cube");

	click(find_button(chat.dock, "Send"));

	Label *fault = find_label(chat.dock, chat.choice.get_service().name + " has no key");
	REQUIRE(fault != nullptr);
	CHECK(fault->is_visible_in_stage());
	CHECK(input->get_text() == "Add a cube");

	SUBCASE("a click on New chat clears the conversation") {
		Button *fresh = find_button(chat.dock, "New chat");
		REQUIRE(fresh != nullptr);
		CHECK_FALSE(fresh->is_disabled());
		click(fresh);
		CHECK(find_label(chat.dock, chat.choice.get_service().name + " has no key") == nullptr);
		CHECK(find_label(chat.dock, "Ask for a scene")->is_visible_in_stage());
		CHECK(fresh->is_disabled());
	}
}

TEST_CASE("[Stage][Editor][AiChat] The gear swaps the chat for the settings and back") {
	Chat chat(TestUtils::get_temp_path("ai_chat_dock_gear"));
	REQUIRE(chat.gear != nullptr);
	Button *send = find_button(chat.dock, "Send");
	Label *service = find_label(chat.dock, "Service");
	REQUIRE(send != nullptr);
	REQUIRE(service != nullptr);
	CHECK(send->is_visible_in_stage());
	CHECK_FALSE(service->is_visible_in_stage());

	click(chat.gear);
	CHECK(chat.gear->is_pressed());
	CHECK(service->is_visible_in_stage());
	CHECK_FALSE(send->is_visible_in_stage());

	click(chat.gear);
	CHECK_FALSE(service->is_visible_in_stage());
	CHECK(send->is_visible_in_stage());
}

TEST_CASE("[Stage][Editor][AiChat] Clicks on a key row show the key and clear it") {
	Chat chat(TestUtils::get_temp_path("ai_chat_dock_key"));
	const AiService first = AiServices::get_all()[0];
	REQUIRE(chat.keys.set_key(first, "sk-abc") == OK);
	click(chat.gear);
	Button *show = find_button(chat.dock, "Show");
	Button *clear = find_button(chat.dock, "Clear");
	REQUIRE(show != nullptr);
	REQUIRE(clear != nullptr);
	LineEdit *edit = Object::cast_to<LineEdit>(show->get_parent()->get_child(0));
	REQUIRE(edit != nullptr);
	CHECK(edit->get_text() == "sk-abc");
	CHECK(edit->is_secret());

	click(show);
	CHECK_FALSE(edit->is_secret());
	click(show);
	CHECK(edit->is_secret());

	click(clear);
	CHECK(chat.keys.get_stored_key(first).is_empty());
	CHECK(edit->get_text().is_empty());
}

TEST_CASE("[Stage][Editor][AiChat] A click on the link switch in the settings lights the dot") {
	Chat chat(TestUtils::get_temp_path("ai_chat_dock_dot"));
	AiStatusDot *dot = find_first<AiStatusDot>(chat.dock);
	REQUIRE(dot != nullptr);
	CHECK(dot->get_state() == AiLinkState::OFF);

	click(chat.gear);
	CheckButton *on_switch = find_first<CheckButton>(chat.dock);
	REQUIRE(on_switch != nullptr);
	click(on_switch);
	CHECK(dot->get_state() == AiLinkState::LISTENING);

	click(on_switch);
	CHECK(dot->get_state() == AiLinkState::OFF);
}

} // namespace TestAiChatDock

#endif // TOOLS_ENABLED
