/**************************************************************************/
/*  codesign_requirements.cpp                                             */

#include "codesign_requirements.h"

#include "core/os/time.h"

// The requirement language is a byte code in prefix order. Each token is a 32 bit
// big endian number, followed by its operands.

static constexpr uint32_t SET_MAGIC = 0xfade0c01;
static constexpr uint32_t REQUIREMENT_MAGIC = 0xfade0c00;
// Certificate dates count from the start of 2001.
static constexpr uint32_t EPOCH_2001 = 978307200;

enum class Operand {
	NONE,
	TEXT,
	DATE,
};

// The comparisons a key can be matched with, indexed by their code.
static const struct {
	const char *prefix;
	Operand operand;
	const char *suffix;
} MATCHES[] = {
	{ "exists", Operand::NONE, "" },
	{ "= ", Operand::TEXT, "" },
	{ "~ ", Operand::TEXT, "" },
	{ "= *", Operand::TEXT, "" },
	{ "= ", Operand::TEXT, "*" },
	{ "< ", Operand::TEXT, "" },
	{ "> ", Operand::TEXT, "" },
	{ "<= ", Operand::TEXT, "" },
	{ ">= ", Operand::TEXT, "" },
	{ "= ", Operand::DATE, "" },
	{ "< ", Operand::DATE, "" },
	{ "> ", Operand::DATE, "" },
	{ "<= ", Operand::DATE, "" },
	{ ">= ", Operand::DATE, "" },
	{ "absent", Operand::NONE, "" },
};

// Reads the operands of one requirement. It never reads past the blob, so a signature
// from a damaged or hostile binary cannot crash an export.
class RequirementReader {
	const PackedByteArray &blob;
	uint64_t at = 0;
	uint64_t end = 0;

	[[nodiscard]] uint32_t _word(uint64_t in_at) const {
		const uint8_t *in = blob.ptr() + in_at;
		return (uint32_t(in[0]) << 24) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 8) | uint32_t(in[3]);
	}
	// The length of the counted string at the read position, or -1 when it does not fit.
	[[nodiscard]] int64_t _counted_length() const;
	// Strings are padded to the next four byte boundary.
	void _skip_counted(uint32_t in_length) { at += 4 + in_length + (4 - in_length % 4) % 4; }

	void _certificate(String &r_out);
	void _quoted(String &r_out, const char *in_open, const char *in_close);
	void _hash(String &r_out);
	void _object_id(String &r_out);
	void _date(String &r_out);
	[[nodiscard]] bool _match(String &r_out);
	// The tokens that carry operands. Returns false for an unknown token or match.
	[[nodiscard]] bool _operand_token(uint32_t in_tag, String &r_token);
	// The token at the read position, as text. Returns false when the parse must stop.
	[[nodiscard]] bool _token(String &r_token);

public:
	RequirementReader(const PackedByteArray &in_blob, uint64_t in_at, uint64_t in_end) :
			blob(in_blob), at(in_at), end(in_end) {}

	// Reads every token. Returns false when one cannot be read.
	[[nodiscard]] bool read(Vector<String> &r_tokens);
};

int64_t RequirementReader::_counted_length() const {
	RETURN_VALUE_IF_MSG(at >= end || at + 4 > end, -1, "CodeSign/Requirements: Out of bounds.");
	const uint32_t length = _word(at);
	RETURN_VALUE_IF_MSG(at + 4 + length > end, -1, "CodeSign/Requirements: Out of bounds.");
	return length;
}

void RequirementReader::_certificate(String &r_out) {
	RETURN_IF_MSG(at >= end || at + 4 > end, "CodeSign/Requirements: Out of bounds.");
	const uint32_t slot = _word(at);
	r_out += "certificate ";
	if (slot == 0) {
		r_out += "leaf";
	} else if (slot == UINT32_MAX) {
		r_out += "root";
	} else {
		r_out += itos(int32_t(slot));
	}
	at += 4;
}

void RequirementReader::_quoted(String &r_out, const char *in_open, const char *in_close) {
	const int64_t length = _counted_length();
	if (length < 0) {
		return;
	}
	r_out += in_open + String::utf8((const char *)blob.ptr() + at + 4, length) + in_close;
	_skip_counted(length);
}

void RequirementReader::_hash(String &r_out) {
	const int64_t length = _counted_length();
	if (length < 0) {
		return;
	}
	r_out += "H\"" + String::hex_encode_buffer(blob.ptr() + at + 4, length) + "\"";
	_skip_counted(length);
}

// An object identifier: the first byte holds two numbers, the rest are base 128.
void RequirementReader::_object_id(String &r_out) {
	const int64_t length = _counted_length();
	if (length < 0) {
		return;
	}
	const uint64_t size = blob.size();
	uint64_t next = at + 4;
	RETURN_IF_MSG(next >= size, "CodeSign/Requirements: Out of bounds.");
	r_out += "[field." + itos(blob[next] / 40) + "." + itos(blob[next] % 40);
	next++;
	while (next < at + 4 + length) {
		uint32_t value = 0;
		uint8_t byte = 0;
		do {
			RETURN_IF_MSG(next >= size, "CodeSign/Requirements: Out of bounds.");
			byte = blob[next++];
			value = (value << 7) | (byte & 0x7F);
		} while (byte > 127);
		r_out += "." + itos(value);
	}
	r_out += "]";
	_skip_counted(length);
}

void RequirementReader::_date(String &r_out) {
	RETURN_IF_MSG(at >= end || at + 8 > end, "CodeSign/Requirements: Out of bounds.");
	const int64_t seconds = EPOCH_2001 + int64_t((uint64_t(_word(at)) << 32) | _word(at + 4));
	at += 8;
	r_out += "<" + Time::get_singleton()->get_datetime_string_from_unix_time(seconds, true) + " +0000>";
}

bool RequirementReader::_match(String &r_out) {
	RETURN_VALUE_IF_MSG(at >= end || at + 4 > end, false, "CodeSign/Requirements: Out of bounds.");
	const uint32_t code = _word(at);
	at += 4;
	if (code >= std_size(MATCHES)) {
		return false;
	}
	r_out += MATCHES[code].prefix;
	if (MATCHES[code].operand == Operand::TEXT) {
		_quoted(r_out, "\"", "\"");
	} else if (MATCHES[code].operand == Operand::DATE) {
		_date(r_out);
	}
	r_out += MATCHES[code].suffix;
	return true;
}

bool RequirementReader::_operand_token(uint32_t in_tag, String &r_token) {
	switch (in_tag) {
		case 0x2: {
			r_token = "identifier ";
			_quoted(r_token, "\"", "\"");
		} break;
		case 0x4: {
			_certificate(r_token);
			r_token += " ";
			_hash(r_token);
		} break;
		case 0x5: {
			r_token = "info";
			_quoted(r_token, "[", "]");
			r_token += " = ";
			_quoted(r_token, "\"", "\"");
		} break;
		case 0x8: {
			r_token = "cdhash ";
			_hash(r_token);
		} break;
		case 0xA: {
			r_token = "info";
			_quoted(r_token, "[", "]");
			r_token += " ";
			return _match(r_token);
		}
		case 0xB: {
			_certificate(r_token);
			_quoted(r_token, "[", "]");
			r_token += " ";
			return _match(r_token);
		}
		case 0xC: {
			_certificate(r_token);
			r_token += " trusted";
		} break;
		case 0xE: {
			_certificate(r_token);
			_object_id(r_token);
			r_token += " ";
			return _match(r_token);
		}
		default: {
			return false;
		}
	}
	return true;
}

bool RequirementReader::_token(String &r_token) {
	// The tokens without operands.
	static const char *WORDS[16] = { "false", "true", nullptr, "anchor apple", nullptr, nullptr, "and", "or", nullptr, "!", nullptr, nullptr, nullptr, "anchor trusted", nullptr, "anchor apple generic" };

	RETURN_VALUE_IF_MSG(at + 4 > end, false, "CodeSign/Requirements: Out of bounds.");
	const uint32_t tag = _word(at);
	at += 4;
	RETURN_VALUE_IF_MSG(tag >= std_size(WORDS), false, "CodeSign/Requirements: Invalid requirement token.");
	if (WORDS[tag]) {
		r_token = WORDS[tag];
		return true;
	}
	const bool has_match = tag == 0xA || tag == 0xB || tag == 0xE;
	const bool ok = _operand_token(tag, r_token);
	RETURN_VALUE_IF_MSG(!ok && has_match, false, "CodeSign/Requirements: Unsupported match suffix.");
	return ok;
}

bool RequirementReader::read(Vector<String> &r_tokens) {
	while (at < end) {
		String token;
		if (!_token(token)) {
			return false;
		}
		r_tokens.push_back(token);
	}
	return true;
}

// Turns prefix order into infix. Reading from the back, each operator finds its two
// operands on the stack. Returns an empty string when the tokens do not form one.
static String _to_infix(const Vector<String> &in_tokens) {
	Vector<String> stack;
	for (int i = in_tokens.size() - 1; i >= 0; i--) {
		const String &token = in_tokens[i];
		if (token != "and" && token != "or") {
			stack.push_back(token);
			continue;
		}
		if (stack.size() < 2) {
			return String();
		}
		const String left = stack[stack.size() - 1];
		const String right = stack[stack.size() - 2];
		stack.resize(stack.size() - 1);
		stack.write[stack.size() - 1] = "(" + left + " " + token + " " + right + ")";
	}
	return stack.size() == 1 ? stack[0] : String();
}

static uint32_t _be32(const PackedByteArray &in_blob, uint64_t in_at) {
	const uint8_t *in = in_blob.ptr() + in_at;
	return (uint32_t(in[0]) << 24) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 8) | uint32_t(in[3]);
}

// Reads the requirement that starts at in_offset into one line. Empty when it cannot.
static String _read_requirement(const PackedByteArray &in_blob, uint32_t in_kind, uint32_t in_offset) {
	static const char *KINDS[] = { "host", "guest", "designated", "library", "plugin" };
	RETURN_VALUE_IF_MSG(in_kind < 1 || in_kind > std_size(KINDS), String(), "CodeSign/Requirements: Invalid requirement type.");

	const uint32_t size = _be32(in_blob, in_offset + 4);
	RETURN_VALUE_IF_MSG(_be32(in_blob, in_offset) != REQUIREMENT_MAGIC, String(), "CodeSign/Requirements: Invalid requirement magic.");
	RETURN_VALUE_IF_MSG(_be32(in_blob, in_offset + 8) != 1, String(), "CodeSign/Requirements: Invalid requirement version.");
	const uint64_t end = uint64_t(in_offset) + size;
	RETURN_VALUE_IF_MSG(end > uint64_t(in_blob.size()), String(), "CodeSign/Requirements: Out of bounds.");

	RequirementReader reader(in_blob, uint64_t(in_offset) + 12, end);
	Vector<String> tokens;
	if (!reader.read(tokens)) {
		return String();
	}
	const String expression = _to_infix(tokens);
	RETURN_VALUE_IF_MSG(expression.is_empty(), String(), "CodeSign/Requirements: Invalid token sequence.");
	return String(KINDS[in_kind - 1]) + " => " + expression;
}

Vector<String> codesign_parse_requirements(const PackedByteArray &in_blob) {
	Vector<String> lines;
	const uint64_t size = in_blob.size();
	RETURN_VALUE_IF_MSG(size < 12, lines, "CodeSign/Requirements: Blob is too small.");
	RETURN_VALUE_IF_MSG(_be32(in_blob, 0) != SET_MAGIC, lines, "CodeSign/Requirements: Invalid set magic.");
	RETURN_VALUE_IF_MSG(_be32(in_blob, 4) != size, lines, "CodeSign/Requirements: Invalid set size.");
	const uint32_t count = _be32(in_blob, 8);

	// The index holds a type and an offset for each requirement.
	for (uint64_t i = 0; i < count; i++) {
		const uint64_t entry = 12 + i * 8;
		RETURN_VALUE_IF_MSG(entry + 8 > size, lines, "CodeSign/Requirements: Out of bounds.");
		const uint32_t offset = _be32(in_blob, entry + 4);
		RETURN_VALUE_IF_MSG(uint64_t(offset) + 12 >= size, lines, "CodeSign/Requirements: Invalid requirement offset.");
		const String line = _read_requirement(in_blob, _be32(in_blob, entry), offset);
		if (line.is_empty()) {
			return lines;
		}
		lines.push_back(line);
	}
	return lines;
}
