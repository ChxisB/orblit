/**************************************************************************/
/*  tab_checks.h                                                          */

#pragma once

#include "scene/stage/canvas_item.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/scene/message_delivery.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

// Shared assertions for the TabBar and TabContainer tests. Both expose the same
// tab API and report the same signals.
//
// Every macro expands to plain CHECK calls, so a failure points at the test
// line that used the macro and each property is still one assertion.

#define EXPECT_TAB_COUNT(m_tabs, m_count) CHECK((m_tabs)->get_tab_count() == (m_count))
#define EXPECT_CURRENT_TAB(m_tabs, m_tab) CHECK((m_tabs)->get_current_tab() == (m_tab))
#define EXPECT_PREVIOUS_TAB(m_tabs, m_tab) CHECK((m_tabs)->get_previous_tab() == (m_tab))
#define EXPECT_TAB_TITLE(m_tabs, m_index, m_title) CHECK((m_tabs)->get_tab_title(m_index) == (m_title))

#define EXPECT_CURRENT_AND_PREVIOUS(m_tabs, m_current, m_previous) \
	do { \
		EXPECT_CURRENT_TAB(m_tabs, m_current); \
		EXPECT_PREVIOUS_TAB(m_tabs, m_previous); \
	} while (false)

#define EXPECT_TABS(m_tabs, m_count, m_current, m_previous) \
	do { \
		EXPECT_TAB_COUNT(m_tabs, m_count); \
		EXPECT_CURRENT_AND_PREVIOUS(m_tabs, m_current, m_previous); \
	} while (false)

// A tab that still has every default property except its title and tooltip.
#define EXPECT_PLAIN_TAB(m_tabs, m_index, m_title, m_tooltip) \
	do { \
		EXPECT_TAB_TITLE(m_tabs, m_index, m_title); \
		CHECK((m_tabs)->get_tab_tooltip(m_index) == (m_tooltip)); \
		CHECK((m_tabs)->get_tab_text_direction(m_index) == Control::TEXT_DIRECTION_INHERITED); \
		CHECK_FALSE((m_tabs)->is_tab_disabled(m_index)); \
		CHECK_FALSE((m_tabs)->is_tab_hidden(m_index)); \
	} while (false)

// A tab whose content is a control, with every default property except its
// title and tooltip.
#define EXPECT_PLAIN_CONTROL_TAB(m_tabs, m_index, m_control, m_title, m_tooltip) \
	do { \
		CHECK((m_tabs)->get_tab_control(m_index) == (m_control)); \
		CHECK((m_tabs)->get_tab_idx_from_control(m_control) == (m_index)); \
		EXPECT_TAB_TITLE(m_tabs, m_index, m_title); \
		CHECK((m_tabs)->get_tab_tooltip(m_index) == (m_tooltip)); \
		CHECK_FALSE((m_tabs)->is_tab_disabled(m_index)); \
		CHECK_FALSE((m_tabs)->is_tab_hidden(m_index)); \
	} while (false)

namespace TabChecks {

struct VisibilityEntry {
	const CanvasItem *item;
	bool expected_visible;
};

inline void expect_visibility(std::initializer_list<VisibilityEntry> in_entries, int in_test_line) {
	INFO("visibility checked at test line " << in_test_line);
	for (const VisibilityEntry &entry : in_entries) {
		CHECK(entry.item->is_visible() == entry.expected_visible);
	}
}

} // namespace TabChecks

// Checks each item against its expected visibility. Pass { item, visible } pairs.
#define EXPECT_VISIBILITY(...) TabChecks::expect_visibility(__VA_ARGS__, __LINE__)

// Selecting a tab reports `tab_selected` and `tab_changed` with its index.
#define EXPECT_TAB_SWITCHED(m_tab) \
	do { \
		SIGNAL_CHECK("tab_selected", { { m_tab } }); \
		SIGNAL_CHECK("tab_changed", { { m_tab } }); \
	} while (false)

#define EXPECT_TAB_CHANGED_ONLY(m_tab) \
	do { \
		SIGNAL_CHECK_FALSE("tab_selected"); \
		SIGNAL_CHECK("tab_changed", { { m_tab } }); \
	} while (false)

#define EXPECT_NO_TAB_SWITCH() \
	do { \
		SIGNAL_CHECK_FALSE("tab_selected"); \
		SIGNAL_CHECK_FALSE("tab_changed"); \
	} while (false)

#define DROP_TAB_SWITCH_SIGNALS() \
	do { \
		SIGNAL_DISCARD("tab_selected"); \
		SIGNAL_DISCARD("tab_changed"); \
	} while (false)

#define WATCH_TAB_SWITCH_SIGNALS(m_tabs) \
	do { \
		SIGNAL_WATCH(m_tabs, "tab_selected"); \
		SIGNAL_WATCH(m_tabs, "tab_changed"); \
	} while (false)

#define UNWATCH_TAB_SWITCH_SIGNALS(m_tabs) \
	do { \
		SIGNAL_UNWATCH(m_tabs, "tab_selected"); \
		SIGNAL_UNWATCH(m_tabs, "tab_changed"); \
	} while (false)

// Owns a tab bar or tab container and deletes it when the scope ends.
template <typename T>
class ScopedTabs {
	T *tabs = heap_new(T);

public:
	ScopedTabs() = default;
	~ScopedTabs() { heap_delete(tabs); }
	// The destructor deletes the tabs, so copying is deleted and moves are not declared.
	ScopedTabs(const ScopedTabs &) = delete;
	ScopedTabs &operator=(const ScopedTabs &) = delete;

	T *operator->() const { return tabs; }
	T *get() const { return tabs; }

	void attach() {
		Stage::get_singleton()->get_root()->add_child(tabs);
		deliver_messages();
	}
};

// Tabs whose two switch signals are reported to the signal watcher. The watcher is keyed by
// signal name only, so a second set of tabs in the same test must be a plain ScopedTabs.
template <typename T>
class WatchedTabs final : public ScopedTabs<T> {
public:
	WatchedTabs() { WATCH_TAB_SWITCH_SIGNALS(this->get()); }
	// ScopedTabs deletes copying and moving, so only the destructor is written here.
	~WatchedTabs() { UNWATCH_TAB_SWITCH_SIGNALS(this->get()); }
};
