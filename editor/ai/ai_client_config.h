/**************************************************************************/
/*  ai_client_config.h                                                    */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/dictionary.h"

// An assistant program that can start the editor's tool server. A client with a file has its entry written there. A
// client with no file we can write has a command the person pastes into a terminal.
struct AiClient {
	enum Base {
		HOME,
		SETTINGS,
	};

	String name;
	Base base = HOME;
	// Where the client keeps its file under the base folder, or empty when it has none.
	String file;
	// The key that holds the client's servers in its file.
	String root_key;
	// The command to paste for a client with no file. {0} stands for the editor's own command line.
	String paste_command;
};

// Writes and removes the entry that lets an assistant client start the editor's tool server for one project. The entry
// holds the command only. The link token stays in the record of the signed in person, so a client file never holds a
// secret.
class AiClientConfig {
	String home;
	String settings;
	String program;
	String project;

	Vector<String> _get_arguments() const;
	Dictionary _get_entry() const;
	static Dictionary _load(const AiClient &in_client, const String &in_file, String &out_fault);
	static Dictionary _get_servers(const Dictionary &in_root, const AiClient &in_client, String &out_fault);
	static String _save(const String &in_file, const Dictionary &in_root);
	static String _refuse(const AiClient &in_client, const String &in_why);

public:
	static const char *ENTRY_NAME;

	// The folders are the person's home and the folder for application settings. The program starts the editor, and
	// the project is the full path of the folder the client opens it with.
	AiClientConfig(const String &in_home, const String &in_settings, const String &in_program, const String &in_project) :
			home(in_home), settings(in_settings), program(in_program), project(in_project) {}

	static Vector<AiClient> get_clients();

	// The full command line that starts the server, quoted for a terminal.
	String get_command_line() const;
	// What the person pastes into a terminal for a client with no file, or the plain command line.
	String get_paste_text(const AiClient &in_client) const;
	// The client's file, or an empty string when it has none or its folder is not a full path.
	String get_file(const AiClient &in_client) const;
	// Whether the client's file already holds this entry. A file that cannot be read says no.
	bool is_connected(const AiClient &in_client) const;

	// Each of these gives the words that say why nothing was changed, or an empty string when it worked.
	// Puts the entry in the client's file and keeps every other entry. It makes the file when there is none.
	String connect(const AiClient &in_client);
	// Takes this entry out of the client's file. A missing file or entry is already done, and an entry for another
	// project stays.
	String disconnect(const AiClient &in_client);

	static String get_posix_quoted(const String &in_text);
	static String get_windows_quoted(const String &in_text);
};
