// license:BSD-3-Clause
//
// XG Editerer's data model, in C++ (the plug-in's own editor; see xged.h).
//
// A port of XG Editerer's xge_format.py. The setup is an image of XG parameter
// memory in XGedit95's .XGE layout; every byte is kept, so a file is written
// back exactly as it was read and only edited bytes change.
//
//   0x0000  7    System        XG 00 00 00-06
//   0x0007  20   Reverb        XG 02 01 00-0D, 10-15
//   0x001B  21   Chorus        XG 02 01 20-2E, 30-35
//   0x0030  39   Variation     XG 02 01 40-60, 70-75
//   0x0057  21   Multi EQ      XG 02 40 00-14
//   0x006C  24   Insertion     XG 03 00 00-11, 20-25
//   0x0084  32 x 104   Multi Part 1-32   XG 08 nn 00-28, 30-6E
//   0x0E10  4 x 79 x 16  Drum Setup 1-4, notes 13-91   XG 3n rr 00-0F
//   0x21DE  32 x 19   Multi Part extension   XG 08 nn 6E-80
//   0x260D  4 x 79 x 19   drum note extensions (kept, not decoded)
//   the rest: kept verbatim
//
// Nothing here depends on the plug-in, so it builds and is tested on its own
// (tests/xge_core_test.cpp checks it byte for byte against the Python version).

#ifndef S_MU2000_XGE_CORE_H
#define S_MU2000_XGE_CORE_H

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xge {

using bytes = std::vector<uint8_t>;
using message = std::vector<uint8_t>;
using messages = std::vector<message>;

constexpr int EXPECTED_SIZE   = 16648;
constexpr int SYSTEM_OFS      = 0x0000;
constexpr int MULTI_EQ_OFS    = 0x0057;
constexpr int INSERTION_OFS   = 0x006C;
constexpr int PART_OFS        = 0x0084;
constexpr int PART_SIZE       = 0x68;
constexpr int PART_COUNT      = 32;
constexpr int DRUM_OFS        = 0x0E10;
constexpr int DRUM_SETUPS     = 4;
constexpr int DRUM_FIRST_NOTE = 13;
constexpr int DRUM_NOTES      = 79;
constexpr int DRUM_NOTE_SIZE  = 16;
constexpr int PART_EXT_OFS    = 0x21DE;
constexpr int PART_EXT_SIZE   = 19;
constexpr int PART_EXT_FIRST  = 0x6E;
constexpr int DRUM_EXT_OFS    = 0x260D;
constexpr int DRUM_EXT_SIZE   = 19;

enum class block { system, reverb, chorus, variation, eq, insertion, part, drum };

const char *block_name(block b);

// Where an effect's fields sit (low address within its XG block)
struct effect_fields
{
	int type;
	std::vector<int> params;   // parameter 1..16
	int wide;                  // the first `wide` params are 14-bit (MSB, LSB)
	int ret, pan, to_rev, to_cho, connection, part, ctrl;   // -1 when the effect has none
};
const effect_fields &fields_of(block effect);   // reverb / chorus / variation / insertion

// The XG low addresses of a block, in the order its bytes sit in the file
const std::vector<int> &addrs_of(block b);

struct send_options
{
	int device = 0;
	bool xg_on = true;
	std::vector<int> parts;    // empty = all 32
	bool all_parts = true;     // false: only `parts` (may be empty: no parts)
	bool drums = true;
	bool insertion = true;
	bool eq = true;
	int drum_setups = DRUM_SETUPS;
	bool part_eq = false;
};

bytes default_image();

class image
{
public:
	image() : data(default_image()) {}
	explicit image(bytes d) : data(std::move(d)) {}

	bytes data;

	// File offset of an XG address, or -1 when the layout has no room for it.
	// index: part 0-31; drum: setup * 79 + (note - 13)
	int offset(block b, int addr, int index = 0) const;
	int get(block b, int addr, int index = 0) const;
	bool set(block b, int addr, int value, int index = 0);   // clamps 0..127; true if it changed

	int master_tune() const;             // -1024 .. +1023 (tenths of a cent)
	void set_master_tune(int v);
	int part_detune(int p) const;        // -128 .. +127
	void set_part_detune(int p, int v);
	int effect_param(block effect, int i) const;
	void set_effect_param(block effect, int i, int v);
	bool is_wide(block effect, int i) const;

	static void xg_address(block b, int addr, int index, int &hi, int &mid, int &lo);
	message param_message(block b, int addr, int index = 0, int device = 0, int length = 1) const;
	messages messages_for(block b, int addr, int index = 0, int device = 0) const;   // after one edit
	static message bulk_message(int hi, int mid, int lo, const bytes &d, int device = 0);
	static message xg_on(int device = 0);

	messages part_messages(int p, int device = 0, bool part_eq = false) const;
	messages all_messages(const send_options &o) const;      // single parameter changes
	messages bulk_messages(const send_options &o) const;     // one dump per block (much faster)
	messages part_bulk_messages(int p, const send_options &o) const;

	int drum_setup_of(int p) const;      // 0-3, or -1 when part p is not a drum part

private:
	bytes block_bytes(block b, const std::vector<int> &addrs, int size, int index) const;
};

// ---- applying SysEx as a module would (opening .syx / .mid)
bool apply_xg_sysex(image &x, const message &m);
messages split_sysex(const bytes &raw);

// ---- XGedit95 files
bool load_file(const std::string &path, bytes &out);           // UTF-8 path
bool save_file(const std::string &path, const bytes &data);    // atomic (temp + rename)

constexpr int XGP_SIZE = 123, XGD_SIZE = 2888, XGF_SIZE = 215;
bytes make_xgp(const image &x, int p);
bool  load_xgp(image &x, int p, const bytes &f);
bytes make_xgd(const image &x, int p);                 // empty when p is not a drum part
int   load_xgd(image &x, int p, const bytes &f);       // drum setup used, or -1
bytes make_xgf(const image &x);
bool  load_xgf(image &x, const bytes &f);

bytes join(const messages &m);   // messages back to back (.syx)

// The pacing a real MU module needs (MIDI cable speed, settle times); seconds
double pause_after(const message &m);
std::vector<double> schedule(const messages &m);   // start of each message, then the end

} // namespace xge

#endif
