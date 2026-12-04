/**************************************************************************/
/*  plist.cpp                                                             */

#include "plist.h"

#include "core/crypto/crypto_core.h"
#include "core/os/time.h"

PList::PLNodeType PListNode::get_type() const {
	return data_type;
}

Variant PListNode::get_value() const {
	switch (data_type) {
		case PList::PL_NODE_TYPE_NIL: {
			return Variant();
		} break;
		case PList::PL_NODE_TYPE_STRING: {
			return String::utf8(data_string.get_data());
		} break;
		case PList::PL_NODE_TYPE_ARRAY: {
			Array arr;
			for (const Ref<PListNode> &E : data_array) {
				arr.push_back(E);
			}
			return arr;
		} break;
		case PList::PL_NODE_TYPE_DICT: {
			Dictionary dict;
			for (const KeyValue<String, Ref<PListNode>> &E : data_dict) {
				dict[E.key] = E.value;
			}
			return dict;
		} break;
		case PList::PL_NODE_TYPE_BOOLEAN: {
			return data_bool;
		} break;
		case PList::PL_NODE_TYPE_INTEGER: {
			return data_int;
		} break;
		case PList::PL_NODE_TYPE_REAL: {
			return data_real;
		} break;
		case PList::PL_NODE_TYPE_DATA: {
			int strlen = data_string.length();

			size_t arr_len = 0;
			Vector<uint8_t> buf;
			{
				buf.resize(strlen / 4 * 3 + 1);
				uint8_t *w = buf.ptrw();

				RETURN_VALUE_IF(CryptoCore::b64_decode(&w[0], buf.size(), &arr_len, (unsigned char *)data_string.get_data(), strlen) != OK, Vector<uint8_t>());
			}
			buf.resize(arr_len);
			return buf;
		} break;
		case PList::PL_NODE_TYPE_DATE: {
			return String(data_string.get_data());
		} break;
	}
	return Variant();
}

Ref<PListNode> PListNode::new_node(const Variant &in_value) {
	Ref<PListNode> node;
	node.instantiate();

	switch (in_value.get_type()) {
		case Variant::NIL: {
			node->data_type = PList::PL_NODE_TYPE_NIL;
		} break;
		case Variant::BOOL: {
			node->data_type = PList::PL_NODE_TYPE_BOOLEAN;
			node->data_bool = in_value;
		} break;
		case Variant::INT: {
			node->data_type = PList::PL_NODE_TYPE_INTEGER;
			node->data_int = in_value;
		} break;
		case Variant::FLOAT: {
			node->data_type = PList::PL_NODE_TYPE_REAL;
			node->data_real = in_value;
		} break;
		case Variant::STRING_NAME:
		case Variant::STRING: {
			node->data_type = PList::PL_NODE_TYPE_STRING;
			node->data_string = in_value.operator String().utf8();
		} break;
		case Variant::DICTIONARY: {
			node->data_type = PList::PL_NODE_TYPE_DICT;
			Dictionary dict = in_value;
			const Variant *next = dict.next(nullptr);
			while (next) {
				Ref<PListNode> sub_node = dict[*next];
				RETURN_VALUE_IF_MSG(sub_node.is_null(), Ref<PListNode>(), "Invalid dictionary element, should be PListNode.");
				node->data_dict[*next] = sub_node;
				next = dict.next(next);
			}
		} break;
		case Variant::ARRAY: {
			node->data_type = PList::PL_NODE_TYPE_ARRAY;
			Array ar = in_value;
			for (int i = 0; i < ar.size(); i++) {
				Ref<PListNode> sub_node = ar[i];
				RETURN_VALUE_IF_MSG(sub_node.is_null(), Ref<PListNode>(), "Invalid array element, should be PListNode.");
				node->data_array.push_back(sub_node);
			}
		} break;
		case Variant::PACKED_BYTE_ARRAY: {
			node->data_type = PList::PL_NODE_TYPE_DATA;
			PackedByteArray buf = in_value;
			node->data_string = CryptoCore::b64_encode_str(buf.ptr(), buf.size()).utf8();
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<PListNode>(), "Unsupported data type.");
		} break;
	}
	return node;
}

Ref<PListNode> PListNode::new_array() {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_ARRAY;
	return node;
}

Ref<PListNode> PListNode::new_dict() {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_DICT;
	return node;
}

Ref<PListNode> PListNode::new_string(const String &in_string_arg) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_STRING;
	node->data_string = in_string_arg.utf8();
	return node;
}

Ref<PListNode> PListNode::new_data(const String &in_string_arg) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_DATA;
	node->data_string = in_string_arg.utf8();
	return node;
}

Ref<PListNode> PListNode::new_date(const String &in_string_arg) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_DATE;
	node->data_string = in_string_arg.utf8();
	node->data_real = (double)Time::get_singleton()->get_unix_time_from_datetime_string(in_string_arg) - 978307200.0;
	return node;
}

Ref<PListNode> PListNode::new_bool(bool in_bool) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_BOOLEAN;
	node->data_bool = in_bool;
	return node;
}

Ref<PListNode> PListNode::new_int(int64_t in_int) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_INTEGER;
	node->data_int = in_int;
	return node;
}

Ref<PListNode> PListNode::new_real(double in_real) {
	Ref<PListNode> node = heap_new(PListNode());
	RETURN_VALUE_IF(node.is_null(), Ref<PListNode>());
	node->data_type = PList::PLNodeType::PL_NODE_TYPE_REAL;
	node->data_real = in_real;
	return node;
}

bool PListNode::push_subnode(const Ref<PListNode> &in_node_arg, const String &in_key) {
	RETURN_VALUE_IF(in_node_arg.is_null(), false);
	if (data_type == PList::PLNodeType::PL_NODE_TYPE_DICT) {
		RETURN_VALUE_IF(in_key.is_empty(), false);
		RETURN_VALUE_IF(data_dict.has(in_key), false);
		data_dict[in_key] = in_node_arg;
		return true;
	} else if (data_type == PList::PLNodeType::PL_NODE_TYPE_ARRAY) {
		data_array.push_back(in_node_arg);
		return true;
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "PList: Invalid parent node type, should be DICT or ARRAY.");
	}
}

uint8_t PListNode::_get_len_octets(size_t in_size_arg) {
	uint8_t len_octets = 0;
	if (in_size_arg <= 0xFF) {
		len_octets = 1;
	} else if (in_size_arg <= 0xFFFF) {
		len_octets = 2;
	} else if (in_size_arg <= 0xFFFFFF) {
		len_octets = 3;
	} else if (in_size_arg <= 0xFFFFFFFF) {
		len_octets = 4;
	} else {
		RETURN_VALUE_AFTER_ERROR_MSG(0, "PList: Data is too big for ASN.1 serializer, should be < 4 GiB.");
	}
	return len_octets;
}

int PListNode::_asn1_size_len(size_t in_size_arg) {
	uint8_t len_octets = _get_len_octets(in_size_arg);
	if (len_octets > 1 || in_size_arg >= 0x80) {
		return len_octets + 1;
	} else {
		return 1;
	}
}

void PListNode::_store_asn1_size(PackedByteArray &in_stream, size_t in_size_arg) {
	uint8_t len_octets = _get_len_octets(in_size_arg);

	if (len_octets > 1 || in_size_arg >= 0x80) {
		in_stream.push_back(0x80 + len_octets);
	}
	for (int i = len_octets - 1; i >= 0; i--) {
		uint8_t x = (in_size_arg >> i * 8) & 0xFF;
		in_stream.push_back(x);
	}
}

size_t PListNode::_get_asn1_size() const {
	// Get size of all data, excluding type and size information.
	switch (data_type) {
		case PList::PLNodeType::PL_NODE_TYPE_NIL: {
			return 2;
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DATA:
		case PList::PLNodeType::PL_NODE_TYPE_DATE: {
			RETURN_VALUE_AFTER_ERROR_MSG(0, "PList: DATE and DATA nodes are not supported by ASN.1 serialization.");
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_STRING: {
			size_t len = data_string.length();
			len += _asn1_size_len(len) + 1;
			return len;
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_BOOLEAN: {
			return _asn1_size_len(1) + 1 + 1;
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_INTEGER:
		case PList::PLNodeType::PL_NODE_TYPE_REAL: {
			return _asn1_size_len(4) + 1 + 4;
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_ARRAY: {
			size_t size = 0;
			for (int i = 0; i < data_array.size(); i++) {
				size += data_array[i]->_get_asn1_size();
			}
			size += _asn1_size_len(size) + 1;
			return size;
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DICT: {
			size_t size = 0;
			for (const KeyValue<String, Ref<PListNode>> &E : data_dict) {
				CharString cs = E.key.utf8();
				uint32_t str_size = cs.length();

				size_t seq_size = E.value->_get_asn1_size() + str_size + 1 + str_size;
				size += 1 + _asn1_size_len(seq_size) + seq_size;
			}
			size += 1 + _asn1_size_len(size);
			return size;
		} break;
		default: {
			return 0;
		} break;
	}
}

bool PListNode::store_asn1(PackedByteArray &in_stream) const {
	// Convert to binary ASN1 stream.
	bool valid = true;
	switch (data_type) {
		case PList::PLNodeType::PL_NODE_TYPE_NIL: {
			in_stream.push_back(0x05);
			in_stream.push_back(0x00);
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DATE:
		case PList::PLNodeType::PL_NODE_TYPE_DATA: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "PList: DATE and DATA nodes are not supported by ASN.1 serialization.");
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_STRING: {
			in_stream.push_back(0x0C);
			_store_asn1_size(in_stream, data_string.size());
			for (int i = 0; i < data_string.size(); i++) {
				in_stream.push_back(data_string[i]);
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_BOOLEAN: {
			in_stream.push_back(0x01);
			_store_asn1_size(in_stream, 1);
			if (data_bool) {
				in_stream.push_back(0xFF);
			} else {
				in_stream.push_back(0x00);
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_INTEGER: {
			in_stream.push_back(0x02);
			_store_asn1_size(in_stream, 4);
			for (int i = 4; i >= 0; i--) {
				uint8_t x = (data_int >> i * 8) & 0xFF;
				in_stream.push_back(x);
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_REAL: {
			in_stream.push_back(0x03);
			_store_asn1_size(in_stream, 4);
			for (int i = 4; i >= 0; i--) {
				uint8_t x = (data_int >> i * 8) & 0xFF;
				in_stream.push_back(x);
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_ARRAY: {
			in_stream.push_back(0x30); // Sequence.
			size_t size = 0;
			for (int i = 0; i < data_array.size(); i++) {
				size += data_array[i]->_get_asn1_size();
			}
			_store_asn1_size(in_stream, size);
			for (int i = 0; i < data_array.size(); i++) {
				valid = valid && data_array[i]->store_asn1(in_stream);
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DICT: {
			in_stream.push_back(0x31); // Set.
			size_t size = 0;
			for (const KeyValue<String, Ref<PListNode>> &E : data_dict) {
				CharString cs = E.key.utf8();
				uint32_t str_size = cs.length();

				size_t seq_size = E.value->_get_asn1_size() + str_size + 1 + _asn1_size_len(str_size);
				size += 1 + _asn1_size_len(seq_size) + seq_size;
			}
			_store_asn1_size(in_stream, size);
			for (const KeyValue<String, Ref<PListNode>> &E : data_dict) {
				CharString cs = E.key.utf8();
				uint32_t str_size = cs.length();

				// Sequence.
				in_stream.push_back(0x30);
				size_t seq_size = E.value->_get_asn1_size() + str_size + 1 + _asn1_size_len(str_size);
				_store_asn1_size(in_stream, seq_size);
				// Key.
				in_stream.push_back(0x0C);
				_store_asn1_size(in_stream, str_size);
				for (uint32_t i = 0; i < str_size; i++) {
					in_stream.push_back(cs[i]);
				}
				// Value.
				valid = valid && E.value->store_asn1(in_stream);
			}
		} break;
	}
	return valid;
}

void PListNode::store_text(String &in_stream, uint8_t in_indent_arg) const {
	// Convert to text XML stream.
	switch (data_type) {
		case PList::PLNodeType::PL_NODE_TYPE_NIL: {
			// Nothing to store.
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DATA: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<data>\n";
			in_stream += String("\t").repeat(in_indent_arg);
			// Data should be Base64 (i.e. ASCII only).
			in_stream += String::ascii(data_string) + "\n";
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "</data>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DATE: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<date>";
			// Data should be ISO 8601 (i.e. ASCII only).
			in_stream += String::ascii(data_string);
			in_stream += "</date>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_STRING: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<string>";
			in_stream += String::utf8(data_string);
			in_stream += "</string>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_BOOLEAN: {
			in_stream += String("\t").repeat(in_indent_arg);
			if (data_bool) {
				in_stream += "<true/>\n";
			} else {
				in_stream += "<false/>\n";
			}
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_INTEGER: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<integer>";
			in_stream += itos(data_int);
			in_stream += "</integer>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_REAL: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<real>";
			in_stream += rtos(data_real);
			in_stream += "</real>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_ARRAY: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<array>\n";
			for (int i = 0; i < data_array.size(); i++) {
				data_array[i]->store_text(in_stream, in_indent_arg + 1);
			}
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "</array>\n";
		} break;
		case PList::PLNodeType::PL_NODE_TYPE_DICT: {
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "<dict>\n";
			for (const KeyValue<String, Ref<PListNode>> &E : data_dict) {
				in_stream += String("\t").repeat(in_indent_arg + 1);
				in_stream += "<key>";
				in_stream += E.key;
				in_stream += "</key>\n";
				E.value->store_text(in_stream, in_indent_arg + 1);
			}
			in_stream += String("\t").repeat(in_indent_arg);
			in_stream += "</dict>\n";
		} break;
	}
}

/*************************************************************************/

PList::PList() {
	root = PListNode::new_dict();
}

PList::PList(const String &in_string_arg) {
	String err_str;
	bool ok = load_string(in_string_arg, err_str);
	RETURN_IF_MSG(!ok, vformat("PList: %s.", err_str));
}

uint64_t PList::read_bplist_var_size_int(Ref<FileAccess> in_file, uint8_t in_size_arg) {
	uint64_t pos = in_file->get_position();
	uint64_t ret = 0;
	switch (in_size_arg) {
		case 1: {
			ret = in_file->get_8();
		} break;
		case 2: {
			ret = BSWAP16(in_file->get_16());
		} break;
		case 3: {
			ret = BSWAP32(in_file->get_32() & 0x00FFFFFF);
		} break;
		case 4: {
			ret = BSWAP32(in_file->get_32());
		} break;
		case 5: {
			ret = BSWAP64(in_file->get_64() & 0x000000FFFFFFFFFF);
		} break;
		case 6: {
			ret = BSWAP64(in_file->get_64() & 0x0000FFFFFFFFFFFF);
		} break;
		case 7: {
			ret = BSWAP64(in_file->get_64() & 0x00FFFFFFFFFFFFFF);
		} break;
		case 8: {
			ret = BSWAP64(in_file->get_64());
		} break;
		default: {
			ret = 0;
		}
	}
	in_file->seek(pos + in_size_arg);

	return ret;
}

Ref<PListNode> PList::read_bplist_obj(Ref<FileAccess> in_file, uint64_t in_offset_idx) {
	Ref<PListNode> node;
	node.instantiate();

	uint64_t ot_off = trailer.offset_table_start + in_offset_idx * trailer.offset_size;
	in_file->seek(ot_off);
	uint64_t marker_off = read_bplist_var_size_int(in_file, trailer.offset_size);
	RETURN_VALUE_IF_MSG(marker_off == 0, Ref<PListNode>(), "Invalid marker size.");

	in_file->seek(marker_off);
	uint8_t marker = in_file->get_8();
	uint8_t marker_type = marker & 0xF0;
	uint64_t marker_size = marker & 0x0F;

	switch (marker_type) {
		case 0x00: {
			if (marker_size == 0x00) {
				node->data_type = PL_NODE_TYPE_NIL;
			} else if (marker_size == 0x08) {
				node->data_type = PL_NODE_TYPE_BOOLEAN;
				node->data_bool = false;
			} else if (marker_size == 0x09) {
				node->data_type = PL_NODE_TYPE_BOOLEAN;
				node->data_bool = true;
			} else {
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<PListNode>(), "Invalid nil/bool marker value.");
			}
		} break;
		case 0x10: {
			node->data_type = PL_NODE_TYPE_INTEGER;
			node->data_int = static_cast<int64_t>(read_bplist_var_size_int(in_file, std::pow(2, marker_size)));
		} break;
		case 0x20: {
			node->data_type = PL_NODE_TYPE_REAL;
			node->data_int = static_cast<int64_t>(read_bplist_var_size_int(in_file, std::pow(2, marker_size)));
		} break;
		case 0x30: {
			node->data_type = PL_NODE_TYPE_DATE;
			node->data_int = BSWAP64(in_file->get_64());
			node->data_string = Time::get_singleton()->get_datetime_string_from_unix_time(node->data_real + 978307200.0).utf8();
		} break;
		case 0x40: {
			if (marker_size == 0x0F) {
				uint8_t ext = in_file->get_8() & 0xF;
				marker_size = read_bplist_var_size_int(in_file, std::pow(2, ext));
			}
			node->data_type = PL_NODE_TYPE_DATA;
			PackedByteArray buf;
			buf.resize(marker_size + 1);
			in_file->get_buffer(reinterpret_cast<uint8_t *>(buf.ptrw()), marker_size);
			node->data_string = CryptoCore::b64_encode_str(buf.ptr(), buf.size()).utf8();
		} break;
		case 0x50: {
			if (marker_size == 0x0F) {
				uint8_t ext = in_file->get_8() & 0xF;
				marker_size = read_bplist_var_size_int(in_file, std::pow(2, ext));
			}
			node->data_type = PL_NODE_TYPE_STRING;
			node->data_string.resize_uninitialized(marker_size + 1);
			in_file->get_buffer(reinterpret_cast<uint8_t *>(node->data_string.ptrw()), marker_size);
		} break;
		case 0x60: {
			if (marker_size == 0x0F) {
				uint8_t ext = in_file->get_8() & 0xF;
				marker_size = read_bplist_var_size_int(in_file, std::pow(2, ext));
			}
			Char16String cs16;
			cs16.resize_uninitialized(marker_size + 1);
			for (uint64_t i = 0; i < marker_size; i++) {
				cs16[i] = BSWAP16(in_file->get_16());
			}
			node->data_type = PL_NODE_TYPE_STRING;
			node->data_string = String::utf16(cs16.ptr(), cs16.length()).utf8();
		} break;
		case 0x80: {
			node->data_type = PL_NODE_TYPE_INTEGER;
			node->data_int = static_cast<int64_t>(read_bplist_var_size_int(in_file, marker_size + 1));
		} break;
		case 0xA0:
		case 0xC0: {
			if (marker_size == 0x0F) {
				uint8_t ext = in_file->get_8() & 0xF;
				marker_size = read_bplist_var_size_int(in_file, std::pow(2, ext));
			}
			uint64_t pos = in_file->get_position();

			node->data_type = PL_NODE_TYPE_ARRAY;
			for (uint64_t i = 0; i < marker_size; i++) {
				in_file->seek(pos + trailer.ref_size * i);
				uint64_t ref = read_bplist_var_size_int(in_file, trailer.ref_size);

				Ref<PListNode> element = read_bplist_obj(in_file, ref);
				RETURN_VALUE_IF(element.is_null(), Ref<PListNode>());
				node->data_array.push_back(element);
			}
		} break;
		case 0xD0: {
			if (marker_size == 0x0F) {
				uint8_t ext = in_file->get_8() & 0xF;
				marker_size = read_bplist_var_size_int(in_file, std::pow(2, ext));
			}
			uint64_t pos = in_file->get_position();

			node->data_type = PL_NODE_TYPE_DICT;
			for (uint64_t i = 0; i < marker_size; i++) {
				in_file->seek(pos + trailer.ref_size * i);
				uint64_t key_ref = read_bplist_var_size_int(in_file, trailer.ref_size);

				in_file->seek(pos + trailer.ref_size * (i + marker_size));
				uint64_t obj_ref = read_bplist_var_size_int(in_file, trailer.ref_size);

				Ref<PListNode> element_key = read_bplist_obj(in_file, key_ref);
				RETURN_VALUE_IF(element_key.is_null() || element_key->data_type != PL_NODE_TYPE_STRING, Ref<PListNode>());
				Ref<PListNode> element = read_bplist_obj(in_file, obj_ref);
				RETURN_VALUE_IF(element.is_null(), Ref<PListNode>());
				node->data_dict[String::utf8(element_key->data_string.ptr(), element_key->data_string.length())] = element;
			}
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<PListNode>(), "Invalid marker type.");
		}
	}
	return node;
}

bool PList::load_file(const String &in_filename) {
	root = Ref<PListNode>();

	Ref<FileAccess> fb = FileAccess::open(in_filename, FileAccess::READ);
	if (fb.is_null()) {
		return false;
	}

	unsigned char magic[8];
	fb->get_buffer(magic, 8);

	if (String::ascii(Span((const char *)magic, 8)) == "bplist00") {
		fb->seek_end(-26);
		trailer.offset_size = fb->get_8();
		trailer.ref_size = fb->get_8();
		trailer.object_num = BSWAP64(fb->get_64());
		trailer.root_offset_idx = BSWAP64(fb->get_64());
		trailer.offset_table_start = BSWAP64(fb->get_64());
		root = read_bplist_obj(fb, trailer.root_offset_idx);

		return root.is_valid();
	} else {
		// Load text plist.
		Error err;
		Vector<uint8_t> array = FileAccess::get_file_as_bytes(in_filename, &err);
		RETURN_VALUE_IF(err != OK, false);

		String err_str;
		bool ok = load_string(String::utf8((const char *)array.ptr(), array.size()), err_str);
		RETURN_VALUE_IF_MSG(!ok, false, "PList: " + err_str);

		return true;
	}
}

bool PList::load_string(const String &in_string_arg, String &out_err_out) {
	root = Ref<PListNode>();

	int pos = 0;
	bool in_plist = false;
	bool done_plist = false;
	List<Ref<PListNode>> stack;
	String key;
	while (pos >= 0) {
		int open_token_s = in_string_arg.find_char('<', pos);
		if (open_token_s == -1) {
			out_err_out = "Unexpected end of data. No tags found.";
			return false;
		}
		int open_token_e = in_string_arg.find_char('>', open_token_s);
		pos = open_token_e;

		String token = in_string_arg.substr(open_token_s + 1, open_token_e - open_token_s - 1);
		if (token.is_empty()) {
			out_err_out = "Invalid token name.";
			return false;
		}
		String value;
		if (token[0] == '?' || token[0] == '!') { // Skip <?xml ... ?> and <!DOCTYPE ... >
			int end_token_e = in_string_arg.find_char('>', open_token_s);
			pos = end_token_e;
			continue;
		}

		if (token.find("plist", 0) == 0) {
			in_plist = true;
			continue;
		}

		if (token == "/plist") {
			done_plist = true;
			break;
		}

		if (!in_plist) {
			out_err_out = "Entity outside of <plist> tag.";
			return false;
		}

		if (token == "dict") {
			if (!stack.is_empty()) {
				// Add subnode end enter it.
				Ref<PListNode> dict = PListNode::new_dict();
				dict->data_type = PList::PLNodeType::PL_NODE_TYPE_DICT;
				if (!stack.back()->get()->push_subnode(dict, key)) {
					out_err_out = "Can't push subnode, invalid parent type.";
					return false;
				}
				stack.push_back(dict);
			} else {
				// Add root node.
				if (root.is_valid()) {
					out_err_out = "Root node already set.";
					return false;
				}
				Ref<PListNode> dict = PListNode::new_dict();
				stack.push_back(dict);
				root = dict;
			}
			continue;
		}

		if (token == "/dict") {
			// Exit current dict.
			if (stack.is_empty() || stack.back()->get()->data_type != PList::PLNodeType::PL_NODE_TYPE_DICT) {
				out_err_out = "Mismatched </dict> tag.";
				return false;
			}
			stack.pop_back();
			continue;
		}

		if (token == "array") {
			if (!stack.is_empty()) {
				// Add subnode end enter it.
				Ref<PListNode> arr = PListNode::new_array();
				if (!stack.back()->get()->push_subnode(arr, key)) {
					out_err_out = "Can't push subnode, invalid parent type.";
					return false;
				}
				stack.push_back(arr);
			} else {
				// Add root node.
				if (root.is_valid()) {
					out_err_out = "Root node already set.";
					return false;
				}
				Ref<PListNode> arr = PListNode::new_array();
				stack.push_back(arr);
				root = arr;
			}
			continue;
		}

		if (token == "/array") {
			// Exit current array.
			if (stack.is_empty() || stack.back()->get()->data_type != PList::PLNodeType::PL_NODE_TYPE_ARRAY) {
				out_err_out = "Mismatched </array> tag.";
				return false;
			}
			stack.pop_back();
			continue;
		}

		if (token[token.length() - 1] == '/') {
			token = token.substr(0, token.length() - 1);
		} else {
			int end_token_s = in_string_arg.find("</", pos);
			if (end_token_s == -1) {
				out_err_out = vformat("Mismatched <%s> tag.", token);
				return false;
			}
			int end_token_e = in_string_arg.find_char('>', end_token_s);
			pos = end_token_e;
			String end_token = in_string_arg.substr(end_token_s + 2, end_token_e - end_token_s - 2);
			if (end_token != token) {
				out_err_out = vformat("Mismatched <%s> and <%s> token pair.", token, end_token);
				return false;
			}
			value = in_string_arg.substr(open_token_e + 1, end_token_s - open_token_e - 1);
		}
		if (token == "key") {
			key = value;
		} else {
			Ref<PListNode> var = nullptr;
			if (token == "true") {
				var = PListNode::new_bool(true);
			} else if (token == "false") {
				var = PListNode::new_bool(false);
			} else if (token == "integer") {
				var = PListNode::new_int(value.to_int());
			} else if (token == "real") {
				var = PListNode::new_real(value.to_float());
			} else if (token == "string") {
				var = PListNode::new_string(value);
			} else if (token == "data") {
				var = PListNode::new_data(value);
			} else if (token == "date") {
				var = PListNode::new_date(value);
			} else {
				out_err_out = vformat("Invalid value type: %s.", token);
				return false;
			}
			if (stack.is_empty() || !stack.back()->get()->push_subnode(var, key)) {
				out_err_out = "Can't push subnode, invalid parent type.";
				return false;
			}
		}
	}
	if (!stack.is_empty() || !done_plist) {
		out_err_out = "Unexpected end of data. Root node is not closed.";
		return false;
	}
	return true;
}

PackedByteArray PList::save_asn1() const {
	if (root.is_null()) {
		RETURN_VALUE_AFTER_ERROR_MSG(PackedByteArray(), "PList: Invalid PList, no root node.");
	}
	PackedByteArray ret;
	if (!root->store_asn1(ret)) {
		RETURN_VALUE_AFTER_ERROR_MSG(PackedByteArray(), "PList: ASN.1 serializer error.");
	}
	return ret;
}

String PList::save_text() const {
	if (root.is_null()) {
		RETURN_VALUE_AFTER_ERROR_MSG(String(), "PList: Invalid PList, no root node.");
	}

	String ret;
	ret += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
	ret += "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n";
	ret += "<plist version=\"1.0\">\n";

	root->store_text(ret, 0);

	ret += "</plist>\n\n";
	return ret;
}

Ref<PListNode> PList::get_root() {
	return root;
}
