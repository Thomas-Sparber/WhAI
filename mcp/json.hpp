#pragma once

// A small JSON value with parser and serializer, enough for JSON-RPC / MCP:
//   - objects keep the insertion order of their keys (deterministic output),
//   - integers and floating-point numbers are kept apart, so request ids round-trip exactly,
//   - strings are UTF-8; \uXXXX escapes (with surrogate pairs) are decoded, control characters are escaped on output,
//     so a serialized value never contains a raw newline (required by the stdio transport),
//   - the parser rejects trailing data, invalid escapes, invalid UTF-8 and nesting deeper than maxDepth.
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcp
{

class Json
{

public:
	enum class Type { Null, Bool, Integer, Number, String, Array, Object };
	using Array = std::vector<Json>;
	using Object = std::vector<std::pair<std::string, Json>>;

	Json() : type(Type::Null), boolean(false), integer(0), number(0), text(), array(), object() {}
	Json(std::nullptr_t) : Json() {}
	Json(bool b) : Json() { type = Type::Bool; boolean = b; }
	Json(int i) : Json() { type = Type::Integer; integer = i; }
	Json(long i) : Json() { type = Type::Integer; integer = i; }
	Json(long long i) : Json() { type = Type::Integer; integer = i; }
	Json(unsigned i) : Json() { type = Type::Integer; integer = i; }
	Json(unsigned long i) : Json() { type = Type::Integer; integer = static_cast<std::int64_t>(i); }
	Json(unsigned long long i) : Json() { type = Type::Integer; integer = static_cast<std::int64_t>(i); }
	Json(double d) : Json() { type = Type::Number; number = d; }
	Json(const char *s) : Json() { type = Type::String; text = s; }
	Json(const std::string &s) : Json() { type = Type::String; text = s; }
	Json(std::string &&s) : Json() { type = Type::String; text = std::move(s); }
	Json(const Array &a) : Json() { type = Type::Array; array = a; }
	Json(const Object &o) : Json() { type = Type::Object; object = o; }

	static Json makeArray() { Json j; j.type = Type::Array; return j; }
	static Json makeObject() { Json j; j.type = Type::Object; return j; }

	Type getType() const { return type; }
	bool isNull() const { return type == Type::Null; }
	bool isBool() const { return type == Type::Bool; }
	bool isInteger() const { return type == Type::Integer; }
	bool isNumber() const { return type == Type::Integer || type == Type::Number; }
	bool isString() const { return type == Type::String; }
	bool isArray() const { return type == Type::Array; }
	bool isObject() const { return type == Type::Object; }

	bool asBool() const { check(Type::Bool); return boolean; }
	std::int64_t asInteger() const { check(Type::Integer); return integer; }
	double asNumber() const { if(type == Type::Integer)return static_cast<double>(integer); check(Type::Number); return number; }
	const std::string& asString() const { check(Type::String); return text; }
	const Array& asArray() const { check(Type::Array); return array; }
	const Object& asObject() const { check(Type::Object); return object; }

	// Object access. find returns nullptr if the key is missing or this is not an object.
	const Json* find(const std::string &key) const
	{
		if(type != Type::Object)return nullptr;
		for(const auto &kv : object)if(kv.first == key)return &kv.second;
		return nullptr;
	}

	bool contains(const std::string &key) const { return find(key) != nullptr; }

	// Sets (or replaces) a key, keeping the position of an existing key
	Json& set(const std::string &key, Json value)
	{
		if(type == Type::Null)type = Type::Object;
		check(Type::Object);
		for(auto &kv : object)if(kv.first == key){ kv.second = std::move(value); return *this; }
		object.emplace_back(key, std::move(value));
		return *this;
	}

	Json& push(Json value)
	{
		if(type == Type::Null)type = Type::Array;
		check(Type::Array);
		array.push_back(std::move(value));
		return *this;
	}

	std::size_t size() const
	{
		return type == Type::Array ? array.size() : (type == Type::Object ? object.size() : 0);
	}

	bool operator==(const Json &o) const
	{
		if(isNumber() && o.isNumber() && (type != o.type))return asNumber() == o.asNumber();
		if(type != o.type)return false;
		switch(type)
		{
			case Type::Null: return true;
			case Type::Bool: return boolean == o.boolean;
			case Type::Integer: return integer == o.integer;
			case Type::Number: return number == o.number;
			case Type::String: return text == o.text;
			case Type::Array: return array == o.array;
			case Type::Object: return object == o.object;
		}
		return false;
	}

	bool operator!=(const Json &o) const { return !(*this == o); }

	// Compact serialization without any newline
	std::string dump() const
	{
		std::string out;
		write(out);
		return out;
	}

	// Throws std::runtime_error with a position on invalid input
	static Json parse(const std::string &input, std::size_t maxDepth = 64)
	{
		Parser p{input, 0, maxDepth};
		p.skipSpace();
		Json value = p.parseValue(0);
		p.skipSpace();
		if(p.pos != input.size())p.fail("trailing characters");
		return value;
	}

private:
	void check(Type t) const
	{
		if(type != t)throw std::runtime_error("json: wrong type");
	}

	// Length of a valid UTF-8 sequence starting at pos, 0 if invalid (overlong forms and surrogates are invalid)
	static std::size_t utf8Length(const std::string &in, std::size_t pos)
	{
		const unsigned char c = static_cast<unsigned char>(in[pos]);
		std::size_t n = 0;
		std::uint32_t cp = 0;
		if(c < 0x80)return 1;
		if(c >= 0xC2 && c <= 0xDF){ n = 2; cp = c & 0x1F; }
		else if(c >= 0xE0 && c <= 0xEF){ n = 3; cp = c & 0x0F; }
		else if(c >= 0xF0 && c <= 0xF4){ n = 4; cp = c & 0x07; }
		else return 0;
		if(pos + n > in.size())return 0;
		for(std::size_t i = 1; i < n; ++i)
		{
			const unsigned char x = static_cast<unsigned char>(in[pos + i]);
			if((x & 0xC0) != 0x80)return 0;
			cp = (cp << 6) | (x & 0x3F);
		}
		if((n == 3 && cp < 0x800) || (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp <= 0xDFFF))return 0;
		return n;
	}

	// Invalid UTF-8 bytes (e.g. a Latin-1 source file) are written as U+FFFD, so the output is always valid UTF-8
	static void writeString(std::string &out, const std::string &s)
	{
		out.push_back('"');
		for(std::size_t i = 0; i < s.size();)
		{
			const unsigned char c = static_cast<unsigned char>(s[i]);
			if(c >= 0x80)
			{
				const std::size_t n = utf8Length(s, i);
				if(n == 0){ out += "\\ufffd"; ++i; }
				else { out.append(s, i, n); i += n; }
				continue;
			}
			++i;
			switch(c)
			{
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\b': out += "\\b"; break;
				case '\f': out += "\\f"; break;
				case '\n': out += "\\n"; break;
				case '\r': out += "\\r"; break;
				case '\t': out += "\\t"; break;
				default:
					if(c < 0x20)
					{
						char buffer[8];
						std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
						out += buffer;
					}
					else out.push_back(static_cast<char>(c));
			}
		}
		out.push_back('"');
	}

	void write(std::string &out) const
	{
		switch(type)
		{
			case Type::Null: out += "null"; break;
			case Type::Bool: out += boolean ? "true" : "false"; break;
			case Type::Integer: out += std::to_string(integer); break;
			case Type::Number:
			{
				if(!std::isfinite(number)){ out += "null"; break; }   // JSON has no NaN / Infinity
				char buffer[32];
				std::snprintf(buffer, sizeof(buffer), "%.17g", number);
				std::string s(buffer);
				// keep it a JSON number that reads back as floating point
				if(s.find_first_of(".eE") == std::string::npos)s += ".0";
				out += s;
				break;
			}
			case Type::String: writeString(out, text); break;
			case Type::Array:
			{
				out.push_back('[');
				for(std::size_t i = 0; i < array.size(); ++i){ if(i)out.push_back(','); array[i].write(out); }
				out.push_back(']');
				break;
			}
			case Type::Object:
			{
				out.push_back('{');
				for(std::size_t i = 0; i < object.size(); ++i)
				{
					if(i)out.push_back(',');
					writeString(out, object[i].first);
					out.push_back(':');
					object[i].second.write(out);
				}
				out.push_back('}');
				break;
			}
		}
	}

	struct Parser
	{
		const std::string &in;
		std::size_t pos;
		std::size_t maxDepth;

		[[noreturn]] void fail(const std::string &what) const
		{
			throw std::runtime_error("json: " + what + " at position " + std::to_string(pos));
		}

		void skipSpace()
		{
			while(pos < in.size() && (in[pos] == ' ' || in[pos] == '\t' || in[pos] == '\n' || in[pos] == '\r'))++pos;
		}

		bool consume(const char *word)
		{
			std::size_t n = 0;
			while(word[n])++n;
			if(in.compare(pos, n, word) != 0)return false;
			pos += n;
			return true;
		}

		Json parseValue(std::size_t depth)
		{
			if(depth > maxDepth)fail("nesting too deep");
			if(pos >= in.size())fail("unexpected end");
			const char c = in[pos];
			if(c == '{')return parseObject(depth);
			if(c == '[')return parseArray(depth);
			if(c == '"')return Json(parseString());
			if(consume("true"))return Json(true);
			if(consume("false"))return Json(false);
			if(consume("null"))return Json();
			if(c == '-' || (c >= '0' && c <= '9'))return parseNumber();
			fail("unexpected character");
		}

		Json parseObject(std::size_t depth)
		{
			++pos;
			Json o = Json::makeObject();
			skipSpace();
			if(pos < in.size() && in[pos] == '}'){ ++pos; return o; }
			while(true)
			{
				skipSpace();
				if(pos >= in.size() || in[pos] != '"')fail("expected a key");
				std::string key = parseString();
				skipSpace();
				if(pos >= in.size() || in[pos] != ':')fail("expected ':'");
				++pos;
				skipSpace();
				Json value = parseValue(depth + 1);
				if(o.contains(key))fail("duplicate key");
				o.object.emplace_back(std::move(key), std::move(value));
				skipSpace();
				if(pos < in.size() && in[pos] == ','){ ++pos; continue; }
				if(pos < in.size() && in[pos] == '}'){ ++pos; return o; }
				fail("expected ',' or '}'");
			}
		}

		Json parseArray(std::size_t depth)
		{
			++pos;
			Json a = Json::makeArray();
			skipSpace();
			if(pos < in.size() && in[pos] == ']'){ ++pos; return a; }
			while(true)
			{
				skipSpace();
				a.array.push_back(parseValue(depth + 1));
				skipSpace();
				if(pos < in.size() && in[pos] == ','){ ++pos; continue; }
				if(pos < in.size() && in[pos] == ']'){ ++pos; return a; }
				fail("expected ',' or ']'");
			}
		}

		Json parseNumber()
		{
			const std::size_t start = pos;
			bool floating = false;
			if(in[pos] == '-')++pos;
			if(pos >= in.size())fail("invalid number");
			if(in[pos] == '0')++pos;
			else if(in[pos] >= '1' && in[pos] <= '9')while(pos < in.size() && std::isdigit(static_cast<unsigned char>(in[pos])))++pos;
			else fail("invalid number");
			if(pos < in.size() && in[pos] == '.')
			{
				floating = true;
				++pos;
				if(pos >= in.size() || !std::isdigit(static_cast<unsigned char>(in[pos])))fail("invalid number");
				while(pos < in.size() && std::isdigit(static_cast<unsigned char>(in[pos])))++pos;
			}
			if(pos < in.size() && (in[pos] == 'e' || in[pos] == 'E'))
			{
				floating = true;
				++pos;
				if(pos < in.size() && (in[pos] == '+' || in[pos] == '-'))++pos;
				if(pos >= in.size() || !std::isdigit(static_cast<unsigned char>(in[pos])))fail("invalid number");
				while(pos < in.size() && std::isdigit(static_cast<unsigned char>(in[pos])))++pos;
			}
			const std::string s = in.substr(start, pos - start);
			if(!floating)
			{
				try { return Json(static_cast<long long>(std::stoll(s))); }
				catch(const std::out_of_range&) { /* too large for int64: keep as floating point */ }
			}
			return Json(std::stod(s));
		}

		static void appendUtf8(std::string &out, std::uint32_t cp)
		{
			if(cp < 0x80)out.push_back(static_cast<char>(cp));
			else if(cp < 0x800){ out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else if(cp < 0x10000){ out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
			else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
		}

		std::uint32_t parseHex4()
		{
			if(pos + 4 > in.size())fail("invalid \\u escape");
			std::uint32_t v = 0;
			for(int i = 0; i < 4; ++i)
			{
				const char c = in[pos++];
				v <<= 4;
				if(c >= '0' && c <= '9')v |= static_cast<std::uint32_t>(c - '0');
				else if(c >= 'a' && c <= 'f')v |= static_cast<std::uint32_t>(c - 'a' + 10);
				else if(c >= 'A' && c <= 'F')v |= static_cast<std::uint32_t>(c - 'A' + 10);
				else fail("invalid \\u escape");
			}
			return v;
		}

		std::string parseString()
		{
			++pos;
			std::string out;
			while(true)
			{
				if(pos >= in.size())fail("unterminated string");
				const char c = in[pos];
				if(c == '"'){ ++pos; return out; }
				if(static_cast<unsigned char>(c) < 0x20)fail("control character in string");
				if(c == '\\')
				{
					++pos;
					if(pos >= in.size())fail("unterminated string");
					const char e = in[pos++];
					switch(e)
					{
						case '"': out.push_back('"'); break;
						case '\\': out.push_back('\\'); break;
						case '/': out.push_back('/'); break;
						case 'b': out.push_back('\b'); break;
						case 'f': out.push_back('\f'); break;
						case 'n': out.push_back('\n'); break;
						case 'r': out.push_back('\r'); break;
						case 't': out.push_back('\t'); break;
						case 'u':
						{
							std::uint32_t cp = parseHex4();
							if(cp >= 0xD800 && cp <= 0xDBFF)
							{
								if(!consume("\\u"))fail("unpaired surrogate");
								const std::uint32_t low = parseHex4();
								if(low < 0xDC00 || low > 0xDFFF)fail("unpaired surrogate");
								cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
							}
							else if(cp >= 0xDC00 && cp <= 0xDFFF)fail("unpaired surrogate");
							appendUtf8(out, cp);
							break;
						}
						default: fail("invalid escape");
					}
					continue;
				}
				const std::size_t n = utf8Length(in, pos);
				if(n == 0)fail("invalid UTF-8");
				out.append(in, pos, n);
				pos += n;
			}
		}
	};

	Type type;
	bool boolean;
	std::int64_t integer;
	double number;
	std::string text;
	Array array;
	Object object;
}; //end class Json

} //end namespace mcp
