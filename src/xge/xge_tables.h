// license:BSD-3-Clause
//
// Voices, effect types and their parameter layouts for each MU model, as XG
// Editerer lists them. The data is generated from XG Editerer's Python tables
// (tools/gen_xge_tables.py -> xge_tables.inc), so both editors always agree.

#ifndef S_MU2000_XGE_TABLES_H
#define S_MU2000_XGE_TABLES_H

#pragma once

#include <string>
#include <vector>

namespace xge {

struct voice
{
	int prg;              // 1..128
	const char *name;
	int elements;         // 1, or 2+ (drawn with a marker)
	const char *origin;   // first model it appeared on ("XG", "MU80", "MU100" ...), may be ""
};

struct bank
{
	int msb, lsb;
	const char *title;
	std::vector<voice> voices;
};

// Voice sets: "MU50", "SW1000XG", "MU80", "MU90", "MU100", "MU128", "MU2000"
std::vector<std::string> voice_set_names();
const std::vector<bank> &voice_banks(const std::string &set);
// The name of a voice, or "" when the set has none there
const char *voice_name(const std::string &set, int msb, int lsb, int prg);
const voice *find_voice(const std::string &set, int msb, int lsb, int prg);

struct effect_type
{
	int msb, lsb;
	const char *name;
	int layout;           // index into effect_layout(), -1 when unknown
};

// Effect sets: "MU50", "SW1000XG", "MU2000"; effect: "reverb", "chorus", "variation"
const std::vector<effect_type> &effect_types(const std::string &set, const std::string &effect);
const effect_type *find_effect(const std::string &set, const std::string &effect, int msb, int lsb);

struct layout_param
{
	const char *name;
	const char *range;
};
const std::vector<layout_param> &effect_layout(int layout);
const char *layout_name(int layout);

const char *eq_freq_label(int value);   // "" when out of range
const char *gm_name(int prg);           // 1..128

} // namespace xge

#endif
