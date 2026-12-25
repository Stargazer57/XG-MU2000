// license:BSD-3-Clause
//
// S-MU2000 XGE: an alternate build of the plug-in whose editor is XG Editerer,
// drawn natively in the plug-in window (src/xge/xge_editor.h) instead of the
// front panel.
//
// Built with `make vst3 XGED=1`, which defines SMU2000_XGED. It registers as a
// different plug-in ("S-MU2000 XGE", own class IDs), so it sits next to the
// normal S-MU2000 rather than replacing it.
//
// The machine itself is saved whole in the song by the normal state code, so
// nothing is re-sent to the synth when a song is opened; the editor's state
// (its setup image and options) is kept here and saved with it (state v7), and
// only puts the editor back where it was.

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
	void set_vec(const std::vector<uint8_t> &v) { set(v.data(), v.size()); }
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

} // namespace vst3
} // namespace smu2000

#endif
