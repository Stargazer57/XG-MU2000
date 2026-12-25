// license:BSD-3-Clause
// xge_tables.h over the generated xge_tables.inc

#include "xge_tables.h"

#include <map>

namespace xge {

namespace {

struct voice_row { int prg, name, elements, origin; };
struct bank_row { int msb, lsb, title, first, count; };
struct set_row { int name, first, count; };
struct layout_param_row { int name, range; };
using layout_param_tab = layout_param_row;
struct layout_row { int name, first, count; };
struct effect_row { int msb, lsb, name, layout; };
struct effect_set_row { int set, effect, first, count; };
struct eq_row { int value, label; };

#define layout_param layout_param_row
#include "xge_tables.inc"
#undef layout_param

template <class T, size_t N> constexpr size_t count_of(const T (&)[N]) { return N; }

const std::map<std::string, std::vector<bank>> &all_banks()
{
	static const std::map<std::string, std::vector<bank>> m = [] {
		std::map<std::string, std::vector<bank>> r;
		for (const set_row &s : k_voice_sets) {
			std::vector<bank> &v = r[k_str[s.name]];
			for (int i = s.first; i < s.first + s.count; i++) {
				const bank_row &b = k_banks[i];
				bank out{ b.msb, b.lsb, k_str[b.title], {} };
				for (int j = b.first; j < b.first + b.count; j++) {
					const voice_row &x = k_voices[j];
					out.voices.push_back({ x.prg, k_str[x.name], x.elements, k_str[x.origin] });
				}
				v.push_back(std::move(out));
			}
		}
		return r;
	}();
	return m;
}

} // namespace

std::vector<std::string> voice_set_names()
{
	std::vector<std::string> v;
	for (const auto &kv : all_banks())
		v.push_back(kv.first);
	return v;
}

const std::vector<bank> &voice_banks(const std::string &set)
{
	static const std::vector<bank> none;
	auto it = all_banks().find(set);
	return it == all_banks().end() ? none : it->second;
}

const voice *find_voice(const std::string &set, int msb, int lsb, int prg)
{
	for (const bank &b : voice_banks(set))
		if (b.msb == msb && b.lsb == lsb)
			for (const voice &v : b.voices)
				if (v.prg == prg)
					return &v;
	return nullptr;
}

const char *voice_name(const std::string &set, int msb, int lsb, int prg)
{
	const voice *v = find_voice(set, msb, lsb, prg);
	return v ? v->name : "";
}

const std::vector<effect_type> &effect_types(const std::string &set, const std::string &effect)
{
	static const std::map<std::string, std::vector<effect_type>> m = [] {
		std::map<std::string, std::vector<effect_type>> r;
		for (const effect_set_row &s : k_effect_sets) {
			std::vector<effect_type> &v = r[std::string(k_str[s.set]) + "/" + k_str[s.effect]];
			for (int i = s.first; i < s.first + s.count; i++)
				v.push_back({ k_effect_types[i].msb, k_effect_types[i].lsb, k_str[k_effect_types[i].name],
				              k_effect_types[i].layout });
		}
		return r;
	}();
	static const std::vector<effect_type> none;
	auto it = m.find(set + "/" + effect);
	return it == m.end() ? none : it->second;
}

const effect_type *find_effect(const std::string &set, const std::string &effect, int msb, int lsb)
{
	for (const effect_type &t : effect_types(set, effect))
		if (t.msb == msb && t.lsb == lsb)
			return &t;
	return nullptr;
}

const std::vector<layout_param> &effect_layout(int layout)
{
	static const std::vector<std::vector<layout_param>> v = [] {
		std::vector<std::vector<layout_param>> r;
		for (const layout_row &l : k_layouts) {
			std::vector<layout_param> ps;
			for (int i = l.first; i < l.first + l.count; i++)
				ps.push_back({ k_str[k_layout_params[i].name], k_str[k_layout_params[i].range] });
			r.push_back(std::move(ps));
		}
		return r;
	}();
	static const std::vector<layout_param> none;
	return layout >= 0 && size_t(layout) < v.size() ? v[size_t(layout)] : none;
}

const char *layout_name(int layout)
{
	return layout >= 0 && size_t(layout) < count_of(k_layouts) ? k_str[k_layouts[layout].name] : "";
}

const char *eq_freq_label(int value)
{
	for (const eq_row &e : k_eq_freq)
		if (e.value == value)
			return k_str[e.label];
	return "";
}

const char *gm_name(int prg)
{
	return prg >= 1 && size_t(prg) <= count_of(k_gm) ? k_str[k_gm[prg - 1]] : "";
}

} // namespace xge
