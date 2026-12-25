// license:BSD-3-Clause
//
// The VST3 view's window on Windows: a child HWND inside the host's parent,
// which is what gives the panel real mouse, wheel and key messages. The VST3
// interface, the panel and the input semantics are all in view.cpp; this is
// only the window.
//
// Extracted from view.cpp when the macOS port arrived, so that view.cpp could
// stop including windows.h -- view_mac.mm includes view.h next to Cocoa.

#include "engine.h"
#include "plug_window.h"
#include "view.h"

#include "ui/imgui_shell.h"

#include "imgui.h"
#include "backends/imgui_impl_win32.h"

#include "ui/fx_editor.h"
#include "ui/master_editor.h"
#include "ui/sampling_editor.h"
#include "ui/keymap.h"
#include "ui/keymap_win.h"
#include "ui/menu.h"
#include "ui/menu_win.h"
#include "ui/part_shapes.h"
#include "ui/pc_editor.h"
#include "ui/overview.h"
#include "ui/pc_host.h"
#include "ui/pc_window.h"
#include "ui/text.h"

#ifdef SMU2000_XGED
#include "xge/xge_editor.h"
#include "rom_search.h"
#include "roms_dir.h"
#include <shlobj.h>
#endif

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <cstdlib>
#include <cwchar>
#include <d3d11.h>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace smu2000 {
namespace vst3 {

#ifdef SMU2000_XGED
static void xge_pick_roms(HWND owner, plug_view &view);   // below
static xge::editor::file_choice xge_file_dialog(HWND owner, bool save, const std::string &title,
                                                const std::vector<std::pair<std::string, std::string>> &filters,
                                                const std::string &initial);
static std::string xge_folder_dialog(HWND owner, const std::string &title);
#endif

const char *plug_window_type() { return Steinberg::kPlatformTypeHWND; }

namespace {

const char *kClassName = "SMU2000PlugView";

// 窓のクラスはこの DLL で 1 度だけ登録する
HINSTANCE this_module()
{
	HMODULE self = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                   reinterpret_cast<LPCSTR>(&this_module), &self);
	return HINSTANCE(self);
}

void register_class(WNDPROC proc)
{
	static bool done = false;
	if (done)
		return;
	WNDCLASSA wc{};
	wc.lpfnWndProc   = proc;
	wc.hInstance     = this_module();
	wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
	wc.lpszClassName = kClassName;
	wc.hbrBackground = nullptr;
	RegisterClassA(&wc);
	done = true;
}

// Hosts sometimes pass keys through. F3/F2/F4 open the PC windows / toggle
// the native engine, the way the GUI front end does; the panel letters share
// their meaning with gui.exe through ui/keymap.h (only VK codes become
// characters here).
plug_key plug_key_of(WPARAM vk)
{
	switch (vk) {
	// gui.exe と同じ割り当て。パネルのボタンではなく窓を開く / native 入切
	case VK_F3: return PLUG_KEY_LIST;
	case VK_F2: return PLUG_KEY_EDITOR;
	case VK_F4: return PLUG_KEY_ENGINE;
	default: break;
	}
	mu2000::button b = mu2000::button::count;
	if (!ui::button_for_char(ui::key_char_of_vk(int(vk)), b))
		return PLUG_KEY_NONE;
	return plug_key_of_button(int(b));
}

// GetDpiForWindow は Windows 10 1607 から。名前で引く（無い Windows でも DLL が読めるように）
using dpi_fn = UINT(WINAPI *)(HWND);
dpi_fn dpi_for_window()
{
	static const dpi_fn f = reinterpret_cast<dpi_fn>(reinterpret_cast<void *>(
	        GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForWindow")));
	return f;
}

} // namespace


class win_window : public plug_window
{
public:
	explicit win_window(plug_view &owner) : m_owner(owner) {}
	~win_window() override { detach(); }

	bool attach(void *parent, int w, int h) override;
	void detach() override;
	void set_size(int w, int h) override;
	double host_scale() const override;
	void card_menu(int x, int y) override;
	void panel_menu(int x, int y) override;
	void alert(const std::string &text) override;
	void pc_frame(::xg::model &m, const ::ui::xg_snapshot &ram, ::ui::bridge &br) override;
	void open_pc_window(int kind) override
	{
		if (kind == PC_BOARDS)
			open_pc(m_boards);
		else
			open_pc(*pc_window_for_kind(kind, m_list, m_editor, m_fx, m_shapes, m_master, m_sampling));
	}
	bool pc_visible(int kind) const override
	{
		return kind == PC_LIST && m_list.visible();
	}

private:
	static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
	LRESULT handle(HWND h, UINT msg, WPARAM wp, LPARAM lp);
	void card_command(UINT id);
	void open_pc(ui::pc_window &w);

	plug_view &m_owner;
	HWND m_hwnd = nullptr;
	HWND m_parent = nullptr;
	bool m_painted = false;         // 記録用: 最初の 1 枚を描き終えたか

	// Direct3D 11 + Dear ImGui, shared with the GUI front end's window
	// (ui/imgui_shell.h). A failed start fails attach (the host falls
	// back to generic UI).
	ui::imshell::dx11_state m_im{};

	// PC で触る窓。gui.exe と同じ中身（ui::overview など）を、同じ ui::pc_window に
	// 載せる。**プラグインなので自分の窓を持つ**: ホストがくれた親の中には
	// パネルしか入らない。閉じても消さずに隠すだけなので、開き直すと同じ姿で出る
	ui::pc_window m_list{ std::make_unique<ui::overview>() };
	ui::pc_window m_editor{ std::make_unique<ui::pc_editor>() };
	ui::pc_window m_fx{ std::make_unique<ui::fx_editor>() };
	ui::pc_window m_shapes{ std::make_unique<ui::part_shapes>() };
	ui::pc_window m_master{ std::make_unique<ui::master_editor>() };
	ui::pc_window m_sampling{ std::make_unique<ui::sampling_editor>() };
	ui::pc_window m_boards{ std::make_unique<ui::board_editor>() };     // プラグインボード（issue #221）
};

bool win_window::attach(void *parent, int w, int h)
{
	if (m_hwnd || !parent)
		return false;

	register_class(&win_window::wnd_proc);
	m_hwnd = CreateWindowExA(0, kClassName, "", WS_CHILD | WS_VISIBLE,
	                         0, 0, w, h, reinterpret_cast<HWND>(parent), nullptr,
	                         this_module(), nullptr);
	if (!m_hwnd)
		return false;

	m_parent = reinterpret_cast<HWND>(parent);
	// The window procedure has to find its way back to this object
	SetWindowLongPtrA(m_hwnd, GWLP_USERDATA, LONG_PTR(this));
	m_painted = false;
	SetTimer(m_hwnd, 1, 33, nullptr);        // 30 コマ／秒
	// No device, no custom view: the host falls back to generic parameters,
	// the way the headless Linux build answers
	if (!ui::imshell::dx11_start(m_im, m_hwnd)) {
		detach();
		return false;
	}
	m_owner.fonts_ready();   // the context is up and no frame is open
	// ホストの窓とこの窓の DPI をログへ（issue #246: 開くたびに大きくなる）。2 つが違えば、ホストは
	// この窓を別の DPI の扱いで抱えている
	if (const auto dpi = dpi_for_window())
		engine::trace("window dpi (host, view)", this, dpi(m_parent), dpi(m_hwnd));
	return true;
}

double win_window::host_scale() const
{
	// 試験用: 拡大率を掛けるホストのまね（vst3probe --fl）。100% の画面でも 150% の動きを試せるように
	if (const char *e = std::getenv("S_MU2000_TEST_HOST_SCALE"))
		if (const double s = std::atof(e); s > 0)
			return s;
	const auto dpi = dpi_for_window();
	const UINT d = (dpi && m_parent) ? dpi(m_parent) : 0;
	return d ? d / 96.0 : 1.0;
}

void win_window::detach()
{
	if (!m_hwnd)
		return;
	KillTimer(m_hwnd, 1);
	ui::imshell::dx11_stop(m_im);
	SetWindowLongPtrA(m_hwnd, GWLP_USERDATA, 0);
	DestroyWindow(m_hwnd);
	m_hwnd = nullptr;
}

void win_window::set_size(int w, int h)
{
	if (m_hwnd)
		MoveWindow(m_hwnd, 0, 0, w, h, TRUE);
}

LRESULT CALLBACK win_window::wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
	auto *self = reinterpret_cast<win_window *>(GetWindowLongPtrA(h, GWLP_USERDATA));
	if (!self)
		return DefWindowProcA(h, msg, wp, lp);
	return self->handle(h, msg, wp, lp);
}

// ---- SmartMedia (the card slot). Content is shared with the macOS plug-in
// in ui/menu.h; the numbers below match it, so both sides choose the same way

namespace {

// Card image sizes, state, and file dialogs stay here: they are Win32's business
std::string ask_card_path(HWND h, bool create)
{
	wchar_t file[MAX_PATH] = {};
	if (create)
		wcscpy(file, L"smartmedia.img");
	const std::wstring title = ui::to_wide(create
	    ? UI_TEXT(dlg_card_save, "Where to save the new SmartMedia image")
	    : UI_TEXT(dlg_card_open, "Insert a SmartMedia image"));
	const std::wstring filter = ui::dlg_filter(UI_TEXT(dlg_smartmedia_desc, "SmartMedia image"), "*.img",
	                                           UI_TEXT(dlg_all_files, "All files"), "*.*");
	OPENFILENAMEW o{};
	o.lStructSize = sizeof(o);
	o.hwndOwner = h;
	o.lpstrFilter = filter.c_str();
	o.lpstrFile = file;
	o.nMaxFile = MAX_PATH;
	o.lpstrDefExt = L"img";
	o.lpstrTitle = title.c_str();
	if (create) {
		o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
		if (!GetSaveFileNameW(&o))
			return {};
	} else {
		o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
		if (!GetOpenFileNameW(&o))
			return {};
	}
	return ui::to_utf8(file);
}

} // namespace

void win_window::alert(const std::string &text)
{
	// 箱を出している間、ホストの窓は止まって見える。出したことと文言を記録に残す
	engine::trace(("alert: " + text).c_str(), this);
	const std::wstring w = ui::to_wide(text);
	MessageBoxW(m_hwnd, w.c_str(), L"S-MU2000", MB_OK | MB_ICONWARNING);
	engine::trace("alert closed", this);
}

void win_window::card_menu(int x, int y)
{
	// A card menu needs somewhere to send the choice, and this window is it:
	// WM_COMMAND comes back to handle() below with the same ids
	HMENU m = ui::render_menu(ui::menu_plug_card(m_owner.menu_state()));
	POINT pt{ x, y };
	ClientToScreen(m_hwnd, &pt);
	ui::track_menu(m_hwnd, pt, m);
}

void win_window::panel_menu(int x, int y)
{
	// A right click that missed the card slot: the PC windows, as on macOS.
	// The choice comes back through WM_COMMAND, so card_command() handles it
	HMENU m = ui::render_menu(ui::menu_plug_panel(m_owner.menu_state()));
	POINT pt{ x, y };
	ClientToScreen(m_hwnd, &pt);
	ui::track_menu(m_hwnd, pt, m);
}

void win_window::card_command(UINT id)
{
	if (m_owner.menu_command(int(id)))          // 音の出口・口 E
		return;
	if (id == ui::ID_PLUG_BOARDS) {
		open_pc(m_boards);
		return;
	}
	if (id >= ui::ID_PLUG_CARD_NEW16 && id <= ui::ID_PLUG_CARD_NEW128) {
		const std::string path = ask_card_path(m_hwnd, true);
		if (!path.empty())
			m_owner.card_make(path, 16 << (id - ui::ID_PLUG_CARD_NEW16));
	} else if (id == ui::ID_PLUG_CARD_OPEN) {
		const std::string path = ask_card_path(m_hwnd, false);
		if (!path.empty())
			m_owner.card_insert_path(path);
	} else if (id == ui::ID_PLUG_CARD_EJECT) {
		m_owner.card_eject();
	} else if (id == ui::ID_PLUG_LIST) {
		open_pc(m_list);
	} else if (id == ui::ID_PLUG_EDITOR) {
		open_pc(m_editor);
	}
}

void win_window::open_pc(ui::pc_window &w)
{
	std::string err;
	if (!w.show(this_module(), err))
		alert(err.empty() ? UI_TEXT(dlg_window_fail, "Cannot open the window") : err);
}

// パネルを描き直すのと同じ周期で呼ばれる。見えていない窓は何もしない
void win_window::pc_frame(::xg::model &m, const ::ui::xg_snapshot &ram, ::ui::bridge &br)
{
	ui::pc_frame_all(m_list, m_editor, m_fx, m_shapes, m_master, m_sampling, m, ram, br,
	                 [this](ui::pc_window &w) { open_pc(w); });
	ui::pc_frame_boards(m_boards, m, ram, br, [this](ui::pc_window &w) { open_pc(w); });
}

// Direct3D 11 + Dear ImGui on the host's child window. Mirrors the GUI
// front end's main window (ui/window_win.cpp); the editor windows
// (ui/pc_window.cpp) are the same pair again.
LRESULT win_window::handle(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
	if (m_im.imgui) {
		ImGui::SetCurrentContext(m_im.imgui);
		ImGui_ImplWin32_WndProcHandler(h, msg, wp, lp);
	}
#ifdef SMU2000_XGED
	// S-MU2000 XGE: XG Editerer takes the mouse and the keys (src/xge/xge_editor.h),
	// unless the original panel is showing (then everything below handles them)
	if (!m_owner.classic()) {
		xge::editor &xe = m_owner.xge();
		if (!xe.on_pick_roms)
			xe.on_pick_roms = [h, &owner = m_owner] { xge_pick_roms(h, owner); };
		if (!xe.on_file_dialog)
			xe.on_file_dialog = [h](bool save, const std::string &title,
			                        const std::vector<std::pair<std::string, std::string>> &filters, const std::string &init) {
				return xge_file_dialog(h, save, title, filters, init);
			};
		if (!xe.on_folder_dialog)
			xe.on_folder_dialog = [h](const std::string &title) { return xge_folder_dialog(h, title); };
		const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
		switch (msg) {
		case WM_LBUTTONDOWN:
		case WM_LBUTTONDBLCLK:
			SetFocus(h);
			SetCapture(h);
			xe.mouse_down(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), shift);
			return 0;
		case WM_MOUSEMOVE:
			xe.mouse_move(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), shift);
			return 0;
		case WM_LBUTTONUP:
			xe.mouse_up(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
			ReleaseCapture();
			return 0;
		case WM_RBUTTONDOWN:
			SetFocus(h);
			xe.mouse_right(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
			return 0;
		case WM_RBUTTONUP:
			return 0;
		case WM_MOUSEWHEEL: {
			POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
			ScreenToClient(h, &pt);
			const int delta = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
			if (delta)
				xe.wheel(pt.x, pt.y, delta, shift);
			return 0;
		}
		case WM_GETDLGCODE:
			return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
			if (msg == WM_SYSKEYDOWN && wp != VK_F10)
				break;
			if (!(lp & (1 << 30)) || wp == VK_BACK || wp == VK_ADD || wp == VK_SUBTRACT)
				xe.key(int(wp), true, (GetKeyState(VK_CONTROL) & 0x8000) != 0);
			return 0;
		case WM_KEYUP:
			xe.key(int(wp), false);
			return 0;
		case WM_CHAR:
			xe.chr(unsigned(wp));
			return 0;
		case WM_KILLFOCUS:
			xe.focus_lost();
			m_owner.focus_lost();
			return 0;
		default:
			break;
		}
	}
#endif
	switch (msg) {
	case WM_TIMER: {
		RECT cr;
		GetClientRect(h, &cr);
		// 最初の 1 枚だけ、描き始めと描き終わりを記録に残す。「エディタを開いた直後にホストが固まる」とき、
		// 描画の中で止まったのか、その外なのかを log.txt で分けられる（discussion #187）
		const bool first = !m_painted;
		if (first)
			engine::trace("view first paint", this, cr.right, cr.bottom);
		ui::imshell::dx11_paint(m_im, cr.right, cr.bottom, [&](ImDrawList *dl) {
			m_owner.repaint(dl, m_im.fonts, cr.right, cr.bottom);
		});
		if (first) {
			m_painted = true;
			engine::trace("view first paint done", this);
		}
		return 0;
	}

	case WM_COMMAND:
		card_command(LOWORD(wp));
		return 0;

	case WM_ERASEBKGND:
		return 1;                        // 全部自分で描く

	case WM_PAINT: {
		PAINTSTRUCT ps;   // Direct3D が出す。validate のためだけに閉じる
		BeginPaint(h, &ps);
		EndPaint(h, &ps);
		return 0;
	}

	case WM_SIZE:
		m_im.resize_w = LOWORD(lp);
		m_im.resize_h = HIWORD(lp);
		return 0;

	case WM_LBUTTONDOWN:
		SetCapture(h);
		m_owner.mouse_down(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
		InvalidateRect(h, nullptr, FALSE);
		return 0;

	case WM_RBUTTONUP:
		m_owner.mouse_right(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
		return 0;

	case WM_MOUSEMOVE:
		m_owner.mouse_drag(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
		return 0;

	case WM_LBUTTONUP:
		m_owner.mouse_up();
		ReleaseCapture();
		InvalidateRect(h, nullptr, FALSE);
		return 0;

	case WM_MOUSEWHEEL: {
		POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
		ScreenToClient(h, &pt);
		const int delta = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
		if (delta)
			m_owner.wheel(pt.x, pt.y, delta);
		return 0;
	}

	case WM_KEYDOWN: {
		if (lp & (1 << 30))              // 押しっぱなしの繰り返しは無視
			return 0;
		const plug_key k = plug_key_of(wp);
		if (k != PLUG_KEY_NONE)
			m_owner.key(k, true);
		return 0;
	}

	case WM_KEYUP: {
		const plug_key k = plug_key_of(wp);
		if (k != PLUG_KEY_NONE)
			m_owner.key(k, false);
		return 0;
	}

	case WM_KILLFOCUS:
		m_owner.focus_lost();
		return 0;
	}
	return DefWindowProcA(h, msg, wp, lp);
}


#ifdef SMU2000_XGED
// S-MU2000 XGE: the ROM folder, chosen from the editor. Written to roms.txt, where
// every S-MU2000 plug-in and the app look, and a start that found no ROMs is retried
static void xge_pick_roms(HWND owner, plug_view &view)
{
	xge::editor &xe = view.xge();
	BROWSEINFOW bi = {};
	bi.hwndOwner = GetAncestor(owner, GA_ROOT);
	bi.lpszTitle = L"Choose the folder that holds the MU2000 ROMs (mu2000_flash.bin and the dump folder)";
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
	wchar_t wpath[MAX_PATH * 4] = {};
	const bool got = id && SHGetPathFromIDListW(id, wpath);
	if (id)
		CoTaskMemFree(id);
	if (SUCCEEDED(co))
		CoUninitialize();
	if (!got)
		return;
	const int n = WideCharToMultiByte(CP_UTF8, 0, wpath, -1, nullptr, 0, nullptr, nullptr);
	std::string picked(size_t(n > 0 ? n - 1 : 0), '\0');
	if (n > 1)
		WideCharToMultiByte(CP_UTF8, 0, wpath, -1, picked.data(), n, nullptr, nullptr);
	const std::string ansi = smu2000::path_to_ansi(std::filesystem::path(wpath));   // the ROM code opens with fopen
	const std::string ok = smu2000::accept_roms_choice(ansi);
	if (ok.empty()) {
		std::string missing;
		for (const smu2000::fs::path &rel : smu2000::roms_missing(smu2000::path_from_ansi(smu2000::full_path(ansi))))
			missing += (missing.empty() ? "" : ", ") + rel.generic_string();
		xe.notice(picked + " does not hold the whole ROM set (missing: " + missing + ")");
		return;
	}
	std::string err;
	if (!smu2000::write_roms_pointer(ok, err)) {
		xe.notice("Cannot remember the ROM folder: " + err);
		return;
	}
	if (view.eng().state() == status::failed) {
		xe.notice("ROM folder saved - starting the MU2000");
		view.eng().retry_boot();
	} else {
		xe.notice("ROM folder saved: it is used from the next time the plug-in starts");
	}
}
#endif

#ifdef SMU2000_XGED
// S-MU2000 XGE: the editor's file dialogs (modal, owned by the host's window)
static std::wstring xge_wide(const std::string &s)
{
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
	std::wstring w(size_t(n > 0 ? n : 1), L'\0');
	if (n > 0)
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
	w.resize(wcslen(w.c_str()));
	return w;
}

static std::string xge_utf8(const wchar_t *w)
{
	const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s(size_t(n > 0 ? n - 1 : 0), '\0');
	if (n > 1)
		WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	return s;
}

static xge::editor::file_choice xge_file_dialog(HWND owner, bool save, const std::string &title,
                                                const std::vector<std::pair<std::string, std::string>> &filters,
                                                const std::string &initial)
{
	std::wstring spec;   // "label\0pattern\0...\0"
	for (const auto &f : filters) {
		spec += xge_wide(f.first);
		spec.push_back(L'\0');
		spec += xge_wide(f.second);
		spec.push_back(L'\0');
	}
	spec.push_back(L'\0');
	wchar_t file[MAX_PATH * 4] = {};
	const std::wstring init = xge_wide(initial);
	wcsncpy(file, init.c_str(), MAX_PATH * 4 - 1);
	const std::wstring wtitle = xge_wide(title);
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = GetAncestor(owner, GA_ROOT);
	ofn.lpstrFilter = spec.c_str();
	ofn.nFilterIndex = 1;
	ofn.lpstrFile = file;
	ofn.nMaxFile = MAX_PATH * 4;
	ofn.lpstrTitle = wtitle.c_str();
	ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
	const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
	xge::editor::file_choice ch;
	if (ok) {
		ch.path = xge_utf8(file);
		ch.filter = int(ofn.nFilterIndex) - 1;
	}
	return ch;
}

static std::string xge_folder_dialog(HWND owner, const std::string &title)
{
	const std::wstring wtitle = xge_wide(title);
	BROWSEINFOW bi = {};
	bi.hwndOwner = GetAncestor(owner, GA_ROOT);
	bi.lpszTitle = wtitle.c_str();
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
	wchar_t path[MAX_PATH * 4] = {};
	const bool got = id && SHGetPathFromIDListW(id, path);
	if (id)
		CoTaskMemFree(id);
	if (SUCCEEDED(co))
		CoUninitialize();
	return got ? xge_utf8(path) : std::string();
}
#endif

plug_window *plug_window_create(plug_view &owner)
{
	return new win_window(owner);
}

} // namespace vst3
} // namespace smu2000
