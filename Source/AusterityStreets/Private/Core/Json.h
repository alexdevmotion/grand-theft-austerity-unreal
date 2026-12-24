#pragma once

#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace Streets
{
	/** Just enough JSON to read our own data files in the game and in the headless tests. */
	struct Json
	{
		enum Kind { Null, Bool, Number, Text, List, Object } kind = Null;
		double number = 0;
		std::string text;
		std::vector<Json> items;
		std::vector<std::pair<std::string, Json>> fields;

		const Json& operator[](const char* key) const
		{
			static const Json none;
			for (const auto& f : fields)
				if (f.first == key) return f.second;
			return none;
		}
		const Json& at(size_t i) const { return items[i]; }
		size_t size() const { return items.size(); }
		explicit operator bool() const { return kind != Null; }
		double num(double fallback = 0) const { return kind == Number || kind == Bool ? number : fallback; }
		int integer(int fallback = 0) const { return kind == Number ? static_cast<int>(number) : fallback; }

		/** Null if the text is malformed. */
		static Json parse(const std::string& source)
		{
			const char* p = source.c_str();
			const char* end = p + source.size();
			Json out;
			if (!read(p, end, out, 0)) return Json();
			return out;
		}

	private:
		static void space(const char*& p, const char* end)
		{
			while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
		}
		static bool word(const char*& p, const char* end, const char* expected)
		{
			const char* q = p;
			for (; *expected; expected++, q++)
				if (q >= end || *q != *expected) return false;
			p = q;
			return true;
		}
		static void utf8(std::string& out, unsigned code)
		{
			if (code < 0x80) out += static_cast<char>(code);
			else if (code < 0x800)
			{
				out += static_cast<char>(0xC0 | (code >> 6));
				out += static_cast<char>(0x80 | (code & 63));
			}
			else
			{
				out += static_cast<char>(0xE0 | (code >> 12));
				out += static_cast<char>(0x80 | ((code >> 6) & 63));
				out += static_cast<char>(0x80 | (code & 63));
			}
		}
		static bool string(const char*& p, const char* end, std::string& out)
		{
			if (p >= end || *p != '"') return false;
			for (p++; p < end && *p != '"'; p++)
			{
				if (*p != '\\')
				{
					out += *p;
					continue;
				}
				if (++p >= end) return false;
				if (*p == 'u')
				{
					if (end - p < 5) return false;
					utf8(out, static_cast<unsigned>(std::strtoul(std::string(p + 1, 4).c_str(), nullptr, 16)));
					p += 4;
				}
				else out += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'r' ? '\r' : *p;
			}
			if (p >= end) return false;
			p++;
			return true;
		}
		static bool read(const char*& p, const char* end, Json& out, int depth)
		{
			if (depth > 64) return false;
			space(p, end);
			if (p >= end) return false;
			if (*p == '"')
			{
				out.kind = Text;
				return string(p, end, out.text);
			}
			if (*p == '[')
			{
				out.kind = List;
				p++;
				space(p, end);
				if (p < end && *p == ']') return p++, true;
				while (true)
				{
					out.items.emplace_back();
					if (!read(p, end, out.items.back(), depth + 1)) return false;
					space(p, end);
					if (p >= end) return false;
					if (*p == ']') return p++, true;
					if (*p++ != ',') return false;
				}
			}
			if (*p == '{')
			{
				out.kind = Object;
				p++;
				space(p, end);
				if (p < end && *p == '}') return p++, true;
				while (true)
				{
					out.fields.emplace_back();
					space(p, end);
					if (!string(p, end, out.fields.back().first)) return false;
					space(p, end);
					if (p >= end || *p++ != ':') return false;
					if (!read(p, end, out.fields.back().second, depth + 1)) return false;
					space(p, end);
					if (p >= end) return false;
					if (*p == '}') return p++, true;
					if (*p++ != ',') return false;
				}
			}
			if (word(p, end, "null")) return true;
			if (word(p, end, "true"))
			{
				out.kind = Bool;
				out.number = 1;
				return true;
			}
			if (word(p, end, "false"))
			{
				out.kind = Bool;
				return true;
			}
			char* stop = nullptr;
			out.number = std::strtod(p, &stop);
			if (stop == p) return false;
			out.kind = Number;
			p = stop;
			return true;
		}
	};
}
