// license:BSD-3-Clause
//
// XG Editerer's data model in C++ (xge_core.h). A line-for-line port of
// xge_format.py; tests/xge_core_test.cpp holds it to the Python's bytes.

#include "xge_core.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

#ifdef _WIN32
#include <windows.h>
#endif

namespace xge {

namespace {

std::vector<int> segments(std::initializer_list<std::pair<int, int>> ranges)
{
	std::vector<int> out;
	for (auto [lo, hi] : ranges)
		for (int a = lo; a <= hi; a++)
			out.push_back(a);
	return out;
}

const std::vector<int> &SYSTEM_ADDRS()    { static auto v = segments({ { 0x00, 0x06 } }); return v; }
const std::vector<int> &REVERB_ADDRS()    { static auto v = segments({ { 0x00, 0x0D }, { 0x10, 0x15 } }); return v; }
const std::vector<int> &CHORUS_ADDRS()    { static auto v = segments({ { 0x20, 0x2E }, { 0x30, 0x35 } }); return v; }
const std::vector<int> &VARIATION_ADDRS() { static auto v = segments({ { 0x40, 0x60 }, { 0x70, 0x75 } }); return v; }
const std::vector<int> &EQ_ADDRS()        { static auto v = segments({ { 0x00, 0x14 } }); return v; }
const std::vector<int> &INSERTION_ADDRS() { static auto v = segments({ { 0x00, 0x11 }, { 0x20, 0x25 } }); return v; }
const std::vector<int> &PART_ADDRS()      { static auto v = segments({ { 0x00, 0x28 }, { 0x30, 0x6E } }); return v; }
const std::vector<int> &DRUM_ADDRS()      { static auto v = segments({ { 0x00, 0x0F } }); return v; }

int base_of(block b)
{
	switch (b) {
	case block::system:    return SYSTEM_OFS;
	case block::reverb:    return 0x0007;
	case block::chorus:    return 0x001B;
	case block::variation: return 0x0030;
	case block::eq:        return MULTI_EQ_OFS;
	case block::insertion: return INSERTION_OFS;
	case block::insertion2: return INSERTION2_OFS;
	case block::insertion3: return INSERTION3_OFS;
	case block::insertion4: return INSERTION4_OFS;
	case block::part:      return PART_OFS;
	case block::drum:      return DRUM_OFS;
	}
	return 0;
}

// address -> position within its block, -1 where the block has a gap
const std::vector<int> &index_of(block b)
{
	static std::map<block, std::vector<int>> cache;
	auto it = cache.find(b);
	if (it != cache.end())
		return it->second;
	std::vector<int> idx(128, -1);
	const auto &a = addrs_of(b);
	for (size_t i = 0; i < a.size(); i++)
		idx[size_t(a[i])] = int(i);
	return cache.emplace(b, std::move(idx)).first->second;
}

const std::set<int> EQ_RESERVED = { 0x08, 0x0C, 0x10 };
constexpr int PART_EQ_ADDRS[4] = { 0x72, 0x73, 0x76, 0x77 };

bool is_effect(block b)
{
	return b == block::reverb || b == block::chorus || b == block::variation || b == block::insertion ||
	       b == block::insertion2 || b == block::insertion3 || b == block::insertion4;
}

std::vector<int> range(int lo, int hi_excl, int step = 1)
{
	std::vector<int> v;
	for (int a = lo; a < hi_excl; a += step)
		v.push_back(a);
	return v;
}

std::vector<int> cat(std::vector<int> a, const std::vector<int> &b)
{
	a.insert(a.end(), b.begin(), b.end());
	return a;
}

} // namespace

const char *block_name(block b)
{
	switch (b) {
	case block::system:    return "system";
	case block::reverb:    return "reverb";
	case block::chorus:    return "chorus";
	case block::variation: return "variation";
	case block::eq:        return "eq";
	case block::insertion: return "insertion";
	case block::insertion2: return "insertion2";
	case block::insertion3: return "insertion3";
	case block::insertion4: return "insertion4";
	case block::part:      return "part";
	case block::drum:      return "drum";
	}
	return "?";
}

const std::vector<int> &addrs_of(block b)
{
	switch (b) {
	case block::system:    return SYSTEM_ADDRS();
	case block::reverb:    return REVERB_ADDRS();
	case block::chorus:    return CHORUS_ADDRS();
	case block::variation: return VARIATION_ADDRS();
	case block::eq:        return EQ_ADDRS();
	case block::insertion:
	case block::insertion2:
	case block::insertion3:
	case block::insertion4: return INSERTION_ADDRS();
	case block::part:      return PART_ADDRS();
	case block::drum:      return DRUM_ADDRS();
	}
	return SYSTEM_ADDRS();
}

const effect_fields &fields_of(block effect)
{
	static const effect_fields rev = { 0x00, cat(range(0x02, 0x0C), range(0x10, 0x16)), 0,
	                                   0x0C, 0x0D, -1, -1, -1, -1, -1 };
	static const effect_fields cho = { 0x20, cat(range(0x22, 0x2C), range(0x30, 0x36)), 0,
	                                   0x2C, 0x2D, 0x2E, -1, -1, -1, -1 };
	static const effect_fields var = { 0x40, cat(range(0x42, 0x56, 2), range(0x70, 0x76)), 10,
	                                   0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C };
	static const effect_fields ins = { 0x00, cat(range(0x02, 0x0C), range(0x20, 0x26)), 0,
	                                   -1, -1, -1, -1, -1, 0x0C, 0x0D };
	switch (effect) {
	case block::chorus:    return cho;
	case block::variation: return var;
	case block::insertion:
	case block::insertion2:
	case block::insertion3:
	case block::insertion4: return ins;
	default:               return rev;
	}
}

// ------------------------------------------------------------------ image

int image::offset(block b, int addr, int index) const
{
	if (addr < 0 || addr > 0x7F)
		return -1;
	if (b == block::part) {
		if (index < 0 || index >= PART_MAX || (index >= PART_COUNT && int(data.size()) < FULL_SIZE))
			return -1;
		if (addr > 0x6E) {
			if (!(PART_EXT_FIRST < addr && addr < PART_EXT_FIRST + PART_EXT_SIZE))
				return -1;
			return part_ext_ofs(index) + (addr - PART_EXT_FIRST);
		}
		const int i = index_of(b)[size_t(addr)];
		return i < 0 ? -1 : part_record_ofs(index) + i;
	}
	if (b == block::drum) {
		if (addr >= DRUM_NOTE_SIZE || index < 0 || index >= DRUM_SETUPS * DRUM_NOTES)
			return -1;
		return DRUM_OFS + index * DRUM_NOTE_SIZE + addr;
	}
	const int i = index_of(b)[size_t(addr)];
	return i < 0 ? -1 : base_of(b) + i;
}

int image::get(block b, int addr, int index) const
{
	const int o = offset(b, addr, index);
	return o < 0 || o >= int(data.size()) ? 0 : data[size_t(o)];
}

bool image::set(block b, int addr, int value, int index)
{
	const int o = offset(b, addr, index);
	if (o < 0 || o >= int(data.size()))
		return false;
	value = std::clamp(value, 0, 127);
	if (b == block::insertion) {
		// XGedit95's copy of Insertion 1 in the file's effect tail follows it
		const int c = INSERTION1_COPY_OFS + (o - INSERTION_OFS);
		if (c < int(data.size()))
			data[size_t(c)] = uint8_t(value);
	}
	if (data[size_t(o)] == value)
		return false;
	data[size_t(o)] = uint8_t(value);
	return true;
}

int image::master_tune() const
{
	int n = 0;
	for (int a = 0; a < 4; a++)
		n = n << 4 | (get(block::system, a) & 0x0F);
	return n - 1024;
}

void image::set_master_tune(int v)
{
	const int raw = std::clamp(v + 1024, 0, 2047);
	const int shift[4] = { 12, 8, 4, 0 };
	for (int i = 0; i < 4; i++)
		set(block::system, i, raw >> shift[i] & 0x0F);
}

int image::part_detune(int p) const
{
	return ((get(block::part, 0x09, p) & 0x0F) << 4 | (get(block::part, 0x0A, p) & 0x0F)) - 128;
}

void image::set_part_detune(int p, int v)
{
	const int raw = std::clamp(v + 128, 0, 255);
	set(block::part, 0x09, raw >> 4, p);
	set(block::part, 0x0A, raw & 0x0F, p);
}

int image::effect_param(block effect, int i) const
{
	const effect_fields &f = fields_of(effect);
	const int addr = f.params[size_t(i)];
	if (i < f.wide)
		return get(effect, addr) * 128 + get(effect, addr + 1);
	return get(effect, addr);
}

void image::set_effect_param(block effect, int i, int v)
{
	const effect_fields &f = fields_of(effect);
	const int addr = f.params[size_t(i)];
	if (i < f.wide) {
		v = std::clamp(v, 0, 16383);
		set(effect, addr, v >> 7);
		set(effect, addr + 1, v & 0x7F);
	} else {
		set(effect, addr, v);
	}
}

bool image::is_wide(block effect, int i) const
{
	return i < fields_of(effect).wide;
}

int image::drum_setup_of(int p) const
{
	const int mode = get(block::part, 0x07, p);
	return mode >= 2 && mode <= 5 ? mode - 2 : -1;
}

// ------------------------------------------------------------------ SysEx

void image::xg_address(block b, int addr, int index, int &hi, int &mid, int &lo)
{
	lo = addr;
	switch (b) {
	case block::system:    hi = 0x00; mid = 0x00; break;
	case block::reverb:
	case block::chorus:
	case block::variation: hi = 0x02; mid = 0x01; break;
	case block::eq:        hi = 0x02; mid = 0x40; break;
	case block::insertion: hi = 0x03; mid = 0x00; break;
	case block::insertion2: hi = 0x03; mid = 0x01; break;
	case block::insertion3: hi = 0x03; mid = 0x02; break;
	case block::insertion4: hi = 0x03; mid = 0x03; break;
	case block::part:      hi = 0x08; mid = index; break;
	case block::drum:      hi = 0x30 + index / DRUM_NOTES; mid = DRUM_FIRST_NOTE + index % DRUM_NOTES; break;
	}
}

message image::param_message(block b, int addr, int index, int device, int length) const
{
	int hi, mid, lo;
	xg_address(b, addr, index, hi, mid, lo);
	const int o = offset(b, addr, index);
	message m = { 0xF0, 0x43, uint8_t(0x10 | (device & 0x0F)), 0x4C, uint8_t(hi), uint8_t(mid), uint8_t(lo) };
	for (int k = 0; k < length && o >= 0 && o + k < int(data.size()); k++)
		m.push_back(data[size_t(o + k)]);
	m.push_back(0xF7);
	return m;
}

messages image::messages_for(block b, int addr, int index, int device) const
{
	if (b == block::system && addr <= 0x03)
		return { param_message(block::system, 0x00, 0, device, 4) };
	if (b == block::part && (addr == 0x01 || addr == 0x02 || addr == 0x03))
		// XG applies a bank select only when the program arrives: MSB, LSB, then program
		return { param_message(b, 0x01, index, device), param_message(b, 0x02, index, device),
		         param_message(b, 0x03, index, device) };
	if (b == block::part && (addr == 0x09 || addr == 0x0A))
		return { param_message(b, 0x09, index, device, 2) };
	if (is_effect(b)) {
		const effect_fields &f = fields_of(b);
		if (addr == f.type || addr == f.type + 1)
			return { param_message(b, f.type, 0, device, 2) };
		for (int i = 0; i < f.wide; i++) {
			const int a = f.params[size_t(i)];
			if (addr == a || addr == a + 1)
				return { param_message(b, a, 0, device, 2) };
		}
	}
	return { param_message(b, addr, index, device) };
}

message image::bulk_message(int hi, int mid, int lo, const bytes &d, int device)
{
	const int size = int(d.size());
	message body = { uint8_t(size >> 7), uint8_t(size & 0x7F), uint8_t(hi), uint8_t(mid), uint8_t(lo) };
	body.insert(body.end(), d.begin(), d.end());
	int sum = 0;
	for (uint8_t v : body)
		sum += v;
	message m = { 0xF0, 0x43, uint8_t(device & 0x0F), 0x4C };
	m.insert(m.end(), body.begin(), body.end());
	m.push_back(uint8_t((-sum) & 0x7F));
	m.push_back(0xF7);
	return m;
}

message image::xg_on(int device)
{
	return { 0xF0, 0x43, uint8_t(0x10 | device), 0x4C, 0x00, 0x00, 0x7E, 0x00, 0xF7 };
}

messages image::part_messages(int p, int device, bool part_eq) const
{
	messages out;
	for (int a : PART_ADDRS()) {
		if (a == 0x0A)
			continue;   // sent with 0x09 (detune is two bytes)
		if (a == 0x09)
			out.push_back(param_message(block::part, 0x09, p, device, 2));
		else if (a == 0x01 || a == 0x02 || a == 0x03)
			out.push_back(param_message(block::part, a, p, device));
		else
			out.push_back(messages_for(block::part, a, p, device)[0]);
	}
	if (part_eq)
		for (int a : PART_EQ_ADDRS)
			out.push_back(messages_for(block::part, a, p, device)[0]);
	return out;
}

namespace {

std::vector<int> part_list(const send_options &o)
{
	if (o.all_parts) {
		std::vector<int> v;
		for (int p = 0; p < std::clamp(o.part_count, 0, PART_MAX); p++)
			v.push_back(p);
		return v;
	}
	return o.parts;
}

} // namespace

messages image::all_messages(const send_options &o) const
{
	messages msgs;
	const int dev = o.device;
	if (o.xg_on)
		msgs.push_back(xg_on(dev));
	msgs.push_back(param_message(block::system, 0x00, 0, dev, 4));
	for (int a : { 0x04, 0x05, 0x06 })
		msgs.push_back(param_message(block::system, a, 0, dev));
	auto effect_msgs = [&](block eff) {
		std::set<int> done;
		for (int a : addrs_of(eff)) {
			if (done.count(a))
				continue;
			message m = messages_for(eff, a, 0, dev)[0];
			const int n = int(m.size()) - 8;
			for (int k = a; k < a + n; k++)
				done.insert(k);
			msgs.push_back(std::move(m));
		}
	};
	for (block eff : { block::reverb, block::chorus, block::variation })
		effect_msgs(eff);
	if (o.eq)
		for (int a : EQ_ADDRS())
			if (!EQ_RESERVED.count(a))
				msgs.push_back(param_message(block::eq, a, 0, dev));
	if (o.insertion)
		effect_msgs(block::insertion);
	if (o.insertion2)
		effect_msgs(block::insertion2);
	if (o.insertion34) {
		effect_msgs(block::insertion3);
		effect_msgs(block::insertion4);
	}
	std::set<int> used;
	for (int p : part_list(o)) {
		messages pm = part_messages(p, dev, o.part_eq);
		msgs.insert(msgs.end(), pm.begin(), pm.end());
		const int mode = get(block::part, 0x07, p);
		if (mode >= 2)
			used.insert(mode - 2);
	}
	if (o.drums)
		for (int s : used)
			if (s < std::min(o.drum_setups, DRUM_SETUPS))
				for (int note = 0; note < DRUM_NOTES; note++) {
					const int ofs = offset(block::drum, 0, s * DRUM_NOTES + note);
					msgs.push_back(bulk_message(0x30 + s, DRUM_FIRST_NOTE + note, 0x00,
					                            bytes(data.begin() + ofs, data.begin() + ofs + DRUM_NOTE_SIZE), dev));
				}
	return msgs;
}

bytes image::block_bytes(block b, const std::vector<int> &addrs, int size, int index) const
{
	bytes d(size_t(size), 0);
	for (int a : addrs)
		if (a < size)
			d[size_t(a)] = uint8_t(get(b, a, index));
	return d;
}

messages image::bulk_messages(const send_options &o) const
{
	messages msgs;
	const int dev = o.device;
	if (o.xg_on)
		msgs.push_back(xg_on(dev));
	msgs.push_back(bulk_message(0x00, 0x00, 0x00, block_bytes(block::system, SYSTEM_ADDRS(), 7, 0), dev));
	bytes eff(0x76, 0);
	for (block b : { block::reverb, block::chorus, block::variation })
		for (int a : addrs_of(b))
			eff[size_t(a)] = uint8_t(get(b, a));
	msgs.push_back(bulk_message(0x02, 0x01, 0x00, eff, dev));
	if (o.eq)
		msgs.push_back(bulk_message(0x02, 0x40, 0x00, block_bytes(block::eq, EQ_ADDRS(), 0x15, 0), dev));
	if (o.insertion)
		msgs.push_back(bulk_message(0x03, 0x00, 0x00, block_bytes(block::insertion, INSERTION_ADDRS(), 0x26, 0), dev));
	if (o.insertion2)
		msgs.push_back(bulk_message(0x03, 0x01, 0x00, block_bytes(block::insertion2, INSERTION_ADDRS(), 0x26, 0), dev));
	if (o.insertion34) {
		msgs.push_back(bulk_message(0x03, 0x02, 0x00, block_bytes(block::insertion3, INSERTION_ADDRS(), 0x26, 0), dev));
		msgs.push_back(bulk_message(0x03, 0x03, 0x00, block_bytes(block::insertion4, INSERTION_ADDRS(), 0x26, 0), dev));
	}
	std::set<int> used;
	for (int p : part_list(o)) {
		const int size = o.part_eq ? 0x78 : 0x6F;
		std::vector<int> addrs = PART_ADDRS();
		if (o.part_eq)
			for (int a = 0x6F; a < 0x78; a++)
				addrs.push_back(a);
		msgs.push_back(bulk_message(0x08, p, 0x00, block_bytes(block::part, addrs, size, p), dev));
		const int mode = get(block::part, 0x07, p);
		if (mode >= 2)
			used.insert(mode - 2);
	}
	if (o.drums)
		for (int s : used)
			if (s < std::min(o.drum_setups, DRUM_SETUPS))
				for (int note = 0; note < DRUM_NOTES; note++) {
					const int ofs = offset(block::drum, 0, s * DRUM_NOTES + note);
					msgs.push_back(bulk_message(0x30 + s, DRUM_FIRST_NOTE + note, 0x00,
					                            bytes(data.begin() + ofs, data.begin() + ofs + DRUM_NOTE_SIZE), dev));
				}
	return msgs;
}

messages image::part_bulk_messages(int p, const send_options &o) const
{
	const int size = o.part_eq ? 0x78 : 0x6F;
	std::vector<int> addrs = PART_ADDRS();
	if (o.part_eq)
		for (int a = 0x6F; a < 0x78; a++)
			addrs.push_back(a);
	messages msgs = { bulk_message(0x08, p, 0x00, block_bytes(block::part, addrs, size, p), o.device) };
	const int s = get(block::part, 0x07, p) - 2;
	if (o.drums && s >= 0 && s < std::min(o.drum_setups, DRUM_SETUPS))
		for (int note = 0; note < DRUM_NOTES; note++) {
			const int ofs = offset(block::drum, 0, s * DRUM_NOTES + note);
			msgs.push_back(bulk_message(0x30 + s, DRUM_FIRST_NOTE + note, 0x00,
			                            bytes(data.begin() + ofs, data.begin() + ofs + DRUM_NOTE_SIZE), o.device));
		}
	return msgs;
}

// ------------------------------------------------------------------ default setup

namespace {

bytes default_file_image();

// Parts 33-64 as the MU2000 starts: each on its own channel (C1..D16), parts 42
// and 58 drums (manual, MIDI data format table 1-8); the rest as parts 1-32
void default_extra_parts(bytes &d)
{
	static const bytes base = default_file_image();
	for (int p = PART_COUNT; p < PART_MAX; p++) {
		const int src = p % 16 == 9 ? 9 : 0;   // a drum part or a normal one, as a pattern
		std::copy(base.begin() + part_record_ofs(src), base.begin() + part_record_ofs(src) + PART_SIZE,
		          d.begin() + part_record_ofs(p));
		std::copy(base.begin() + part_ext_ofs(src), base.begin() + part_ext_ofs(src) + PART_EXT_SIZE,
		          d.begin() + part_ext_ofs(p));
		const auto &idx = index_of(block::part);
		d[size_t(part_record_ofs(p) + idx[0x04])] = uint8_t(p);                     // Rcv channel = part
		d[size_t(part_record_ofs(p) + idx[0x07])] = uint8_t(p % 16 == 9 ? 1 : 0);   // DRUM
		d[size_t(part_record_ofs(p) + idx[0x01])] = uint8_t(p % 16 == 9 ? 0x7F : 0);
	}
}

} // namespace

namespace {

void default_insertion34(bytes &d)
{
	// Distortion, like Insertion 1's default (manual: 49 = DISTORTION)
	static const bytes base = default_file_image();
	std::copy(base.begin() + INSERTION_OFS, base.begin() + INSERTION_OFS + 24, d.begin() + INSERTION3_OFS);
	std::copy(base.begin() + INSERTION_OFS, base.begin() + INSERTION_OFS + 24, d.begin() + INSERTION4_OFS);
}

} // namespace

bytes default_image()
{
	bytes d = default_file_image();
	d.resize(FULL_SIZE, 0);
	default_extra_parts(d);
	default_insertion34(d);
	return d;
}

bytes widen(bytes file)
{
	if (int(file.size()) >= FULL_SIZE)
		return file;
	const size_t n = file.size();
	file.resize(FULL_SIZE, 0);
	if (n <= size_t(EXTRA_PART_OFS))
		default_extra_parts(file);
	if (n <= size_t(INSERTION3_OFS))
		default_insertion34(file);
	return file;
}

namespace {

bytes default_file_image()
{
	bytes d(EXPECTED_SIZE, 0);
	const uint8_t sys[7] = { 0x00, 0x04, 0x00, 0x00, 0x7F, 0x00, 0x40 };
	std::copy(sys, sys + 7, d.begin());
	const uint8_t rev[20] = { 0x01, 0x00, 0x12, 0x0A, 0x08, 0x0D, 0x31, 0, 0, 0, 0, 0, 0x40, 0x40, 0, 0, 0, 0, 0, 0 };
	const uint8_t cho[21] = { 0x41, 0x00, 0x06, 0x36, 0x4D, 0x6A, 0x00, 0x1C, 0x40, 0x2E, 0x40, 0x40, 0x40, 0x40,
	                          0x00, 0x2E, 0x40, 0x0A, 0, 0, 0 };
	uint8_t var[39] = { 0x05, 0x00 };
	const uint8_t var_tail[17] = { 0x40, 0x40, 0x00, 0x00, 0x00, 0x7F, 0x40, 0x40, 0x40, 0x40, 0x40, 0, 0, 0, 0, 0, 0 };
	std::copy(var_tail, var_tail + 17, var + 22);
	std::copy(rev, rev + 20, d.begin() + 0x07);
	std::copy(cho, cho + 21, d.begin() + 0x1B);
	std::copy(var, var + 39, d.begin() + 0x30);
	const uint8_t eq[21] = { 0x00, 0x40, 0x0C, 0x07, 0x00, 0x40, 0x1C, 0x07, 0x00, 0x40, 0x22, 0x07,
	                         0x00, 0x40, 0x2E, 0x07, 0x00, 0x40, 0x34, 0x07, 0x00 };
	std::copy(eq, eq + 21, d.begin() + 0x57);
	uint8_t ins[24] = { 0x49, 0x00 };
	for (int i = 2; i < 12; i++) ins[i] = 0x40;
	ins[12] = 0x7F;
	for (int i = 13; i < 18; i++) ins[i] = 0x40;
	std::copy(ins, ins + 24, d.begin() + 0x6C);
	for (int p = 0; p < PART_COUNT; p++) {
		std::map<int, int> v = { { 0x00, 2 }, { 0x01, 0 }, { 0x02, 0 }, { 0x03, 0 },
		                         { 0x04, p < 16 ? p % 16 : (p - 16) % 16 }, { 0x05, 1 }, { 0x06, 1 },
		                         { 0x07, p % 16 == 9 ? 2 : 0 }, { 0x08, 0x40 }, { 0x09, 0x08 }, { 0x0A, 0x00 },
		                         { 0x0B, 0x64 }, { 0x0C, 0x40 }, { 0x0D, 0x40 }, { 0x0E, 0x40 }, { 0x0F, 0x00 },
		                         { 0x10, 0x7F }, { 0x11, 0x7F }, { 0x12, 0x00 }, { 0x13, 0x28 }, { 0x14, 0x00 },
		                         { 0x23, 0x42 }, { 0x20, 0x0A } };
		if (p % 16 == 9)
			v[0x01] = 0x7F;
		const std::set<int> mid = { 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x23, 0x24, 0x25 };
		for (int a = 0x15; a < 0x29; a++)
			v.emplace(a, mid.count(a) ? 0x40 : 0);
		for (int a = 0x30; a < 0x41; a++) v[a] = 1;
		for (int a = 0x41; a < 0x50; a++) v[a] = 0x40;
		for (auto [a, x] : std::map<int, int>{ { 0x53, 0x40 }, { 0x54, 0x40 }, { 0x55, 0x40 }, { 0x59, 0x10 },
		                                       { 0x5A, 0x40 }, { 0x5B, 0x40 }, { 0x5C, 0x40 }, { 0x60, 0x11 },
		                                       { 0x61, 0x40 }, { 0x62, 0x40 }, { 0x63, 0x40 }, { 0x69, 0x40 },
		                                       { 0x6A, 0x40 }, { 0x6B, 0x40 }, { 0x6C, 0x40 }, { 0x6D, 0x01 },
		                                       { 0x6E, 0x7F } })
			v[a] = x;
		const auto &pa = PART_ADDRS();
		for (size_t i = 0; i < pa.size(); i++) {
			auto it = v.find(pa[i]);
			d[size_t(PART_OFS + p * PART_SIZE) + i] = uint8_t(it == v.end() ? 0 : it->second);
		}
	}
	const uint8_t gap[14] = { 0, 0, 0, 0x40, 0x40, 0x40, 0x40, 0x7F, 0x7F, 0, 3, 0, 0, 0 };
	std::copy(gap, gap + 14, d.begin() + 0x21D0);
	const uint8_t ext[19] = { 0x40, 0x40, 0x3E, 0x40, 0x40, 0x40, 0x40, 0x40, 0x0C, 0x36, 0x22, 0x2E, 7, 7, 7, 7, 0, 0, 0 };
	for (int p = 0; p < PART_COUNT; p++)
		std::copy(ext, ext + 19, d.begin() + PART_EXT_OFS + p * PART_EXT_SIZE);
	const uint8_t note[16] = { 0x40, 0x40, 0x7F, 0x00, 0x40, 0x7F, 0x7F, 0x7F, 0x00, 0x00, 0x01, 0x40, 0x40, 0x40, 0x40, 0x40 };
	for (int i = 0; i < DRUM_SETUPS * DRUM_NOTES; i++)
		std::copy(note, note + 16, d.begin() + DRUM_OFS + i * 16);
	// Insertion 1 again in XGedit95's effect tail, and Insertion 2 (Distortion, like 1)
	std::copy(ins, ins + 24, d.begin() + INSERTION1_COPY_OFS);
	std::copy(ins, ins + 24, d.begin() + INSERTION2_OFS);
	return d;
}

} // namespace

// ------------------------------------------------------------------ applying SysEx

namespace {

int xg_address_offset(int h, int m, int l)
{
	const image probe;   // only for its offset(); the layout is the same for every image
	if (h == 0x00 && m == 0x00 && l <= 0x06)
		return SYSTEM_OFS + l;
	if (h == 0x02 && m == 0x01) {
		for (block b : { block::reverb, block::chorus, block::variation }) {
			const int o = probe.offset(b, l);
			if (o >= 0)
				return o;
		}
		return -1;
	}
	if (h == 0x02 && m == 0x40)
		return probe.offset(block::eq, l);
	if (h == 0x03 && m == 0x00)
		return probe.offset(block::insertion, l);
	if (h == 0x03 && m == 0x01)
		return probe.offset(block::insertion2, l);
	if (h == 0x03 && m == 0x02)
		return probe.offset(block::insertion3, l);
	if (h == 0x03 && m == 0x03)
		return probe.offset(block::insertion4, l);
	if (h == 0x08 && m < PART_MAX)
		return probe.offset(block::part, l, m);
	if (h >= 0x30 && h < 0x30 + DRUM_SETUPS && m >= DRUM_FIRST_NOTE && m < DRUM_FIRST_NOTE + DRUM_NOTES && l < 16)
		return DRUM_OFS + ((h - 0x30) * DRUM_NOTES + m - DRUM_FIRST_NOTE) * DRUM_NOTE_SIZE + l;
	return -1;
}

} // namespace

bool apply_xg_sysex(image &x, const message &m)
{
	if (m.size() >= 4 && m[0] == 0xF0 && m[1] == 0x7E && m[2] == 0x7F && m[3] == 0x09) {   // GM System On
		x.data = default_image();
		return true;
	}
	if (m.size() < 9 || m[1] != 0x43 || m[3] != 0x4C)
		return false;
	const int kind = m[2] & 0xF0;
	int h, mm, l;
	bytes d;
	if (kind == 0x10) {   // parameter change: F0 43 1n 4C hh mm ll data... F7
		h = m[4]; mm = m[5]; l = m[6];
		d.assign(m.begin() + 7, m.end() - 1);
		if (h == 0 && mm == 0 && (l == 0x7E || l == 0x7F)) {   // XG System On / All Parameter Reset
			x.data = default_image();
			return true;
		}
	} else if (kind == 0x00) {   // bulk: F0 43 0n 4C sizeH sizeL hh mm ll data... sum F7
		const size_t n = size_t(m[4]) << 7 | m[5];
		h = m[6]; mm = m[7]; l = m[8];
		const size_t end = std::min(m.size(), 9 + n);
		d.assign(m.begin() + 9, m.begin() + long(end));
	} else {
		return false;
	}
	bool hit = false;
	for (size_t k = 0; k < d.size(); k++) {
		const int v = (h << 14 | mm << 7 | l) + int(k);
		const int o = xg_address_offset(v >> 14 & 0x7F, v >> 7 & 0x7F, v & 0x7F);
		if (o >= 0 && o < int(x.data.size())) {
			x.data[size_t(o)] = d[k] & 0x7F;
			hit = true;
		}
	}
	return hit;
}

messages split_sysex(const bytes &raw)
{
	messages out;
	size_t i = 0;
	for (;;) {
		auto a = std::find(raw.begin() + long(i), raw.end(), 0xF0);
		if (a == raw.end())
			return out;
		auto b = std::find(a + 1, raw.end(), 0xF7);
		if (b == raw.end())
			return out;
		out.emplace_back(a, b + 1);
		i = size_t(b - raw.begin()) + 1;
	}
}

// ------------------------------------------------------------------ files

bool load_file(const std::string &path, bytes &out)
{
#ifdef _WIN32
	const int wn = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
	std::wstring w(size_t(wn), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), wn);
	FILE *f = _wfopen(w.c_str(), L"rb");
#else
	FILE *f = fopen(path.c_str(), "rb");
#endif
	if (!f)
		return false;
	out.clear();
	uint8_t buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		out.insert(out.end(), buf, buf + n);
	fclose(f);
	return true;
}

bool save_file(const std::string &path, const bytes &data)
{
	const std::string tmp = path + ".tmp";
#ifdef _WIN32
	auto wide = [](const std::string &s) {
		const int wn = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
		std::wstring w(size_t(wn), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), wn);
		return w;
	};
	FILE *f = _wfopen(wide(tmp).c_str(), L"wb");
#else
	FILE *f = fopen(tmp.c_str(), "wb");
#endif
	if (!f)
		return false;
	const size_t n = data.size() == size_t(FULL_SIZE) ? size_t(EXPECTED_SIZE) : data.size();
	const bool ok = fwrite(data.data(), 1, n, f) == n;
	fclose(f);
	if (!ok)
		return false;
#ifdef _WIN32
	return MoveFileExW(wide(tmp).c_str(), wide(path).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
	return rename(tmp.c_str(), path.c_str()) == 0;
#endif
}

namespace {

constexpr int XGP_EXT_FIRST = 0x70;
constexpr int FX_MAIN_LO = 0x07, FX_MAIN_HI = 0x84;
constexpr int FX_TAIL_LO = 0x25B0, FX_TAIL_HI = 0x260A;

void part_bytes(const image &x, int p, bytes &main, bytes &ext)
{
	main.assign(x.data.begin() + part_record_ofs(p), x.data.begin() + part_record_ofs(p) + PART_SIZE);
	ext.assign(19, 0x40);
	for (int k = 0; k < 19; k++) {
		const int addr = XGP_EXT_FIRST + k;
		if (addr < PART_EXT_FIRST + PART_EXT_SIZE)
			ext[size_t(k)] = x.data[size_t(part_ext_ofs(p) + addr - PART_EXT_FIRST)];
	}
}

void set_part_bytes(image &x, int p, const uint8_t *main, const uint8_t *ext)
{
	std::copy(main, main + PART_SIZE, x.data.begin() + part_record_ofs(p));
	if (ext)
		for (int k = 0; k < 19; k++) {
			const int addr = XGP_EXT_FIRST + k;
			if (addr < PART_EXT_FIRST + PART_EXT_SIZE)
				x.data[size_t(part_ext_ofs(p) + addr - PART_EXT_FIRST)] = ext[k];
		}
}

} // namespace

bytes make_xgp(const image &x, int p)
{
	bytes main, ext;
	part_bytes(x, p, main, ext);
	main.insert(main.end(), ext.begin(), ext.end());
	return main;
}

bool load_xgp(image &x, int p, const bytes &f)
{
	if (f.size() != XGP_SIZE)
		return false;
	set_part_bytes(x, p, f.data(), f.data() + PART_SIZE);
	return true;
}

bytes make_xgd(const image &x, int p)
{
	const int s = x.drum_setup_of(p);
	if (s < 0)
		return {};
	bytes out, ext;
	part_bytes(x, p, out, ext);
	out.insert(out.end(), ext.begin(), ext.end());
	const int n = DRUM_NOTES * DRUM_NOTE_SIZE, e = DRUM_NOTES * DRUM_EXT_SIZE;
	out.insert(out.end(), x.data.begin() + DRUM_OFS + s * n, x.data.begin() + DRUM_OFS + (s + 1) * n);
	out.insert(out.end(), x.data.begin() + DRUM_EXT_OFS + s * e, x.data.begin() + DRUM_EXT_OFS + (s + 1) * e);
	return out;
}

int load_xgd(image &x, int p, const bytes &f)
{
	if (f.size() != XGD_SIZE)
		return -1;
	set_part_bytes(x, p, f.data(), nullptr);   // its 19 extension bytes are unused in .XGD files
	int s = x.drum_setup_of(p);
	if (s < 0) {
		s = 0;
		x.set(block::part, 0x07, 2, p);
	}
	const int o = PART_SIZE + 19, n = DRUM_NOTES * DRUM_NOTE_SIZE, e = DRUM_NOTES * DRUM_EXT_SIZE;
	std::copy(f.begin() + o, f.begin() + o + n, x.data.begin() + DRUM_OFS + s * n);
	std::copy(f.begin() + o + n, f.begin() + o + n + e, x.data.begin() + DRUM_EXT_OFS + s * e);
	return s;
}

bytes make_xgf(const image &x)
{
	bytes out(x.data.begin() + FX_MAIN_LO, x.data.begin() + FX_MAIN_HI);
	out.insert(out.end(), x.data.begin() + FX_TAIL_LO, x.data.begin() + FX_TAIL_HI);
	return out;
}

bool load_xgf(image &x, const bytes &f)
{
	if (f.size() != XGF_SIZE)
		return false;
	const int n = FX_MAIN_HI - FX_MAIN_LO;
	std::copy(f.begin(), f.begin() + n, x.data.begin() + FX_MAIN_LO);
	std::copy(f.begin() + n, f.end(), x.data.begin() + FX_TAIL_LO);
	return true;
}

bytes join(const messages &m)
{
	bytes out;
	for (const message &x : m)
		out.insert(out.end(), x.begin(), x.end());
	return out;
}

double pause_after(const message &m)
{
	if (m.size() > 8 && m[0] == 0xF0 && m[1] == 0x43) {
		if ((m[2] & 0xF0) == 0x00)
			return m.size() > 48 ? 0.030 : 0.010;   // bulk: the module stores the block
		if (m[4] == 0x00 && m[5] == 0x00 && m[6] == 0x7E)
			return 0.120;                           // XG System On
	}
	return 0.0;
}

std::vector<double> schedule(const messages &m)
{
	std::vector<double> t;
	double now = 0;
	for (const message &x : m) {
		t.push_back(now);
		now += double(x.size()) / 3125.0 + pause_after(x);
	}
	t.push_back(now);
	return t;
}

// ------------------------------------------------------------------ Standard MIDI Files

namespace {

struct smf_event { long t; int seq; message m; bool note; };

std::vector<smf_event> smf_events(const bytes &raw)
{
	std::vector<smf_event> out;
	if (raw.size() < 14 || raw[0] != 'M' || raw[1] != 'T' || raw[2] != 'h' || raw[3] != 'd')
		return out;
	auto be32 = [&raw](size_t p) { return size_t(raw[p]) << 24 | size_t(raw[p + 1]) << 16 | size_t(raw[p + 2]) << 8 | raw[p + 3]; };
	size_t pos = 8 + be32(4);
	int seq = 0;
	while (pos + 8 <= raw.size()) {
		const bool trk_ok = raw[pos] == 'M' && raw[pos + 1] == 'T' && raw[pos + 2] == 'r' && raw[pos + 3] == 'k';
		const size_t ln = be32(pos + 4);
		const size_t a = pos + 8, b = std::min(raw.size(), a + ln);
		pos = a + ln;
		if (!trk_ok)
			continue;
		size_t i = a;
		long t = 0;
		int status = 0;
		message pending;
		auto vl = [&]() {
			long n = 0;
			while (i < b) {
				const uint8_t c = raw[i++];
				n = n << 7 | (c & 0x7F);
				if (c < 0x80)
					break;
			}
			return n;
		};
		while (i < b) {
			t += vl();
			if (i >= b)
				break;
			const uint8_t c = raw[i];
			if (c == 0xFF) {
				if (i + 1 >= b)
					break;
				const uint8_t typ = raw[i + 1];
				i += 2;
				i += size_t(vl());
				if (typ == 0x2F)
					break;
				continue;
			}
			if (c == 0xF0 || c == 0xF7) {
				i++;
				const size_t n = size_t(vl());
				const size_t e = std::min(b, i + n);
				if (c == 0xF0)
					pending.assign(1, 0xF0);
				pending.insert(pending.end(), raw.begin() + long(i), raw.begin() + long(e));
				i = e;
				if (!pending.empty() && pending.back() == 0xF7) {
					out.push_back({ t, seq++, pending, false });
					pending.clear();
				}
				continue;
			}
			if (c & 0x80) {
				status = c;
				i++;
			}
			const int hi = status & 0xF0;
			if (hi == 0x90 && i + 1 < b && raw[i + 1] > 0)
				out.push_back({ t, seq++, {}, true });
			i += (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
		}
	}
	std::stable_sort(out.begin(), out.end(), [](const smf_event &x, const smf_event &y) {
		return x.t != y.t ? x.t < y.t : x.seq < y.seq;
	});
	return out;
}

void put_varlen(bytes &o, unsigned long n)
{
	uint8_t tmp[5];
	int k = 0;
	tmp[k++] = uint8_t(n & 0x7F);
	while (n >>= 7)
		tmp[k++] = uint8_t(0x80 | (n & 0x7F));
	while (k--)
		o.push_back(tmp[k]);
}

} // namespace

messages sysex_from_smf(const bytes &raw)
{
	messages out;
	for (smf_event &e : smf_events(raw))
		if (!e.note)
			out.push_back(std::move(e.m));
	return out;
}

bool smf_has_notes(const bytes &raw)
{
	for (const smf_event &e : smf_events(raw))
		if (e.note)
			return true;
	return false;
}

bytes smf_with_sysex(const messages &msgs, const std::string &name)
{
	constexpr int PPQ = 480, TEMPO = 500000;
	const double secs_per_tick = TEMPO / 1e6 / PPQ;
	const std::vector<double> times = schedule(msgs);
	bytes trk;
	if (!name.empty()) {
		const std::string nb = name.substr(0, 120);
		trk.insert(trk.end(), { 0x00, 0xFF, 0x03 });
		put_varlen(trk, nb.size());
		trk.insert(trk.end(), nb.begin(), nb.end());
	}
	trk.insert(trk.end(), { 0x00, 0xFF, 0x51, 0x03, uint8_t(TEMPO >> 16), uint8_t(TEMPO >> 8 & 0xFF), uint8_t(TEMPO & 0xFF) });
	long last = 0;
	for (size_t k = 0; k < msgs.size(); k++) {
		const long tick = std::lround(times[k] / secs_per_tick);
		put_varlen(trk, static_cast<unsigned long>(tick - last));
		trk.push_back(0xF0);
		put_varlen(trk, msgs[k].size() - 1);
		trk.insert(trk.end(), msgs[k].begin() + 1, msgs[k].end());
		last = tick;
	}
	const long end = std::lround(times.back() / secs_per_tick);
	put_varlen(trk, static_cast<unsigned long>(std::max(0L, end - last)));
	trk.insert(trk.end(), { 0xFF, 0x2F, 0x00 });
	bytes f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, uint8_t(PPQ >> 8), uint8_t(PPQ & 0xFF), 'M', 'T', 'r', 'k' };
	const size_t n = trk.size();
	f.insert(f.end(), { uint8_t(n >> 24), uint8_t(n >> 16 & 0xFF), uint8_t(n >> 8 & 0xFF), uint8_t(n & 0xFF) });
	f.insert(f.end(), trk.begin(), trk.end());
	return f;
}

} // namespace xge
