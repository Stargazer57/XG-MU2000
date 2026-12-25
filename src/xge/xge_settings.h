// license:BSD-3-Clause
//
// The settings XG Editerer (the standalone app) keeps in its
// settings.json (in the XGEdit folder of %APPDATA%), shared with the plug-in: favorite voices, recent
// files and the Voice List's favorites filter. Only those keys are touched;
// the rest of the file is written back as it was.

#ifndef S_MU2000_XGE_SETTINGS_H
#define S_MU2000_XGE_SETTINGS_H

#pragma once

#include <array>
#include <string>
#include <vector>

namespace xge {

struct shared_settings
{
	std::vector<std::array<int, 3>> favorites;   // (msb, lsb, program 1-128), in the order added
	std::vector<std::string> recent;             // UTF-8 paths, newest first
	bool fav_only = false;

	static std::string path();                   // UTF-8
	bool load();                                 // false: no file (keeps the defaults)
	bool save() const;                           // merges into the file
};

} // namespace xge

#endif
