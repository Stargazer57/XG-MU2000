// license:BSD-3-Clause
//
// XG Editerer, native: the editor of S-MU2000 XGE, drawn with Dear ImGui's
// draw lists inside the plug-in window.
//
// A port of XG Editerer's main panel (xgedit.pyw): the same frames, controls
// and sizes (737 x 498 panel units, scaled to the window), the same mouse
// handling (drag numbers up / down, wheel, double-click a knob to reset,
// double- or right-click a number to type it, numpad + / - nudges), and the
// same SysEx. What it sends goes into the emulator's MIDI input through the
// `sender` the host passes to frame().
//
// Platform-free: the host turns its window messages into the calls below.

#ifndef S_MU2000_XGE_EDITOR_H
#define S_MU2000_XGE_EDITOR_H

#pragma once

#include "xge_core.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ImDrawList;
struct ImFontAtlas;

namespace xge {

class editor
{
public:
	// Puts one complete MIDI message into the synth; false when it cannot take
	// it now (full): the editor tries again next frame
	using sender = std::function<bool(const uint8_t *, size_t)>;

	editor();
	~editor();

	// The fonts go into the atlas between frames (right after the ImGui context
	// is made, or on a rebuild)
	void load_fonts(ImFontAtlas *atlas);

	// Draw the whole editor into dl, w x h pixels, and pass on what is due to
	// be sent. Call once per frame
	void frame(ImDrawList *dl, int w, int h, const sender &send);

	// Input, in window pixels
	void mouse_down(int x, int y, bool shift);
	void mouse_move(int x, int y, bool shift);
	void mouse_up(int x, int y);
	void mouse_right(int x, int y);
	void wheel(int x, int y, int steps, bool shift);
	// Windows virtual-key codes (the editor's keys are the same on every layout)
	void key(int vk, bool down, bool ctrl = false);
	void chr(unsigned c);           // typed characters, for the number field
	void focus_lost();              // lets go of held notes

	// The editor's state for the song: the setup and the editor's own options.
	// changed() is true once after each edit, so the host can store it
	// Whether the emulated synth is running. While it is not, the editor says
	// why over the panel; with `failed`, it offers to choose the ROM folder
	enum class synth { starting, ready, failed };
	void set_synth(synth s, const std::string &why = "");
	// Asked for by the editor (the ROM prompt, or Settings): the host shows a
	// folder picker and reports back with notice()
	std::function<void()> on_pick_roms;
	void notice(const std::string &text);   // a line in the status bar

	// File dialogs, shown by the host (modal). filters: (label, "*.xge;*.syx"); the
	// answer is the chosen path (UTF-8, empty when cancelled) and which filter it used
	struct file_choice { std::string path; int filter = 0; };
	std::function<file_choice(bool save, const std::string &title,
	                          const std::vector<std::pair<std::string, std::string>> &filters,
	                          const std::string &initial)> on_file_dialog;
	std::function<std::string(const std::string &title)> on_folder_dialog;

	// Asking the synth (a dump request) and reading its MIDI OUT, a byte at a time.
	// Used to learn an effect type's own parameter values after choosing it
	std::function<bool(const uint8_t *, size_t)> on_ask;
	std::function<bool(uint8_t &)> on_take;

	// The emulator's original panel instead of this editor (a setting kept with the song)
	std::function<void()> on_classic;
	bool classic() const;
	void set_classic(bool on);

	// Read the whole setup back from the synth (dump requests; needs on_ask / on_take)
	void receive_from_synth();

	// A MIDI song (opened .mid with notes), played into the synth by the host
	struct song_status { bool playing = false, paused = false, chasing = false; double pos = 0, len = 0; };
	std::function<bool(const std::vector<uint8_t> &file, const std::string &name)> on_song_start;
	std::function<void(bool pause)> on_song_pause;
	std::function<void()> on_song_stop;
	std::function<song_status()> on_song_status;

	std::vector<uint8_t> save_state() const;
	bool load_state(const std::vector<uint8_t> &blob);
	bool take_changed();

	struct impl;                    // (internal; public so the widgets in the .cpp can name it)

private:
	std::unique_ptr<impl> m;
};

} // namespace xge

#endif
