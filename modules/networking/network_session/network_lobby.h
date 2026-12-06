/**************************************************************************/
/*  network_lobby.h                                                       */

#pragma once

#include "core/containers/hash_map.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// The players of one match, with a ready flag each. The host owns the lobby
// and sends it whole to every peer after each change, so a lost or repeated
// message cannot leave peers disagreeing. A lobby read from the network is
// checked in `from_variant`, because a peer can send anything.
class NetworkLobby {
public:
	static constexpr int MAX_PLAYERS = 256;
	static constexpr int MAX_NAME_LENGTH = 32;

	struct Player {
		String name;
		bool ready = false;
	};

	enum ChangeKind {
		CHANGE_JOINED,
		CHANGE_LEFT,
		CHANGE_READY,
		CHANGE_STARTED,
	};

	struct Change {
		ChangeKind kind;
		int id = 0;
	};

private:
	HashMap<int, Player> players;
	bool started = false;

public:
	static String clean_name(const String &p_name);

	bool can_add_player(int p_id) const;
	void add_player(int p_id, const String &p_name);
	void remove_player(int p_id);
	void set_ready(int p_id, bool p_ready);

	bool can_start() const;
	void start();

	bool has_player(int p_id) const;
	Player get_player(int p_id) const;
	int get_player_count() const;
	Vector<int> get_ids() const;
	bool is_started() const;

	// The players as `[[id, name, ready], ...]` in id order, and the started flag.
	Variant to_variant() const;
	// Returns false and leaves `r_lobby` alone when `p_value` is not a lobby.
	static bool from_variant(const Variant &p_value, NetworkLobby &r_lobby);

	// What turns this lobby into `p_next`: players that left, players that
	// joined, ready flags that moved, then the start. Each group is in id order.
	Vector<Change> changes_to(const NetworkLobby &p_next) const;
};
