/**************************************************************************/
/*  rts_production_queue.h                                                */

#pragma once

#include "rts_economy.h"

// What a structure is making, oldest first, at most five at a time. The team pays a little each step as the work grows,
// and the work waits while the team is short. A cancel gives back what was paid so far.
//
// An item is a number the caller gives meaning to, such as an index into the list of what a structure can make.
class RtsProductionQueue final {
public:
	static constexpr int MAX_ITEMS = 5;

private:
	struct Item {
		int what = 0;
		float build_time = 0.0f;
		RtsCost cost;
		float progress = 0.0f;
	};

	// Float sums drift, so a payment may be short by a hair and an item may end a hair short of done.
	static constexpr float AFFORD_SLACK = 0.001f;
	static constexpr float DONE_SLACK = 0.0001f;

	LocalVector<Item> items;
	int finished = -1;
	bool stalled = false;

	// MSVC reports a divide by 0 here after inlining a build time it cannot see is positive.
	ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
	static float get_share(const Item &p_item, float p_delta) {
		const float remaining = 1.0f - p_item.progress;
		const float wanted = p_item.build_time <= 0.0f ? remaining : MAX(p_delta, 0.0f) / p_item.build_time;
		const float share = MIN(wanted, remaining);
		return remaining - share < DONE_SLACK ? remaining : share;
	}
	ORBLIT_MSVC_WARNING_POP

	static bool can_pay(const RtsCost &p_cost, float p_share, const RtsEconomy &p_economy) {
		for (const RtsAmount &entry : p_cost) {
			if (p_economy.get_amount(entry.resource) + AFFORD_SLACK < entry.amount * p_share) {
				return false;
			}
		}
		return true;
	}

public:
	// Ignored when the queue is full. A build time of zero or less means done in one step.
	void enqueue(int p_what, float p_build_time, const RtsCost &p_cost) {
		if (is_full()) {
			return;
		}
		Item item;
		item.what = p_what;
		item.build_time = Math::is_finite(p_build_time) ? MAX(p_build_time, 0.0f) : 0.0f;
		item.cost = p_cost;
		items.push_back(item);
	}

	// Works on the first item only. A step ends with at most one item done, and it leaves the queue.
	// shortcut: time left over from a step that finishes an item is not carried to the next one.
	void advance(RtsEconomy &r_economy, float p_delta) {
		finished = -1;
		stalled = false;
		if (items.is_empty()) {
			return;
		}
		Item &item = items[0];
		const float share = get_share(item, p_delta);
		if (!can_pay(item.cost, share, r_economy)) {
			stalled = true;
			return;
		}
		for (const RtsAmount &entry : item.cost) {
			r_economy.withdraw(entry.resource, entry.amount * share);
		}
		item.progress = MIN(item.progress + share, 1.0f);
		if (item.progress >= 1.0f) {
			finished = item.what;
			items.remove_at(0);
		}
	}

	// Gives back the share of the cost that the item has used up. An index that is not in the queue is ignored.
	void cancel(int p_index, RtsEconomy &r_economy) {
		if (p_index < 0 || p_index >= int(items.size())) {
			return;
		}
		const Item &item = items[p_index];
		for (const RtsAmount &entry : item.cost) {
			r_economy.deposit(entry.resource, entry.amount * item.progress);
		}
		items.remove_at(p_index);
	}

	// The item that was done in the last step, or -1. It reads the same until the next step.
	int get_finished() const { return finished; }
	// True when the last step could not pay and so made no progress.
	bool is_stalled() const { return stalled; }
	float get_progress() const { return items.is_empty() ? 0.0f : items[0].progress; }
	bool is_empty() const { return items.is_empty(); }
	bool is_full() const { return items.size() >= MAX_ITEMS; }
	int size() const { return items.size(); }
};
