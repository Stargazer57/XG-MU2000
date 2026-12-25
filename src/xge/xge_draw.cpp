// license:BSD-3-Clause
// xge_draw.h: XG Editerer's canvas calls on an ImGui draw list

#include "xge_draw.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

#ifdef _WIN32
#include <windows.h>
#endif

namespace xge {

const float LOGO_W = 106.04f, LOGO_H = 25.29f;
static const char *const LOGO_PATH = "M44.33,1.1h-24.11s-6.22,7.18-6.22,7.18c-.3.27-.89.33-1.22.08-2.14-2.38-4.21-4.82-6.3-7.24H.13c-.19.09-.14.35-.04.49l8.01,9.23c.81,1.25,1.05,2.95.06,4.18-1.07,1.32-2.3,2.6-3.41,3.89Q2.42,21.6.12,24.3c-.24.43.14.45.47.48l5.89-.02,6.23-7.17c.4-.32.86-.32,1.26,0l6.25,7.18h24.16c.21.01.31-.12.3-.32V1.58C44.68,1.36,44.58,1.11,44.33,1.1ZM42.62,22.53c-.02.29-.04.34-.33.36h-15.49c-.82-.07-1.61-.39-2.24-.92l-6.22-7.23c-.87-1.24-.6-2.82.3-3.96,1.78-2.25,3.89-4.34,5.7-6.58.45-.6,1.1-.94,1.84-1.08,5.36-.09,10.74-.01,16.11-.04l.27.04.05.12v4.16s-.1.08-.1.08h-14.25c-.22.02-.39.13-.55.27-1.23,1.58-2.73,3.02-3.96,4.59-.4.51-.32.75.06,1.23.6.77,1.34,1.56,1.99,2.31l2.1,2.4h9.97v-3.29h-5.06c-.19,0-.38-.19-.38-.39.08-1.08-.11-2.31,0-3.38,0-.12.06-.32.19-.35h9.83c.16.07.16.23.17.38v11.28ZM53.57,19.34h11v5.44h-16.85c-.21,0-.37-.16-.37-.36V1.57c0-.25.2-.45.46-.45h16.63v5.37h-10.87v3.74h9.01v4.94h-9.01V19.34ZM78.05,8.42c-.42-.33-.86-.61-1.32-.83q-1.56-.72-3.43-.72t-3.53.7-2.77,1.95-1.82,2.92-.64,3.64q0,2.8,1.12,4.87,1.13,2.08,3.09,3.21,1.96,1.13,4.43,1.13,2.41,0,4.16-1.03c.65-.38,1.18-.83,1.6-1.35v1.87h5.26V.44h-6.15V8.42ZM77.58,18.18q-.5.89-1.35,1.37-.85.48-1.92.48-1.06,0-1.93-.48-.86-.48-1.35-1.37-.49-.88-.49-2.1,0-1.22.49-2.11.49-.88,1.34-1.37.86-.48,1.94-.48,1.08,0,1.94.48.85.49,1.34,1.37.49.89.49,2.11Q78.08,17.3,77.58,18.18ZM86.86,5.23q-.91-.8-.91-2.21,0-1.4.91-2.21.91-.81,2.14-.81,1.23,0,2.14.81.91.81.91,2.21,0,1.41-.91,2.21-.91.81-2.14.81Q87.77,6.04,86.86,5.23ZM106.04,24.17q-.8.46-1.98.79-1.18.33-2.52.33-3.01,0-4.71-1.68-1.7-1.68-1.7-5v-6.4h-3.05v12.57h-6.16V7.37h9.21V2.42h6.16v4.95h3.85v4.84h-3.85v5.41q0,1.25.59,1.75.59.51,1.45.51c.34,0,.68-.04,1.03-.13q.51-.12.95-.38L106.04,24.17Z";

// ------------------------------------------------------------------ colours

rgb parse(const char *hex)
{
	unsigned v = 0;
	if (hex && hex[0] == '#')
		v = unsigned(strtoul(hex + 1, nullptr, 16));
	return { int(v >> 16 & 255), int(v >> 8 & 255), int(v & 255) };
}

ImU32 col(rgb c, float alpha)
{
	return IM_COL32(c.r, c.g, c.b, int(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
}

ImU32 col(const char *hex, float alpha) { return col(parse(hex), alpha); }

rgb mix(rgb a, rgb b, float t)
{
	auto m = [t](int x, int y) { return int(std::lround(x + (y - x) * t)); };
	return { m(a.r, b.r), m(a.g, b.g), m(a.b, b.b) };
}

theme::theme()
{
	BG = parse("#111316"); PANEL = parse("#1a1d22"); PANEL_EDGE = parse("#262a31");
	TEXT = parse("#d5d9df"); DIM = parse("#6f7782"); FAINT = parse("#3a3f47"); TITLE = parse("#f2f4f7");
	KNOB = parse("#262a31"); KNOB_EDGE = parse("#3a3f48"); TRACK = parse("#3c434d"); DRUM = parse("#ff6b5e");
	KEY_W = parse("#3a3f47"); KEY_W_OUT = parse("#25282d");
	set_accent(parse("#b9f15c"));
}

void theme::set_accent(rgb a)
{
	ACCENT = a;
	LCD_BG = mix(parse("#0d0f0d"), a, 0.06f);
	LCD = mix(LCD_BG, a, 0.56f);
	LCD_DIM = mix(LCD_BG, a, 0.32f);
	LCD_FAINT = mix(LCD_BG, a, 0.22f);
	LCD_EDGE = mix(LCD_BG, a, 0.15f);
	LCD_EDGE_HI = mix(LCD_BG, a, 0.75f);
	SEL = mix(PANEL, a, 0.16f);
	LED_ON = mix(parse("#1a1d22"), a, 0.55f);
	LED_OFF = mix(parse("#15171a"), a, 0.13f);
}

// ------------------------------------------------------------------ fonts

void fonts::load(ImFontAtlas *atlas)
{
	ui = bold = mono = nullptr;
#ifdef _WIN32
	char windir[MAX_PATH] = "C:\\Windows";
	GetWindowsDirectoryA(windir, MAX_PATH);
	auto add = [&](const char *file) -> ImFont * {
		std::string path = std::string(windir) + "\\Fonts\\" + file;
		if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES)
			return nullptr;
		ImFontConfig cfg;
		cfg.OversampleH = 2;
		cfg.OversampleV = 1;
		return atlas->AddFontFromFileTTF(path.c_str(), 16.0f, &cfg);
	};
	// Segoe UI Symbol fills in what the faces lack (stars, arrows, the element marker)
	auto with_symbols = [&](ImFont *f) {
		if (!f)
			return f;
		std::string path = std::string(windir) + "\\Fonts\\seguisym.ttf";
		if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
			ImFontConfig cfg;
			cfg.MergeMode = true;
			cfg.OversampleH = 2;
			cfg.OversampleV = 1;
			atlas->AddFontFromFileTTF(path.c_str(), 16.0f, &cfg);
		}
		return f;
	};
	ui = with_symbols(add("segoeui.ttf"));
	bold = with_symbols(add("segoeuib.ttf"));
	mono = with_symbols(add("consola.ttf"));
#else
	// tests on other systems: DejaVu from XGE_TEST_FONTS (a folder), if set
	if (const char *dir = std::getenv("XGE_TEST_FONTS")) {
		auto add = [&](const char *file) -> ImFont * {
			const std::string path = std::string(dir) + "/" + file;
			if (FILE *fp = std::fopen(path.c_str(), "rb")) {
				std::fclose(fp);
				return atlas->AddFontFromFileTTF(path.c_str(), 16.0f);
			}
			return nullptr;
		};
		ui = add("DejaVuSans.ttf");
		bold = add("DejaVuSans-Bold.ttf");
		mono = add("DejaVuSansMono.ttf");
		ui_em = bold_em = mono_em = 1.164f;
	}
#endif
	ImFont *fallback = nullptr;
	if (!ui || !bold || !mono)
		fallback = atlas->AddFontDefault();
	if (!ui) { ui = fallback; ui_em = 1.0f; }
	if (!bold) { bold = ui; bold_em = ui_em; }
	if (!mono) { mono = fallback ? fallback : ui; mono_em = 1.0f; }
}

ImFont *gfx::face(bool b, bool m, float &em) const
{
	if (!f) {
		em = 1.0f;
		return ImGui::GetFont();
	}
	if (m) { em = f->mono_em; return f->mono; }
	if (b) { em = f->bold_em; return f->bold; }
	em = f->ui_em;
	return f->ui;
}

// Tk's size for XG Editerer's points: max(7, round(size * S * 1.18)) pixels to the em
float gfx::font_px(float size, bool b, bool m) const
{
	float em;
	face(b, m, em);
	return std::max(7.0f, std::round(size * S * 1.18f)) * em;
}

float gfx::text_width(const std::string &s, float size, bool b, bool m) const
{
	float em;
	ImFont *fo = face(b, m, em);
	const float fs = font_px(size, b, m);
	return fo->CalcTextSizeA(fs, 1e9f, 0.0f, s.c_str()).x / S;
}

std::string gfx::fit(const std::string &s, float size, float max_w, bool b, bool m) const
{
	if (text_width(s, size, b, m) <= max_w)
		return s;
	std::string t = s;
	while (!t.empty() && text_width(t + "\xE2\x80\xA6", size, b, m) > max_w)
		t.pop_back();
	while (!t.empty() && t.back() == ' ')
		t.pop_back();
	return t + "\xE2\x80\xA6";
}

void gfx::text(float x, float y, const std::string &s, ImU32 c, float size, anchor a, bool b, bool m,
               bool baseline) const
{
	if (s.empty())
		return;
	float em;
	ImFont *fo = face(b, m, em);
	const float fs = font_px(size, b, m);
	const ImVec2 sz = fo->CalcTextSizeA(fs, 1e9f, 0.0f, s.c_str());
	ImVec2 p = P(x, y);
	// horizontal
	if (a == A_CENTER || a == A_N || a == A_S)
		p.x -= sz.x / 2;
	else if (a == A_E || a == A_NE || a == A_SE)
		p.x -= sz.x;
	// vertical (the line box is fs tall, like Tk's ascent + descent)
	if (baseline) {
		ImFontBaked *bk = fo->GetFontBaked(fs);
		p.y -= bk ? bk->Ascent : fs * 0.8f;
	} else if (a == A_CENTER || a == A_W || a == A_E) {
		p.y -= fs / 2;
	} else if (a == A_S || a == A_SW || a == A_SE) {
		p.y -= fs;
	}
	dl->AddText(fo, fs, ImVec2(std::round(p.x), std::round(p.y)), c, s.c_str());
}

// ------------------------------------------------------------------ shapes

void gfx::rect(float x0, float y0, float x1, float y1, ImU32 fill, ImU32 outline) const
{
	if (fill)
		dl->AddRectFilled(P(x0, y0), P(x1, y1), fill);
	if (outline)
		dl->AddRect(P(x0, y0), P(x1, y1), outline);
}

void gfx::rrect(float x0, float y0, float x1, float y1, float r, ImU32 fill, ImU32 outline) const
{
	r = std::min({ r, (x1 - x0) / 2, (y1 - y0) / 2 });
	if (fill)
		dl->AddRectFilled(P(x0, y0), P(x1, y1), fill, px(r));
	if (outline) {
		const ImVec2 a = P(x0, y0), b = P(x1, y1);
		dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), outline, px(r));
	}
}

void gfx::circle(float cx, float cy, float r, ImU32 fill, ImU32 outline, float ring) const
{
	const ImVec2 c = P(cx, cy);
	const float R = px(r);
	if (outline) {
		dl->AddCircleFilled(c, R, outline, 0);
		const float ringpx = ring > 0 ? px(ring) : std::max(1.0f, 2 * R / 10.0f);
		if (fill)
			dl->AddCircleFilled(c, std::max(0.0f, R - ringpx), fill, 0);
	} else if (fill) {
		dl->AddCircleFilled(c, R, fill, 0);
	}
}

void gfx::line(const std::vector<float> &pts, ImU32 c, float width, bool dash) const
{
	const float w = std::max(1.0f, px(width));
	if (!dash) {
		for (size_t i = 0; i + 1 < pts.size(); i += 2)
			dl->PathLineTo(P(pts[i], pts[i + 1]));
		dl->PathStroke(c, ImDrawFlags_None, w);
		return;
	}
	// Tk's dash (2, 3): 2 px on, 3 px off
	for (size_t i = 0; i + 3 < pts.size(); i += 2) {
		const ImVec2 a = P(pts[i], pts[i + 1]), b = P(pts[i + 2], pts[i + 3]);
		const float len = std::hypot(b.x - a.x, b.y - a.y);
		for (float t = 0; t < len; t += 5) {
			const float t1 = std::min(len, t + 2);
			dl->AddLine(ImVec2(a.x + (b.x - a.x) * t / len, a.y + (b.y - a.y) * t / len),
			            ImVec2(a.x + (b.x - a.x) * t1 / len, a.y + (b.y - a.y) * t1 / len), c, w);
		}
	}
}

void gfx::poly(const std::vector<float> &pts, ImU32 c) const
{
	std::vector<ImVec2> v;
	for (size_t i = 0; i + 1 < pts.size(); i += 2)
		v.push_back(P(pts[i], pts[i + 1]));
	dl->AddConvexPolyFilled(v.data(), int(v.size()), c);
}

void gfx::knob(float cx, float cy, float r, float t0, float t1, float ptr, ImU32 value, const theme &th) const
{
	const ImVec2 c = P(cx, cy);
	const float R = px(r), ring = px(r - 1.6f), w = px(2.2f);
	dl->AddCircleFilled(c, R, col(th.KNOB_EDGE), 0);
	dl->AddCircleFilled(c, R - 1.0f, col(th.KNOB), 0);
	// angles: 225 degrees (left stop) round to -45 (right stop), clockwise on screen
	auto ang = [](float t) { return float((225.0 - 270.0 * t) * 3.14159265358979323846 / 180.0); };
	auto arc = [&](float a0t, float a1t, ImU32 cc) {
		const float a0 = -ang(a0t), a1 = -ang(a1t);   // ImGui's angles run with y down
		const int n = std::max(2, int(std::fabs(a1 - a0) * R / 2.0f));
		dl->PathArcTo(c, ring, a0, a1, n);
		dl->PathStroke(cc, ImDrawFlags_None, w);
	};
	arc(0.0f, 1.0f, col(th.TRACK));
	if (t0 >= 0) {
		if (t1 - t0 > 0.002f)
			arc(t0, t1, value);
		const float a = ang(ptr);
		const ImVec2 u(std::cos(a), -std::sin(a));
		dl->AddLine(ImVec2(c.x + u.x * 0.25f * R, c.y + u.y * 0.25f * R),
		            ImVec2(c.x + u.x * 0.62f * R, c.y + u.y * 0.62f * R), col(th.TEXT), px(1.6f));
	}
}

// ------------------------------------------------------------------ logo

namespace {

using polygon = std::vector<std::pair<float, float>>;

std::vector<polygon> svg_polygons(const char *d, int steps = 10)
{
	std::vector<polygon> polys;
	polygon cur;
	float x = 0, y = 0, sx = 0, sy = 0, cx2 = 0, cy2 = 0;
	bool have_ctrl = false;
	char cmd = 'M', prev = 0;
	const char *p = d;
	auto skip = [&] { while (*p == ' ' || *p == ',') p++; };
	auto num = [&]() -> float {
		skip();
		char *end;
		const float v = strtof(p, &end);
		p = end;
		return v;
	};
	auto bez = [&](std::vector<std::pair<float, float>> pts) {
		for (int k = 1; k <= steps; k++) {
			const float t = float(k) / steps;
			auto ps = pts;
			while (ps.size() > 1) {
				for (size_t i = 0; i + 1 < ps.size(); i++)
					ps[i] = { ps[i].first + (ps[i + 1].first - ps[i].first) * t,
					          ps[i].second + (ps[i + 1].second - ps[i].second) * t };
				ps.pop_back();
			}
			cur.push_back(ps[0]);
		}
	};
	for (;;) {
		skip();
		if (!*p)
			break;
		if (std::isalpha((unsigned char)*p)) {
			cmd = *p++;
			if (cmd == 'Z' || cmd == 'z') {
				if (!cur.empty())
					polys.push_back(cur);
				cur.clear();
				x = sx; y = sy; prev = 'Z';
				continue;
			}
		}
		const bool rel = std::islower((unsigned char)cmd);
		const float ox = rel ? x : 0, oy = rel ? y : 0;
		const char c = char(std::toupper((unsigned char)cmd));
		if (c == 'M') {
			if (!cur.empty())
				polys.push_back(cur);
			cur.clear();
			x = ox + num(); y = oy + num();
			sx = x; sy = y;
			cur.push_back({ x, y });
			cmd = rel ? 'l' : 'L';
		} else if (c == 'L') {
			x = ox + num(); y = oy + num();
			cur.push_back({ x, y });
		} else if (c == 'H') {
			x = ox + num();
			cur.push_back({ x, y });
		} else if (c == 'V') {
			y = oy + num();
			cur.push_back({ x, y });
		} else if (c == 'C' || c == 'S') {
			float x1, y1;
			if (c == 'C') { x1 = ox + num(); y1 = oy + num(); }
			else if ((prev == 'C' || prev == 'S') && have_ctrl) { x1 = 2 * x - cx2; y1 = 2 * y - cy2; }
			else { x1 = x; y1 = y; }
			const float x2 = ox + num(), y2 = oy + num(), ex = ox + num(), ey = oy + num();
			bez({ { x, y }, { x1, y1 }, { x2, y2 }, { ex, ey } });
			cx2 = x2; cy2 = y2; have_ctrl = true; x = ex; y = ey;
		} else if (c == 'Q' || c == 'T') {
			float x1, y1;
			if (c == 'Q') { x1 = ox + num(); y1 = oy + num(); }
			else if ((prev == 'Q' || prev == 'T') && have_ctrl) { x1 = 2 * x - cx2; y1 = 2 * y - cy2; }
			else { x1 = x; y1 = y; }
			const float ex = ox + num(), ey = oy + num();
			bez({ { x, y }, { x1, y1 }, { ex, ey } });
			cx2 = x1; cy2 = y1; have_ctrl = true; x = ex; y = ey;
		} else {
			p++;   // something unexpected: step over it
		}
		prev = c;
	}
	if (!cur.empty())
		polys.push_back(cur);
	return polys;
}

// Coverage runs of the logo at one pixel height: (row, x0, x1, alpha 0..255)
struct run { int y, x0, x1, a; };

std::vector<run> logo_runs(int ph)
{
	static const std::vector<polygon> polys = svg_polygons(LOGO_PATH);
	const float scale = ph / LOGO_H;
	const int pw = int(std::lround(ph * LOGO_W / LOGO_H)) + 1;
	struct edge { float x0, y0, x1, y1; };
	std::vector<edge> edges;
	for (const polygon &pg : polys)
		for (size_t i = 0; i < pg.size(); i++) {
			const auto &a = pg[i], &b = pg[(i + 1) % pg.size()];
			if (a.second != b.second)
				edges.push_back({ a.first * scale, a.second * scale, b.first * scale, b.second * scale });
		}
	const int ss = 4;
	std::vector<float> cov(size_t(pw) * size_t(ph), 0.0f);
	std::vector<std::pair<float, int>> xs;
	for (int sy = 0; sy < ph * ss; sy++) {
		const float yy = (sy + 0.5f) / ss;
		xs.clear();
		for (const edge &e : edges)
			if ((e.y0 <= yy && yy < e.y1) || (e.y1 <= yy && yy < e.y0))
				xs.push_back({ e.x0 + (yy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.y1 > e.y0 ? 1 : -1 });
		std::sort(xs.begin(), xs.end());
		int wind = 0;
		for (size_t k = 0; k + 1 < xs.size(); k++) {
			wind += xs[k].second;
			if (!wind)
				continue;
			const float a = xs[k].first, b = xs[k + 1].first;
			for (int sx = std::max(0, int(a * ss)); sx < std::min(pw * ss, int(b * ss + 1)); sx++) {
				const float xx = (sx + 0.5f) / ss;
				if (a <= xx && xx < b)
					cov[size_t(sy / ss) * size_t(pw) + size_t(sx / ss)] += 1.0f / (ss * ss);
			}
		}
	}
	std::vector<run> runs;
	for (int y = 0; y < ph; y++) {
		int x = 0;
		while (x < pw) {
			const int a = std::min(255, int(cov[size_t(y) * size_t(pw) + size_t(x)] * 255.0f + 0.5f)) / 8 * 8;
			int e = x + 1;
			while (e < pw && std::min(255, int(cov[size_t(y) * size_t(pw) + size_t(e)] * 255.0f + 0.5f)) / 8 * 8 == a)
				e++;
			if (a)
				runs.push_back({ y, x, e, std::min(255, a + (a ? 7 : 0)) });
			x = e;
		}
	}
	return runs;
}

} // namespace

void gfx::logo(float x, float cy, float height, ImU32 c) const
{
	static std::map<int, std::vector<run>> cache;
	const int ph = std::max(4, int(std::lround(px(height))));
	auto it = cache.find(ph);
	if (it == cache.end()) {
		if (cache.size() > 8)
			cache.clear();
		it = cache.emplace(ph, logo_runs(ph)).first;
	}
	const ImVec2 o(std::round(P(x, 0).x), std::round(P(0, cy).y - ph / 2.0f));
	const ImU32 rgb_part = c & 0x00FFFFFFu;
	const float base_a = float((c >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
	for (const run &r : it->second)
		dl->AddRectFilled(ImVec2(o.x + r.x0, o.y + r.y), ImVec2(o.x + r.x1, o.y + r.y + 1),
		                  rgb_part | (ImU32(r.a * base_a) << IM_COL32_A_SHIFT));
}

} // namespace xge
