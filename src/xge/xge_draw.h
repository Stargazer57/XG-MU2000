// license:BSD-3-Clause
//
// Drawing for the native XG Editerer (S-MU2000 XGE): XG Editerer's Tk canvas
// calls, in its panel units (737 x 498), on a Dear ImGui draw list.
//
// Everything is placed in panel units and scaled by S, as in the Python
// version, so layouts port across unchanged. Text uses Segoe UI / Consolas
// loaded from Windows (any size is sharp: ImGui 1.92+ bakes sizes on demand).

#ifndef S_MU2000_XGE_DRAW_H
#define S_MU2000_XGE_DRAW_H

#pragma once

#include "imgui.h"

#include <cstdint>
#include <string>
#include <vector>

namespace xge {

// ---- colours ("#rrggbb" as in XG Editerer)
struct rgb { int r, g, b; };
rgb parse(const char *hex);
ImU32 col(const char *hex, float alpha = 1.0f);
ImU32 col(rgb c, float alpha = 1.0f);
rgb mix(rgb a, rgb b, float t);

// XG Editerer's palette, derived from one accent colour (set_accent)
struct theme
{
	rgb BG, PANEL, PANEL_EDGE, TEXT, DIM, FAINT, TITLE, KNOB, KNOB_EDGE, TRACK, DRUM, KEY_W, KEY_W_OUT;
	rgb ACCENT, LCD, LCD_DIM, LCD_FAINT, LCD_BG, LCD_EDGE, LCD_EDGE_HI, SEL, LED_ON, LED_OFF;
	void set_accent(rgb a);
	theme();
};

struct fonts
{
	ImFont *ui = nullptr, *bold = nullptr, *mono = nullptr;
	// ImGui sizes a face by its ascent+descent; Tk (which XG Editerer's sizes are
	// written for) by its em. These put the em back (Segoe UI 1.33, Consolas 1.0)
	float ui_em = 1.33f, bold_em = 1.33f, mono_em = 1.0f;
	// Load Segoe UI, Segoe UI Bold and Consolas into the atlas (Windows; elsewhere
	// the default font). Call only between frames
	void load(ImFontAtlas *atlas);
};

enum anchor { A_CENTER, A_W, A_E, A_N, A_S, A_NW, A_NE, A_SW, A_SE };

class gfx
{
public:
	ImDrawList *dl = nullptr;
	const fonts *f = nullptr;
	float S = 1.0f, ox = 0, oy = 0;   // scale and offset: pixel = o + unit * S

	ImVec2 P(float x, float y) const { return ImVec2(ox + x * S, oy + y * S); }
	float px(float v) const { return v * S; }

	void rect(float x0, float y0, float x1, float y1, ImU32 fill, ImU32 outline = 0) const;
	void rrect(float x0, float y0, float x1, float y1, float r, ImU32 fill, ImU32 outline = 0) const;
	void circle(float cx, float cy, float r, ImU32 fill, ImU32 outline = 0, float ring_units = 0) const;
	void line(const std::vector<float> &pts, ImU32 c, float width, bool dash = false) const;
	void poly(const std::vector<float> &pts, ImU32 c) const;

	// Text in Tk terms: size in XG Editerer's points, anchored like a Tk canvas
	// item. baseline: y is where the letters sit
	void text(float x, float y, const std::string &s, ImU32 c, float size, anchor a = A_CENTER,
	          bool bold = false, bool mono = false, bool baseline = false) const;
	float text_width(const std::string &s, float size, bool bold = false, bool mono = false) const;   // units
	std::string fit(const std::string &s, float size, float max_w, bool bold = false, bool mono = false) const;

	// XG Editerer's knob: body, 270-degree track, value arc t0..t1, pointer at ptr
	// (t0 < 0: disabled, no value and no pointer)
	void knob(float cx, float cy, float r, float t0, float t1, float ptr, ImU32 value, const theme &th) const;
	// The XG Edit logo, anti-aliased, `height` units tall, left edge at x, centred on cy
	void logo(float x, float cy, float height, ImU32 c) const;

private:
	ImFont *face(bool bold, bool mono, float &em) const;
	float font_px(float size, bool bold, bool mono) const;
};

extern const float LOGO_W, LOGO_H;   // the logo's own box (its SVG viewBox)

} // namespace xge

#endif
