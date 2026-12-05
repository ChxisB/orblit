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
	static String clean_name(const String &in_name_arg);

	bool can_add_player(int in_id_arg) const;
	void add_player(int in_id_arg, const String &in_name_arg);
	void remove_player(int in_id_arg);
	void set_ready(int in_id_arg, bool in_ready);

	bool can_start() const;
	void start();

	bool has_player(int in_id_arg) const;
	Player get_player(int in_id_arg) const;
	int get_player_count() const;
	Vector<int> get_ids() const;
	bool is_started() const;

	// The players as `[[id, name, ready], ...]` in id order, and the started flag.
	Variant to_variant() const;
	// Returns false and leaves `out_lobby` alone when `in_value` is not a lobby.
	static bool from_variant(const Variant &in_value, NetworkLobby &out_lobby);

	// What turns this lobby into `in_next`: players that left, players that
	// joined, ready flags that moved, then the start. Each group is in id order.
	Vector<Change> changes_to(const NetworkLobby &in_next) const;
};
