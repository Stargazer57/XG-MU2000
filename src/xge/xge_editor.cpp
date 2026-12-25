// license:BSD-3-Clause
// xge_editor.h: XG Editerer's main panel, native

#include "xge_editor.h"

#include "xge_draw.h"
#include "xge_settings.h"
#include "xge_tables.h"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <filesystem>

namespace xge {

namespace {

constexpr float BASE_W = 737, BASE_H = 498;

double now_s()
{
	using namespace std::chrono;
	return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string fmt(const char *f, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(buf, sizeof(buf), f, ap);
	va_end(ap);
	return buf;
}

std::string upper(std::string s)
{
	for (char &c : s)
		if (c >= 'a' && c <= 'z')
			c = char(c - 32);
	return s;
}

const char *const NOTE_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

std::string note_name(int n) { return fmt("%s%d", NOTE_NAMES[((n % 12) + 12) % 12], n / 12 - 2); }
std::string fmt_signed(int v) { return v > 0 ? fmt("+%d", v) : fmt("%d", v); }
std::string fmt_int(int v) { return fmt("%d", v); }

std::string fmt_pan(int v)
{
	if (v == 0)
		return "RND";
	if (v == 64)
		return "C";
	return v < 64 ? fmt("L%d", 64 - v) : fmt("R%d", v - 64);
}

std::string eq_freq_short(int v)
{
	std::string t = eq_freq_label(v);
	if (t.empty())
		return fmt_int(v);
	const size_t par = t.find('(');
	if (par != std::string::npos) {
		t = t.substr(0, par);
		while (!t.empty() && t.back() == ' ')
			t.pop_back();
	}
	auto repl = [&t](const std::string &a, const std::string &b) {
		for (size_t p; (p = t.find(a)) != std::string::npos;)
			t.replace(p, a.size(), b);
	};
	repl(" kHz", "K");
	repl(" Hz", "");
	return t;
}

const std::map<std::string, std::string> &abbrevs()
{
	static const std::map<std::string, std::string> m = {
		{ "Reverb Time", "TIME" }, { "Diffusion", "DIFF" }, { "Initial Delay", "I.DLY" }, { "HPF Cutoff", "HPF" },
		{ "LPF Cutoff", "LPF" }, { "Width", "WIDTH" }, { "Height", "HEIGHT" }, { "Depth", "DEPTH" },
		{ "Wall Variation", "WALL" }, { "Dry / Wet", "D/W" }, { "Reverb Delay", "R.DLY" }, { "Density", "DENSE" },
		{ "ER / Reverb Balance", "BAL" }, { "High Damp", "DAMP" }, { "Feedback Level", "FB" },
		{ "LFO Frequency", "FREQ" }, { "LFO Depth", "DEPTH" }, { "Delay Offset", "OFFSET" },
		{ "EQ Low Frequency", "LO F" }, { "EQ Low Gain", "LO G" }, { "EQ High Frequency", "HI F" },
		{ "EQ High Gain", "HI G" }, { "EQ Mid Frequency", "MID F" }, { "EQ Mid Gain", "MID G" },
		{ "EQ Mid Width", "MID W" }, { "Input Select", "INPUT" }, { "Input Mode", "MODE" }, { "Drive", "DRIVE" },
		{ "Output Level", "OUT" }, { "Edge (Clip Curve)", "EDGE" }, { "Pan Direction", "DIR" },
		{ "Lch Delay", "L DLY" }, { "Rch Delay", "R DLY" }, { "Cch Delay", "C DLY" }, { "Cch Level", "C LVL" },
		{ "Lch Delay 1", "L DLY1" }, { "Rch Delay 1", "R DLY1" }, { "Lch Delay 2", "L DLY2" },
		{ "Rch Delay 2", "R DLY2" }, { "Delay 2 Level", "DLY2 L" }, { "Lch Feedback Level", "L FB" },
		{ "Rch Feedback Level", "R FB" }, { "L to R Delay", "L>R" }, { "R to L Delay", "R>L" },
		{ "Feedback Delay", "FB DLY" }, { "Feedback Delay 1", "FB D1" }, { "Feedback Delay 2", "FB D2" },
		{ "Attack", "ATTACK" }, { "Release", "RELEASE" }, { "Threshold", "THRESH" }, { "Ratio", "RATIO" },
		{ "Sensitivity", "SENS" }, { "Resonance", "RESO" }, { "Cutoff Frequency Offset", "CUTOFF" },
		{ "Phase Shift Offset", "PHASE" }, { "Stage", "STAGE" }, { "Diffusion Mode", "DIFF M" },
		{ "Pitch", "PITCH" }, { "Initial Delay 1", "I.DLY1" }, { "Initial Delay 2", "I.DLY2" },
		{ "Fine 1", "FINE1" }, { "Fine 2", "FINE2" }, { "Delay Time", "DELAY" }, { "Delay Time L", "DLY L" },
		{ "Delay Time R", "DLY R" }, { "Delay Mix", "D MIX" }, { "Room Size", "SIZE" }, { "Liveness", "LIVE" },
		{ "Type", "TYPE" }, { "Level", "LEVEL" }, { "Mode", "MODE" }, { "Speed", "SPEED" }, { "Mix Level", "MIX" },
	};
	return m;
}

std::string abbrev(const std::string &name)
{
	auto it = abbrevs().find(name);
	if (it != abbrevs().end())
		return it->second;
	std::string s = name;
	for (char &c : s)
		if (c == '/' || c == '(' || c == ')')
			c = ' ';
	std::vector<std::string> words;
	size_t i = 0;
	while (i < s.size()) {
		while (i < s.size() && s[i] == ' ')
			i++;
		size_t j = i;
		while (j < s.size() && s[j] != ' ')
			j++;
		if (j > i)
			words.push_back(s.substr(i, j - i));
		i = j;
	}
	if (words.empty())
		return "";
	if (words.size() == 1)
		return upper(words[0].substr(0, 6));
	return upper((words[0].substr(0, 3) + " " + words[1].substr(0, 3))).substr(0, 7);
}

struct model_info
{
	const char *id, *name;
	int parts;
	const char *data, *fx;
	bool ins, eq;
	int drums;
	bool exact, peq;
	bool ins2;                  // Insertion Effect 2
	bool ins4 = false;          // Insertion Effects 3 and 4 (MU1000 / MU2000)
};

const model_info MODELS[] = {
	{ "GENERIC_XG_16", "Generic XG (16 parts)", 16, "MU50", "MU50", false, false, 2, false, false, false },
	{ "MU10", "MU10", 16, "MU50", "MU50", false, false, 2, false, false, false },
	{ "MU15", "MU15", 16, "MU50", "MU50", false, false, 2, false, false, false },
	{ "MU50", "MU50", 16, "MU50", "MU50", false, false, 2, true, false, false },
	{ "MU80", "MU80 / MU80R", 32, "MU80", "SW1000XG", false, false, 2, true, false, false },
	{ "MU90", "MU90 / MU90R", 32, "MU90", "SW1000XG", true, true, 2, true, false, false },
	{ "MU100", "MU100 / MU100R", 32, "MU100", "SW1000XG", true, true, 4, true, true, true },
	{ "MU128", "MU128", 64, "MU128", "SW1000XG", true, true, 4, true, true, true },
	{ "MU500", "MU500", 64, "MU2000", "MU2000", true, true, 4, false, true, true, true },
	{ "MU1000", "MU1000", 64, "MU2000", "MU2000", true, true, 4, true, true, true, true },
	{ "MU2000", "MU2000", 64, "MU2000", "MU2000", true, true, 4, true, true, true, true },
	{ "SW1000XG", "SW1000XG", 32, "SW1000XG", "SW1000XG", true, true, 4, true, true, true },
};
constexpr int MODEL_COUNT = int(sizeof(MODELS) / sizeof(MODELS[0]));
constexpr int DEFAULT_MODEL = 10;   // MU2000: this is the S-MU2000's own editor

struct ctrl_source { const char *name; int addr[6]; };
const ctrl_source CTRL_SOURCES[] = {
	{ "MODULATION", { 0x1D, 0x1F, 0x1E, 0x20, 0x22, 0x21 } },
	{ "PITCH BEND", { 0x23, 0x25, 0x24, 0x26, 0x28, 0x27 } },
	{ "CH AFTERTOUCH", { 0x4D, 0x4F, 0x4E, 0x50, 0x52, 0x51 } },
	{ "POLY AFTERTOUCH", { 0x53, 0x55, 0x54, 0x56, 0x58, 0x57 } },
	{ "AC1", { 0x5A, 0x5C, 0x5B, 0x5D, 0x5F, 0x5E } },
	{ "AC2", { 0x61, 0x63, 0x62, 0x64, 0x66, 0x65 } },
};

struct rcv_switch { const char *name; int addr; };
const rcv_switch RCV_SWITCHES[] = {
	{ "PB", 0x30 }, { "CHP", 0x31 }, { "PRO", 0x32 }, { "CC", 0x33 }, { "PP", 0x34 }, { "NO", 0x35 },
	{ "RPN", 0x36 }, { "NRP", 0x37 }, { "MO", 0x38 }, { "VOL", 0x39 }, { "PAN", 0x3A }, { "EXP", 0x3B },
	{ "SUS", 0x3C }, { "POR", 0x3D }, { "SOS", 0x3E }, { "SOF", 0x3F }, { "BS", 0x40 }, { "M/P", 0x05 },
};

// band 1..5: gain, freq, q, shape (-1: none)
const int EQ_BANDS[6][4] = { {}, { 0x01, 0x02, 0x03, 0x04 }, { 0x05, 0x06, 0x07, -1 }, { 0x09, 0x0A, 0x0B, -1 },
                             { 0x0D, 0x0E, 0x0F, -1 }, { 0x11, 0x12, 0x13, 0x14 } };

const block EFFECTS[] = { block::reverb, block::chorus, block::variation, block::insertion, block::insertion2,
                          block::insertion3, block::insertion4 };

// 0-3 for the insertion blocks, -1 for the others
int ins_index(block b)
{
	switch (b) {
	case block::insertion: return 0;
	case block::insertion2: return 1;
	case block::insertion3: return 2;
	case block::insertion4: return 3;
	default: return -1;
	}
}

const char *effect_name(block b)
{
	switch (b) {
	case block::reverb: return "reverb";
	case block::chorus: return "chorus";
	case block::variation: return "variation";
	case block::insertion: return "insertion";
	case block::insertion2: return "insertion2";
	case block::insertion3: return "insertion3";
	case block::insertion4: return "insertion4";
	default: return "";
	}
}

// Computer keys as a piano: Windows virtual keys -> offset from the base C
const std::map<int, int> &vk_notes()
{
	static const std::map<int, int> m = {
		{ 0x5A, 0 }, { 0x53, 1 }, { 0x58, 2 }, { 0x44, 3 }, { 0x43, 4 }, { 0x56, 5 }, { 0x47, 6 }, { 0x42, 7 },
		{ 0x48, 8 }, { 0x4E, 9 }, { 0x4A, 10 }, { 0x4D, 11 }, { 0xBC, 12 }, { 0x4C, 13 }, { 0xBE, 14 },
		{ 0xBA, 15 }, { 0xBF, 16 },
		{ 0x51, 12 }, { 0x32, 13 }, { 0x57, 14 }, { 0x33, 15 }, { 0x45, 16 }, { 0x52, 17 }, { 0x35, 18 },
		{ 0x54, 19 }, { 0x36, 20 }, { 0x59, 21 }, { 0x37, 22 }, { 0x55, 23 },
		{ 0x49, 24 }, { 0x39, 25 }, { 0x4F, 26 }, { 0x30, 27 }, { 0x50, 28 }, { 0xDB, 29 }, { 0xBB, 30 },
		{ 0xDD, 31 },
	};
	return m;
}
constexpr int VK_SPAN = 32;

const char *const ACCENTS[][2] = {
	{ "Lime", "#b9f15c" }, { "Amber", "#ffb347" }, { "Coral", "#ff7a6b" }, { "Rose", "#ff6fa8" },
	{ "Violet", "#b59cff" }, { "Sky", "#5cc8ff" }, { "Aqua", "#4fe0c8" }, { "White", "#e6e9ee" },
};

} // namespace

// ====================================================================== impl

struct pkey { block b = block::system; int addr = -1; int idx = 0; bool valid() const { return addr >= 0; } };

struct bind
{
	std::function<int()> get;
	std::function<void(int)> set;
	int lo = 0, hi = 127;
	std::function<std::string(int)> fmtf = fmt_int;
	std::optional<int> def;
	std::function<bool()> enabled = [] { return true; };
	std::string tip;
	std::vector<std::string> choices;
	std::function<std::vector<int>()> offs;       // file offsets (none: an editor setting)
	std::function<int()> hi_fn, lo_fn;
	bool effect_param = false;
	int ep = -1;                    // effect parameter number (0-15), for its tooltip

	int hi_now() const { return hi_fn ? hi_fn() : hi; }
	int lo_now() const { return lo_fn ? lo_fn() : lo; }
	std::string text() const
	{
		if (!enabled())
			return "--";
		const int v = get();
		if (!choices.empty())
			return v >= 0 && v < int(choices.size()) ? choices[size_t(v)] : fmt_int(v);
		return fmtf(v);
	}
};


struct ctrl
{
	float x = 0, y = 0, w = 0, h = 0;
	std::string tip;
	virtual ~ctrl() = default;
	virtual bool contains(float bx, float by) const { return bx >= x && bx <= x + w && by >= y && by <= y + h; }
	virtual void draw(editor::impl &) {}
	virtual void press(editor::impl &, float, float, int /*py*/, bool /*shift*/) {}
	virtual void drag(editor::impl &, float, float, int /*px*/, int /*py*/, bool /*shift*/) {}
	virtual void release(editor::impl &) {}
	virtual void wheel(editor::impl &, int, bool) {}
	virtual void dbl(editor::impl &, float, float) {}
	virtual void right(editor::impl &, float, float) {}
	virtual void shift_y(float dy) { y += dy; }
	virtual bool hit_test() const { return true; }
};

struct popup_item
{
	std::string label;
	std::function<void()> action;
	bool checked = false;
	std::vector<popup_item> children;
	bool separator = false;
};

struct popup
{
	std::vector<popup_item> items;
	float x = 0, y = 0, w = 0, h = 0;   // units
	int scroll = 0, rows = 0;
	int hover = -1;
	int open_child = -1;
};

struct editor::impl
{
	// ---- the data
	image x;
	bytes base;                     // as opened: what "tweaked" is measured against
	bytes default_img = default_image();
	std::string doc_name = "Untitled";
	bool dirty = false;
	bool state_changed = false;
	std::vector<bytes> undo_stack, redo_stack;
	std::optional<bytes> edit_snapshot;

	// ---- editor state
	int model_i = DEFAULT_MODEL;
	int sel = 0, part_page = 0;
	block effect = block::reverb;
	int ctrl_src = 0, eq_band = 1, scale_key = 0;
	std::string tab = "VOLUME";
	struct {
		bool live = true, xg_on = true, drums = true, insertion = true, parts32 = true, keys = true;
		int device = 0, velocity = 100, octave = 3;
		std::string accent = "#b9f15c";
	} opt;

	// ---- drawing
	theme th;
	fonts fnt;
	gfx g;
	struct static_item { float dy = 0; std::function<void()> fn; };
	std::vector<static_item> statics;
	std::vector<std::unique_ptr<ctrl>> ctrls;
	size_t sec_statics = 0, sec_ctrls = 0;
	float sec_dy = 0;
	bool sec_open = false;
	std::pair<float, float> logo_box_w{};

	// ---- input
	ctrl *pressed = nullptr;
	ctrl *last_value = nullptr;
	ctrl *last_click = nullptr;
	double last_click_t = 0;
	int last_click_x = 0, last_click_y = 0;
	int mx = -1, my = -1;
	std::string hover_tip, status_msg;
	ctrl *hover_ctrl = nullptr, *tip_hidden = nullptr;   // a click hides the tip until the pointer moves on
	double hover_since = 0;
	void draw_tooltip();
	std::string tip_for(ctrl *c);
	std::map<int, int> vk_held;     // vk -> note
	int mouse_note = -1;

	// the number field
	struct {
		bool open = false;
		ctrl *c = nullptr;
		bind *b = nullptr;
		std::string text;
		bool all = true;
		float x, y, w, h;
	} entry;

	std::vector<popup> popups;      // [0] the menu, [1] its open submenu

	// the synth: while it is not running, a notice over the panel
	editor::synth synth_state = editor::synth::ready;
	std::string synth_why;
	std::function<void()> pick_roms;
	editor *owner = nullptr;        // for the host's dialogs
	bool classic = false;           // the original panel is showing

	// a new effect type brings its own parameter values: ask the synth for them
	struct {
		bool want = false, waiting = false;
		block b = block::reverb;
		double at = 0, until = 0;
	} dump;
	message inbuf;

	// reading the whole setup back from the synth
	struct {
		bool active = false, waiting = false;
		std::deque<std::array<int, 3>> reqs;
		double until = 0;
		int asked = 0, got = 0;
	} rx;
	void start_receive();
	void take_receive(const message &m);

	// the MIDI song
	std::string song_path;
	bool song_pending = false;      // play once the setup has gone out
	void song_toggle();
	void song_stop();
	editor::song_status song() const
	{
		return owner && owner->on_song_status ? owner->on_song_status() : editor::song_status{};
	}
	void request_effect_values(block b) { dump.want = true; dump.waiting = false; dump.b = b; dump.at = now_s() + 0.2; }
	void poll_synth();
	void take_effect_dump(const message &m);

	// ---- the files
	std::string doc_path;           // UTF-8; empty: untitled or imported
	std::string doc_source;         // an imported .syx / .mid
	shared_settings shared;         // favorites, recent files (shared with the standalone app)
	void open_menu(ctrl *c);
	void confirm_discard(std::function<void()> then, ctrl *c = nullptr);
	void cmd_open();
	void cmd_new();
	void open_file(const std::string &path);
	bool cmd_save();
	bool cmd_save_as();
	bool save_other(const std::string &path, const std::string &ext);
	void cmd_export();
	void batch_menu(ctrl *c);
	void batch(const std::string &ext);
	void add_recent(const std::string &path);
	static std::string base_name(const std::string &path);
	static std::string ext_of(const std::string &path);

	// ---- the Voice List (an overlay over the left of the panel)
	struct ventry { int prg, lsb, msb; std::string name; rgb mark; bool has_mark; std::string bank; int el; };
	struct vtype { std::string label; std::vector<int> msbs; std::vector<std::string> cats; std::map<int, std::vector<ventry>> by_cat; };
	struct {
		bool open = false;
		std::vector<vtype> types;
		int type_i = 0, cat_i = 0, cat_scroll = 0, voice_scroll = 0;
		std::string query;
		bool search = false;            // the search field has the keys
		std::string hover_kind;
		int hover_i = -1;
		bool info = false, mark_additions = false;
		std::string res_key;
		std::vector<ventry> res;
	} br;
	static constexpr float BX = 108.5f, BY = 64, BW = 440, BH = 292;
	void browser_open();
	void browser_load();
	void browser_sync();
	void browser_draw();
	bool browser_contains(float bx, float by) const { return br.open && bx >= BX && bx <= BX + BW && by >= BY && by <= BY + BH; }
	bool browser_hit(float bx, float by, std::string &kind, int &i);
	void browser_click(float bx, float by);
	void browser_right(float bx, float by);
	void browser_wheel(float bx, float by, int steps);
	void browser_step(int d);
	bool browser_key(int vk, bool ctrl);
	const std::vector<ventry> &browser_results();
	std::vector<ventry> browser_entries();
	bool is_favorite(int msb, int lsb, int prg1) const;
	void toggle_favorite(int msb, int lsb, int prg1, const std::string &name);
	float rom_btn[4] = {};          // the notice's button (units)
	void draw_synth_notice();

	// ---- sending
	struct queued { message m; bool live; };
	std::deque<queued> q;           // paced (SysEx)
	std::deque<message> imm;        // short messages, at once
	double next_send = 0;
	size_t job_total = 0, job_done = 0;
	bool job = false;

	impl() : base(x.data) { th.set_accent(parse(opt.accent.c_str())); build(); }

	const model_info &model() const { return MODELS[model_i]; }
	int nparts() const { return std::min(PART_MAX, model().parts); }
	int max_channel() const { return nparts() > 32 ? 63 : 31; }   // A1..D16, or A1..B16
	int pages() const { return (nparts() + 15) / 16; }
	bool effect_available(block e) const
	{
		const int k = ins_index(e);
		return k < 0 || (k == 0 && model().ins) || (k == 1 && model().ins2) || (k >= 2 && model().ins4);
	}
	std::string effect_title(block e) const
	{
		if (e == block::insertion)
			return model().ins2 ? "INSERTION 1" : "INSERTION";
		if (ins_index(e) > 0)
			return fmt("INSERTION %d", ins_index(e) + 1);
		return upper(effect_name(e));
	}
	std::string voice_set() const { return model().data; }
	std::string fx_set() const { return model().fx; }

	// ----------------------------------------------------------- data helpers
	bool is_tweaked(const std::vector<int> &o) const
	{
		for (int i : o)
			if (i >= 0 && size_t(i) < base.size() && size_t(i) < x.data.size() && x.data[size_t(i)] != base[size_t(i)])
				return true;
		return false;
	}
	bool tweaked(const bind &b) const { return b.offs && is_tweaked(b.offs()); }
	bool part_tweaked(int p) const
	{
		const int o = part_record_ofs(p);
		for (int i = 0; i < PART_SIZE; i++)
			if (x.data[size_t(o + i)] != base[size_t(o + i)])
				return true;
		const int e = part_ext_ofs(p);
		for (int i = 0; i < PART_EXT_SIZE; i++)
			if (x.data[size_t(e + i)] != base[size_t(e + i)])
				return true;
		return false;
	}
	int pget(int addr, int p) const { return x.get(block::part, addr, p); }
	bool is_port_b(int p) const { return pget(0x04, p) > 15; }
	bool is_drum(int p) const { return pget(0x07, p) >= 1 || pget(0x01, p) == 126 || pget(0x01, p) == 127; }
	std::string ch_text(int p) const
	{
		const int c = pget(0x04, p);
		if (c > 63)
			return "--";
		return c < 16 ? fmt_int(c + 1) : fmt("%c%d", "ABCD"[c / 16], c % 16 + 1);
	}

	std::string lookup_voice(int msb, int lsb, int prg) const
	{
		if (msb == 127)
			lsb = 0;
		const auto &banks = voice_banks(voice_set());
		for (const bank &b : banks)
			if (b.msb == msb && b.lsb == lsb)
				for (const voice &v : b.voices)
					if (v.prg == prg + 1)
						return v.name;
		if (msb == 0)
			for (const bank &b : banks)
				if (b.msb == 0 && b.lsb == 0) {
					for (const voice &v : b.voices)
						if (v.prg == prg + 1)
							return std::string(v.name) + "*";
					return "?*";
				}
		if (msb == 127)
			return fmt("KIT %d", prg + 1);
		return fmt("%d/%d/%d", msb, lsb, prg + 1);
	}
	std::string voice_name(int p) const { return lookup_voice(pget(1, p), pget(2, p), pget(3, p)); }

	const effect_fields &eff() const { return fields_of(effect); }
	std::string eff_cat() const
	{
		return ins_index(effect) >= 0 ? "variation" : effect_name(effect);
	}

	struct type_entry { int msb, lsb; std::string name; int layout; };
	type_entry effect_type_entry() const
	{
		const effect_fields &f = eff();
		const int msb = x.get(effect, f.type), lsb = x.get(effect, f.type + 1);
		const auto &types = effect_types(fx_set(), eff_cat());
		for (const effect_type &e : types)
			if (e.msb == msb && e.lsb == lsb)
				return { msb, lsb, e.name, e.layout };
		for (const effect_type &e : types)
			if (e.msb == msb && e.lsb == 0)
				return { msb, lsb, fmt("%s (%d)", e.name, lsb), e.layout };
		return { msb, lsb, fmt("TYPE %02X/%02X", msb, lsb), -1 };
	}
	struct bounds { int lo = 0, hi = 127; bool ms = false; };
	// Raw range of effect parameter i, read from its range text in the effect lists
	bounds effect_param_bounds(int i) const
	{
		bounds bd;
		const type_entry t = effect_type_entry();
		if (t.layout < 0)
			return bd;
		const auto &lay = effect_layout(t.layout);
		if (i >= int(lay.size()) || !lay[size_t(i)].range)
			return bd;
		return param_bounds(lay[size_t(i)].range, x.is_wide(effect, i));
	}
	static bounds param_bounds(const std::string &r, bool wide)
	{
		bounds bd;
		auto num = [](const std::string &s, size_t &p, double &v) {
			char *end;
			v = strtod(s.c_str() + p, &end);
			const size_t q = size_t(end - s.c_str());
			if (q == p)
				return false;
			p = q;
			return true;
		};
		size_t p = 0;
		double a, b;
		// "0.1-1486 ms": a delay time, 14-bit in 0.1 ms steps
		if (wide && r.compare(0, 4, "0.1-") == 0 && r.size() > 3 && r.compare(r.size() - 3, 3, " ms") == 0) {
			p = 4;
			if (num(r, p, b) && b >= 300) {   // the delay family (0.1 ms steps); shorter ones are tables
				bd.lo = 1;
				bd.hi = int(std::lround(b * 10));
				bd.ms = true;
				return bd;
			}
		}
		// "0-127", "1-62", "0-127 (Yamaha table)", "0-127, mild-sharp": the numbers themselves
		p = 0;
		if (!r.empty() && std::isdigit((unsigned char)r[0]) && num(r, p, a) && p < r.size() && r[p] == '-' &&
		    r.find('.') == std::string::npos) {
			p++;
			if (num(r, p, b) && (p == r.size() || r[p] == ' ' || r[p] == ',') &&
			    (p == r.size() || r[p] == ',' || r.compare(p, 2, " (") == 0)) {
				bd.lo = int(a);
				bd.hi = std::min(int(b), 127);
				return bd;
			}
		}
		// "-63...+63", "L63...R63", "D63>W ... W63": centred on 64
		if (r == "-63...+63" || r == "L63...R63" || (r.size() > 3 && r.compare(r.size() - 2, 2, "63") == 0 && r.find("63>") == 1)) {
			bd.lo = 1;
			bd.hi = 127;
			return bd;
		}
		// "-12...+12 dB", "-24...+24 semitones", "-50...+50 cents": centred on 64
		if (!r.empty() && r[0] == '-') {
			auto inum = [&r](size_t &q, double &v) {
				size_t e = q;
				while (e < r.size() && std::isdigit((unsigned char)r[e]))
					e++;
				if (e == q)
					return false;
				v = atof(r.substr(q, e - q).c_str());
				q = e;
				return true;
			};
			p = 1;
			if (inum(p, a) && r.compare(p, 4, "...+") == 0) {
				p += 4;
				if (inum(p, b) && a == b && a <= 63) {
					bd.lo = 64 - int(a);
					bd.hi = 64 + int(a);
					return bd;
				}
			}
		}
		// "Off / On", "L / R / C": one value per choice (not "4 / 6 / 8 / 10 / 12")
		if (r.find(" / ") != std::string::npos && !std::isdigit((unsigned char)r[0])) {
			int n = 1;
			for (size_t q = 0; (q = r.find(" / ", q)) != std::string::npos; q += 3)
				n++;
			bd.hi = n - 1;
			return bd;
		}
		return bd;   // 0-127
	}

	std::string effect_param_label(int i) const
	{
		const type_entry t = effect_type_entry();
		if (t.layout < 0)
			return "";
		const auto &lay = effect_layout(t.layout);
		return i < int(lay.size()) ? abbrev(lay[size_t(i)].name) : "";
	}

	// ----------------------------------------------------------- edit / undo / send
	pkey pending;

	void set_val(pkey k, int v)
	{
		if (x.set(k.b, k.addr, v, k.idx))
			pending = k;
	}

	void begin_edit()
	{
		if (!edit_snapshot)
			edit_snapshot = x.data;
	}
	void end_edit()
	{
		if (edit_snapshot && *edit_snapshot != x.data) {
			undo_stack.push_back(*edit_snapshot);
			if (undo_stack.size() > 200)
				undo_stack.erase(undo_stack.begin());
			redo_stack.clear();
		}
		edit_snapshot.reset();
	}
	void changed(pkey k = {})
	{
		if (!k.valid())
			k = pending;
		pending = {};
		state_changed = true;
		if (k.valid() && k.b != block::drum) {
			dirty = true;
			if (opt.live)
				for (const message &mm : x.messages_for(k.b, k.addr, k.idx, opt.device))
					queue_live(mm);
		}
	}
	void undo()
	{
		if (undo_stack.empty()) {
			status("Nothing to undo");
			return;
		}
		redo_stack.push_back(x.data);
		x.data = undo_stack.back();
		undo_stack.pop_back();
		dirty = true;
		state_changed = true;
		status("Undone - press SEND ALL to resync the module");
	}
	void status(const std::string &s) { status_msg = s; }

	void queue_live(const message &mm)
	{
		// a newer value for the same address replaces one still waiting
		if (mm.size() > 7)
			for (queued &e : q)
				if (e.live && e.m.size() == mm.size() && std::equal(mm.begin(), mm.begin() + 7, e.m.begin())) {
					e.m = mm;
					return;
				}
		q.push_back({ mm, true });
	}
	void queue_job(const messages &ms)
	{
		for (const message &mm : ms)
			q.push_back({ mm, false });
		job = true;
		job_total = ms.size();
		job_done = 0;
	}
	void cancel_send()
	{
		std::deque<queued> keep;
		for (queued &e : q)
			if (e.live)
				keep.push_back(std::move(e));
		q.swap(keep);
		job = false;
		status("Sending cancelled");
	}
	void pump(const sender &send)
	{
		if (!send)
			return;
		while (!imm.empty()) {
			if (!send(imm.front().data(), imm.front().size()))
				return;
			imm.pop_front();
		}
		const double t = now_s();
		if (next_send < t - 0.05)
			next_send = t;
		while (!q.empty() && next_send <= t) {
			const queued &e = q.front();
			if (!send(e.m.data(), e.m.size()))
				break;                               // the synth's input is full: next frame
			next_send += double(e.m.size()) / 3125.0 + pause_after(e.m);
			if (!e.live && job)
				job_done++;
			q.pop_front();
		}
		if (job && (job_done >= job_total || q.empty())) {
			job = false;
			status("Setup sent");
			if (song_pending) {
				song_pending = false;
				bytes raw;
				if (!song_path.empty() && load_file(song_path, raw) && owner && owner->on_song_start &&
				    owner->on_song_start(raw, base_name(song_path)))
					status("Playing " + base_name(song_path));
				else
					status("Cannot play " + base_name(song_path));
			}
		}
	}
	void short_msg(std::initializer_list<int> b)
	{
		message mm;
		for (int v : b)
			mm.push_back(uint8_t(v));
		imm.push_back(mm);
	}

	send_options send_opts() const
	{
		send_options o;
		o.device = opt.device;
		o.xg_on = opt.xg_on;
		o.drums = opt.drums;
		o.insertion = opt.insertion && model().ins;
		o.insertion2 = opt.insertion && model().ins2;
		o.insertion34 = opt.insertion && model().ins4;
		o.part_count = nparts();
		o.eq = model().eq;
		o.drum_setups = model().drums;
		o.part_eq = model().peq;
		return o;
	}
	void send_all()
	{
		const messages ms = x.bulk_messages(send_opts());
		queue_job(ms);
		size_t n = 0;
		for (const message &mm : ms)
			n += mm.size();
		const std::vector<double> s = schedule(ms);
		status(fmt("Sending %.1f KB (bulk dumps), about %.0f s", n / 1024.0, s.empty() ? 0.0 : s.back()));
	}
	void send_part(int p)
	{
		queue_job(x.part_bulk_messages(p, send_opts()));
		status(fmt("Sending part %d", p + 1));
	}
	void xg_reset()
	{
		q.push_back({ image::xg_on(opt.device), false });
		status("XG reset sent - the synth is back to its defaults; SEND ALL sends this setup again");
	}
	void panic()
	{
		for (int ch = 0; ch < 16; ch++) {
			short_msg({ 0xB0 | ch, 123, 0 });
			short_msg({ 0xB0 | ch, 121, 0 });
		}
		status("Panic sent");
	}
	int vk_base() const { return std::clamp((opt.octave + 2) * 12, 0, 127); }
	void note_on(int n)
	{
		const int ch = pget(0x04, sel);
		if (opt.keys && ch < 16)
			short_msg({ 0x90 | ch, n, opt.velocity });
	}
	void note_off(int n)
	{
		const int ch = pget(0x04, sel);
		if (opt.keys && ch < 16)
			short_msg({ 0x80 | ch, n, 0 });
	}
	void all_keys_off()
	{
		std::set<int> notes;
		for (auto &kv : vk_held)
			notes.insert(kv.second);
		vk_held.clear();
		for (int n : notes)
			note_off(n);
	}

	std::optional<int> default_for(const bind &b)
	{
		if (b.def)
			return b.def;
		if (!b.offs)
			return std::nullopt;
		const std::vector<int> o = b.offs();
		if (o.empty())
			return std::nullopt;
		const bytes &ref = b.effect_param ? base : default_img;
		std::vector<std::pair<int, uint8_t>> keep;
		for (int i : o) {
			keep.push_back({ i, x.data[size_t(i)] });
			x.data[size_t(i)] = ref[size_t(i)];
		}
		const int v = b.get();
		for (auto &kv : keep)
			x.data[size_t(kv.first)] = kv.second;
		return v;
	}

	// ----------------------------------------------------------- parts and voices
	void select_part(int p)
	{
		sel = std::clamp(p, 0, nparts() - 1);
		part_page = sel / 16;
	}
	void set_part_page(int pg)
	{
		if (pg < 0 || pg >= pages())
			return;
		part_page = pg;
		if (sel / 16 != pg)
			sel = std::min(nparts() - 1, pg * 16 + sel % 16);
	}
	static int step_index(const std::vector<int> &vals, int cur, int d)
	{
		auto it = std::find(vals.begin(), vals.end(), cur);
		int i;
		if (it != vals.end()) {
			i = int(it - vals.begin()) + d;
		} else {
			const int above = int(std::find_if(vals.begin(), vals.end(), [cur](int v) { return v > cur; }) - vals.begin());
			i = d > 0 ? above + d - 1 : above + d;
		}
		return std::clamp(i, 0, int(vals.size()) - 1);
	}
	void assign_live(int msb, int lsb, int prg)
	{
		bool hit = false;
		hit |= x.set(block::part, 1, msb, sel);
		hit |= x.set(block::part, 2, lsb, sel);
		hit |= x.set(block::part, 3, prg, sel);
		if (hit)
			changed({ block::part, 3, sel });   // sends MSB, LSB and program together
		status(fmt("P%d: %s   (MSB %d / LSB %d / PRG %d)", sel + 1, voice_name(sel).c_str(), msb, lsb, prg + 1));
	}
	void step_voice(int d)
	{
		const int msb = pget(1, sel), lsb = pget(2, sel), prg = pget(3, sel);
		std::set<int> progs;
		for (const bank &b : voice_banks(voice_set()))
			if (b.msb == msb && (b.lsb == lsb || msb == 127))
				for (const voice &v : b.voices)
					progs.insert(v.prg - 1);
		std::vector<int> list(progs.begin(), progs.end());
		if (list.size() < 2) {
			list.clear();
			for (int i = 0; i < 128; i++)
				list.push_back(i);
		}
		assign_live(msb, lsb, list[size_t(step_index(list, prg, d))]);
	}
	void step_bank(int d)
	{
		const int msb = pget(1, sel), lsb = pget(2, sel), prg = pget(3, sel);
		if (msb == 127) {
			step_voice(d);
			return;
		}
		std::set<int> lsbs;
		for (const bank &b : voice_banks(voice_set()))
			if (b.msb == msb)
				for (const voice &v : b.voices)
					if (v.prg - 1 == prg)
						lsbs.insert(b.lsb);
		if (lsbs.empty())
			return;
		std::vector<int> list(lsbs.begin(), lsbs.end());
		assign_live(msb, list[size_t(step_index(list, lsb, d))], prg);
	}

	// ----------------------------------------------------------- layout helpers
	void add_static(std::function<void()> fn) { statics.push_back({ 0, std::move(fn) }); }
	template <class T> T *add(T *c)
	{
		ctrls.emplace_back(c);
		return c;
	}
	void section_flush()
	{
		if (!sec_open)
			return;
		sec_open = false;
		if (!sec_dy)
			return;
		for (size_t i = sec_statics; i < statics.size(); i++)
			statics[i].dy += sec_dy;
		for (size_t i = sec_ctrls; i < ctrls.size(); i++)
			ctrls[i]->shift_y(sec_dy);
	}
	void panel(float x0, float y0, float x1, float y1, const char *title = nullptr, float title_x = -1)
	{
		section_flush();
		static const std::map<int, std::array<float, 3>> FRAMES = {
			{ 2, { 2, 93.38f, 2.19f } }, { 98, { 96.38f, 169.46f, 1.27f } }, { 175, { 172.46f, 248.54f, 0.35f } },
			{ 250, { 251.54f, 322.32f, 4.43f } }, { 321, { 325.32f, 410, 6.81f } } };
		float ny0 = y0, ny1 = y1, dy = 0;
		auto it = FRAMES.find(int(y0));
		if (it != FRAMES.end()) {
			ny0 = it->second[0];
			ny1 = it->second[1];
			dy = it->second[2];
		}
		if (int(x0) == 268)
			dy = 3.35f;                          // the Controller frame centres its own content
		add_static([this, x0, ny0, x1, ny1] {
			g.rrect(x0, ny0, x1, ny1, 4, col(th.PANEL), col(th.PANEL_EDGE));
		});
		sec_statics = statics.size();
		sec_ctrls = ctrls.size();
		sec_dy = dy;
		sec_open = true;
		if (title) {
			const std::string t = title;
			const float tx = title_x >= 0 ? title_x : x1 - 5;
			add_static([this, t, tx, y0] { g.text(tx, y0 + 7, t, col(th.TITLE), 9.5f, A_E, true); });
		}
	}
	void build();

	// ----------------------------------------------------------- popups / entry
	void open_popup(std::vector<popup_item> items, float px, float py, float min_w = 0);
	void draw_popups();
	bool popup_mouse_down(float bx, float by);
	void popup_hover(float bx, float by);
	int popup_row_at(const popup &p, float bx, float by) const;
	void layout_popup(popup &p, float px, float py, float min_w);
	void choice_menu(bind *b, ctrl *c);
	void open_entry(ctrl *c, bind *b);
	void close_entry(bool apply);
	void draw_entry();

	void nudge_last(int d);

	std::string model_text() const
	{
		return std::string(model().name) + (model().exact ? "" : std::string("  (lists: ") + model().data + ")");
	}
	std::string midi_status() const
	{
		std::string s;
		if (job)
			s = fmt("  sending %d%%", int(100 * job_done / std::max<size_t>(1, job_total)));
		else if (!q.empty())
			s = fmt("  sending %d", int(q.size()));
		return "MIDI: S-MU2000 internal" + s;
	}
	void effect_select_menu(ctrl *c);
	void effect_type_menu(ctrl *c);
	void open_settings_menu();
	ctrl *find_button(const std::string &label);
	void set_model(int i);
	void set_accent(const std::string &hex);

	ctrl *hit(float bx, float by)
	{
		for (size_t i = ctrls.size(); i-- > 0;)
			if (ctrls[i]->hit_test() && ctrls[i]->contains(bx, by))
				return ctrls[i].get();
		return nullptr;
	}
	void draw_all();
	std::vector<uint8_t> save_state() const;
	bool load_state(const std::vector<uint8_t> &blob);
};

// ====================================================================== widgets

namespace {

using impl = editor::impl;

struct value_ctrl : ctrl
{
	bind b;
	bool is_box = false;
	ctrl *box = nullptr;            // a knob types into the box above it
	float v0 = 0;
	int y0 = 0;
	bool dragging = false;

	void apply(impl &a, int v)
	{
		if (!b.enabled())
			return;
		v = std::clamp(v, b.lo_now(), b.hi_now());
		if (v != b.get()) {
			b.set(v);
			a.changed();
		}
	}
	void press(impl &a, float, float, int py, bool) override
	{
		a.last_value = this;
		if (!b.enabled())
			return;
		if (!b.choices.empty() && is_box) {
			a.choice_menu(&b, this);
			return;
		}
		a.begin_edit();
		y0 = py;
		v0 = float(b.get());
		dragging = true;
	}
	void drag(impl &a, float, float, int, int py, bool shift) override
	{
		if (!dragging || !b.enabled())
			return;
		const float span = float(b.hi_now() - b.lo_now());
		float sens = span > 60 ? span / 160.0f : span / 100.0f;
		if (shift)
			sens /= 6.0f;
		apply(a, int(std::lround(v0 + float(y0 - py) * std::max(sens, 0.04f))));
	}
	void release(impl &a) override
	{
		if (dragging) {
			dragging = false;
			a.end_edit();
		}
	}
	void wheel(impl &a, int steps, bool shift) override
	{
		if (!b.enabled())
			return;
		a.begin_edit();
		const int span = b.hi_now() - b.lo_now();
		const int mult = (shift || span <= 200) ? 1 : span / 128;
		apply(a, b.get() + steps * mult);
		a.end_edit();
	}
	void dbl(impl &a, float, float) override
	{
		if (!b.enabled() || (!b.choices.empty() && is_box))
			return;
		if (is_box) {
			a.open_entry(this, &b);
			return;
		}
		const std::optional<int> v = a.default_for(b);
		if (!v)
			return;
		a.begin_edit();
		apply(a, *v);
		a.end_edit();
	}
	void right(impl &a, float, float) override
	{
		a.last_value = this;
		if (b.enabled() && b.choices.empty())
			a.open_entry(box ? box : this, &b);
	}
	void nudge(impl &a, int d)
	{
		if (!b.enabled())
			return;
		a.begin_edit();
		apply(a, b.get() + d);
		a.end_edit();
	}
};

struct value_box : value_ctrl
{
	bool left = false, big = false;
	value_box(float x_, float y_, float w_, float h_, bind b_, bool left_ = false, bool big_ = false)
	{
		x = x_; y = y_; w = w_; h = h_;
		b = std::move(b_);
		tip = b.tip;
		is_box = true;
		left = left_;
		big = big_;
	}
	void draw(impl &a) override
	{
		const bool on = b.enabled();
		const bool tw = on && a.tweaked(b);
		a.g.rrect(x, y, x + w, y + h, 2, col(on ? a.th.LCD_BG : a.th.PANEL),
		          col(on ? (tw ? a.th.LCD_EDGE_HI : a.th.LCD_EDGE) : a.th.FAINT));
		if (a.entry.open && a.entry.c == this)
			return;
		a.g.text(left ? x + 3 : x + w / 2, y + h / 2, b.text(),
		         col(on ? (tw ? a.th.ACCENT : a.th.LCD) : a.th.DIM), big ? 8.0f : 7.0f, left ? A_W : A_CENTER,
		         false, true);
	}
};

struct knob : value_ctrl
{
	float r;
	knob(float cx, float cy, float r_, bind b_) : r(r_)
	{
		x = cx - r; y = cy - r; w = h = 2 * r;
		b = std::move(b_);
		tip = b.tip;
	}
	void draw(impl &a) override
	{
		const float cx = x + r, cy = y + r;
		if (!b.enabled()) {
			a.g.knob(cx, cy, r, -1, -1, 0, 0, a.th);
			return;
		}
		const int lo = b.lo_now();
		const float span = float(std::max(1, b.hi_now() - lo));
		const float frac = std::clamp(float(b.get() - lo) / span, 0.0f, 1.0f);
		const float zero = (lo < 0 && 0 < b.hi_now()) ? float(-lo) / span : 0.0f;
		a.g.knob(cx, cy, r, std::min(zero, frac), std::max(zero, frac), frac,
		         col(a.tweaked(b) ? a.th.ACCENT : a.th.LCD), a.th);
	}
};

struct label : ctrl
{
	std::string text;
	std::function<std::string()> textf;
	float size;
	rgb theme::*color;
	anchor anc;
	bool bold = false, baseline = false;
	label(float x_, float y_, std::string t, float size_ = 6.2f, rgb theme::*c = &theme::DIM, anchor an = A_CENTER,
	      bool bold_ = false, std::function<std::string()> f = nullptr)
	    : text(std::move(t)), textf(std::move(f)), size(size_), color(c), anc(an), bold(bold_)
	{
		x = x_; y = y_;
	}
	bool hit_test() const override { return false; }
	bool contains(float, float) const override { return false; }
	void draw(impl &a) override
	{
		a.g.text(x, y, textf ? textf() : text, col(a.th.*color), size, anc, bold, false, baseline);
	}
};

struct led : ctrl
{
	std::string lab;
	std::function<bool()> get;
	std::function<void()> toggle;
	std::function<std::vector<int>()> offs;
	rgb theme::*bg = &theme::PANEL;
	led(float x_, float y_, std::string l, std::function<bool()> g_, std::function<void()> t_, std::string tip_,
	    std::function<std::vector<int>()> o = nullptr)
	    : lab(std::move(l)), get(std::move(g_)), toggle(std::move(t_)), offs(std::move(o))
	{
		x = x_; y = y_;
		w = 8 + float(lab.size()) * 4.2f;
		h = 9;
		tip = tip_.empty() ? lab : tip_;
	}
	void draw(impl &a) override
	{
		const bool on = get();
		const bool tw = offs && a.is_tweaked(offs());
		a.g.circle(x + 3.5f, y + 4.5f, 3.5f, col(on ? (tw ? a.th.ACCENT : a.th.LED_ON) : a.th.LED_OFF),
		           tw ? col(a.th.ACCENT) : col("#0c0f0a"));
		a.g.text(x + 10, y + 4.5f, lab, col(tw ? a.th.ACCENT : a.th.TEXT), 6.2f, A_W);
	}
	void press(impl &a, float, float, int, bool) override
	{
		a.begin_edit();
		toggle();
		a.changed();
		a.end_edit();
	}
};

struct button : ctrl
{
	std::function<std::string()> lab;
	std::function<void()> action;
	std::function<bool()> active;
	bool accent = false;
	button(float x_, float y_, float w_, float h_, std::function<std::string()> l, std::function<void()> act,
	       std::string tip_ = "", bool acc = false, std::function<bool()> active_ = nullptr)
	    : lab(std::move(l)), action(std::move(act)), active(std::move(active_)), accent(acc)
	{
		x = x_; y = y_; w = w_; h = h_;
		tip = tip_;
	}
	void draw(impl &a) override
	{
		const bool act = active && active();
		const ImU32 fill = act ? col(a.th.SEL) : (accent ? col(a.th.LCD) : col("#252a31"));
		const ImU32 edge = act ? col(a.th.LCD) : (accent ? col(a.th.LCD) : col("#2f353d"));
		a.g.rrect(x, y, x + w, y + h, 2.5f, fill, edge);
		const std::string t = lab();
		float size = 6.3f;
		while (size > 4.6f && a.g.text_width(t, size, true) > w - 3)
			size -= 0.2f;
		a.g.text(x + w / 2, y + h / 2, t, accent ? col("#11160b") : (act ? col(a.th.LCD) : col(a.th.TEXT)), size,
		         A_CENTER, true);
	}
	void press(impl &, float, float, int, bool) override { action(); }
};

struct text_box : ctrl
{
	std::function<std::string()> textf;
	std::function<void(text_box *)> action;
	std::function<std::vector<int>()> offs;
	text_box(float x_, float y_, float w_, float h_, std::function<std::string()> f, std::function<void(text_box *)> act,
	         std::string tip_, std::function<std::vector<int>()> o = nullptr)
	    : textf(std::move(f)), action(std::move(act)), offs(std::move(o))
	{
		x = x_; y = y_; w = w_; h = h_;
		tip = tip_;
	}
	void draw(impl &a) override
	{
		const bool tw = offs && a.is_tweaked(offs());
		a.g.rrect(x, y, x + w, y + h, 2, col(a.th.LCD_BG), col(tw ? a.th.LCD_EDGE_HI : a.th.LCD_EDGE));
		const float room = w - 4 - (action ? 10 : 3);
		a.g.text(x + 4, y + h / 2, a.g.fit(textf(), 7, room, false, true), col(tw ? a.th.ACCENT : a.th.LCD), 7, A_W,
		         false, true);
		if (action)
			a.g.poly({ x + w - 8, y + h / 2 - 1.5f, x + w - 3, y + h / 2 - 1.5f, x + w - 5.5f, y + h / 2 + 1.8f },
			         col(a.th.LCD_DIM));
	}
	void press(impl &, float, float, int, bool) override
	{
		if (action)
			action(this);
	}
};

// Value box + knob + caption: the column the classic panel is made of
struct cell
{
	value_box *box;
	knob *kn;
	label *lab;
};

cell add_cell(impl &a, float x, float y, float w, const std::string &lab, const bind &b, float knob_r = 11.5f,
              float box_h = 10.5f, float gap = 2.5f)
{
	cell c;
	c.box = a.add(new value_box(x, y, w, box_h, b));
	const float cy = y + box_h + gap + knob_r;
	c.kn = a.add(new knob(x + w / 2, cy, knob_r, b));
	c.kn->box = c.box;
	c.lab = a.add(new label(x + w / 2, cy + knob_r + 5.2f, lab));
	return c;
}

// ---------------------------------------------------------------- play button (a loaded MIDI song)

std::string fmt_time(double s)
{
	const int t = int(std::max(0.0, s));
	return fmt("%d:%02d", t / 60, t % 60);
}

struct play_button : ctrl
{
	play_button(float right, float y_, float h_)
	{
		x = right - 16; y = y_; w = 16; h = h_;
		tip = "Play / pause the MIDI song (starts by sending the setup)";
	}
	void draw(impl &a) override;
	void press(impl &a, float, float, int, bool) override;
};

// ---------------------------------------------------------------- part list

struct part_list : ctrl
{
	static constexpr int ROWS = 16;
	static constexpr float FS = 8.2f, LBL_W = 25, CH_X = 28, CH_W = 20, EL_X = 51, EL_W = 18, NAME_X = 72;
	static constexpr int V_STEP = 7, H_STEP = 16;
	float rh;
	std::string col_;
	int x0p = 0, y0p = 0, steps = 0, v0 = 0;
	char axis = 0;
	part_list(float x_, float y_, float w_, float h_)
	{
		x = x_; y = y_; w = w_; h = h_;
		rh = h / ROWS;
		tip = "Parts: click to select; drag a voice name up / down (voice) or left / right (bank); "
		      "drag CH / EL up / down";
	}
	int row(impl &a, float by) const
	{
		const int r = std::clamp(int((by - y) / rh), 0, ROWS - 1);
		return a.part_page * ROWS + r;
	}
	std::string column(float bx) const
	{
		if (bx >= x + CH_X && bx < x + CH_X + CH_W)
			return "ch";
		if (bx >= x + EL_X && bx < x + EL_X + EL_W)
			return "el";
		if (bx >= x + NAME_X)
			return "voice";
		return "";
	}
	void draw(impl &a) override
	{
		const theme &t = a.th;
		for (int r = 0; r < ROWS; r++) {
			const int p = a.part_page * ROWS + r;
			const float y0 = y + r * rh, y1 = y0 + rh - 1.6f, ym = (y0 + y1) / 2;
			const bool sel = p == a.sel;
			if (p >= a.nparts()) {
				a.g.rrect(x, y0, x + LBL_W, y1, 2, col("#16181c"));
				a.g.text(x + LBL_W / 2, ym, fmt("P%d", p + 1), col(t.FAINT), FS);
				a.g.rrect(x + CH_X, y0, x + w, y1, 2, col(mix(t.BG, t.LCD_BG, 0.5f)));
				continue;
			}
			const bool drum = a.is_drum(p);
			const bool far = a.is_port_b(p);
			const bool tw_part = a.part_tweaked(p);
			a.g.rrect(x, y0, x + LBL_W, y1, 2, sel ? col(t.LCD) : col(far ? "#1c1f24" : "#232830"));
			a.g.text(x + LBL_W / 2, ym, fmt("P%d", p + 1), sel ? col("#0d100b") : col(far ? t.DIM : t.TEXT), FS,
			         A_CENTER, sel);
			const rgb normal = far ? t.LCD_FAINT : t.LCD;
			const struct { float cx, cw; std::string txt; int addr; } cols[2] = {
				{ x + CH_X, CH_W, a.ch_text(p), 0x04 }, { x + EL_X, EL_W, fmt_int(a.pget(0, p)), 0x00 } };
			for (const auto &c : cols) {
				const bool tw = a.is_tweaked({ a.x.offset(block::part, c.addr, p) });
				a.g.rrect(c.cx, y0, c.cx + c.cw, y1, 2, col(t.LCD_BG));
				a.g.text(c.cx + c.cw / 2, ym, c.txt, col(tw ? t.ACCENT : normal), FS, A_CENTER, false, true);
			}
			const float nx = x + NAME_X;
			const rgb drum_col = far ? mix(t.LCD_BG, t.DRUM, 0.45f) : mix(t.LCD_BG, t.DRUM, 0.8f);
			a.g.rrect(nx, y0, x + w, y1, 2, col(sel ? t.SEL : t.LCD_BG),
			          drum ? col(drum_col) : (sel ? col(t.LCD) : 0));
			const std::string name = a.g.fit(upper(a.voice_name(p)), FS, x + w - nx - 4, false, true);
			a.g.text((nx + x + w) / 2, ym, name, col(tw_part ? t.ACCENT : (drum ? drum_col : normal)), FS, A_CENTER,
			         false, true);
		}
	}
	void press(impl &a, float bx, float by, int py, bool) override
	{
		const int p = row(a, by);
		if (p >= a.nparts()) {
			col_.clear();
			return;
		}
		const std::string c = column(bx);
		a.select_part(p);
		if (c == "voice") {
			x0p = a.mx;
			axis = 0;
			steps = 0;
		}
		col_ = c;
		y0p = py;
		if (!c.empty()) {
			a.begin_edit();
			if (c != "voice")
				v0 = a.pget(c == "ch" ? 0x04 : 0x00, p);
		}
	}
	void drag(impl &a, float, float, int px, int py, bool) override
	{
		if (col_ == "voice") {
			const int dx = px - x0p, dy = y0p - py;
			if (!axis) {
				if (std::max(std::abs(dx), std::abs(dy)) < 4)
					return;
				axis = std::abs(dx) > std::abs(dy) ? 'h' : 'v';
			}
			const int s = axis == 'v' ? dy / V_STEP : dx / H_STEP;
			if (s != steps) {
				const int d = s - steps;
				steps = s;
				if (axis == 'v')
					a.step_voice(d);
				else
					a.step_bank(d);
			}
			return;
		}
		if (!col_.empty()) {
			const int addr = col_ == "ch" ? 0x04 : 0x00, hi = col_ == "ch" ? a.max_channel() : 32;
			const int v = std::clamp(int(v0 + (y0p - py) / 6.0f), 0, hi);
			if (a.x.set(block::part, addr, v, a.sel))
				a.changed({ block::part, addr, a.sel });
		}
	}
	void release(impl &a) override
	{
		const std::string c = col_;
		if (!c.empty()) {
			col_.clear();
			a.end_edit();
		}
		if (c == "voice" && !axis)
			a.browser_open();
	}
	void wheel(impl &a, int s, bool) override
	{
		const int n = a.nparts();
		a.select_part(((a.sel - s) % n + n) % n);
	}
	void right(impl &a, float, float by) override
	{
		const int p = row(a, by);
		if (p >= a.nparts())
			return;
		a.select_part(p);
		const bool drum = a.pget(0x07, p) >= 2;
		a.open_popup({ { fmt("Send part %d only", p + 1) + (drum && a.opt.drums ? " (with its drum setup)" : ""),
		                 [&a, p] { a.send_part(p); } } },
		             float(a.mx - a.g.ox) / a.g.S, float(a.my - a.g.oy) / a.g.S);
	}
};

// ---------------------------------------------------------------- keyboard

struct keyboard : ctrl
{
	float kw;
	std::map<int, float> white_x;
	int down = -1;
	int end = 0;            // dragging the note-limit bar: 0x0F / 0x10
	keyboard(float x_, float y_, float w_, float h_)
	{
		x = x_; y = y_; w = w_; h = h_;
		tip = "Keyboard: click to audition, or play the computer keys (Z / Q / I rows, F3 / F4 octave) - "
		      "drag the bar above to set the note limit";
		int whites = 0;
		for (int n = 0; n < 128; n++)
			if (NOTE_NAMES[n % 12][1] != '#')
				whites++;
		kw = w / whites;
		int i = 0;
		for (int n = 0; n < 128; n++)
			if (NOTE_NAMES[n % 12][1] != '#')
				white_x[n] = x + kw * float(i++);
	}
	bool rect(int n, float &x0, float &y0, float &x1, float &y1) const
	{
		auto it = white_x.find(n);
		if (it != white_x.end()) {
			x0 = it->second; y0 = y + 6; x1 = x0 + kw; y1 = y + h;
			return false;
		}
		x0 = white_x.at(n - 1) + kw * 0.65f;
		y0 = y + 6;
		x1 = x0 + kw * 0.7f;
		y1 = y + 6 + (h - 6) * 0.6f;
		return true;
	}
	void draw(impl &a) override
	{
		const theme &t = a.th;
		const int lo = a.pget(0x0F, a.sel), hi = a.pget(0x10, a.sel);
		std::set<int> held;
		for (auto &kv : a.vk_held)
			held.insert(kv.second);
		float x0, y0, x1, y1;
		for (int pass = 0; pass < 2; pass++)
			for (int n = 0; n < 128; n++) {
				const bool black = rect(n, x0, y0, x1, y1);
				if (black != (pass == 1))
					continue;
				const bool inside = lo <= n && n <= hi;
				const bool lit = n == down || held.count(n);
				if (!black) {
					a.g.rect(x0, y0, x1 - 0.4f, y1, col(lit ? t.ACCENT : (inside ? t.KEY_W : t.KEY_W_OUT)), col("#0d0f12"));
				} else {
					a.g.rect(x0, y0, x1, y1, col(lit ? t.ACCENT : (inside ? t.LCD : t.LCD_FAINT)), col("#000000"));
				}
			}
		a.g.rect(x, y, x + w, y + 3.5f, col(t.FAINT));
		float l0, l1, dummy0, dummy1, dummy2, dummy3;
		rect(lo, l0, dummy0, dummy1, dummy2);
		rect(hi, dummy3, dummy0, l1, dummy2);
		a.g.rect(l0, y, l1, y + 3.5f, col(t.DRUM));
		const int base = a.vk_base(), top = std::min(127, base + VK_SPAN - 1);
		if (a.opt.keys) {
			float b0, b1;
			rect(base, b0, dummy0, dummy1, dummy2);
			rect(top, dummy3, dummy0, b1, dummy2);
			a.g.rect(b0, y + h + 0.6f, b1, y + h + 1.8f, col(t.LCD_DIM));
		}
		for (int n = 0; n < 128; n += 12)
			a.g.text(white_x[n] + 1, y + h + 5, note_name(n),
			         col(a.opt.keys && base <= n && n <= top ? t.LCD : t.DIM), 5.6f, A_W);
	}
	int note_at(float bx, float by) const
	{
		float x0, y0, x1, y1;
		for (int n = 0; n < 128; n++)
			if (rect(n, x0, y0, x1, y1) && bx >= x0 && bx <= x1 && by >= y0 && by <= y1)
				return n;
		for (auto &kv : white_x)
			if (bx >= kv.second && bx <= kv.second + kw)
				return kv.first;
		return -1;
	}
	void press(impl &a, float bx, float by, int, bool) override
	{
		const int n = note_at(bx, std::max(by, y + 7));
		if (n < 0)
			return;
		if (by < y + 6) {
			const int lo = a.pget(0x0F, a.sel), hi = a.pget(0x10, a.sel);
			end = std::abs(n - lo) <= std::abs(n - hi) ? 0x0F : 0x10;
			a.begin_edit();
			drag(a, bx, by, 0, 0, false);
			return;
		}
		end = 0;
		down = n;
		a.mouse_note = n;
		a.note_on(n);
	}
	void drag(impl &a, float bx, float by, int, int, bool) override
	{
		if (end) {
			int n = note_at(bx, y + h - 1);
			if (n < 0)
				return;
			const int lo = a.pget(0x0F, a.sel), hi = a.pget(0x10, a.sel);
			n = end == 0x0F ? std::min(n, hi) : std::max(n, lo);
			if (a.x.set(block::part, end, n, a.sel))
				a.changed({ block::part, end, a.sel });
			return;
		}
		const int n = note_at(bx, by);
		if (down >= 0 && n >= 0 && n != down) {
			a.note_off(down);
			down = n;
			a.note_on(n);
		}
	}
	void release(impl &a) override
	{
		if (end) {
			end = 0;
			a.end_edit();
		}
		if (down >= 0) {
			a.note_off(down);
			down = -1;
		}
	}
};

// ---------------------------------------------------------------- graph

const char *const TABS[] = { "VOLUME", "PAN", "AMP EG", "PITCH EG", "REVERB", "CHORUS", "VAR" };

int bar_addr(const std::string &tab)
{
	if (tab == "VOLUME") return 0x0B;
	if (tab == "PAN") return 0x0E;
	if (tab == "REVERB") return 0x13;
	if (tab == "CHORUS") return 0x12;
	if (tab == "VAR") return 0x14;
	return -1;
}

struct graph : ctrl
{
	int handle = -1;
	float anchor_x = 0;
	graph(float x_, float y_, float w_, float h_)
	{
		x = x_; y = y_; w = w_; h = h_;
		tip = "Drag to edit";
	}
	int np(impl &a) const { return std::min(a.nparts(), a.opt.parts32 ? 32 : 16); }
	int first(impl &a) const { return a.sel / np(a) * np(a); }   // parts 33-64 show as a second set
	void area(float &x0, float &y0, float &x1, float &y1) const
	{
		x0 = x + 14; y0 = y + 7; x1 = x + w - 10; y1 = y + h - 12;
	}
	void draw(impl &a) override
	{
		const theme &t = a.th;
		a.g.rrect(x, y, x + w, y + h, 3, col(t.LCD_BG), col(t.LCD_EDGE));
		float x0, y0, x1, y1;
		area(x0, y0, x1, y1);
		for (int i = 1; i < 4; i++) {
			const float yy = y0 + (y1 - y0) * i / 4;
			a.g.line({ x0, yy, x1, yy }, col("#22301a"), 0.8f, true);
		}
		if (bar_addr(a.tab) >= 0)
			draw_bars(a, x0, y0, x1, y1);
		else if (a.tab == "AMP EG")
			draw_amp(a, x0, y0, x1, y1);
		else
			draw_pitch(a, x0, y0, x1, y1);
	}
	void draw_bars(impl &a, float x0, float y0, float x1, float y1)
	{
		const theme &t = a.th;
		const int n = np(a), addr = bar_addr(a.tab);
		const float bw = (x1 - x0) / n;
		const bool bip = a.tab == "PAN";
		const float mid = (y0 + y1) / 2;
		a.g.text(x0 - 3, y0, bip ? "R" : "127", col(t.LCD_DIM), 5.4f, A_E);
		a.g.text(x0 - 3, y1, bip ? "L" : "0", col(t.LCD_DIM), 5.4f, A_E);
		if (bip)
			a.g.line({ x0, mid, x1, mid }, col(t.LCD_DIM), 0.8f);
		const int p0 = first(a);
		for (int i = 0; i < n; i++) {
			const int p = p0 + i;
			if (p >= a.nparts())
				break;
			const int v = a.pget(addr, p);
			const float bx0 = x0 + i * bw + bw * 0.18f, bx1 = x0 + (i + 1) * bw - bw * 0.18f;
			const bool tw = a.is_tweaked({ a.x.offset(block::part, addr, p) });
			const ImU32 c = col(tw ? t.ACCENT : (p == a.sel ? t.LCD : (a.is_port_b(p) ? t.LCD_FAINT : t.LCD_DIM)));
			if (bip) {
				if (v == 0) {
					a.g.text((bx0 + bx1) / 2, mid, "R", c, 5.2f);
				} else {
					const float yv = mid - (v - 64) / 63.0f * (mid - y0);
					a.g.rect(bx0, std::min(mid, yv) - 0.4f, bx1, std::max(mid, yv) + 0.4f, c);
				}
			} else {
				a.g.rect(bx0, y1 - v / 127.0f * (y1 - y0), bx1, y1, c);
			}
			a.g.text((bx0 + bx1) / 2, y1 + 5.5f, fmt_int(p + 1), (tw || p == a.sel) ? c : col(t.LCD_DIM), 4.8f);
		}
		const int sv = a.pget(addr, a.sel);
		a.g.text(x1, y0 - 3.5f, fmt("P%d  %s  %s", a.sel + 1, a.tab.c_str(), bip ? fmt_pan(sv).c_str() : fmt_int(sv).c_str()),
		         col(t.LCD), 6, A_E);
	}
	void amp_points(impl &a, float x0, float y0, float x1, float y1, float px[5], float py[5], int vals[3])
	{
		vals[0] = a.pget(0x1A, a.sel); vals[1] = a.pget(0x1B, a.sel); vals[2] = a.pget(0x1C, a.sel);
		const float seg = (x1 - x0) / 4.2f;
		px[0] = x0;
		px[1] = x0 + seg * vals[0] / 127;
		px[2] = px[1] + seg * vals[1] / 127;
		px[3] = px[2] + seg * 0.9f;
		px[4] = px[3] + seg * vals[2] / 127;
		const float sus = y0 + (y1 - y0) * 0.35f;
		py[0] = y1; py[1] = y0; py[2] = sus; py[3] = sus; py[4] = y1;
	}
	void draw_amp(impl &a, float x0, float y0, float x1, float y1)
	{
		const theme &t = a.th;
		float px[5], py[5];
		int vals[3];
		amp_points(a, x0, y0, x1, y1, px, py, vals);
		std::vector<float> pts;
		for (int i = 0; i < 5; i++) {
			pts.push_back(px[i]);
			pts.push_back(py[i]);
		}
		auto off = [&a](int ad) { return a.x.offset(block::part, ad, a.sel); };
		const bool tw = a.is_tweaked({ off(0x1A), off(0x1B), off(0x1C) });
		a.g.line(pts, col(tw ? t.ACCENT : t.LCD), 1.6f);
		const struct { int i; const char *nm; int ad, vi; } hs[3] = { { 1, "ATK", 0x1A, 0 }, { 2, "DEC", 0x1B, 1 },
		                                                              { 4, "REL", 0x1C, 2 } };
		for (const auto &hd : hs) {
			a.g.rect(px[hd.i] - 2.2f, py[hd.i] - 2.2f, px[hd.i] + 2.2f, py[hd.i] + 2.2f, col(t.LCD_BG),
			         col(a.is_tweaked({ off(hd.ad) }) ? t.ACCENT : t.LCD));
			a.g.text(px[hd.i], py[hd.i] + (hd.i != 4 ? 6 : -6), fmt("%s %s", hd.nm, fmt_signed(vals[hd.vi] - 64).c_str()),
			         col(t.LCD), 5.4f);
		}
		a.g.text(x1, y0 - 3.5f, fmt("P%d  AMP EG", a.sel + 1), col(t.LCD), 6, A_E);
	}
	float pitch_points(impl &a, float x0, float y0, float x1, float y1, float px[4], float py[4], int vals[4])
	{
		for (int i = 0; i < 4; i++)
			vals[i] = a.pget(0x69 + i, a.sel);
		const float mid = (y0 + y1) / 2, seg = (x1 - x0) / 3.2f;
		auto yv = [&](int v) { return mid - (v - 64) / 64.0f * (mid - y0); };
		px[0] = x0;
		px[1] = x0 + seg * vals[1] / 127;
		px[2] = x0 + seg * 1.25f + seg * 0.6f;
		px[3] = px[2] + seg * vals[3] / 127;
		py[0] = yv(vals[0]); py[1] = mid; py[2] = mid; py[3] = yv(vals[2]);
		return mid;
	}
	void draw_pitch(impl &a, float x0, float y0, float x1, float y1)
	{
		const theme &t = a.th;
		float px[4], py[4];
		int vals[4];
		const float mid = pitch_points(a, x0, y0, x1, y1, px, py, vals);
		a.g.line({ x0, mid, x1, mid }, col(t.LCD_DIM), 0.8f);
		std::vector<int> o;
		for (int ad = 0x69; ad <= 0x6C; ad++)
			o.push_back(a.x.offset(block::part, ad, a.sel));
		const bool tw = a.is_tweaked(o);
		a.g.line({ px[0], py[0], px[1], py[1], px[2], py[2], px[3], py[3] }, col(tw ? t.ACCENT : t.LCD), 1.6f);
		for (int i : { 0, 1, 3 })
			a.g.rect(px[i] - 2.2f, py[i] - 2.2f, px[i] + 2.2f, py[i] + 2.2f, col(t.LCD_BG), col(tw ? t.ACCENT : t.LCD));
		a.g.text(px[0] + 4, py[0] - 5, "INIT LVL " + fmt_signed(vals[0] - 64), col(t.LCD), 5.4f, A_W);
		a.g.text(px[1], mid + 6, "ATK T " + fmt_signed(vals[1] - 64), col(t.LCD), 5.4f);
		a.g.text(px[3], py[3] > y0 + 8 ? py[3] - 5 : py[3] + 6,
		         "REL LVL " + fmt_signed(vals[2] - 64) + "  T " + fmt_signed(vals[3] - 64), col(t.LCD), 5.4f, A_E);
		a.g.text(x1, y0 - 3.5f, fmt("P%d  PITCH EG", a.sel + 1), col(t.LCD), 6, A_E);
	}
	void press(impl &a, float bx, float by, int, bool) override
	{
		a.begin_edit();
		handle = -1;
		float x0, y0, x1, y1;
		area(x0, y0, x1, y1);
		if (a.tab == "AMP EG") {
			float px[5], py[5];
			int v[3];
			amp_points(a, x0, y0, x1, y1, px, py, v);
			handle = 1;
			for (int i : { 2, 4 })
				if (std::fabs(px[i] - bx) < std::fabs(px[handle] - bx))
					handle = i;
			anchor_x = px[handle == 1 ? 0 : handle == 2 ? 1 : 3];
		} else if (a.tab == "PITCH EG") {
			float px[4], py[4];
			int v[4];
			pitch_points(a, x0, y0, x1, y1, px, py, v);
			handle = 0;
			auto d2 = [&](int i) { return (px[i] - bx) * (px[i] - bx) + (py[i] - by) * (py[i] - by); };
			for (int i : { 1, 3 })
				if (d2(i) < d2(handle))
					handle = i;
			anchor_x = px[2];
		}
		drag(a, bx, by, 0, 0, false);
	}
	// Right-click an EG node: back to its centre (64 = no change from the voice)
	void right(impl &a, float bx, float by) override
	{
		float x0, y0, x1, y1;
		area(x0, y0, x1, y1);
		std::vector<int> addrs;
		if (a.tab == "AMP EG") {
			float px[5], py[5];
			int v[3];
			amp_points(a, x0, y0, x1, y1, px, py, v);
			int h = 1;
			for (int i : { 2, 4 })
				if (std::fabs(px[i] - bx) < std::fabs(px[h] - bx))
					h = i;
			addrs = { h == 1 ? 0x1A : h == 2 ? 0x1B : 0x1C };
		} else if (a.tab == "PITCH EG") {
			float px[4], py[4];
			int v[4];
			pitch_points(a, x0, y0, x1, y1, px, py, v);
			int h = 0;
			auto d2 = [&](int i) { return (px[i] - bx) * (px[i] - bx) + (py[i] - by) * (py[i] - by); };
			for (int i : { 1, 3 })
				if (d2(i) < d2(h))
					h = i;
			addrs = h == 0 ? std::vector<int>{ 0x69 } : h == 1 ? std::vector<int>{ 0x6A } : std::vector<int>{ 0x6B, 0x6C };
		} else {
			return;
		}
		a.begin_edit();
		for (int ad : addrs)
			setp(a, ad, 0x40, a.sel);
		a.end_edit();
	}
	void setp(impl &a, int addr, int v, int p)
	{
		if (a.x.set(block::part, addr, v, p))
			a.changed({ block::part, addr, p });
	}
	void drag(impl &a, float bx, float by, int, int, bool) override
	{
		float x0, y0, x1, y1;
		area(x0, y0, x1, y1);
		const int addr = bar_addr(a.tab);
		if (addr >= 0) {
			const int n = np(a);
			const float rel = (bx - x0) / ((x1 - x0) / n);
			if (rel < 0 || rel >= n)
				return;
			const int p = first(a) + int(rel);
			if (p >= a.nparts())
				return;
			int v;
			if (a.tab == "PAN") {
				const float mid = (y0 + y1) / 2;
				v = std::clamp(int(std::lround(64 + (mid - by) / (mid - y0) * 63)), 1, 127);
			} else {
				v = std::clamp(int(std::lround((y1 - by) / (y1 - y0) * 127)), 0, 127);
			}
			setp(a, addr, v, p);
			return;
		}
		if (a.tab == "AMP EG") {
			const float seg = (x1 - x0) / 4.2f;
			const int ad = handle == 1 ? 0x1A : handle == 2 ? 0x1B : 0x1C;
			setp(a, ad, std::clamp(int(std::lround((bx - anchor_x) / seg * 127)), 14, 113), a.sel);
		} else if (a.tab == "PITCH EG") {
			const float seg = (x1 - x0) / 3.2f, mid = (y0 + y1) / 2;
			const int lvl = std::clamp(int(std::lround(64 + (mid - by) / (mid - y0) * 64)), 0, 127);
			if (handle == 0) {
				setp(a, 0x69, lvl, a.sel);
			} else if (handle == 1) {
				setp(a, 0x6A, std::clamp(int(std::lround((bx - x0) / seg * 127)), 0, 127), a.sel);
			} else {
				setp(a, 0x6B, lvl, a.sel);
				setp(a, 0x6C, std::clamp(int(std::lround((bx - anchor_x) / seg * 127)), 0, 127), a.sel);
			}
		}
	}
	void release(impl &a) override { a.end_edit(); }
};

// ---------------------------------------------------------------- pitch wheel

struct pitch_wheel : ctrl
{
	int value = 0, sent = -1;
	int y0p = 0;
	pitch_wheel(float x_, float y_, float w_, float h_)
	{
		x = x_; y = y_; w = w_; h = h_;
		tip = "Pitch bend: drag up / down (selected part's channel); springs back to centre when released";
	}
	void send(impl &a, int v)
	{
		value = std::clamp(v, -8192, 8191);
		const int ch = a.pget(0x04, a.sel), raw = value + 8192;
		if (ch < 16 && raw != sent) {
			sent = raw;
			a.short_msg({ 0xE0 | ch, raw & 0x7F, raw >> 7 });
		}
	}
	void press(impl &, float, float, int py, bool) override { y0p = py; }
	void drag(impl &a, float, float, int, int py, bool) override
	{
		const float travel = (h / 2 - 3) * a.g.S;
		send(a, int((y0p - py) / travel * 8192));
	}
	void release(impl &a) override
	{
		send(a, 0);
		sent = -1;
	}
	void dbl(impl &a, float, float) override { send(a, 0); }
	void draw(impl &a) override
	{
		const theme &t = a.th;
		const float x0 = x, y0 = y, x1 = x + w, y1 = y + h, cy = (y0 + y1) / 2;
		a.g.rrect(x0, y0, x1, y1, 2, col("#0d0f12"), col(t.FAINT));
		const float f = value / 8192.0f, phase = -f * 1.2f;
		for (int k = -7; k < 8; k++) {
			const float ang = k * 0.22f + phase;
			if (std::fabs(ang) >= 1.45f)
				continue;
			const float yy = cy - std::sin(ang) * (h / 2 - 2.5f);
			const float c2 = std::cos(ang) * std::cos(ang);
			a.g.rect(x0 + 2.5f, yy - 0.35f, x1 - 2.5f, yy + 0.35f, col(mix(parse("#0d0f12"), parse("#5a626c"), c2)));
		}
		a.g.rect(x0 - 2, cy - 0.4f, x0 - 0.6f, cy + 0.4f, col(t.DIM));
		a.g.rect(x1 + 0.6f, cy - 0.4f, x1 + 2, cy + 0.4f, col(t.DIM));
		const float py = cy - f * (h / 2 - 3);
		a.g.rect(x0 + 1.8f, py - 1.3f, x1 - 1.8f, py + 1.3f, col(value ? t.ACCENT : t.LCD));
		a.g.circle(x0 + w / 2, y1 + 6, 3, col(value ? t.LED_ON : t.LED_OFF), col("#000000"));
	}
};

} // namespace

// ====================================================================== popups and the number field

void editor::impl::layout_popup(popup &p, float px, float py, float min_w)
{
	float tw = 0;
	for (const popup_item &it : p.items)
		tw = std::max(tw, g.text_width(it.label, 7.4f));
	p.w = std::max(min_w, tw + 12 + 18);
	const float row_h = 12;
	const float max_h = BASE_H - 8;
	p.rows = int(p.items.size());
	float hh = 0;
	for (const popup_item &it : p.items)
		hh += it.separator ? 5 : row_h;
	hh += 6;
	if (hh > max_h) {
		p.rows = int((max_h - 6) / row_h);
		hh = p.rows * row_h + 6;
	}
	p.h = hh;
	p.x = std::clamp(px, 2.0f, BASE_W - p.w - 2);
	p.y = py + p.h > BASE_H - 2 ? std::max(2.0f, BASE_H - 2 - p.h) : py;
}

void editor::impl::open_popup(std::vector<popup_item> items, float px, float py, float min_w)
{
	popups.clear();
	popup p;
	p.items = std::move(items);
	layout_popup(p, px, py, min_w);
	popups.push_back(std::move(p));
}

int editor::impl::popup_row_at(const popup &p, float bx, float by) const
{
	if (bx < p.x || bx > p.x + p.w || by < p.y + 3 || by > p.y + p.h - 3)
		return -1;
	float yy = p.y + 3;
	for (int i = p.scroll; i < int(p.items.size()) && i < p.scroll + p.rows; i++) {
		const float rh = p.items[size_t(i)].separator ? 5 : 12;
		if (by >= yy && by < yy + rh)
			return p.items[size_t(i)].separator ? -1 : i;
		yy += rh;
	}
	return -1;
}

void editor::impl::popup_hover(float bx, float by)
{
	for (size_t k = popups.size(); k-- > 0;) {
		popup &p = popups[k];
		const int r = popup_row_at(p, bx, by);
		if (r < 0 && !(bx >= p.x && bx <= p.x + p.w && by >= p.y && by <= p.y + p.h))
			continue;
		p.hover = r;
		if (k == 0 && r >= 0 && r != p.open_child) {
			popups.resize(1);
			popups[0].open_child = -1;
			const popup_item &it = popups[0].items[size_t(r)];
			if (!it.children.empty()) {
				float yy = popups[0].y + 3;
				for (int i = popups[0].scroll; i < r; i++)
					yy += popups[0].items[size_t(i)].separator ? 5 : 12;
				popup c;
				c.items = it.children;
				layout_popup(c, popups[0].x + popups[0].w - 2, yy - 3, 0);
				if (c.x < popups[0].x + popups[0].w - 2)          // no room on the right: the left side
					c.x = std::max(2.0f, popups[0].x - c.w + 2);
				popups[0].open_child = r;
				popups.push_back(std::move(c));
			}
		}
		return;
	}
}

bool editor::impl::popup_mouse_down(float bx, float by)
{
	if (popups.empty())
		return false;
	for (size_t k = popups.size(); k-- > 0;) {
		popup &p = popups[k];
		if (bx >= p.x && bx <= p.x + p.w && by >= p.y && by <= p.y + p.h) {
			const int r = popup_row_at(p, bx, by);
			if (r >= 0 && p.items[size_t(r)].children.empty()) {
				std::function<void()> act = p.items[size_t(r)].action;
				popups.clear();
				if (act)
					act();
			}
			return true;
		}
	}
	popups.clear();      // a click outside closes the menu (and does nothing else)
	return true;
}

void editor::impl::draw_popups()
{
	for (popup &p : popups) {
		g.rrect(p.x, p.y, p.x + p.w, p.y + p.h, 3, col("#16191d"), col(th.ACCENT, 0.85f));
		float yy = p.y + 3;
		for (int i = p.scroll; i < int(p.items.size()) && i < p.scroll + p.rows; i++) {
			const popup_item &it = p.items[size_t(i)];
			if (it.separator) {
				g.rect(p.x + 6, yy + 2.2f, p.x + p.w - 6, yy + 2.7f, col(th.FAINT));
				yy += 5;
				continue;
			}
			if (i == p.hover || (&p == &popups[0] && i == p.open_child))
				g.rrect(p.x + 2, yy, p.x + p.w - 2, yy + 12, 2, col(th.SEL));
			if (it.checked)
				g.circle(p.x + 8, yy + 6, 1.8f, col(th.ACCENT));
			g.text(p.x + 15, yy + 6, it.label, col(it.checked ? th.ACCENT : th.TEXT), 7.4f, A_W);
			if (!it.children.empty())
				g.poly({ p.x + p.w - 8, yy + 3.5f, p.x + p.w - 8, yy + 8.5f, p.x + p.w - 4.5f, yy + 6 }, col(th.LCD_DIM));
			yy += 12;
		}
		if (int(p.items.size()) > p.rows) {     // scroll position
			const float frac = float(p.rows) / float(p.items.size());
			const float top = p.y + 3 + (p.h - 6) * float(p.scroll) / float(p.items.size());
			g.rect(p.x + p.w - 2.6f, top, p.x + p.w - 1.4f, top + (p.h - 6) * frac, col(th.LCD_DIM));
		}
	}
}

void editor::impl::choice_menu(bind *b, ctrl *c)
{
	std::vector<popup_item> items;
	const int cur = b->get();
	for (size_t i = 0; i < b->choices.size(); i++)
		items.push_back({ b->choices[i], [this, b, i] {
			                  begin_edit();
			                  b->set(int(i));
			                  changed();
			                  end_edit();
		                  },
		                  int(i) == cur });
	open_popup(std::move(items), c->x, c->y + c->h + 1, c->w);
}

void editor::impl::open_entry(ctrl *c, bind *b)
{
	close_entry(false);
	entry.open = true;
	entry.c = c;
	entry.b = b;
	entry.text = fmt_int(b->get());
	entry.all = true;
	const auto *vb = dynamic_cast<value_box *>(c);
	entry.w = std::max(c->w, 24.0f);
	entry.h = vb ? c->h : 12;
	entry.x = c->x + c->w / 2 - entry.w / 2;
	entry.y = c->y + c->h / 2 - entry.h / 2;
	status(fmt("%s: type %d to %d, Enter to apply, Esc to cancel", c->tip.empty() ? "Value" : c->tip.c_str(), b->lo_now(),
	           b->hi_now()));
}

void editor::impl::close_entry(bool apply)
{
	if (!entry.open)
		return;
	entry.open = false;
	if (!apply)
		return;
	std::string t;
	for (char ch : entry.text)
		if (ch != '+')
			t += ch == ',' ? '.' : ch;
	char *endp = nullptr;
	const double v = strtod(t.c_str(), &endp);
	if (t.empty() || !endp || *endp) {
		status("Not a number");
		return;
	}
	if (auto *vc = dynamic_cast<value_ctrl *>(entry.c)) {
		begin_edit();
		// the box shares its bind with the knob below it
		vc->b.enabled() ? vc->apply(*this, int(std::lround(v))) : void();
		end_edit();
	}
}

void editor::impl::draw_entry()
{
	if (!entry.open)
		return;
	g.rect(entry.x, entry.y, entry.x + entry.w, entry.y + entry.h, col("#0d0f12"), col(th.ACCENT));
	const float tw = g.text_width(entry.text, 7, false, true);
	const float cx = entry.x + entry.w / 2;
	if (entry.all && !entry.text.empty())
		g.rect(cx - tw / 2 - 0.5f, entry.y + 1.5f, cx + tw / 2 + 0.5f, entry.y + entry.h - 1.5f, col(th.ACCENT, 0.35f));
	g.text(cx, entry.y + entry.h / 2, entry.text, col(th.ACCENT), 7, A_CENTER, false, true);
	if (!entry.all && std::fmod(now_s(), 1.0) < 0.6) {
		const float cxr = cx + tw / 2 + 0.6f;
		g.rect(cxr, entry.y + 2, cxr + 0.5f, entry.y + entry.h - 2, col(th.ACCENT));
	}
}

void editor::impl::nudge_last(int d)
{
	for (auto &c : ctrls)
		if (c.get() == last_value)
			if (auto *vc = dynamic_cast<value_ctrl *>(c.get())) {
				vc->nudge(*this, d);
				return;
			}
}

// ====================================================================== layout (XG Editerer's build())

void editor::impl::build()
{
	impl &a = *this;
	auto part_bind = [this](int addr, int lo, int hi, int center = 0, std::function<std::string(int)> f = nullptr,
	                        std::string tip = "", std::optional<int> def = std::nullopt,
	                        std::vector<std::string> choices = {}) {
		bind b;
		b.get = [this, addr, center] { return pget(addr, sel) - center; };
		b.set = [this, addr, center](int v) { set_val({ block::part, addr, sel }, v + center); };
		b.lo = lo;
		b.hi = hi;
		b.fmtf = f ? f : (center ? std::function<std::string(int)>(fmt_signed) : fmt_int);
		b.def = def ? def : (center ? std::optional<int>(0) : std::nullopt);
		b.tip = tip;
		b.choices = choices;
		b.offs = [this, addr] { return std::vector<int>{ x.offset(block::part, addr, sel) }; };
		return b;
	};
	auto sys_bind = [this](int addr, int lo, int hi, int center, std::optional<int> def, std::string tip,
	                       std::function<std::string(int)> f = fmt_int) {
		bind b;
		b.get = [this, addr, center] { return x.get(block::system, addr) - center; };
		b.set = [this, addr, center](int v) { set_val({ block::system, addr, 0 }, v + center); };
		b.lo = lo; b.hi = hi; b.def = def; b.tip = tip; b.fmtf = f;
		b.offs = [this, addr] { return std::vector<int>{ x.offset(block::system, addr) }; };
		return b;
	};
	auto opt_bind = [](int *p, int lo, int hi, int def, std::string tip, std::function<std::string(int)> f = fmt_int) {
		bind b;
		b.get = [p] { return *p; };
		b.set = [p](int v) { *p = v; };
		b.lo = lo; b.hi = hi; b.def = def; b.tip = tip; b.fmtf = f;
		return b;
	};
	auto has = [](int a_) { return a_ >= 0; };
	auto eff_bind = [this, has](int effect_fields::*field, int lo, int hi, int center = 0,
	                            std::function<std::string(int)> f = nullptr, std::string tip = "",
	                            std::vector<std::string> choices = {}) {
		bind b;
		b.enabled = [this, field, has] { return has(eff().*field); };
		b.get = [this, field, center, has] { return has(eff().*field) ? x.get(effect, eff().*field) - center : 0; };
		b.set = [this, field, center](int v) { set_val({ effect, eff().*field, 0 }, v + center); };
		b.lo = lo; b.hi = hi;
		b.fmtf = f ? f : (center ? std::function<std::string(int)>(fmt_signed) : fmt_int);
		b.def = center ? std::optional<int>(0) : std::nullopt;
		b.tip = tip;
		b.choices = choices;
		b.offs = [this, field, has] {
			return has(eff().*field) ? std::vector<int>{ x.offset(effect, eff().*field) } : std::vector<int>{};
		};
		return b;
	};
	auto eq_bind = [this](int which, int lo, int hi, int center, std::function<std::string(int)> f, std::string tip) {
		bind b;
		auto addr = [this, which] { return EQ_BANDS[eq_band][which]; };
		b.enabled = [this, addr] { return model().eq && addr() >= 0; };
		b.get = [this, addr, center, en = b.enabled] { return en() ? x.get(block::eq, addr()) - center : 0; };
		b.set = [this, addr, center](int v) { set_val({ block::eq, addr(), 0 }, v + center); };
		b.lo = lo; b.hi = hi;
		b.fmtf = f ? f : fmt_int;
		b.def = center ? std::optional<int>(0) : std::nullopt;
		b.tip = tip;
		if (which == 3)
			b.choices = { "SHELF", "PEAK" };
		b.offs = [this, addr, en = b.enabled] {
			return en() ? std::vector<int>{ x.offset(block::eq, addr()) } : std::vector<int>{};
		};
		return b;
	};
	auto ctrl_bind = [this](int column, int lo, int hi, int center, std::string tip) {
		bind b;
		auto addr = [this, column] { return CTRL_SOURCES[ctrl_src].addr[column]; };
		b.get = [this, addr, center] { return pget(addr(), sel) - center; };
		b.set = [this, addr, center](int v) { set_val({ block::part, addr(), sel }, v + center); };
		b.lo = lo; b.hi = hi;
		b.fmtf = center ? std::function<std::string(int)>(fmt_signed) : fmt_int;
		b.def = center ? std::optional<int>(0) : std::nullopt;
		b.tip = tip;
		b.offs = [this, addr] { return std::vector<int>{ x.offset(block::part, addr(), sel) }; };
		return b;
	};
	auto small_label = [&a](float lx, float ly, const char *t) { a.add(new label(lx, ly, t, 5.8f, &theme::DIM, A_W)); };

	// ---------- system
	panel(2, 2, 212, 95);
	struct { const char *lab; bool *v; const char *tip; } opts[] = {
		{ "LIVE", &opt.live, "Send every edit to the synth as you make it" },
		{ "XG ON", &opt.xg_on, "Send XG System On before a full setup" },
		{ "DRUMS", &opt.drums, "Include drum setups when sending" },
		{ "INSERT", &opt.insertion, "Include the insertion effect when sending" },
		{ "32 PART", &opt.parts32, "Show 32 parts in the graph (off: 16)" },
		{ "KEYS", &opt.keys, "Play the selected part from the on-screen keyboard or the computer keys "
		                     "(Z / Q / I rows, F3 / F4 octave)" },
	};
	for (int i = 0; i < 6; i++) {
		bool *v = opts[i].v;
		add(new led(7 + (i / 3) * 52, 6 + (i % 3) * 11.5f, opts[i].lab, [v] { return *v; },
		            [this, v] { *v = !*v; state_changed = true; }, opts[i].tip));
	}
	add(new text_box(112, 5, 96, 11, [] { return std::string("S-MU2000 (INTERNAL)"); }, nullptr,
	                 "The emulated MU2000 inside this plug-in"));
	add(new button(112, 19, 34, 13, [this] { return std::string(job ? "CANCEL" : "SEND ALL"); },
	               [this] { job ? cancel_send() : send_all(); }, "Send the whole setup now (click again to cancel)",
	               true));
	add(new button(149, 19, 33, 13, [] { return std::string("XG RESET"); }, [this] { xg_reset(); },
	               "XG System On: resets the synth to its XG defaults (the editor is not changed)"));
	add(new button(185, 19, 23, 13, [] { return std::string("PANIC"); }, [this] { panic(); },
	               "All notes off / reset controllers"));
	{
		bind tune;
		tune.get = [this] { return x.master_tune(); };
		tune.set = [this](int v) { x.set_master_tune(v); pending = { block::system, 0, 0 }; };
		tune.lo = -1024; tune.hi = 1023; tune.def = 0; tune.tip = "Master tune (cents)";
		tune.fmtf = [](int v) { return fmt("%+.1f", v / 10.0); };
		tune.offs = [this] {
			return std::vector<int>{ x.offset(block::system, 0), x.offset(block::system, 1),
			                         x.offset(block::system, 2), x.offset(block::system, 3) };
		};
		const std::pair<const char *, bind> sysb[] = {
			{ "VOL", sys_bind(4, 0, 127, 0, 127, "Master volume") },
			{ "ATT", sys_bind(5, 0, 127, 0, 0, "Master attenuator") },
			{ "TUNE", tune },
			{ "KSHIFT", sys_bind(6, -24, 24, 64, 0, "Master transpose (semitones)", fmt_signed) },
			{ "DEV", opt_bind(&opt.device, 0, 15, 0, "SysEx device number", [](int v) { return fmt_int(v + 1); }) },
			{ "VEL", opt_bind(&opt.velocity, 1, 127, 100, "Keyboard audition velocity") },
		};
		for (int i = 0; i < 6; i++)
			add_cell(a, 5 + i * 34.5f, 41, 30, sysb[i].first, sysb[i].second, 12);
	}

	// ---------- multi EQ
	panel(2, 98, 212, 172, "Multi EQ");
	{
		bind t = sys_bind(0, 0, 4, 0, std::nullopt, "Multi EQ type");
		t.get = [this] { return x.get(block::eq, 0); };
		t.set = [this](int v) { set_val({ block::eq, 0, 0 }, v); };
		t.choices = { "FLAT", "JAZZ", "POPS", "ROCK", "CONCERT" };
		t.enabled = [this] { return model().eq; };
		t.offs = [this] { return std::vector<int>{ x.offset(block::eq, 0) }; };
		add(new value_box(6, 102, 88, 11, t, true, true));
		bind band = opt_bind(&eq_band, 1, 5, 1, "EQ band shown below");
		band.def = std::nullopt;
		const std::pair<const char *, bind> eqb[] = {
			{ "BAND", band },
			{ "GAIN", eq_bind(0, -12, 12, 64, [](int v) { return fmt("%+ddB", v); }, "Band gain") },
			{ "FREQ", eq_bind(1, 0, 60, 0, nullptr, "Band frequency (raw)") },
			{ "Q", eq_bind(2, 1, 120, 0, [](int v) { return fmt("%.1f", v / 10.0); }, "Band Q") },
			{ "SHAPE", eq_bind(3, 0, 1, 0, nullptr, "Band shape (bands 1 and 5)") },
		};
		for (int i = 0; i < 5; i++)
			add_cell(a, 5 + i * 34.5f, 117, 30, eqb[i].first, eqb[i].second, 12);
	}
	section_flush();

	// ---------- header
	add_static([this] { g.rrect(215, 2, 545, 62, 4, col(th.PANEL), col(th.PANEL_EDGE)); });
	{
		struct { const char *lab; std::function<void()> fn; } btns[] = {
			{ "OPEN", [this] { open_menu(find_button("OPEN")); } },
			{ "SAVE", [this] { cmd_save(); } },
			{ "SAVE AS", [this] { cmd_save_as(); } },
			{ "EXPORT .SYX", [this] { cmd_export(); } },
			{ "BATCH", [this] { batch_menu(find_button("BATCH")); } },
			{ "UNDO", [this] { undo(); } },
			{ "SETTINGS", [this] { open_settings_menu(); } },
		};
		float bx = 221;
		for (auto &b : btns) {
			const float bw = 14 + float(strlen(b.lab)) * 4.3f;
			const std::string l = b.lab;
			add(new button(bx, 43, bw, 13, [l] { return l; }, b.fn));
			bx += bw + 4;
		}
		const float right = bx - 4;
		const float logo_h = 27, logo_w = logo_h * LOGO_W / LOGO_H;
		const float ink_bot = 24.79f / LOGO_H * logo_h;
		const float logo_top = (2 + 43) / 2.0f - ink_bot / 2;
		add_static([this, logo_top, logo_h] { g.logo(221, logo_top + logo_h / 2, logo_h, col(th.LCD)); });
		const float base_y = logo_top + ink_bot;
		const float tx = 221 + logo_w + 4;
		auto *title = add(new label(tx, base_y, "", 9, &theme::TEXT, A_SW, true, nullptr));
		title->baseline = true;
		title->textf = [this, title, right, tx] {
			const std::string model_txt = model_text();
			const float room = right - tx - g.text_width(model_txt, 6.5f) - 8;
			const std::string dot = dirty ? "  \xE2\x80\xA2" : "";
			return g.fit(doc_name, 9, room - (dirty ? 6 : 0), true) + dot;
		};
		auto *mt = add(new label(right, base_y, "", 6.5f, &theme::DIM, A_SE, false, [this] { return model_text(); }));
		mt->baseline = true;
		add(new play_button(right, 11.5f, 12));
	}
	add(new graph(215, 79, 330, 90.46f));
	{
		const float tw = 330.0f / 7;
		for (int i = 0; i < 7; i++) {
			const std::string t = TABS[i];
			add(new button(215 + i * tw + 0.5f, 65, tw - 1.5f, 11, [t] { return t; }, [this, t] { tab = t; }, "",
			               false, [this, t] { return tab == t; }));
		}
	}

	// ---------- effect
	panel(2, 175, 262, 247, "Effect", 242);
	add(new text_box(6, 178, 80, 11, [this] { return effect_title(effect); },
	                 [this](text_box *tb) { effect_select_menu(tb); }, "Choose which effect block to edit"));
	small_label(90, 183.5f, "BLOCK");
	{
		const std::pair<const char *, bind> effb[] = {
			{ "LEVEL", eff_bind(&effect_fields::ret, 0, 127, 0, nullptr, "Return level") },
			{ "PAN", eff_bind(&effect_fields::pan, -63, 63, 64, [](int v) { return fmt_pan(v + 64); }, "Return pan") },
			{ "ToREV", eff_bind(&effect_fields::to_rev, 0, 127, 0, nullptr, "Send to reverb") },
			{ "ToCHR", eff_bind(&effect_fields::to_cho, 0, 127, 0, nullptr, "Send to chorus") },
			{ "CON", eff_bind(&effect_fields::connection, 0, 1, 0, nullptr, "Variation connection", { "INS", "SYS" }) },
			{ "PART", eff_bind(&effect_fields::part, 0, 127, 0,
			                   [](int v) { return v > 63 ? std::string("OFF") : fmt("P%d", v + 1); },
			                   "Insertion part (Variation in INS mode / Insertion)") },
			{ "CTRL", eff_bind(&effect_fields::ctrl, -63, 63, 64, nullptr, "Modulation wheel control depth") },
		};
		for (int i = 0; i < 7; i++)
			add_cell(a, 5 + i * 34.0f, 193, 29, effb[i].first, effb[i].second);
	}
	add(new pitch_wheel(248, 179, 11, 55));

	// ---------- controller
	panel(268, 175, 545, 247, "Controller");
	add(new text_box(272, 178, 92, 11, [this] { return std::string(CTRL_SOURCES[ctrl_src].name); },
	                 [this](text_box *tb) {
		                 std::vector<popup_item> items;
		                 for (int i = 0; i < 6; i++)
			                 items.push_back({ CTRL_SOURCES[i].name, [this, i] { ctrl_src = i; state_changed = true; },
			                                   i == ctrl_src });
		                 open_popup(std::move(items), tb->x, tb->y + tb->h + 1, tb->w);
	                 },
	                 "Controller source"));
	// the LFO caption sits on a gap in the line
	add_static([this] {
		g.rect(374, 186.5f, 468, 187, col(th.FAINT));
		const float w = g.text_width(" LFO ", 5.6f);
		g.rect(421 - w / 2, 184, 421 + w / 2, 189.5f, col(th.PANEL));
		g.text(421, 186.5f, "LFO", col(th.DIM), 5.6f);
		g.rect(401, 182, 401.6f, 186.6f, col(th.FAINT));
	});
	{
		const struct { const char *lab; int column, lo, hi, c; const char *tip; } ctb[] = {
			{ "PITCH", 0, -24, 24, 64, "Pitch control (semitones)" }, { "AMP", 1, -64, 63, 64, "Amplitude control" },
			{ "FILT", 2, -64, 63, 64, "Filter control" }, { "PMOD", 3, 0, 127, 0, "LFO pitch modulation depth" },
			{ "AMOD", 4, 0, 127, 0, "LFO amplitude modulation depth" },
			{ "FMOD", 5, 0, 127, 0, "LFO filter modulation depth" },
		};
		for (int i = 0; i < 6; i++)
			add_cell(a, 272 + i * 33.0f, 193, 29, ctb[i].lab, ctrl_bind(ctb[i].column, ctb[i].lo, ctb[i].hi, ctb[i].c, ctb[i].tip));
	}
	add(new value_box(476, 196, 26, 11, part_bind(0x59, 0, 95, 0, nullptr, "AC1 controller number")));
	small_label(505, 201.5f, "CTRL 1");
	add(new value_box(476, 216, 26, 11, part_bind(0x60, 0, 95, 0, nullptr, "AC2 controller number")));
	small_label(505, 221.5f, "CTRL 2");

	// ---------- effect parameters
	panel(2, 250, 545, 318, "Effect Parameters");
	add(new text_box(6, 253, 104, 11, [this] { return upper(effect_type_entry().name); },
	                 [this](text_box *tb) { effect_type_menu(tb); }, "Effect type",
	                 [this] { return std::vector<int>{ x.offset(effect, eff().type), x.offset(effect, eff().type + 1) }; }));
	small_label(114, 258.5f, "EFFECT NAME");
	for (int i = 0; i < 16; i++) {
		bind b;
		b.get = [this, i] { return x.effect_param(effect, i); };
		b.set = [this, i](int v) {
			x.set_effect_param(effect, i, v);
			pending = { effect, eff().params[size_t(i)], 0 };
		};
		b.lo = 0;
		b.hi = 127;
		// the raw range this type gives the parameter (14-bit values only for long delay times)
		b.lo_fn = [this, i] { return effect_param_bounds(i).lo; };
		b.hi_fn = [this, i] { return effect_param_bounds(i).hi; };
		b.fmtf = [this, i](int v) { return effect_param_bounds(i).ms ? fmt("%.1f", v / 10.0) : fmt_int(v); };
		b.tip = fmt("Effect parameter %d", i + 1);
		b.effect_param = true;
		b.ep = i;
		b.offs = [this, i] {
			const int ad = eff().params[size_t(i)];
			std::vector<int> o{ x.offset(effect, ad) };
			if (x.is_wide(effect, i))
				o.push_back(o[0] + 1);
			return o;
		};
		cell c = add_cell(a, 5 + i * 33.7f, 268, 29.5f, "", b);
		c.lab->textf = [this, i] { return effect_param_label(i); };
	}

	// ---------- part
	panel(2, 321, 545, 410, "Part");
	{
		std::vector<std::string> modes = { "NORM", "DRUM", "DRS1", "DRS2", "DRS3", "DRS4" };
		modes.resize(size_t(2 + model().drums));
		add(new value_box(6, 324, 26, 10.5f, part_bind(0x07, 0, 1 + model().drums, 0, nullptr, "Part mode", std::nullopt, modes)));
		small_label(35, 329.3f, "MODE");
		add(new value_box(6, 337, 26, 10.5f, part_bind(0x06, 0, 1, 0, nullptr, "Same-note key assign", std::nullopt,
		                                               { "SNGL", "MULT" })));
		small_label(35, 342.3f, "ASSN");
		small_label(62, 329.3f, "SCALE");
		bind key = opt_bind(&scale_key, 0, 11, 0, "Scale tuning key");
		key.def = std::nullopt;
		key.choices.assign(NOTE_NAMES, NOTE_NAMES + 12);
		add(new value_box(84, 324, 18, 10.5f, key));
		small_label(62, 342.3f, "TUNE");
		bind st;
		st.get = [this] { return pget(0x41 + scale_key, sel) - 64; };
		st.set = [this](int v) { set_val({ block::part, 0x41 + scale_key, sel }, v + 64); };
		st.lo = -64; st.hi = 63; st.fmtf = fmt_signed; st.def = 0; st.tip = "Scale tuning for the selected key (cents)";
		st.offs = [this] { return std::vector<int>{ x.offset(block::part, 0x41 + scale_key, sel) }; };
		add(new value_box(84, 337, 18, 10.5f, st));
		add(new led(110, 324.5f, "PORTA", [this] { return pget(0x67, sel) != 0; },
		            [this] { set_val({ block::part, 0x67, sel }, pget(0x67, sel) ? 0 : 1); }, "Portamento switch",
		            [this] { return std::vector<int>{ x.offset(block::part, 0x67, sel) }; }));
		add(new value_box(110, 337, 22, 10.5f, part_bind(0x68, 0, 127, 0, nullptr, "Portamento time")));
		small_label(135, 342.3f, "PTIME");
		const struct { const char *lab; int addr, lo, hi, c; std::function<std::string(int)> f; const char *tip; } row1[] = {
			{ "BEND", 0x23, -24, 24, 64, fmt_signed, "Pitch bend range (semitones)" },
			{ "NOTE LO", 0x0F, 0, 127, 0, note_name, "Note limit low" },
			{ "NOTE HI", 0x10, 0, 127, 0, note_name, "Note limit high" },
			{ "ELEMENT", 0x00, 0, 32, 0, fmt_int, "Element reserve" },
		};
		for (int i = 0; i < 4; i++) {
			const float bx = 168 + i * 74.0f;
			add(new value_box(bx, 324, 28, 10.5f, part_bind(row1[i].addr, row1[i].lo, row1[i].hi, row1[i].c, row1[i].f,
			                                                row1[i].tip, row1[i].addr == 0 ? std::optional<int>(2) : std::nullopt)));
			small_label(bx + 31, 329.3f, row1[i].lab);
		}
		auto db = [](int v) { return fmt("%+ddB", v); };
		const struct { const char *lab; int addr, lo, hi, c; std::function<std::string(int)> f; const char *tip; int d; } row2[] = {
			{ "LGAIN", 0x72, -12, 12, 64, db, "Part EQ bass gain", 0 },
			{ "LFREQ", 0x76, 4, 40, 0, eq_freq_short, "Part EQ bass frequency", 12 },
			{ "HGAIN", 0x73, -12, 12, 64, db, "Part EQ treble gain", 0 },
			{ "HFREQ", 0x77, 28, 58, 0, eq_freq_short, "Part EQ treble frequency", 54 },
		};
		for (int i = 0; i < 4; i++) {
			const float bx = 168 + i * 74.0f;
			bind b = part_bind(row2[i].addr, row2[i].lo, row2[i].hi, row2[i].c, row2[i].f, row2[i].tip, row2[i].d);
			b.enabled = [this] { return model().peq; };
			add(new value_box(bx, 337, 28, 10.5f, b));
			small_label(bx + 31, 342.3f, row2[i].lab);
		}
		const struct { const char *lab; int addr, lo, hi, c; std::function<std::string(int)> f; const char *tip; int d; } pc[] = {
			{ "VOL", 0x0B, 0, 127, 0, nullptr, "Volume", 100 }, { "DETUNE", -1, -128, 127, 0, nullptr, "Detune", 0 },
			{ "KSHIFT", 0x08, -24, 24, 64, nullptr, "Note shift", 0 },
			{ "PAN", 0x0E, 0, 127, 0, fmt_pan, "Pan (0 = random)", 64 },
			{ "V.SEN", 0x0C, 0, 127, 0, nullptr, "Velocity sense depth", 64 },
			{ "V.OFF", 0x0D, 0, 127, 0, nullptr, "Velocity sense offset", 64 },
			{ "RATE", 0x15, -64, 63, 64, nullptr, "Vibrato rate", 0 },
			{ "DEPTH", 0x16, -64, 63, 64, nullptr, "Vibrato depth", 0 },
			{ "DELAY", 0x17, -64, 63, 64, nullptr, "Vibrato delay", 0 },
			{ "CUTOFF", 0x18, -64, 63, 64, nullptr, "Filter cutoff", 0 },
			{ "RES", 0x19, -64, 63, 64, nullptr, "Filter resonance", 0 },
			{ "ATTACK", 0x1A, -64, 63, 64, nullptr, "EG attack", 0 },
			{ "DECAY", 0x1B, -64, 63, 64, nullptr, "EG decay", 0 },
			{ "RELEASE", 0x1C, -64, 63, 64, nullptr, "EG release", 0 },
			{ "REV", 0x13, 0, 127, 0, nullptr, "Reverb send", 40 },
			{ "CHORUS", 0x12, 0, 127, 0, nullptr, "Chorus send", 0 },
			{ "VAR", 0x14, 0, 127, 0, nullptr, "Variation send", 0 },
			{ "DRY", 0x11, 0, 127, 0, nullptr, "Dry level", 127 },
		};
		const float step = 540.0f / 18;
		for (int i = 0; i < 18; i++) {
			bind b;
			if (pc[i].addr < 0) {
				b.get = [this] { return x.part_detune(sel); };
				b.set = [this](int v) { x.set_part_detune(sel, v); pending = { block::part, 0x09, sel }; };
				b.lo = -128; b.hi = 127; b.def = 0; b.tip = "Detune (Hz)";
				b.fmtf = [](int v) { return fmt("%+.1f", v / 10.0); };
				b.offs = [this] {
					return std::vector<int>{ x.offset(block::part, 0x09, sel), x.offset(block::part, 0x0A, sel) };
				};
			} else {
				b = part_bind(pc[i].addr, pc[i].lo, pc[i].hi, pc[i].c, pc[i].f, pc[i].tip, pc[i].d);
			}
			add_cell(a, 4.5f + i * step, 356, step - 4, pc[i].lab, b, 10.5f);
		}
		const struct { const char *name; int a0, a1; } groups[] = {
			{ "VIBRATO", 6, 8 }, { "FILTER", 9, 10 }, { "AMP EG", 11, 13 }, { "EFFECT", 14, 17 } };
		for (const auto &gr : groups) {
			const float x0 = 4.5f + gr.a0 * step, x1 = 4.5f + (gr.a1 + 1) * step - 4;
			const std::string name = gr.name;
			add_static([this, x0, x1, name] {
				g.rect(x0, 350.5f, x1, 351, col(th.FAINT));
				g.rect(x0, 350.5f, x0 + 0.5f, 354, col(th.FAINT));
				g.rect(x1 - 0.5f, 350.5f, x1, 354, col(th.FAINT));
				const float hw = g.text_width(name, 5.6f) / 2 + 2;
				g.rrect((x0 + x1) / 2 - hw, 347, (x0 + x1) / 2 + hw, 354.5f, 1, col(th.PANEL));
				g.text((x0 + x1) / 2, 350.7f, name, col(th.DIM), 5.6f);
			});
		}
	}
	section_flush();

	// ---------- receive switches (on the window background)
	for (int i = 0; i < 18; i++) {
		const int ad = RCV_SWITCHES[i].addr;
		auto *l = add(new led(6 + i * 30.0f, 413, RCV_SWITCHES[i].name, [this, ad] { return pget(ad, sel) != 0; },
		                      [this, ad] { set_val({ block::part, ad, sel }, pget(ad, sel) ? 0 : 1); },
		                      ad != 5 ? std::string("Receive ") + RCV_SWITCHES[i].name : "Mono / Poly",
		                      [this, ad] { return std::vector<int>{ x.offset(block::part, ad, sel) }; }));
		l->bg = &theme::BG;
	}

	// ---------- keyboard
	add(new keyboard(4, 425, 616, 51));

	// ---------- part list + voice
	{
		// two pages (P1-16, P17-32), or four on the 64-part models
		const int n = std::max(2, pages());
		const float gap = 2, bw = (183 - gap * (n - 1)) / n;
		for (int pg = 0; pg < n; pg++) {
			const std::string lab = n > 2 ? fmt("%d\xE2\x80\x93%d", pg * 16 + 1, pg * 16 + 16)
			                              : fmt("P%d \xE2\x80\x93 %d", pg * 16 + 1, pg * 16 + 16) +
			                                    (pg * 16 >= nparts() ? "  (n/a)" : "");
			add(new button(552 + pg * (bw + gap), 3, bw, 11, [lab] { return lab; }, [this, pg] { set_part_page(pg); },
			               fmt("Parts %d-%d", pg * 16 + 1, pg * 16 + 16), false, [this, pg] { return part_page == pg; }));
		}
	}
	add(new part_list(552, 17, 183, 374));
	add_static([this] {
		// capitals centred on the CH / EL / MSB... boxes (y 402-413); Segoe UI caps are 0.70 em
		const float em = std::max(7.0f, std::round(9.5f * g.S * 1.18f)) / g.S;
		g.text(555, 407.5f + 0.35f * em, "Voice", col(th.TITLE), 9.5f, A_SW, true, false, true);
	});
	{
		const struct { const char *lab; int addr, lo, hi; std::function<std::string(int)> f; } vcols[] = {
			{ "CH", 0x04, 0, 31, [this](int) { return ch_text(sel); } }, { "EL", 0x00, 0, 32, fmt_int },
			{ "MSB", 0x01, 0, 127, fmt_int }, { "LSB", 0x02, 0, 127, fmt_int },
			{ "PRG", 0x03, 0, 127, [](int v) { return fmt_int(v + 1); } },
		};
		for (int i = 0; i < 5; i++) {
			const float vx = 590 + i * 29.0f;
			add(new label(vx + 12, 397, vcols[i].lab, 5.8f));
			bind b = part_bind(vcols[i].addr, vcols[i].lo, vcols[i].hi, 0, vcols[i].f, std::string("Part ") + vcols[i].lab);
			if (vcols[i].addr == 0x04)
				b.hi_fn = [this] { return max_channel(); };
			add(new value_box(vx, 402, 24, 11, b));
		}
	}
	add(new text_box(628, 428, 107, 12, [this] { return upper(voice_name(sel)); },
	                 [this](text_box *) {
		                 br.open ? (void)(br.open = false) : browser_open();
	                 },
	                 "Open the Voice List",
	                 [this] {
		                 return std::vector<int>{ x.offset(block::part, 1, sel), x.offset(block::part, 2, sel),
		                                          x.offset(block::part, 3, sel) };
	                 }));
	add(new label(640, 452, "LO", 5.8f));
	add(new value_box(648, 447, 24, 11, part_bind(0x6D, 1, 127, 0, nullptr, "Velocity limit low", 1)));
	add(new label(685, 452, "HI", 5.8f));
	add(new value_box(692, 447, 26, 11, part_bind(0x6E, 1, 127, 0, nullptr, "Velocity limit high", 127)));
	add(new label(681, 467, "VELOCITY LIMIT", 5.8f));

	// ---------- status bar
	add(new label(6, 491, "", 6.3f, &theme::DIM, A_W, false, [this] { return status_msg; }));
	add(new label(727, 491, "", 6.3f, &theme::DIM, A_E, false, [this] { return midi_status(); }));
}

} // namespace xge

namespace xge {

// ====================================================================== menus

void editor::impl::effect_select_menu(ctrl *c)
{
	std::vector<popup_item> items;
	for (block e : EFFECTS)
		if (effect_available(e))
			items.push_back({ effect_title(e), [this, e] { effect = e; state_changed = true; }, e == effect });
	open_popup(std::move(items), c->x, c->y + c->h + 1, c->w);
}

void editor::impl::effect_type_menu(ctrl *c)
{
	const effect_fields &f = eff();
	const block e = effect;
	const int type_addr = f.type;
	auto pick = [this, e, type_addr](int msb, int lsb) {
		return [this, e, type_addr, msb, lsb] {
			begin_edit();
			x.set(e, type_addr, msb);
			x.set(e, type_addr + 1, lsb);
			changed({ e, type_addr, 0 });
			end_edit();
			if (opt.live)
				request_effect_values(e);
		};
	};
	const auto &types = effect_types(fx_set(), eff_cat());
	const type_entry cur = effect_type_entry();
	std::vector<popup_item> items;
	if (types.size() > 30) {
		// grouped by parameter layout, in the order they first appear
		std::vector<int> order;
		std::map<int, std::vector<const effect_type *>> groups;
		for (const effect_type &t : types) {
			if (!groups.count(t.layout))
				order.push_back(t.layout);
			groups[t.layout].push_back(&t);
		}
		for (int lay : order) {
			const auto &lst = groups[lay];
			if (lst.size() == 1) {
				items.push_back({ lst[0]->name, pick(lst[0]->msb, lst[0]->lsb),
				                  lst[0]->msb == cur.msb && lst[0]->lsb == cur.lsb });
				continue;
			}
			std::string title = lay >= 0 ? layout_name(lay) : "Other";
			for (char &ch : title)
				if (ch == '_')
					ch = ' ';
			bool word = true;
			for (char &ch : title) {
				if (word && ch >= 'a' && ch <= 'z')
					ch = char(ch - 32);
				else if (!word && ch >= 'A' && ch <= 'Z')
					ch = char(ch + 32);
				word = ch == ' ';
			}
			popup_item group{ title, nullptr, false, {} };
			for (const effect_type *t : lst) {
				const bool on = t->msb == cur.msb && t->lsb == cur.lsb;
				group.children.push_back({ t->name, pick(t->msb, t->lsb), on });
				group.checked |= on;
			}
			items.push_back(std::move(group));
		}
	} else {
		for (const effect_type &t : types)
			items.push_back({ t.name, pick(t.msb, t.lsb), t.msb == cur.msb && t.lsb == cur.lsb });
	}
	open_popup(std::move(items), c->x, c->y + c->h + 1, c->w);
}

void editor::impl::set_model(int i)
{
	model_i = std::clamp(i, 0, MODEL_COUNT - 1);
	sel = std::min(sel, nparts() - 1);
	part_page = sel / 16;
	if (!effect_available(effect))
		effect = block::insertion;
	if (effect == block::insertion && !model().ins)
		effect = block::variation;
	// the layout depends on the model (part modes, ...): build it again
	const std::string keep_tab = tab;
	statics.clear();
	ctrls.clear();
	pressed = last_value = last_click = nullptr;
	entry.open = false;
	build();
	tab = keep_tab;
	state_changed = true;
}

void editor::impl::set_accent(const std::string &hex)
{
	opt.accent = hex;
	th.set_accent(parse(hex.c_str()));
	state_changed = true;
}

void editor::impl::open_settings_menu()
{
	std::vector<popup_item> items;
	popup_item synth{ "Synth", nullptr, false, {} };
	for (int i = 0; i < MODEL_COUNT; i++)
		synth.children.push_back({ MODELS[i].name, [this, i] { set_model(i); }, i == model_i });
	items.push_back(std::move(synth));
	popup_item acc{ "Accent colour", nullptr, false, {} };
	for (auto &a : ACCENTS) {
		const std::string hex = a[1];
		acc.children.push_back({ a[0], [this, hex] { set_accent(hex); }, hex == opt.accent });
	}
	items.push_back(std::move(acc));
	popup_item sep;
	sep.separator = true;
	items.push_back(sep);
	items.push_back({ "Send every edit live", [this] { opt.live = !opt.live; state_changed = true; }, opt.live });
	items.push_back(sep);
	items.push_back({ "Get the setup from the synth", [this] { start_receive(); } });
	items.push_back({ "Original S-MU2000 panel", [this] {
		                 if (owner && owner->on_classic)
			                 owner->on_classic();
	                 } });
	items.push_back({ "ROM folder...", [this] {
		                 if (pick_roms)
			                 pick_roms();
	                 } });
	// under the SETTINGS button
	for (auto &c : ctrls)
		if (auto *b = dynamic_cast<button *>(c.get()))
			if (b->lab() == "SETTINGS") {
				open_popup(std::move(items), b->x, b->y + b->h + 1, b->w);
				return;
			}
	open_popup(std::move(items), 400, 57);
}

// ====================================================================== drawing

void editor::impl::draw_all()
{
	const ImVec2 a0 = g.P(0, 0), a1 = g.P(BASE_W, BASE_H);
	g.dl->AddRectFilled(ImVec2(0, 0), ImVec2(std::max(a1.x, a0.x + 1) + 4000, a1.y + 4000), col(th.BG));
	for (const static_item &s : statics) {
		const float keep = g.oy;
		g.oy += s.dy * g.S;
		s.fn();
		g.oy = keep;
	}
	for (auto &c : ctrls)
		c->draw(*this);
	draw_entry();
	browser_draw();
	draw_synth_notice();
	draw_popups();
	draw_tooltip();
}

void editor::impl::draw_synth_notice()
{
	if (synth_state == editor::synth::ready)
		return;
	g.rect(0, 0, BASE_W, BASE_H, col("#000000", 0.55f));
	std::vector<std::string> lines;
	if (synth_state == editor::synth::starting) {
		lines.push_back("Starting the MU2000...");
	} else {
		lines.push_back("The MU2000 cannot start: its ROMs were not found.");
		lines.push_back("Choose the folder that holds mu2000_flash.bin and the dump folder;");
		lines.push_back("it is remembered for every S-MU2000 plug-in and the S-MU2000 app.");
		// the places looked in (the engine's message lists them indented)
		bool any = false;
		size_t at = 0;
		while (at < synth_why.size()) {
			size_t e = synth_why.find('\n', at);
			if (e == std::string::npos)
				e = synth_why.size();
			const std::string ln = synth_why.substr(at, e - at);
			at = e + 1;
			if (ln.size() > 2 && ln[0] == ' ' && ln[1] == ' ') {
				if (!any)
					lines.push_back(""), lines.push_back("Looked in:");
				any = true;
				if (lines.size() < 18)
					lines.push_back(ln);
			}
		}
	}
	float tw = 0;
	for (const std::string &l : lines)
		tw = std::max(tw, g.text_width(l, 7));
	const float lh = 11, bw = std::min(BASE_W - 20, tw + 30);
	const bool btn = synth_state == editor::synth::failed;
	const float bh = lines.size() * lh + 20 + (btn ? 24 : 0);
	const float x0 = (BASE_W - bw) / 2, y0 = (BASE_H - bh) / 2;
	g.rrect(x0, y0, x0 + bw, y0 + bh, 5, col(th.PANEL), col(th.ACCENT, 0.8f));
	float y = y0 + 10 + lh / 2;
	for (size_t i = 0; i < lines.size(); i++, y += lh)
		g.text(x0 + 15, y, g.fit(lines[i], 7, bw - 30), col(i == 0 ? th.TITLE : th.TEXT), 7, A_W, i == 0);
	if (btn) {
		const float w = 110, h = 15, bx = (BASE_W - w) / 2, by = y0 + bh - h - 10;
		rom_btn[0] = bx; rom_btn[1] = by; rom_btn[2] = bx + w; rom_btn[3] = by + h;
		g.rrect(bx, by, bx + w, by + h, 2.5f, col(th.LCD), col(th.LCD));
		g.text(bx + w / 2, by + h / 2, "CHOOSE ROM FOLDER...", col("#11160b"), 6.5f, A_CENTER, true);
	}
}

// ====================================================================== state for the song

namespace {

const char STATE_MAGIC[4] = { 'X', 'G', 'E', 'd' };
constexpr uint8_t STATE_VERSION = 1;

void put32(std::vector<uint8_t> &v, uint32_t n)
{
	for (int i = 0; i < 4; i++)
		v.push_back(uint8_t(n >> (8 * i)));
}
uint32_t get32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

} // namespace

std::vector<uint8_t> editor::impl::save_state() const
{
	std::vector<uint8_t> v(STATE_MAGIC, STATE_MAGIC + 4);
	v.push_back(STATE_VERSION);
	put32(v, uint32_t(x.data.size()));
	v.insert(v.end(), x.data.begin(), x.data.end());
	put32(v, uint32_t(base.size()));
	v.insert(v.end(), base.begin(), base.end());
	std::string o;
	auto kv = [&o](const char *k, const std::string &val) { o += std::string(k) + "=" + val + "\n"; };
	kv("model", MODELS[model_i].id);
	kv("sel", fmt_int(sel));
	kv("effect", effect_name(effect));
	kv("ctrl", fmt_int(ctrl_src));
	kv("band", fmt_int(eq_band));
	kv("tab", tab);
	kv("live", fmt_int(opt.live));
	kv("xg_on", fmt_int(opt.xg_on));
	kv("drums", fmt_int(opt.drums));
	kv("insertion", fmt_int(opt.insertion));
	kv("parts32", fmt_int(opt.parts32));
	kv("keys", fmt_int(opt.keys));
	kv("device", fmt_int(opt.device));
	kv("velocity", fmt_int(opt.velocity));
	kv("octave", fmt_int(opt.octave));
	kv("accent", opt.accent);
	kv("doc", doc_name);
	kv("path", doc_path);
	kv("browser", fmt_int(br.open));
	kv("classic", fmt_int(classic));
	kv("dirty", fmt_int(dirty));
	put32(v, uint32_t(o.size()));
	v.insert(v.end(), o.begin(), o.end());
	return v;
}

bool editor::impl::load_state(const std::vector<uint8_t> &blob)
{
	if (blob.size() < 9 || memcmp(blob.data(), STATE_MAGIC, 4) != 0 || blob[4] < 1)
		return false;
	size_t p = 5;
	auto take = [&](bytes &out) -> bool {
		if (p + 4 > blob.size())
			return false;
		const uint32_t n = get32(&blob[p]);
		p += 4;
		if (p + n > blob.size())
			return false;
		out.assign(blob.begin() + long(p), blob.begin() + long(p + n));
		p += n;
		return true;
	};
	bytes d, b, o;
	// an .XGE image, or one with parts 33-64 (and later Insertion 3 / 4) after it
	auto ok_size = [](const bytes &v) { return v.size() >= size_t(EXPECTED_SIZE) && v.size() <= size_t(FULL_SIZE); };
	if (!take(d) || !take(b) || !ok_size(d) || !ok_size(b))
		return false;
	d = widen(std::move(d));                // states saved before parts 33-64 existed
	b = widen(std::move(b));
	take(o);
	std::map<std::string, std::string> kv;
	std::string line;
	for (uint8_t ch : o) {
		if (ch == '\n') {
			const size_t eq = line.find('=');
			if (eq != std::string::npos)
				kv[line.substr(0, eq)] = line.substr(eq + 1);
			line.clear();
		} else {
			line += char(ch);
		}
	}
	auto num = [&kv](const char *k, int def) { auto it = kv.find(k); return it == kv.end() ? def : atoi(it->second.c_str()); };
	int mi = DEFAULT_MODEL;
	for (int i = 0; i < MODEL_COUNT; i++)
		if (kv["model"] == MODELS[i].id)
			mi = i;
	opt.live = num("live", 1);
	opt.xg_on = num("xg_on", 1);
	opt.drums = num("drums", 1);
	opt.insertion = num("insertion", 1);
	opt.parts32 = num("parts32", 1);
	opt.keys = num("keys", 1);
	opt.device = std::clamp(num("device", 0), 0, 15);
	opt.velocity = std::clamp(num("velocity", 100), 1, 127);
	opt.octave = std::clamp(num("octave", 3), -2, 8);
	if (kv.count("accent") && kv["accent"].size() == 7 && kv["accent"][0] == '#')
		set_accent(kv["accent"]);
	x.data = d;
	base = b;
	undo_stack.clear();
	redo_stack.clear();
	ctrl_src = std::clamp(num("ctrl", 0), 0, 5);
	eq_band = std::clamp(num("band", 1), 1, 5);
	if (kv.count("tab"))
		for (const char *t : TABS)
			if (kv["tab"] == t)
				tab = t;
	for (block e : EFFECTS)
		if (kv["effect"] == effect_name(e))
			effect = e;
	if (kv.count("doc") && !kv["doc"].empty())
		doc_name = kv["doc"];
	doc_path = kv["path"];
	dirty = num("dirty", 0);
	set_model(mi);
	select_part(num("sel", 0));
	if (num("browser", 0))
		browser_open();
	classic = num("classic", 0) != 0;
	state_changed = false;
	return true;
}

// ====================================================================== editor

editor::editor() : m(std::make_unique<impl>())
{
	m->owner = this;
	m->shared.load();
}
editor::~editor() = default;

void editor::load_fonts(ImFontAtlas *atlas) { m->fnt.load(atlas); }

void editor::frame(ImDrawList *dl, int w, int h, const sender &send)
{
	impl &a = *m;
	a.pump(send);
	if (send)
		a.poll_synth();
	if (!dl || w <= 0 || h <= 0)
		return;
	a.g.dl = dl;
	a.g.f = &a.fnt;
	a.g.S = std::min(w / BASE_W, h / BASE_H);
	a.g.ox = std::floor((w - BASE_W * a.g.S) / 2);
	a.g.oy = std::floor((h - BASE_H * a.g.S) / 2);
	a.draw_all();
}

void editor::mouse_down(int px, int py, bool shift)
{
	impl &a = *m;
	a.tip_hidden = a.hover_ctrl;
	a.mx = px;
	a.my = py;
	const float bx = (px - a.g.ox) / a.g.S, by = (py - a.g.oy) / a.g.S;
	if (a.popup_mouse_down(bx, by))
		return;
	if (a.synth_state != synth::ready) {
		if (a.synth_state == synth::failed && bx >= a.rom_btn[0] && bx <= a.rom_btn[2] && by >= a.rom_btn[1] &&
		    by <= a.rom_btn[3] && a.pick_roms)
			a.pick_roms();
		return;
	}
	if (a.entry.open) {
		const bool inside = bx >= a.entry.x && bx <= a.entry.x + a.entry.w && by >= a.entry.y && by <= a.entry.y + a.entry.h;
		if (inside) {
			a.entry.all = !a.entry.all;
			return;
		}
		a.close_entry(false);     // clicking anywhere else closes the field
	}
	if (a.browser_contains(bx, by)) {
		a.browser_click(bx, by);
		return;
	}
	ctrl *c = a.hit(bx, by);
	const double t = now_s();
	const bool dbl = c && c == a.last_click && t - a.last_click_t < 0.45 && std::abs(px - a.last_click_x) < 5 &&
	                 std::abs(py - a.last_click_y) < 5;
	a.last_click = dbl ? nullptr : c;
	a.last_click_t = t;
	a.last_click_x = px;
	a.last_click_y = py;
	if (!c)
		return;
	if (dbl) {
		c->dbl(a, bx, by);
		a.pressed = nullptr;
		return;
	}
	a.pressed = c;
	c->press(a, bx, by, py, shift);
	if (!a.popups.empty() || a.entry.open)
		a.pressed = nullptr;   // the press opened a menu or the number field: no drag
}

void editor::mouse_move(int px, int py, bool shift)
{
	impl &a = *m;
	a.mx = px;
	a.my = py;
	const float bx = (px - a.g.ox) / a.g.S, by = (py - a.g.oy) / a.g.S;
	if (a.pressed) {
		a.pressed->drag(a, bx, by, px, py, shift);
		return;
	}
	if (!a.popups.empty()) {
		a.popup_hover(bx, by);
		return;
	}
	if (a.browser_contains(bx, by)) {
		std::string k;
		int i = -1;
		a.browser_hit(bx, by, k, i);
		a.br.hover_kind = k;
		a.br.hover_i = i;
		a.hover_tip.clear();
		a.hover_ctrl = nullptr;
		return;
	}
	a.br.hover_kind.clear();
	ctrl *c = a.hit(bx, by);
	if (c != a.hover_ctrl) {
		a.hover_ctrl = c;
		a.hover_since = now_s();
		a.tip_hidden = nullptr;
	}
	a.hover_tip = a.tip_for(c);
}

void editor::mouse_up(int, int)
{
	impl &a = *m;
	if (a.pressed) {
		ctrl *c = a.pressed;
		a.pressed = nullptr;
		c->release(a);
	}
}

void editor::mouse_right(int px, int py)
{
	impl &a = *m;
	a.tip_hidden = a.hover_ctrl;
	const float bx = (px - a.g.ox) / a.g.S, by = (py - a.g.oy) / a.g.S;
	if (a.synth_state != synth::ready)
		return;
	a.popups.clear();
	a.close_entry(false);
	a.mx = px;
	a.my = py;
	if (a.browser_contains(bx, by)) {
		a.browser_right(bx, by);
		return;
	}
	if (ctrl *c = a.hit(bx, by))
		c->right(a, bx, by);
}

void editor::wheel(int px, int py, int steps, bool shift)
{
	impl &a = *m;
	a.tip_hidden = a.hover_ctrl;
	const float bx = (px - a.g.ox) / a.g.S, by = (py - a.g.oy) / a.g.S;
	if (!a.popups.empty()) {
		for (popup &p : a.popups)
			if (bx >= p.x && bx <= p.x + p.w && by >= p.y && by <= p.y + p.h) {
				p.scroll = std::clamp(p.scroll - steps * 3, 0, std::max(0, int(p.items.size()) - p.rows));
				if (&p == &a.popups[0]) {
					a.popups.resize(1);
					a.popups[0].open_child = -1;
				}
				return;
			}
		return;
	}
	if (a.browser_contains(bx, by)) {
		a.browser_wheel(bx, by, steps);
		return;
	}
	if (ctrl *c = a.hit(bx, by))
		c->wheel(a, steps, shift);
}

void editor::key(int vk, bool down, bool ctrl_held)
{
	impl &a = *m;
	if (a.entry.open) {
		if (!down)
			return;
		if (vk == 0x0D) {                                   // Enter
			a.close_entry(true);
		} else if (vk == 0x1B) {                            // Esc
			a.close_entry(false);
			a.status("");
		} else if (vk == 0x08) {                            // Backspace
			if (a.entry.all)
				a.entry.text.clear();
			else if (!a.entry.text.empty())
				a.entry.text.pop_back();
			a.entry.all = false;
		}
		return;
	}
	if (vk == 0x1B && down && !a.popups.empty()) {
		a.popups.clear();
		return;
	}
	if (a.br.open && down && a.browser_key(vk, ctrl_held))
		return;
	if (a.br.search)                       // typing a search: no piano
		return;
	if (ctrl_held) {
		if (down && vk == 'Z')
			a.undo();
		return;
	}
	if (down && (vk == 0x6B || vk == 0x6D)) {                // numpad + / -
		a.nudge_last(vk == 0x6B ? 1 : -1);
		return;
	}
	if (down && (vk == 0x72 || vk == 0x73)) {                // F3 / F4: octave
		const int o = std::clamp(a.opt.octave + (vk == 0x72 ? -1 : 1), -2, 8);
		if (o != a.opt.octave) {
			a.all_keys_off();
			a.opt.octave = o;
			a.state_changed = true;
			a.status(fmt("Keyboard octave %d: Z = %s, Q = %s, I = %s", o, note_name(a.vk_base()).c_str(),
			             note_name(std::min(127, a.vk_base() + 12)).c_str(),
			             note_name(std::min(127, a.vk_base() + 24)).c_str()));
		}
		return;
	}
	auto it = vk_notes().find(vk);
	if (it == vk_notes().end())
		return;
	if (down) {
		if (!a.opt.keys || a.vk_held.count(vk))
			return;
		const int note = a.vk_base() + it->second;
		if (note > 127)
			return;
		a.vk_held[vk] = note;
		a.note_on(note);
	} else {
		auto h = a.vk_held.find(vk);
		if (h == a.vk_held.end())
			return;
		const int note = h->second;
		a.vk_held.erase(h);
		bool still = false;
		for (auto &kv : a.vk_held)
			still |= kv.second == note;
		if (!still)
			a.note_off(note);
	}
}

void editor::chr(unsigned c)
{
	impl &a = *m;
	if (a.br.open && a.br.search && !a.entry.open) {
		if (c >= 0x20 && c != 0x7F && a.br.query.size() < 40) {
			// UTF-8, for names typed with accents
			if (c < 0x80) {
				a.br.query += char(c);
			} else if (c < 0x800) {
				a.br.query += char(0xC0 | c >> 6);
				a.br.query += char(0x80 | (c & 0x3F));
			} else {
				a.br.query += char(0xE0 | c >> 12);
				a.br.query += char(0x80 | (c >> 6 & 0x3F));
				a.br.query += char(0x80 | (c & 0x3F));
			}
			a.br.voice_scroll = 0;
		}
		return;
	}
	if (!a.entry.open)
		return;
	if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == ',') {
		if (a.entry.all)
			a.entry.text.clear();
		a.entry.all = false;
		if (a.entry.text.size() < 12)
			a.entry.text += char(c);
	}
}

void editor::set_synth(synth s, const std::string &why)
{
	m->synth_state = s;
	m->synth_why = why;
	m->pick_roms = on_pick_roms;
	m->owner = this;
}

void editor::notice(const std::string &text) { m->status(text); }

bool editor::classic() const { return m->classic; }

void editor::set_classic(bool on)
{
	if (m->classic != on) {
		m->classic = on;
		m->state_changed = true;
	}
	m->popups.clear();
	m->pressed = nullptr;
}

void editor::focus_lost()
{
	m->all_keys_off();
}

std::vector<uint8_t> editor::save_state() const { return m->save_state(); }
bool editor::load_state(const std::vector<uint8_t> &blob) { return m->load_state(blob); }

bool editor::take_changed()
{
	const bool c = m->state_changed;
	m->state_changed = false;
	return c;
}

} // namespace xge

namespace xge {

// ====================================================================== files

namespace {

const std::vector<std::pair<std::string, std::string>> &file_types()
{
	static const std::vector<std::pair<std::string, std::string>> t = {
		{ "XGedit95 setup (*.XGE)", "*.xge" },
		{ "XGedit95 part (*.XGP)", "*.xgp" },
		{ "XGedit95 drum part (*.XGD)", "*.xgd" },
		{ "XGedit95 effects (*.XGF)", "*.xgf" },
		{ "SysEx (*.syx)", "*.syx" },
		{ "MIDI file (*.mid)", "*.mid" },
	};
	return t;
}

std::string lower(std::string s)
{
	for (char &c : s)
		if (c >= 'A' && c <= 'Z')
			c = char(c + 32);
	return s;
}

std::string u8s(const std::filesystem::path &p)
{
	const std::u8string u = p.u8string();
	return std::string(u.begin(), u.end());
}

bool file_exists(const std::string &utf8)
{
	std::error_code ec;
	return std::filesystem::exists(std::filesystem::path(std::u8string(utf8.begin(), utf8.end())), ec);
}

} // namespace

std::string editor::impl::base_name(const std::string &path)
{
	const size_t s = path.find_last_of("/\\");
	return s == std::string::npos ? path : path.substr(s + 1);
}

std::string editor::impl::ext_of(const std::string &path)
{
	const std::string b = base_name(path);
	const size_t d = b.find_last_of('.');
	return d == std::string::npos ? "" : lower(b.substr(d));
}

ctrl *editor::impl::find_button(const std::string &label)
{
	for (auto &c : ctrls)
		if (auto *b = dynamic_cast<button *>(c.get()))
			if (b->lab() == label)
				return b;
	return nullptr;
}

void editor::impl::add_recent(const std::string &path)
{
	auto &r = shared.recent;
	const std::string key = lower(path);
	r.erase(std::remove_if(r.begin(), r.end(), [&key](const std::string &p) { return lower(p) == key; }), r.end());
	r.insert(r.begin(), path);
	if (r.size() > 10)
		r.resize(10);
	shared.save();
}

void editor::impl::confirm_discard(std::function<void()> then, ctrl *c)
{
	if (!dirty) {
		then();
		return;
	}
	const float px = c ? c->x : 300, py = c ? c->y + c->h + 1 : 60;
	open_popup({ { "Discard the changes to " + doc_name, then }, { "Keep editing", nullptr } }, px, py, 120);
	status("This setup has changes that are not saved");
}

void editor::impl::open_menu(ctrl *c)
{
	std::vector<popup_item> items;
	items.push_back({ "Open...", [this, c] { confirm_discard([this] { cmd_open(); }, c); } });
	items.push_back({ "New (XG defaults)", [this, c] { confirm_discard([this] { cmd_new(); }, c); } });
	popup_item sep;
	sep.separator = true;
	items.push_back(sep);
	if (shared.recent.empty())
		items.push_back({ "(no recent files)", nullptr });
	for (size_t i = 0; i < shared.recent.size(); i++) {
		const std::string p = shared.recent[i];
		const std::string dir = p.substr(0, p.find_last_of("/\\") == std::string::npos ? 0 : p.find_last_of("/\\"));
		std::string label = fmt("%d  ", int(i + 1)) + base_name(p) + "   \xE2\x80\x94 " + base_name(dir);
		if (!file_exists(p))
			label += "  (missing)";
		const bool partial = ext_of(p) == ".xgp" || ext_of(p) == ".xgd" || ext_of(p) == ".xgf";
		items.push_back({ label, [this, p, c, partial] {
			                 if (!file_exists(p)) {
				                 shared.recent.erase(std::remove(shared.recent.begin(), shared.recent.end(), p), shared.recent.end());
				                 shared.save();
				                 status(base_name(p) + " no longer exists - removed from the recent files");
				                 return;
			                 }
			                 if (partial)
				                 open_file(p);
			                 else
				                 confirm_discard([this, p] { open_file(p); }, c);
		                 } });
	}
	if (!shared.recent.empty())
		items.push_back({ "Clear recent files", [this] { shared.recent.clear(); shared.save(); } });
	open_popup(std::move(items), c ? c->x : 221, c ? c->y + c->h + 1 : 57, 150);
}

void editor::impl::cmd_new()
{
	song_stop();
	song_path.clear();
	begin_edit();
	x.data = default_image();
	end_edit();
	base = x.data;
	doc_name = "Untitled";
	doc_path.clear();
	doc_source.clear();
	dirty = false;
	state_changed = true;
	status("New setup (XG defaults) - SEND ALL to put it in the synth");
}

void editor::impl::cmd_open()
{
	if (!owner || !owner->on_file_dialog)
		return;
	std::vector<std::pair<std::string, std::string>> f = {
		{ "All XG files", "*.xge;*.xgp;*.xgd;*.xgf;*.mid;*.midi;*.syx" } };
	for (auto &t : file_types())
		f.push_back(t);
	f.push_back({ "All files", "*.*" });
	const editor::file_choice ch = owner->on_file_dialog(false, "Open", f, "");
	if (!ch.path.empty())
		open_file(ch.path);
}

void editor::impl::open_file(const std::string &path)
{
	bytes raw;
	if (!load_file(path, raw)) {
		status("Cannot open " + path);
		return;
	}
	const std::string ext = ext_of(path);
	const std::string name = base_name(path);
	// part / drum part / effects: into the open setup
	if (ext == ".xgp" || ext == ".xgd" || ext == ".xgf") {
		begin_edit();
		std::string msg;
		bool ok = true;
		if (ext == ".xgp") {
			ok = load_xgp(x, sel, raw);
			msg = fmt("Loaded %s into part %d", name.c_str(), sel + 1);
		} else if (ext == ".xgd") {
			const int s = load_xgd(x, sel, raw);
			ok = s >= 0;
			msg = fmt("Loaded %s into part %d (drum setup %d)", name.c_str(), sel + 1, s + 1);
		} else {
			ok = load_xgf(x, raw);
			msg = "Loaded the effects from " + name;
		}
		end_edit();
		if (!ok) {
			status(name + " is not an XGedit95 " + (ext == ".xgp" ? "part" : ext == ".xgd" ? "drum" : "effects") + " file");
			return;
		}
		dirty = true;
		state_changed = true;
		if (opt.live) {
			if (ext == ".xgf") {
				send_options o = send_opts();
				o.xg_on = false;
				o.all_parts = false;
				o.drums = false;
				queue_job(x.bulk_messages(o));
			} else {
				send_part(sel);
			}
		}
		add_recent(path);
		status(msg);
		return;
	}
	image nx;
	std::string warn;
	if (ext == ".xge") {
		if (raw.size() < size_t(PART_EXT_OFS + PART_COUNT * PART_EXT_SIZE)) {
			status(name + " is too short to be an XGedit95 .XGE file");
			return;
		}
		if (raw.size() != size_t(EXPECTED_SIZE))
			warn = fmt("unexpected file size %d bytes; known blocks decoded", int(raw.size()));
		nx.data = raw.size() == size_t(EXPECTED_SIZE) ? widen(raw) : raw;
	} else {
		// .syx / .mid: what an XG module would make of their SysEx, from XG defaults
		const bool smf = raw.size() >= 4 && raw[0] == 'M' && raw[1] == 'T' && raw[2] == 'h' && raw[3] == 'd';
		const messages ms = smf ? sysex_from_smf(raw) : split_sysex(raw);
		int used = 0, skipped = 0;
		for (const message &mm : ms)
			apply_xg_sysex(nx, mm) ? used++ : skipped++;
		if (!used) {
			status(smf ? name + " has no XG settings" : name + ": no XG SysEx found");
			return;
		}
		if (skipped)
			warn = fmt("%d SysEx message(s) had nothing the editor can hold", skipped);
		if (smf && smf_has_notes(raw))
			warn += std::string(warn.empty() ? "" : "; ") + "\xE2\x96\xB6 above the synth name plays the song";
	}
	song_stop();
	{
		const bool smf = raw.size() >= 4 && raw[0] == 'M' && raw[1] == 'T' && raw[2] == 'h' && raw[3] == 'd';
		song_path = smf && smf_has_notes(raw) ? path : std::string();
	}
	begin_edit();
	x.data = nx.data;
	end_edit();
	undo_stack.clear();
	redo_stack.clear();
	base = x.data;
	dirty = false;
	state_changed = true;
	const size_t dot = name.find_last_of('.');
	if (ext == ".xge") {
		doc_name = name;
		doc_path = path;
		doc_source.clear();
	} else {
		doc_name = dot == std::string::npos ? name : name.substr(0, dot);
		doc_path.clear();
		doc_source = path;
	}
	add_recent(path);
	if (br.open)
		browser_sync();
	status((ext == ".xge" ? "Opened " + name : "Imported " + name + " - SAVE AS to keep it as an .XGE") +
	       (warn.empty() ? "" : " (" + warn + ")"));
	// straight into the synth: a .syx as it is (all of its SysEx, also what the editor does
	// not show), anything else as the editor's setup
	if (opt.live) {
		if (ext == ".syx") {
			const messages ms = split_sysex(raw);
			queue_job(ms);
			status(fmt("Sending %s (%d SysEx messages)", name.c_str(), int(ms.size())));
		} else {
			send_all();
		}
	}
}

bool editor::impl::cmd_save()
{
	if (doc_path.empty())
		return cmd_save_as();
	if (!save_file(doc_path, x.data)) {
		status("Save failed: " + doc_path);
		return false;
	}
	dirty = false;
	base = x.data;
	state_changed = true;
	status("Saved " + base_name(doc_path) + (nparts() > 32 ? " (parts 33-64 are not in .XGE files: export .SYX / .MID to keep them)" : ""));
	return true;
}

bool editor::impl::cmd_save_as()
{
	if (!owner || !owner->on_file_dialog)
		return false;
	std::string initial = doc_path.empty() ? doc_source : doc_path;
	initial = base_name(initial);
	if (initial.find('.') != std::string::npos)
		initial = initial.substr(0, initial.find_last_of('.'));
	const editor::file_choice ch = owner->on_file_dialog(true, "Save As", file_types(), initial);
	if (ch.path.empty())
		return false;
	std::string path = ch.path;
	std::string ext = ext_of(path);
	static const std::set<std::string> known = { ".xge", ".xgp", ".xgd", ".xgf", ".mid", ".midi", ".syx" };
	if (!known.count(ext)) {
		const std::string chosen = file_types()[size_t(std::clamp(ch.filter, 0, int(file_types().size()) - 1))].second.substr(1);
		path += upper(chosen);
		ext = chosen;
	}
	if (ext != ".xge")
		return save_other(path, ext);
	doc_path = path;
	doc_name = base_name(path);
	doc_source.clear();
	const bool ok = cmd_save();
	if (ok)
		add_recent(path);
	return ok;
}

bool editor::impl::save_other(const std::string &path, const std::string &ext)
{
	const std::string name = base_name(path);
	bytes out;
	std::string msg;
	if (ext == ".xgp") {
		out = make_xgp(x, sel);
		msg = fmt("Saved part %d to %s", sel + 1, name.c_str());
	} else if (ext == ".xgd") {
		out = make_xgd(x, sel);
		if (out.empty()) {
			status("The selected part is not a drum part (its MODE must be DRS1-4)");
			return false;
		}
		msg = fmt("Saved part %d and its drum setup to %s", sel + 1, name.c_str());
	} else if (ext == ".xgf") {
		out = make_xgf(x);
		msg = "Saved the effects to " + name;
	} else {
		const messages ms = x.bulk_messages(send_opts());
		if (ext == ".syx") {
			out = join(ms);
			msg = fmt("Saved %d SysEx messages to %s", int(ms.size()), name.c_str());
		} else {
			const size_t dot = name.find_last_of('.');
			out = smf_with_sysex(ms, dot == std::string::npos ? name : name.substr(0, dot));
			msg = "Saved the setup to " + name;
		}
	}
	if (!save_file(path, out)) {
		status("Could not save " + path);
		return false;
	}
	add_recent(path);
	status(msg);
	return true;
}

void editor::impl::cmd_export()
{
	if (!owner || !owner->on_file_dialog)
		return;
	std::string initial = base_name(doc_path.empty() ? (doc_source.empty() ? "setup" : doc_source) : doc_path);
	if (initial.find('.') != std::string::npos)
		initial = initial.substr(0, initial.find_last_of('.'));
	const editor::file_choice ch =
	    owner->on_file_dialog(true, "Export", { { "SysEx (*.syx)", "*.syx" }, { "MIDI file (*.mid)", "*.mid" } }, initial);
	if (ch.path.empty())
		return;
	std::string path = ch.path, ext = ext_of(path);
	if (ext != ".syx" && ext != ".mid" && ext != ".midi") {
		ext = ch.filter == 1 ? ".mid" : ".syx";
		path += ext;
	}
	save_other(path, ext);
}

void editor::impl::batch_menu(ctrl *c)
{
	open_popup({ { "Convert a folder of .XGE files to .syx...", [this] { batch(".syx"); } },
	             { "Convert a folder of .XGE files to .mid...", [this] { batch(".mid"); } } },
	           c ? c->x : 400, c ? c->y + c->h + 1 : 57, 0);
}

void editor::impl::batch(const std::string &ext)
{
	if (!owner || !owner->on_folder_dialog)
		return;
	const std::string folder = owner->on_folder_dialog("Choose a folder of .XGE files (sub-folders are included)");
	if (folder.empty())
		return;
	namespace fs = std::filesystem;
	int done = 0, failed = 0;
	std::error_code ec;
	for (fs::recursive_directory_iterator it(fs::path(std::u8string(folder.begin(), folder.end())), fs::directory_options::skip_permission_denied, ec), end;
	     it != end; it.increment(ec)) {
		if (ec)
			break;
		if (!it->is_regular_file(ec) || lower(u8s(it->path().extension())) != ".xge")
			continue;
		const std::string src = u8s(it->path());
		bytes raw;
		if (!load_file(src, raw) || raw.size() < size_t(PART_EXT_OFS + PART_COUNT * PART_EXT_SIZE)) {
			failed++;
			continue;
		}
		image f(raw.size() == size_t(EXPECTED_SIZE) ? widen(raw) : raw);
		send_options o = send_opts();
		o.part_count = std::min(o.part_count, PART_COUNT);   // a file has 32 parts
		const messages ms = f.bulk_messages(o);
		fs::path dst = it->path();
		dst.replace_extension(ext);
		const bytes out = ext == ".syx" ? join(ms) : smf_with_sysex(ms, u8s(it->path().stem()));
		save_file(u8s(dst), out) ? done++ : failed++;
	}
	status(fmt("Batch: %d file(s) converted to %s", done, ext.c_str()) + (failed ? fmt(", %d failed", failed) : ""));
}

// ====================================================================== Voice List

namespace {

const char *const GM_FAMILIES[16] = { "Piano", "Chromatic Perc.", "Organ", "Guitar", "Bass", "Strings", "Ensemble",
                                      "Brass", "Reed", "Pipe", "Synth Lead", "Synth Pad", "Synth Effects", "Ethnic",
                                      "Percussive", "Sound Effects" };
const char *const ADD_MARK = "#d65cc8";
const std::pair<const char *, const char *> ORIGIN_COLOURS[] = {
	{ "MU80", "#62d26f" }, { "MU90", "#4fc9e8" }, { "MU100", "#d65cc8" }, { "MU128", "#f0a14a" }, { "MU1000/2000", "#e8d84f" } };
const char *const FAV_LABEL = "\xE2\x98\x85 Favorites";
constexpr float TYPE_BOX[4] = { 6, 22, 108, 98 }, INFO_BOX[4] = { 6, 103, 108, 254 }, CAT_BOX[4] = { 113, 22, 272, 254 },
                VOICE_BOX[4] = { 277, 22, 434, 254 }, FAVONLY_BOX[4] = { 168, 5.5f, 230, 18 };
constexpr float RH = 9.6f;

int visible(const float *box) { return int((box[3] - box[1] - 4) / RH); }

std::string norm(const std::string &t)
{
	std::string o;
	for (unsigned char c : t)
		if (std::isalnum(c))
			o += char(std::tolower(c));
		else if (c >= 0x80)
			o += char(c);
	return o;
}

std::string family(const editor::impl::ventry &e)
{
	if (e.msb == 0)
		return GM_FAMILIES[std::clamp((e.prg - 1) / 8, 0, 15)];
	switch (e.msb) {
	case 64: return "sfx";
	case 126: return "sfx kit";
	case 127: return "drum kit";
	case 48: return "exclusive";
	default: return "";
	}
}

} // namespace

bool editor::impl::is_favorite(int msb, int lsb, int prg1) const
{
	const std::array<int, 3> k{ msb, msb == 127 ? 0 : lsb, prg1 };
	return std::find(shared.favorites.begin(), shared.favorites.end(), k) != shared.favorites.end();
}

void editor::impl::toggle_favorite(int msb, int lsb, int prg1, const std::string &name)
{
	const std::array<int, 3> k{ msb, msb == 127 ? 0 : lsb, prg1 };
	auto &f = shared.favorites;
	auto it = std::find(f.begin(), f.end(), k);
	if (it != f.end()) {
		f.erase(it);
		status("Removed " + (name.empty() ? std::string("voice") : name) + " from favorites");
	} else {
		f.push_back(k);
		status("\xE2\x98\x85 Added " + (name.empty() ? std::string("voice") : name) + " to favorites");
	}
	shared.save();
	if (br.open) {
		const int t = br.type_i, c = br.cat_i;
		browser_load();
		br.type_i = std::min(t, int(br.types.size()) - 1);
		if (br.type_i == 0)
			br.cat_i = std::min(c, int(br.types[0].cats.size()) - 1);
	}
}

void editor::impl::browser_load()
{
	const std::string set = voice_set();
	const auto &banks = voice_banks(set);
	br.info = false;
	for (const bank &b : banks)
		for (const voice &v : b.voices)
			if (v.origin && *v.origin)
				br.info = true;
	std::set<std::array<int, 3>> base_set;
	if (!br.info)
		for (const bank &b : voice_banks("MU50"))
			for (const voice &v : b.voices)
				base_set.insert({ b.msb, b.lsb, v.prg });
	br.mark_additions = set != "MU50";
	auto marker = [&](int msb, int lsb, const voice &v, rgb &col, bool &has) {
		has = false;
		if (br.info) {
			for (auto &oc : ORIGIN_COLOURS)
				if (v.origin && std::string(v.origin) == oc.first) {
					col = parse(oc.second);
					has = true;
				}
		} else if (!base_set.count({ msb, lsb, v.prg })) {
			col = parse(ADD_MARK);
			has = true;
		}
	};
	static const std::pair<const char *, std::vector<int>> TYPES[] = {
		{ "Melody", { 0 } }, { "SFX", { 64 } }, { "Exclusive", { 48 } }, { "SFX Kit", { 126 } }, { "Drum Kit", { 127 } } };
	br.types.clear();
	for (auto &[label0, msbs] : TYPES) {
		std::string label = label0;
		if (label == "Exclusive") {
			std::string id = model().id;
			label = (id == "GENERIC_XG_16" ? std::string("XG") : id) + " Exclusive";
		}
		std::vector<ventry> entries;
		for (const bank &b : banks) {
			if (std::find(msbs.begin(), msbs.end(), b.msb) == msbs.end())
				continue;
			std::string t = b.title;
			const size_t dash = t.find(" - ");
			const std::string short_name = dash == std::string::npos ? t : t.substr(dash + 3);
			for (const voice &v : b.voices) {
				ventry e{ v.prg, b.lsb, b.msb, v.name, {}, false, short_name, v.elements };
				marker(b.msb, b.lsb, v, e.mark, e.has_mark);
				entries.push_back(e);
			}
		}
		if (entries.empty())
			continue;
		std::sort(entries.begin(), entries.end(), [](const ventry &a, const ventry &b) {
			return std::tie(a.prg, a.lsb, a.msb, a.name) < std::tie(b.prg, b.lsb, b.msb, b.name);
		});
		vtype vt;
		vt.label = label;
		vt.msbs = msbs;
		if (msbs[0] == 0) {
			vt.cats.assign(GM_FAMILIES, GM_FAMILIES + 16);
			for (const ventry &e : entries)
				vt.by_cat[std::clamp((e.prg - 1) / 8, 0, 15)].push_back(e);
		} else {
			std::vector<std::string> names;
			for (const ventry &e : entries)
				if (std::find(names.begin(), names.end(), e.bank) == names.end())
					names.push_back(e.bank);
			if (names.size() > 1) {
				vt.cats = names;
				for (const ventry &e : entries)
					vt.by_cat[int(std::find(names.begin(), names.end(), e.bank) - names.begin())].push_back(e);
			} else {
				vt.cats = { "All" };
				vt.by_cat[0] = entries;
			}
		}
		br.types.push_back(std::move(vt));
	}
	// favorites that exist on this model, grouped by voice type
	std::vector<std::pair<std::string, ventry>> favs;
	for (const auto &f : shared.favorites)
		for (const vtype &t : br.types) {
			bool found = false;
			for (auto &[ci, lst] : t.by_cat) {
				for (const ventry &e : lst)
					if (e.msb == f[0] && (e.msb == 127 ? 0 : e.lsb) == f[1] && e.prg == f[2]) {
						favs.push_back({ t.label, e });
						found = true;
						break;
					}
				if (found)
					break;
			}
			if (found)
				break;
		}
	vtype fv;
	fv.label = FAV_LABEL;
	fv.cats = { "All" };
	for (const vtype &t : br.types)
		for (auto &fe : favs)
			if (fe.first == t.label) {
				fv.cats.push_back(t.label);
				break;
			}
	if (!favs.empty())
		for (auto &fe : favs)
			fv.by_cat[0].push_back(fe.second);
	for (size_t i = 1; i < fv.cats.size(); i++)
		for (auto &fe : favs)
			if (fe.first == fv.cats[i])
				fv.by_cat[int(i)].push_back(fe.second);
	br.types.insert(br.types.begin(), std::move(fv));
	br.res_key.clear();
}

void editor::impl::browser_open()
{
	br.open = true;
	br.search = false;
	popups.clear();
	browser_sync();
	state_changed = true;
}

void editor::impl::browser_sync()
{
	browser_load();
	const int msb = pget(1, sel), lsb = pget(2, sel), prg = pget(3, sel);
	for (size_t ti = 0; ti < br.types.size(); ti++) {
		const vtype &t = br.types[ti];
		if (std::find(t.msbs.begin(), t.msbs.end(), msb) == t.msbs.end())
			continue;
		br.type_i = int(ti);
		for (auto &[ci, lst] : t.by_cat)
			for (size_t i = 0; i < lst.size(); i++)
				if (lst[i].prg == prg + 1 && (lst[i].lsb == lsb || msb == 127)) {
					br.cat_i = ci;
					br.voice_scroll = std::max(0, int(i) - visible(VOICE_BOX) / 2);
					br.cat_scroll = std::max(0, ci - visible(CAT_BOX) + 1);
					return;
				}
		if (msb == 0)
			br.cat_i = prg / 8;
		break;
	}
	br.voice_scroll = 0;
}

const std::vector<editor::impl::ventry> &editor::impl::browser_results()
{
	const std::string key = br.query + "|" + model().id;
	if (br.res_key == key)
		return br.res;
	std::vector<std::string> words;
	{
		std::string w;
		for (char c : br.query + " ") {
			if (c == ' ') {
				if (!norm(w).empty())
					words.push_back(norm(w));
				w.clear();
			} else {
				w += c;
			}
		}
	}
	br.res.clear();
	for (const vtype &t : br.types) {
		if (t.msbs.empty())
			continue;   // favorites repeat voices listed elsewhere
		for (auto &[ci, lst] : t.by_cat)
			for (const ventry &e : lst) {
				const std::string gm = e.msb == 0 ? gm_name(e.prg - 1) : "";
				const std::string hay = norm(e.name) + " " + norm(e.bank) + " " + norm(family(e)) + " " + norm(gm);
				bool all = true;
				for (const std::string &w : words)
					all &= hay.find(w) != std::string::npos;
				if (all)
					br.res.push_back(e);
			}
	}
	br.res_key = key;
	return br.res;
}

std::vector<editor::impl::ventry> editor::impl::browser_entries()
{
	if (br.types.empty())
		return {};
	std::vector<ventry> ent;
	if (!br.query.empty()) {
		ent = browser_results();
	} else {
		auto it = br.types[size_t(br.type_i)].by_cat.find(br.cat_i);
		if (it != br.types[size_t(br.type_i)].by_cat.end())
			ent = it->second;
	}
	if (shared.fav_only)
		ent.erase(std::remove_if(ent.begin(), ent.end(), [this](const ventry &e) { return !is_favorite(e.msb, e.lsb, e.prg); }),
		          ent.end());
	return ent;
}

void editor::impl::browser_draw()
{
	if (!br.open)
		return;
	if (!br.query.empty())
		browser_results();
	const float X = BX, Y = BY;
	auto R = [&](float x0, float y0, float x1, float y1, float r, ImU32 fill, ImU32 out = 0) {
		g.rrect(X + x0, Y + y0, X + x1, Y + y1, r, fill, out);
	};
	auto T = [&](float x, float y, const std::string &t, ImU32 c, float size = 6.6f, anchor an = A_W, bool bold = false,
	             bool mono = false) { g.text(X + x, Y + y, t, c, size, an, bold, mono); };
	// a shadow, then the window
	g.rrect(X + 1.5f, Y + 2.5f, X + BW + 1.5f, Y + BH + 2.5f, 6, col("#000000", 0.45f));
	R(0, 0, BW, BH, 5, col(th.PANEL), col(th.ACCENT, 0.6f));
	T(8, 12, "Voice List", col(th.TITLE), 9.5f, A_W, true);
	T(78, 12.5f, model().name, col(th.DIM), 6.2f);
	const float sx0 = VOICE_BOX[0], sx1 = VOICE_BOX[2];
	T(sx0 - 3, 12.5f, "SEARCH", col(!br.query.empty() || br.search ? th.LCD : th.DIM), 5.8f, A_E, true);
	{
		const bool on = shared.fav_only, hov = br.hover_kind == "favonly";
		R(FAVONLY_BOX[0], FAVONLY_BOX[1], FAVONLY_BOX[2], FAVONLY_BOX[3], 2.5f,
		  col(on ? th.LCD : (hov ? th.SEL : parse("#252a31"))), col(on || hov ? th.LCD : parse("#2f353d")));
		T((FAVONLY_BOX[0] + FAVONLY_BOX[2]) / 2, (FAVONLY_BOX[1] + FAVONLY_BOX[3]) / 2, "\xE2\x98\x85 FAVS ONLY",
		  on ? col("#0d100b") : col(th.TEXT), 5.8f, A_CENTER, true);
	}
	// the search field
	R(sx0, 5.5f, sx1, 18, 1.5f, col(th.LCD_BG), col(br.search ? th.LCD : th.LCD_EDGE));
	{
		const std::string q = br.query;
		T(sx0 + 3, 11.75f, g.fit(q, 7, sx1 - sx0 - 8, false, true), col(th.LCD), 7, A_W, false, true);
		if (br.search && std::fmod(now_s(), 1.0) < 0.6) {
			const float cx = sx0 + 3 + std::min(g.text_width(q, 7, false, true), sx1 - sx0 - 8) + 0.6f;
			g.rect(X + cx, Y + 7.5f, X + cx + 0.5f, Y + 16, col(th.LCD));
		}
		if (q.empty() && !br.search)
			T(sx0 + 3, 11.75f, "Ctrl+F to search", col(th.LCD_FAINT), 6.2f);
	}
	const int msb = pget(1, sel), lsb = pget(2, sel), prg = pget(3, sel);
	const bool searching = !br.query.empty();
	struct row { std::string text; std::optional<rgb> color; std::optional<rgb> mark; bool current; std::string right; };
	auto list_box = [&](const float *box, const std::vector<row> &rows, int selected, int scroll, const std::string &hk) {
		const float x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3];
		R(x0, y0, x1, y1, 3, col(th.LCD_BG), col(th.LCD_EDGE));
		const int n = visible(box);
		for (int k = 0; k < n; k++) {
			const int i = k + scroll;
			if (i >= int(rows.size()))
				break;
			const row &r = rows[size_t(i)];
			const float ry0 = y0 + 2 + k * RH, ry1 = ry0 + RH - 0.6f, ym = (ry0 + ry1) / 2;
			ImU32 tc;
			if (i == selected) {
				R(x0 + 2, ry0, x1 - 7, ry1, 1.5f, col(th.LCD));
				tc = col("#0d100b");
			} else if (br.hover_kind == hk && br.hover_i == i) {
				R(x0 + 2, ry0, x1 - 7, ry1, 1.5f, col(th.SEL));
				tc = col(th.TEXT);
			} else {
				tc = col(r.color ? *r.color : th.LCD);
			}
			if (r.current && i != selected) {
				R(x0 + 2, ry0, x1 - 7, ry1, 1.5f, 0, col(th.ACCENT));
				tc = col(th.ACCENT);
			}
			if (r.mark)
				g.rect(X + x0 + 4, Y + ry0 + 2.2f, X + x0 + 8.4f, Y + ry1 - 2, col(*r.mark));
			float rx = x1 - 9;
			if (!r.right.empty()) {
				const bool star = r.right.size() >= 3 && r.right.compare(r.right.size() - 3, 3, "\xE2\x98\x85") == 0;
				std::string code = star ? r.right.substr(0, r.right.size() - 3) : r.right;
				while (!code.empty() && code.back() == ' ')
					code.pop_back();
				if (star) {
					T(rx, ym, "\xE2\x98\x85", i == selected ? col("#0d100b") : col(th.ACCENT), 6.4f, A_E);
					rx -= 9;
				}
				if (!code.empty()) {
					T(rx, ym, code, i == selected ? col("#0d100b") : col(th.LCD_DIM), 5.6f, A_E, false, true);
					rx -= g.text_width(code, 5.6f, false, true) + 3;
				}
			}
			T(x0 + 11, ym, g.fit(r.text, 6.6f, rx - x0 - 12), tc);
		}
		if (rows.empty() && searching && hk == "voice" && !shared.fav_only)
			T((x0 + x1) / 2, y0 + 14, "no matches", col(th.LCD_DIM), 6.4f, A_CENTER);
		if (int(rows.size()) > n) {
			const float tr0 = y0 + 3, tr1 = y1 - 3;
			const float h = std::max(8.0f, (tr1 - tr0) * n / float(rows.size()));
			const float top = tr0 + (tr1 - tr0 - h) * scroll / float(std::max(1, int(rows.size()) - n));
			R(x1 - 5, tr0, x1 - 2.5f, tr1, 1.2f, col(mix(th.LCD_BG, th.LCD, 0.12f)));
			R(x1 - 5, top, x1 - 2.5f, top + h, 1.2f, col(th.LCD_DIM));
		}
	};
	// voice types
	std::vector<row> rows;
	for (const vtype &t : br.types)
		rows.push_back({ t.label, searching ? std::optional<rgb>(th.LCD_FAINT) : std::nullopt, std::nullopt,
		                 std::find(t.msbs.begin(), t.msbs.end(), msb) != t.msbs.end(), "" });
	list_box(TYPE_BOX, rows, searching ? -1 : br.type_i, 0, "type");
	// categories
	rows.clear();
	int cur_cat = -1;
	if (!br.types.empty()) {
		const vtype &t = br.types[size_t(br.type_i)];
		if (std::find(t.msbs.begin(), t.msbs.end(), msb) != t.msbs.end())
			for (auto &[ci, lst] : t.by_cat)
				for (const ventry &e : lst)
					if (e.prg == prg + 1 && (e.lsb == lsb || msb == 127))
						cur_cat = ci;
		for (size_t i = 0; i < t.cats.size(); i++)
			rows.push_back({ t.cats[i], (t.by_cat.count(int(i)) && !searching) ? std::nullopt : std::optional<rgb>(th.LCD_FAINT),
			                 std::nullopt, int(i) == cur_cat && !searching, "" });
	}
	list_box(CAT_BOX, rows, searching ? -1 : br.cat_i, br.cat_scroll, "cat");
	const std::vector<ventry> ent = browser_entries();
	if (searching) {
		const int n = int(ent.size());
		R(CAT_BOX[0] + 10, CAT_BOX[3] - 26, CAT_BOX[2] - 10, CAT_BOX[3] - 8, 3, col(th.PANEL), col(th.LCD_EDGE));
		T((CAT_BOX[0] + CAT_BOX[2]) / 2, CAT_BOX[3] - 17,
		  fmt("%d match%s for \xE2\x80\x9C", n, n != 1 ? "es" : "") + br.query + "\xE2\x80\x9D", col(th.LCD), 6.2f, A_CENTER);
	}
	// voices
	rows.clear();
	for (const ventry &e : ent)
		rows.push_back({ (e.el >= 2 ? "\xE2\x96\xAA " : "") + e.name, std::nullopt,
		                 (br.mark_additions || br.info) && e.has_mark ? std::optional<rgb>(e.mark) : std::nullopt,
		                 e.msb == msb && e.prg == prg + 1 && (e.lsb == lsb || msb == 127),
		                 (searching ? fmt("%d/%d/%d", e.msb, e.lsb, e.prg) : std::string()) +
		                     (is_favorite(e.msb, e.lsb, e.prg) ? " \xE2\x98\x85" : "") });
	list_box(VOICE_BOX, rows, -1, br.voice_scroll, "voice");
	const float vx = (VOICE_BOX[0] + VOICE_BOX[2]) / 2, vy = VOICE_BOX[1];
	if (ent.empty() && shared.fav_only && (searching || !br.types[size_t(br.type_i)].msbs.empty())) {
		T(vx, vy + 16, "No favorites here.", col(th.LCD_DIM), 6.2f, A_CENTER);
		T(vx, vy + 25, "\xE2\x98\x85 FAVS ONLY is on.", col(th.LCD_DIM), 6.2f, A_CENTER);
	} else if (ent.empty() && !searching && !br.types.empty() && br.types[size_t(br.type_i)].msbs.empty()) {
		const char *lines[] = { "No favorites yet.", "", "Right-click a voice (or", "Ctrl+D for the part's", "voice) to add it here." };
		for (int k = 0; k < 5; k++)
			T(vx, vy + 16 + k * 9, lines[k], col(th.LCD_DIM), 6.2f, A_CENTER);
	}
	// part info
	{
		const float x0 = INFO_BOX[0], y0 = INFO_BOX[1], x1 = INFO_BOX[2], y1 = INFO_BOX[3];
		R(x0, y0, x1, y1, 3, col(th.LCD_BG), col(th.LCD_EDGE));
		T(x0 + 6, y0 + 9, fmt("PART %d", sel + 1), col(th.TEXT), 7.2f, A_W, true);
		T(x1 - 6, y0 + 9, "CH " + ch_text(sel), col(th.DIM), 6.4f, A_E);
		T(x0 + 6, y0 + 22, g.fit(upper(voice_name(sel)), 7.6f, x1 - x0 - 10, false, true),
		  col(part_tweaked(sel) ? th.ACCENT : th.LCD), 7.6f, A_W, false, true);
		const std::pair<const char *, int> kv[3] = { { "MSB", msb }, { "LSB", lsb }, { "PRG", prg + 1 } };
		for (int i = 0; i < 3; i++) {
			T(x0 + 6, y0 + 36 + i * 10, kv[i].first, col(th.DIM), 6.2f);
			T(x1 - 6, y0 + 36 + i * 10, fmt_int(kv[i].second), col(th.LCD), 6.6f, A_E, false, true);
		}
		float y = y0 + 74;
		for (const char *line : { "Click a voice to assign", "it to the selected part.", "Right-click  \xE2\x98\x85 favorite",
		                          "Your keys play notes here.", "Ctrl+F or click the search", "field to type a search.",
		                          "\xE2\x86\x91 / \xE2\x86\x93  step through voices", "Enter  pick first match",
		                          "Esc  clear / hide" }) {
			T(x0 + 6, y, line, col(th.DIM), 5.9f);
			y += 8.5f;
		}
	}
	// legend + hide
	const float ly = 266;
	struct leg { std::string glyph, label; std::optional<rgb> c; };
	std::vector<leg> items;
	if (br.info) {
		items.push_back({ "\xE2\x96\xAA", "2 ELEMENTS", std::nullopt });
		items.push_back({ "", "XG", th.LCD_DIM });
		std::set<std::string> used;
		for (const bank &b : voice_banks(voice_set()))
			for (const voice &v : b.voices)
				if (v.origin)
					used.insert(v.origin);
		for (auto &oc : ORIGIN_COLOURS)
			if (used.count(oc.first)) {
				std::string l = oc.first;
				if (l == "MU1000/2000")
					l = "MU1000/2K";
				items.push_back({ "", l, parse(oc.second) });
			}
	} else {
		items.push_back({ "", "XG STANDARD", th.LCD_DIM });
		if (br.mark_additions)
			items.push_back({ "", std::string(model().id) + " ADDITION", parse(ADD_MARK) });
	}
	float lx = 10;
	for (const leg &l : items) {
		if (l.c)
			g.rect(X + lx, Y + ly - 2.5f, X + lx + 5, Y + ly + 2.5f, col(*l.c));
		else
			T(lx + 2.5f, ly, l.glyph, col(th.LCD), 6.4f, A_CENTER);
		T(lx + 8, ly, l.label, col(th.DIM), 5.6f);
		lx += 15 + float(l.label.size()) * 4.1f;
	}
	g.rect(X + BW - 74, Y + ly - 3, X + BW - 69, Y + ly + 2, 0, col(th.ACCENT));
	T(BW - 66, ly, "CURRENT VOICE", col(th.DIM), 5.6f);
	const bool hh = br.hover_kind == "hide";
	R(BW / 2 - 22, 274, BW / 2 + 22, 286, 2.5f, col(hh ? th.SEL : parse("#252a31")), col(hh ? th.LCD : parse("#2f353d")));
	T(BW / 2, 280, "HIDE", col(th.TEXT), 6.4f, A_CENTER, true);
}

bool editor::impl::browser_hit(float bx, float by, std::string &kind, int &i)
{
	const float x = bx - BX, y = by - BY;
	auto row_at = [&](const float *box, int scroll, int count) {
		if (!(box[0] <= x && x <= box[2] - 6 && box[1] + 2 <= y && y <= box[3] - 2))
			return -1;
		const int r = int((y - box[1] - 2) / RH) + scroll;
		return r >= 0 && r < count ? r : -1;
	};
	kind.clear();
	i = -1;
	if ((i = row_at(TYPE_BOX, 0, int(br.types.size()))) >= 0) {
		kind = "type";
		return true;
	}
	const int ncat = br.types.empty() ? 0 : int(br.types[size_t(br.type_i)].cats.size());
	if ((i = row_at(CAT_BOX, br.cat_scroll, ncat)) >= 0) {
		kind = "cat";
		return true;
	}
	if ((i = row_at(VOICE_BOX, br.voice_scroll, int(browser_entries().size()))) >= 0) {
		kind = "voice";
		return true;
	}
	i = 0;
	if (BW / 2 - 22 <= x && x <= BW / 2 + 22 && 274 <= y && y <= 286) {
		kind = "hide";
		return true;
	}
	if (FAVONLY_BOX[0] <= x && x <= FAVONLY_BOX[2] && FAVONLY_BOX[1] <= y && y <= FAVONLY_BOX[3]) {
		kind = "favonly";
		return true;
	}
	if (VOICE_BOX[0] <= x && x <= VOICE_BOX[2] && 5.5f <= y && y <= 18) {
		kind = "search";
		return true;
	}
	i = -1;
	return false;
}

void editor::impl::browser_click(float bx, float by)
{
	std::string kind;
	int i;
	if (!browser_hit(bx, by, kind, i)) {
		br.search = false;
		return;
	}
	if (kind == "search") {
		all_keys_off();
		br.search = true;
		return;
	}
	br.search = false;
	if ((kind == "type" || kind == "cat") && !br.query.empty())
		br.query.clear();
	if (kind == "type") {
		br.type_i = i;
		br.cat_scroll = br.voice_scroll = 0;
		const auto &bc = br.types[size_t(i)].by_cat;
		br.cat_i = bc.empty() ? 0 : bc.begin()->first;
	} else if (kind == "cat") {
		br.cat_i = i;
		br.voice_scroll = 0;
	} else if (kind == "voice") {
		const std::vector<ventry> ent = browser_entries();
		const ventry &e = ent[size_t(i)];
		begin_edit();
		assign_live(e.msb, e.msb == 127 ? 0 : e.lsb, e.prg - 1);
		end_edit();
	} else if (kind == "hide") {
		br.open = false;
		state_changed = true;
	} else if (kind == "favonly") {
		shared.fav_only = !shared.fav_only;
		shared.save();
		br.voice_scroll = 0;
	}
}

void editor::impl::browser_right(float bx, float by)
{
	std::string kind;
	int i;
	if (browser_hit(bx, by, kind, i) && kind == "voice") {
		const std::vector<ventry> ent = browser_entries();
		const ventry &e = ent[size_t(i)];
		toggle_favorite(e.msb, e.lsb, e.prg, e.name);
	}
}

void editor::impl::browser_wheel(float bx, float, int steps)
{
	const float x = bx - BX;
	const int d = -steps * 3;
	if (x >= VOICE_BOX[0]) {
		const int n = int(browser_entries().size()) - visible(VOICE_BOX);
		br.voice_scroll = std::clamp(br.voice_scroll + d, 0, std::max(0, n));
	} else if (x >= CAT_BOX[0] && !br.types.empty()) {
		const int n = int(br.types[size_t(br.type_i)].cats.size()) - visible(CAT_BOX);
		br.cat_scroll = std::clamp(br.cat_scroll + d, 0, std::max(0, n));
	}
}

void editor::impl::browser_step(int d)
{
	const std::vector<ventry> ent = browser_entries();
	if (ent.empty())
		return;
	const int msb = pget(1, sel), lsb = pget(2, sel), prg = pget(3, sel);
	int idx = -1;
	for (size_t i = 0; i < ent.size(); i++)
		if (ent[i].msb == msb && ent[i].prg == prg + 1 && (ent[i].lsb == lsb || msb == 127)) {
			idx = int(i);
			break;
		}
	if (d == 0 && idx >= 0)
		return;
	const int i = std::clamp(idx >= 0 ? idx + d : 0, 0, int(ent.size()) - 1);
	const int n = visible(VOICE_BOX);
	if (i < br.voice_scroll)
		br.voice_scroll = i;
	else if (i >= br.voice_scroll + n)
		br.voice_scroll = i - n + 1;
	const ventry &e = ent[size_t(i)];
	begin_edit();
	assign_live(e.msb, e.msb == 127 ? 0 : e.lsb, e.prg - 1);
	end_edit();
}

// Keys while the Voice List is open; true when it took the key
bool editor::impl::browser_key(int vk, bool ctrl)
{
	if (ctrl && vk == 'F') {
		all_keys_off();
		br.search = true;
		return true;
	}
	if (ctrl && vk == 'D') {
		toggle_favorite(pget(1, sel), pget(2, sel), pget(3, sel) + 1, voice_name(sel));
		return true;
	}
	if (vk == 0x09) {   // Tab
		all_keys_off();
		br.search = !br.search;
		return true;
	}
	if (vk == 0x26 || vk == 0x28) {   // Up / Down
		browser_step(vk == 0x26 ? -1 : 1);
		return true;
	}
	if (br.search) {
		if (vk == 0x08) {   // Backspace: one character (UTF-8 aware)
			while (!br.query.empty() && (uint8_t(br.query.back()) & 0xC0) == 0x80)
				br.query.pop_back();
			if (!br.query.empty())
				br.query.pop_back();
			br.voice_scroll = 0;
			return true;
		}
		if (vk == 0x0D) {   // Enter: the first match, and back to the piano
			browser_step(0);
			br.search = false;
			return true;
		}
		if (vk == 0x1B) {
			if (!br.query.empty()) {
				br.query.clear();
				browser_sync();
			} else {
				br.search = false;
			}
			return true;
		}
		return false;   // the characters come through chr()
	}
	if (vk == 0x1B) {
		br.open = false;
		state_changed = true;
		return true;
	}
	return false;
}

} // namespace xge

namespace xge {

// The synth's answers: after an effect type change, its own values for that
// type's parameters (a real XG module resets them when the type changes)
void editor::impl::poll_synth()
{
	editor *e = owner;
	if (!e)
		return;
	const double t = now_s();
	if (dump.want && !dump.waiting && q.empty() && t >= dump.at && e->on_ask) {
		int hi = 0x02, mid = 0x01;
		if (ins_index(dump.b) >= 0) {
			hi = 0x03;
			mid = ins_index(dump.b);
		}
		const uint8_t req[] = { 0xF0, 0x43, uint8_t(0x20 | (opt.device & 0x0F)), 0x4C, uint8_t(hi), uint8_t(mid), 0x00, 0xF7 };
		if (e->on_ask(req, sizeof req)) {
			dump.waiting = true;
			dump.until = t + 1.5;
		}
	}
	if (dump.waiting && t > dump.until)
		dump.want = dump.waiting = false;   // no answer: keep what we have
	if (rx.active && !rx.waiting && q.empty() && e->on_ask) {
		if (rx.reqs.empty()) {
			rx.active = false;
			end_edit();
			state_changed = true;
			dirty = true;
			status(fmt("Received the setup from the synth (%d of %d blocks)", rx.got, rx.asked));
		} else {
			const auto r = rx.reqs.front();
			const uint8_t req[] = { 0xF0, 0x43, uint8_t(0x20 | (opt.device & 0x0F)), 0x4C, uint8_t(r[0]), uint8_t(r[1]),
			                        uint8_t(r[2]), 0xF7 };
			if (e->on_ask(req, sizeof req)) {
				rx.reqs.pop_front();
				rx.asked++;
				rx.waiting = true;
				rx.until = t + 0.5;
			}
		}
	}
	if (rx.waiting && t > rx.until)
		rx.waiting = false;                  // no answer for that block: on to the next
	if (!e->on_take)
		return;
	uint8_t v;
	for (int n = 0; n < 8192 && e->on_take(v); n++) {
		if (v == 0xF0)
			inbuf.assign(1, 0xF0);
		else if (!inbuf.empty() && v < 0xF8)   // (real-time bytes may sit inside SysEx)
			inbuf.push_back(v);
		if (v == 0xF7 && !inbuf.empty()) {
			if (rx.active)
				take_receive(inbuf);
			else
				take_effect_dump(inbuf);
			inbuf.clear();
		}
		if (inbuf.size() > 4096)
			inbuf.clear();
	}
}

void editor::impl::take_effect_dump(const message &m)
{
	if (!dump.waiting || m.size() < 11 || m[1] != 0x43 || (m[2] & 0xF0) != 0x00 || m[3] != 0x4C)
		return;
	const int hi = m[6], mid = m[7];
	const bool match = ins_index(dump.b) >= 0 ? (hi == 3 && mid == ins_index(dump.b)) : (hi == 2 && mid == 1);
	if (!match)
		return;
	image tmp(x.data);
	if (!apply_xg_sysex(tmp, m))
		return;
	// only the parameters of the effect whose type changed
	const effect_fields &f = fields_of(dump.b);
	bool any = false;
	for (size_t i = 0; i < f.params.size(); i++) {
		const int ad = f.params[i];
		for (int k = 0; k < (int(i) < f.wide ? 2 : 1); k++) {
			const int o = x.offset(dump.b, ad + k);
			if (o >= 0 && x.data[size_t(o)] != tmp.data[size_t(o)]) {
				x.data[size_t(o)] = tmp.data[size_t(o)];
				any = true;
			}
		}
	}
	dump.want = dump.waiting = false;
	if (any) {
		state_changed = true;
		dirty = true;
	}
}

} // namespace xge

namespace xge {

// ====================================================================== song, read-back

void play_button::draw(impl &a)
{
	if (a.song_path.empty())
		return;
	const editor::song_status st = a.song();
	const bool on = st.playing && !st.paused;
	a.g.rrect(x, y, x + w, y + h, 2.5f, on ? col(a.th.LCD) : col("#252a31"), col(a.th.LCD));
	const float cx = x + w / 2, cy = y + h / 2;
	const ImU32 c = on ? col("#11160b") : col(a.th.LCD);
	if (on) {
		for (float dx : { -1.9f, 0.9f })
			a.g.rect(cx + dx, cy - 3, cx + dx + 1.4f, cy + 3, c);
	} else {
		a.g.poly({ cx - 2.2f, cy - 3.2f, cx - 2.2f, cy + 3.2f, cx + 3.2f, cy }, c);
	}
	const std::string t = a.song_pending ? std::string("sending setup\xE2\x80\xA6")
	                    : st.chasing      ? std::string("cueing\xE2\x80\xA6")
	                                      : fmt_time(st.pos) + " / " + fmt_time(st.len);
	a.g.text(x - 4, cy, t, col(on ? a.th.ACCENT : a.th.DIM), 6.2f, A_E, false, true);
}

void play_button::press(impl &a, float, float, int, bool)
{
	if (!a.song_path.empty())
		a.song_toggle();
}

void editor::impl::song_toggle()
{
	const editor::song_status st = song();
	if (st.playing) {
		if (owner && owner->on_song_pause)
			owner->on_song_pause(!st.paused);
		return;
	}
	if (song_pending)
		return;
	song_pending = true;
	send_all();   // the setup first, then the song (pump starts it when the setup is out)
}

void editor::impl::song_stop()
{
	song_pending = false;
	if (owner && owner->on_song_stop && song().playing)
		owner->on_song_stop();
}

void editor::impl::start_receive()
{
	if (!owner || !owner->on_ask || !owner->on_take) {
		status("The synth cannot be asked from here");
		return;
	}
	rx = {};
	rx.active = true;
	rx.reqs.push_back({ 0x00, 0x00, 0x00 });
	rx.reqs.push_back({ 0x02, 0x01, 0x00 });
	if (model().eq)
		rx.reqs.push_back({ 0x02, 0x40, 0x00 });
	for (block e : EFFECTS)
		if (ins_index(e) >= 0 && effect_available(e))
			rx.reqs.push_back({ 0x03, ins_index(e), 0x00 });
	for (int p = 0; p < nparts(); p++)
		rx.reqs.push_back({ 0x08, p, 0x00 });
	begin_edit();   // one undo step for the lot
	status("Reading the setup from the synth...");
}

void editor::impl::take_receive(const message &m)
{
	if (m.size() < 11 || m[1] != 0x43 || (m[2] & 0xF0) != 0x00 || m[3] != 0x4C)
		return;
	if (apply_xg_sysex(x, m)) {
		rx.got++;
		rx.waiting = false;
	}
}

void editor::receive_from_synth() { m->start_receive(); }

} // namespace xge

namespace xge {

// ====================================================================== tooltips

std::string editor::impl::tip_for(ctrl *c)
{
	if (!c)
		return "";
	if (auto *vc = dynamic_cast<value_ctrl *>(c))
		if (vc->b.ep >= 0) {
			// the effect parameter's full name and range, for this effect type
			const type_entry t = effect_type_entry();
			if (t.layout >= 0) {
				const auto &lay = effect_layout(t.layout);
				if (vc->b.ep < int(lay.size()))
					return std::string(lay[size_t(vc->b.ep)].name) +
					       (lay[size_t(vc->b.ep)].range ? std::string("  (") + lay[size_t(vc->b.ep)].range + ")" : "");
			}
			return "Not used by this effect type";
		}
	return c->tip;
}

void editor::impl::draw_tooltip()
{
	if (hover_tip.empty() || !hover_ctrl || hover_ctrl == tip_hidden || pressed || entry.open || !popups.empty() ||
	    synth_state != editor::synth::ready || now_s() - hover_since < 0.45)
		return;
	const float size = 6.6f, pad = 4, lh = 9;
	// long tips wrap at about 60 % of the panel
	std::vector<std::string> lines;
	{
		const float max_w = BASE_W * 0.6f;
		std::string cur, word;
		auto flush_word = [&] {
			const std::string t = cur.empty() ? word : cur + " " + word;
			if (!cur.empty() && g.text_width(t, size) > max_w) {
				lines.push_back(cur);
				cur = word;
			} else {
				cur = t;
			}
			word.clear();
		};
		for (char ch : hover_tip) {
			if (ch == ' ')
				flush_word();
			else
				word += ch;
		}
		flush_word();
		if (!cur.empty())
			lines.push_back(cur);
	}
	float w = 0;
	for (const std::string &l : lines)
		w = std::max(w, g.text_width(l, size));
	w += pad * 2;
	const float h = lines.size() * lh + pad;
	const float mxu = (mx - g.ox) / g.S, myu = (my - g.oy) / g.S;
	float x0 = mxu + 9, y0 = myu + 13;
	if (x0 + w > BASE_W - 2)
		x0 = std::max(2.0f, BASE_W - 2 - w);
	if (y0 + h > BASE_H - 2)
		y0 = myu - h - 5;
	g.rrect(x0 + 1, y0 + 1.5f, x0 + w + 1, y0 + h + 1.5f, 3, col("#000000", 0.35f));
	g.rrect(x0, y0, x0 + w, y0 + h, 3, col("#1c1f24"), col(th.LCD_DIM));
	for (size_t i = 0; i < lines.size(); i++)
		g.text(x0 + pad, y0 + pad / 2 + lh * i + lh / 2, lines[i], col(th.TEXT), size, A_W);
}

} // namespace xge
