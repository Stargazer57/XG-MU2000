// license:BSD-3-Clause
// xge_settings.h: XG Editerer's settings.json, the parts shared with the plug-in

#include "xge_settings.h"

#include "xge_core.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace xge {

namespace {

// ---- a small JSON value (enough to read and write the app's settings file)
struct json
{
	enum kind { null_, bool_, num_, str_, arr_, obj_ } k = null_;
	bool b = false;
	double n = 0;
	std::string s;
	std::vector<json> a;
	std::vector<std::pair<std::string, json>> o;   // in file order

	json *find(const std::string &key)
	{
		for (auto &kv : o)
			if (kv.first == key)
				return &kv.second;
		return nullptr;
	}
	void put(const std::string &key, json v)
	{
		if (json *e = find(key))
			*e = std::move(v);
		else
			o.emplace_back(key, std::move(v));
	}
};

struct parser
{
	const std::string &t;
	size_t i = 0;
	bool ok = true;

	void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++; }
	static void utf8(std::string &out, unsigned cp)
	{
		if (cp < 0x80) out += char(cp);
		else if (cp < 0x800) { out += char(0xC0 | cp >> 6); out += char(0x80 | (cp & 0x3F)); }
		else if (cp < 0x10000) { out += char(0xE0 | cp >> 12); out += char(0x80 | (cp >> 6 & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
		else { out += char(0xF0 | cp >> 18); out += char(0x80 | (cp >> 12 & 0x3F)); out += char(0x80 | (cp >> 6 & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
	}
	unsigned hex4()
	{
		if (i + 4 > t.size()) { ok = false; return 0; }
		const unsigned v = unsigned(strtoul(t.substr(i, 4).c_str(), nullptr, 16));
		i += 4;
		return v;
	}
	std::string str()
	{
		std::string out;
		i++;   // "
		while (i < t.size() && t[i] != '"') {
			char c = t[i++];
			if (c != '\\') { out += c; continue; }
			if (i >= t.size()) break;
			c = t[i++];
			switch (c) {
			case 'n': out += '\n'; break;
			case 't': out += '\t'; break;
			case 'r': out += '\r'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'u': {
				unsigned cp = hex4();
				if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < t.size() && t[i] == '\\' && t[i + 1] == 'u') {
					i += 2;
					const unsigned lo = hex4();
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
				}
				utf8(out, cp);
				break;
			}
			default: out += c;
			}
		}
		i++;   // "
		return out;
	}
	json value()
	{
		ws();
		json v;
		if (i >= t.size()) { ok = false; return v; }
		const char c = t[i];
		if (c == '{') {
			v.k = json::obj_;
			i++;
			ws();
			if (i < t.size() && t[i] == '}') { i++; return v; }
			while (ok && i < t.size()) {
				ws();
				if (t[i] != '"') { ok = false; break; }
				std::string key = str();
				ws();
				if (i >= t.size() || t[i] != ':') { ok = false; break; }
				i++;
				v.o.emplace_back(key, value());
				ws();
				if (i < t.size() && t[i] == ',') { i++; continue; }
				if (i < t.size() && t[i] == '}') { i++; break; }
				ok = false;
			}
		} else if (c == '[') {
			v.k = json::arr_;
			i++;
			ws();
			if (i < t.size() && t[i] == ']') { i++; return v; }
			while (ok && i < t.size()) {
				v.a.push_back(value());
				ws();
				if (i < t.size() && t[i] == ',') { i++; continue; }
				if (i < t.size() && t[i] == ']') { i++; break; }
				ok = false;
			}
		} else if (c == '"') {
			v.k = json::str_;
			v.s = str();
		} else if (t.compare(i, 4, "true") == 0) {
			v.k = json::bool_; v.b = true; i += 4;
		} else if (t.compare(i, 5, "false") == 0) {
			v.k = json::bool_; i += 5;
		} else if (t.compare(i, 4, "null") == 0) {
			i += 4;
		} else {
			char *end = nullptr;
			v.k = json::num_;
			v.n = strtod(t.c_str() + i, &end);
			if (!end || end == t.c_str() + i) { ok = false; return v; }
			i = size_t(end - t.c_str());
		}
		return v;
	}
};

void write(std::string &out, const json &v, int indent)
{
	const std::string pad(size_t(indent) * 2, ' '), pad2(size_t(indent + 1) * 2, ' ');
	auto qs = [&out](const std::string &s) {
		out += '"';
		for (unsigned char c : s) {
			if (c == '"') out += "\\\"";
			else if (c == '\\') out += "\\\\";
			else if (c == '\n') out += "\\n";
			else if (c == '\t') out += "\\t";
			else if (c == '\r') out += "\\r";
			else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
			else out += char(c);
		}
		out += '"';
	};
	switch (v.k) {
	case json::null_: out += "null"; break;
	case json::bool_: out += v.b ? "true" : "false"; break;
	case json::num_: {
		char b[32];
		if (v.n == std::floor(v.n) && std::fabs(v.n) < 1e15)
			snprintf(b, sizeof b, "%lld", (long long)v.n);
		else
			snprintf(b, sizeof b, "%.17g", v.n);
		out += b;
		break;
	}
	case json::str_: qs(v.s); break;
	case json::arr_: {
		if (v.a.empty()) { out += "[]"; break; }
		// short lists of numbers on one line, like Python's (indent=2) does not -- but either reads back
		out += "[\n";
		for (size_t i = 0; i < v.a.size(); i++) {
			out += pad2;
			write(out, v.a[i], indent + 1);
			out += i + 1 < v.a.size() ? ",\n" : "\n";
		}
		out += pad + "]";
		break;
	}
	case json::obj_: {
		if (v.o.empty()) { out += "{}"; break; }
		out += "{\n";
		for (size_t i = 0; i < v.o.size(); i++) {
			out += pad2;
			qs(v.o[i].first);
			out += ": ";
			write(out, v.o[i].second, indent + 1);
			out += i + 1 < v.o.size() ? ",\n" : "\n";
		}
		out += pad + "}";
		break;
	}
	}
}

bool read_json(json &root)
{
	bytes raw;
	if (!load_file(shared_settings::path(), raw))
		return false;
	const std::string t(raw.begin(), raw.end());
	parser p{ t };
	root = p.value();
	return p.ok && root.k == json::obj_;
}

#ifdef _WIN32
std::string to_utf8(const wchar_t *w)
{
	const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s(size_t(n > 0 ? n - 1 : 0), '\0');
	if (n > 1)
		WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	return s;
}
#endif

} // namespace

std::string shared_settings::path()
{
#ifdef _WIN32
	wchar_t buf[MAX_PATH * 2];
	const DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH * 2);
	if (n && n < MAX_PATH * 2)
		return to_utf8(buf) + "\\XGEdit\\settings.json";
	return {};
#else
	const char *home = std::getenv("HOME");
	return std::string(home ? home : ".") + "/.config/XGEdit/settings.json";
#endif
}

bool shared_settings::load()
{
	json root;
	if (!read_json(root))
		return false;
	if (json *f = root.find("favorites"); f && f->k == json::arr_) {
		favorites.clear();
		for (const json &e : f->a)
			if (e.k == json::arr_ && e.a.size() == 3 && e.a[0].k == json::num_ && e.a[1].k == json::num_ &&
			    e.a[2].k == json::num_) {
				std::array<int, 3> v{ int(e.a[0].n), int(e.a[1].n), int(e.a[2].n) };
				if (v[0] >= 0 && v[0] <= 128 && v[1] >= 0 && v[1] <= 128 && v[2] >= 0 && v[2] <= 128)
					favorites.push_back(v);
			}
	}
	if (json *r = root.find("recent"); r && r->k == json::arr_) {
		recent.clear();
		for (const json &e : r->a)
			if (e.k == json::str_ && recent.size() < 12)
				recent.push_back(e.s);
	}
	if (json *o = root.find("options"); o && o->k == json::obj_)
		if (json *fo = o->find("fav_only"); fo && fo->k == json::bool_)
			fav_only = fo->b;
	return true;
}

bool shared_settings::save() const
{
	json root;
	if (!read_json(root)) {
		root = json();
		root.k = json::obj_;
	}
	json fav;
	fav.k = json::arr_;
	for (const auto &f : favorites) {
		json e;
		e.k = json::arr_;
		for (int v : f) {
			json n;
			n.k = json::num_;
			n.n = v;
			e.a.push_back(n);
		}
		fav.a.push_back(e);
	}
	root.put("favorites", fav);
	json rec;
	rec.k = json::arr_;
	for (const std::string &p : recent) {
		json s;
		s.k = json::str_;
		s.s = p;
		rec.a.push_back(s);
	}
	root.put("recent", rec);
	json *o = root.find("options");
	if (!o || o->k != json::obj_) {
		json obj;
		obj.k = json::obj_;
		root.put("options", obj);
		o = root.find("options");
	}
	json b;
	b.k = json::bool_;
	b.b = fav_only;
	o->put("fav_only", b);
	std::string out;
	write(out, root, 0);
	const std::string p = path();
	if (p.empty())
		return false;
#ifdef _WIN32
	{
		// the folder, if the app has never run
		const std::string dir = p.substr(0, p.find_last_of('\\'));
		const int n = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
		std::wstring w(size_t(n), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, w.data(), n);
		CreateDirectoryW(w.c_str(), nullptr);
	}
#endif
	return save_file(p, bytes(out.begin(), out.end()));
}

} // namespace xge
