// license:BSD-3-Clause
//
// S-MU2000 XGE: an alternate build of the plug-in whose editor is XG Editerer
// (a separate Python/Tk program) instead of the front panel.
//
// Built with `make vst3 XGED=1`, which defines SMU2000_XGED. It registers as a
// different plug-in ("S-MU2000 XGE", own class IDs), so it sits next to the
// normal S-MU2000 rather than replacing it.
//
// How it fits together (Windows only):
//
//   * The view's window (xged_win.cpp) starts xgedit.pyw with
//       --embed <hwnd> --link <pipe-name>
//     and XG Editerer puts its own window inside ours.
//   * Two named pipes carry framed messages between them:
//       \\.\pipe\<name>-in    editor -> plug-in
//       \\.\pipe\<name>-out   plug-in -> editor
//     A frame is: 1 byte type, 4 bytes length (little endian), payload.
//       'M'  editor -> plug-in   one or more complete MIDI messages; they go
//                                into the emulator's port A (ui::bridge::send)
//       'S'  both ways           the editor's setup (.XGE image). The plug-in
//                                keeps the latest one and saves it with the
//                                song; on connect it hands it back
//       'Q'  plug-in -> editor   the editor window is closing: quit
//   * The machine itself is already saved whole in the song by the normal
//     state code, so nothing is re-sent to the synth when a song is opened;
//     the stored setup only puts the editor back where it was.

#ifndef S_MU2000_VST3_XGED_H
#define S_MU2000_VST3_XGED_H

#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace smu2000 {
namespace vst3 {

// The editor's setup, owned by the plug-in instance (it outlives the view)
class xged_store
{
public:
	void set(const uint8_t *p, size_t n)
	{
		std::lock_guard<std::mutex> lock(m_lock);
		m_setup.assign(p, p + n);
	}
	std::vector<uint8_t> get() const
	{
		std::lock_guard<std::mutex> lock(m_lock);
		return m_setup;
	}

	static constexpr size_t MAX_SETUP = 1 << 20;   // a .XGE is 16648 bytes; leave room

private:
	mutable std::mutex m_lock;
	std::vector<uint8_t> m_setup;
};

// Frame types
enum : uint8_t {
	XGED_MIDI  = 'M',
	XGED_SETUP = 'S',
	XGED_QUIT  = 'Q',
};

} // namespace vst3
} // namespace smu2000

#endif
