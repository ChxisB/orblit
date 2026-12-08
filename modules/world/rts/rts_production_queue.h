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
	static float get_share(const Item &in_item, float in_delta_arg) {
		const float remaining = 1.0f - in_item.progress;
		const float wanted = in_item.build_time <= 0.0f ? remaining : MAX(in_delta_arg, 0.0f) / in_item.build_time;
		const float share = MIN(wanted, remaining);
		return remaining - share < DONE_SLACK ? remaining : share;
	}
	ORBLIT_MSVC_WARNING_POP

	static bool can_pay(const RtsCost &in_cost, float in_share, const RtsEconomy &in_economy) {
		for (const RtsAmount &entry : in_cost) {
			if (in_economy.get_amount(entry.resource) + AFFORD_SLACK < entry.amount * in_share) {
				return false;
			}
		}
		return true;
	}

public:
	// Ignored when the queue is full. A build time of zero or less means done in one step.
	void enqueue(int in_what, float in_build_time, const RtsCost &in_cost) {
		if (is_full()) {
			return;
		}
		Item item;
		item.what = in_what;
		item.build_time = Math::is_finite(in_build_time) ? MAX(in_build_time, 0.0f) : 0.0f;
		item.cost = in_cost;
		items.push_back(item);
	}

	// Works on the first item only. A step ends with at most one item done, and it leaves the queue.
	// shortcut: time left over from a step that finishes an item is not carried to the next one.
	void advance(RtsEconomy &out_economy, float in_delta_arg) {
		finished = -1;
		stalled = false;
		if (items.is_empty()) {
			return;
		}
		Item &item = items[0];
		const float share = get_share(item, in_delta_arg);
		if (!can_pay(item.cost, share, out_economy)) {
			stalled = true;
			return;
		}
		for (const RtsAmount &entry : item.cost) {
			out_economy.withdraw(entry.resource, entry.amount * share);
		}
		item.progress = MIN(item.progress + share, 1.0f);
		if (item.progress >= 1.0f) {
			finished = item.what;
			items.remove_at(0);
		}
	}

	// Gives back the share of the cost that the item has used up. An index that is not in the queue is ignored.
	void cancel(int in_index, RtsEconomy &out_economy) {
		if (in_index < 0 || in_index >= int(items.size())) {
			return;
		}
		const Item &item = items[in_index];
		for (const RtsAmount &entry : item.cost) {
			out_economy.deposit(entry.resource, entry.amount * item.progress);
		}
		items.remove_at(in_index);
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
