// license:BSD-3-Clause
//
// S-MU2000 XGE (see xged.h): the Windows view window that holds XG Editerer.
//
// Only built into the plug-in when SMU2000_XGED is defined (make vst3 XGED=1).
// The window is a plain child of the host's parent. When it opens it starts
// xgedit.pyw, which reparents its own Tk window into this one, and serves the
// two named pipes the editor talks through. When the host closes the editor,
// the editor is told to quit (and goes anyway once its pipes break).

#ifdef SMU2000_XGED

#include "engine.h"
#include "plug_window.h"
#include "view.h"
#include "xged.h"

#include "ui/bridge.h"

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <string>
#include <thread>
#include <vector>

namespace smu2000 {
namespace vst3 {

namespace {

const char *kXgedClass = "SMU2000XgedView";

HINSTANCE xged_module()
{
	HMODULE self = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                   reinterpret_cast<LPCSTR>(&xged_module), &self);
	return HINSTANCE(self);
}

std::wstring widen(const std::string &s)
{
	const int wn = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
	std::wstring w(size_t(wn), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), w.data(), wn);
	return w;
}

bool exists(const std::wstring &p)
{
	return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Where XG Editerer lives, and the Python that runs it. XG Editerer writes both
// every time it starts (%APPDATA%\XGEdit\app_path.txt: line 1 xgedit.pyw,
// line 2 pythonw.exe, UTF-8), so running it once on its own is enough
struct editor_location
{
	std::wstring script, python;
};

editor_location find_editor()
{
	editor_location loc;
	const wchar_t *appdata = _wgetenv(L"APPDATA");
	if (!appdata)
		return loc;
	std::wstring file = std::wstring(appdata) + L"\\XGEdit\\app_path.txt";
	FILE *f = _wfopen(file.c_str(), L"rb");
	if (!f)
		return loc;
	char buf[4096] = {};
	const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	std::string s(buf, n);
	if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
		s.erase(0, 3);
	std::vector<std::string> lines;
	size_t start = 0;
	while (start <= s.size()) {
		size_t end = s.find('\n', start);
		if (end == std::string::npos)
			end = s.size();
		std::string line = s.substr(start, end - start);
		while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		if (!line.empty())
			lines.push_back(line);
		start = end + 1;
	}
	if (!lines.empty() && exists(widen(lines[0])))
		loc.script = widen(lines[0]);
	if (lines.size() > 1 && exists(widen(lines[1])))
		loc.python = widen(lines[1]);
	return loc;
}

// Waits for an overlapped operation, or for the stop event. True = it completed
bool wait_io(HANDLE pipe, OVERLAPPED &ov, HANDLE stop, DWORD &got)
{
	HANDLE hs[2] = { ov.hEvent, stop };
	const DWORD r = WaitForMultipleObjects(2, hs, FALSE, INFINITE);
	if (r != WAIT_OBJECT_0) {
		CancelIo(pipe);
		GetOverlappedResult(pipe, &ov, &got, TRUE);
		return false;
	}
	return GetOverlappedResult(pipe, &ov, &got, FALSE) != 0;
}

bool io_read(HANDLE pipe, HANDLE stop, void *buf, DWORD n)
{
	auto *p = static_cast<uint8_t *>(buf);
	while (n) {
		OVERLAPPED ov{};
		ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		DWORD got = 0;
		BOOL ok = ReadFile(pipe, p, n, &got, &ov);
		if (!ok && GetLastError() == ERROR_IO_PENDING)
			ok = wait_io(pipe, ov, stop, got);
		CloseHandle(ov.hEvent);
		if (!ok || got == 0)
			return false;
		p += got;
		n -= got;
	}
	return true;
}

bool io_write(HANDLE pipe, HANDLE stop, const void *buf, DWORD n)
{
	auto *p = static_cast<const uint8_t *>(buf);
	while (n) {
		OVERLAPPED ov{};
		ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
		DWORD put = 0;
		BOOL ok = WriteFile(pipe, p, n, &put, &ov);
		if (!ok && GetLastError() == ERROR_IO_PENDING)
			ok = wait_io(pipe, ov, stop, put);
		CloseHandle(ov.hEvent);
		if (!ok || put == 0)
			return false;
		p += put;
		n -= put;
	}
	return true;
}

bool io_connect(HANDLE pipe, HANDLE stop)
{
	OVERLAPPED ov{};
	ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	BOOL ok = ConnectNamedPipe(pipe, &ov);
	DWORD got = 0;
	if (!ok) {
		const DWORD e = GetLastError();
		if (e == ERROR_PIPE_CONNECTED)
			ok = TRUE;
		else if (e == ERROR_IO_PENDING)
			ok = wait_io(pipe, ov, stop, got);
	}
	CloseHandle(ov.hEvent);
	return ok != 0;
}

bool write_frame(HANDLE pipe, HANDLE stop, uint8_t type, const uint8_t *p, size_t n)
{
	uint8_t head[5] = { type, uint8_t(n), uint8_t(n >> 8), uint8_t(n >> 16), uint8_t(n >> 24) };
	return io_write(pipe, stop, head, 5) && (!n || io_write(pipe, stop, p, DWORD(n)));
}

} // namespace


class xged_window : public plug_window
{
public:
	explicit xged_window(plug_view &owner) : m_owner(owner) {}
	~xged_window() override { detach(); }

	bool attach(void *parent, int w, int h) override;
	void detach() override;
	void set_size(int w, int h) override
	{
		if (m_hwnd)
			MoveWindow(m_hwnd, 0, 0, w, h, TRUE);   // XG Editerer follows our size on its own
	}
	void card_menu(int, int) override {}
	void alert(const std::string &text) override
	{
		MessageBoxA(m_hwnd, text.c_str(), "S-MU2000 XGE", MB_OK | MB_ICONWARNING);
	}

private:
	static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
	void start_editor();
	bool launch(const editor_location &loc, const std::wstring &args);
	void serve();                 // the pipe thread
	void stop_link();

	plug_view &m_owner;
	HWND m_hwnd = nullptr;
	std::wstring m_note;          // shown when XG Editerer is not running
	std::wstring m_pipe;          // base name, without -in / -out
	HANDLE m_in = INVALID_HANDLE_VALUE, m_out = INVALID_HANDLE_VALUE;
	HANDLE m_stop = nullptr;      // set to end the pipe thread
	HANDLE m_proc = nullptr;      // what ShellExecuteEx started
	std::thread m_thread;
	std::mutex m_out_lock;        // the out pipe is written by the thread and by detach
	std::atomic<bool> m_connected{false};
};

bool xged_window::attach(void *parent, int w, int h)
{
	if (m_hwnd || !parent)
		return false;
	static bool registered = false;
	if (!registered) {
		WNDCLASSA wc{};
		wc.lpfnWndProc   = &xged_window::wnd_proc;
		wc.hInstance     = xged_module();
		wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
		wc.hbrBackground = CreateSolidBrush(RGB(0x16, 0x19, 0x1d));
		wc.lpszClassName = kXgedClass;
		RegisterClassA(&wc);
		registered = true;
	}
	m_hwnd = CreateWindowExA(0, kXgedClass, "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
	                         0, 0, w, h, reinterpret_cast<HWND>(parent), nullptr, xged_module(), nullptr);
	if (!m_hwnd)
		return false;
	SetWindowLongPtrA(m_hwnd, GWLP_USERDATA, LONG_PTR(this));
	// Open the editor once the emulator is running. If it cannot start (ROMs not
	// found...), say why here: XG Editerer would cover the reason otherwise
	m_note = L"Starting the MU2000\u2026";
	SetTimer(m_hwnd, 2, 200, nullptr);
	return true;
}

void xged_window::start_editor()
{
	const editor_location loc = find_editor();
	if (loc.script.empty()) {
		m_note = L"XG Editerer was not found.\n\nStart xgedit.pyw once on its own, so it can tell the "
		         L"plug-in where it is, then close and reopen this window.";
		InvalidateRect(m_hwnd, nullptr, TRUE);
		return;
	}
	// A name only this window uses: process id, window handle, time
	wchar_t name[96];
	swprintf(name, 96, L"\\\\.\\pipe\\smu2000-xged-%lu-%llx-%lu", GetCurrentProcessId(),
	         (unsigned long long)(uintptr_t)m_hwnd, GetTickCount());
	m_pipe = name;
	m_in = CreateNamedPipeW((m_pipe + L"-in").c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
	                        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 1 << 16, 1 << 16, 0, nullptr);
	m_out = CreateNamedPipeW((m_pipe + L"-out").c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED,
	                         PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 1 << 16, 1 << 16, 0, nullptr);
	if (m_in == INVALID_HANDLE_VALUE || m_out == INVALID_HANDLE_VALUE) {
		m_note = L"Could not open the link to XG Editerer.";
		stop_link();
		InvalidateRect(m_hwnd, nullptr, TRUE);
		return;
	}
	m_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	m_thread = std::thread([this] { serve(); });

	wchar_t args[256];
	swprintf(args, 256, L"--embed %llu --link \"%ls\"", (unsigned long long)(uintptr_t)m_hwnd, m_pipe.c_str());
	if (!launch(loc, args)) {
		m_note = L"Could not start XG Editerer (" + loc.script + L").\n\nIs Python installed? Start "
		         L"xgedit.pyw once on its own, then reopen this window.";
		InvalidateRect(m_hwnd, nullptr, TRUE);
		return;
	}
	m_note = L"Starting XG Editerer\u2026";
	InvalidateRect(m_hwnd, nullptr, TRUE);
	SetTimer(m_hwnd, 1, 15000, nullptr);   // still not connected then: say so
}

// Start Python on the script directly when we know which Python runs it: a .pyw
// file association can drop the arguments (then XG Editerer opens on its own,
// outside the plug-in). The association is only the fallback
bool xged_window::launch(const editor_location &loc, const std::wstring &args)
{
	if (!loc.python.empty()) {
		std::wstring cmd = L"\"" + loc.python + L"\" \"" + loc.script + L"\" " + args;
		std::wstring dir = loc.script.substr(0, loc.script.find_last_of(L"\\/"));
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		if (CreateProcessW(loc.python.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
		                   nullptr, dir.empty() ? nullptr : dir.c_str(), &si, &pi)) {
			CloseHandle(pi.hThread);
			m_proc = pi.hProcess;
			return true;
		}
	}
	SHELLEXECUTEINFOW sei{};
	sei.cbSize = sizeof(sei);
	sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
	sei.hwnd = m_hwnd;
	sei.lpVerb = L"open";
	sei.lpFile = loc.script.c_str();
	sei.lpParameters = args.c_str();
	sei.nShow = SW_HIDE;               // it shows itself once it is inside our window
	if (!ShellExecuteExW(&sei))
		return false;
	m_proc = sei.hProcess;
	return true;
}

// The pipe thread: wait for the editor, give it the stored setup, then pass
// its MIDI into the emulator and keep its setup, until either side goes
void xged_window::serve()
{
	engine &eng = m_owner.eng();
	if (!io_connect(m_in, m_stop) || !io_connect(m_out, m_stop))
		return;
	m_connected = true;
	{
		const std::vector<uint8_t> setup = eng.xged().get();
		std::lock_guard<std::mutex> lock(m_out_lock);
		write_frame(m_out, m_stop, XGED_SETUP, setup.data(), setup.size());   // empty = nothing stored
	}
	std::vector<uint8_t> buf;
	for (;;) {
		uint8_t head[5];
		if (!io_read(m_in, m_stop, head, 5))
			break;
		const size_t n = size_t(head[1]) | size_t(head[2]) << 8 | size_t(head[3]) << 16 | size_t(head[4]) << 24;
		if (n > xged_store::MAX_SETUP)
			break;                         // not ours to understand: drop the link
		buf.resize(n);
		if (n && !io_read(m_in, m_stop, buf.data(), DWORD(n)))
			break;
		if (head[0] == XGED_MIDI && n) {
			// The emulator's MIDI ring holds 4 KB; while the audio thread drains it,
			// a full ring means "try again in a moment". Give up after 2 s (audio stopped)
			const DWORD until = GetTickCount() + 2000;
			while (!eng.panel().send(buf.data(), n)) {
				if (WaitForSingleObject(m_stop, 1) == WAIT_OBJECT_0 || int(GetTickCount() - until) > 0)
					break;
			}
		} else if (head[0] == XGED_SETUP && n) {
			eng.xged().set(buf.data(), n);
		}
	}
	m_connected = false;
}

void xged_window::stop_link()
{
	if (m_stop) {
		if (m_connected) {     // ask the editor to quit before its pipes break
			std::lock_guard<std::mutex> lock(m_out_lock);
			write_frame(m_out, m_stop, XGED_QUIT, nullptr, 0);
			FlushFileBuffers(m_out);
		}
		SetEvent(m_stop);
	}
	if (m_thread.joinable())
		m_thread.join();
	if (m_in != INVALID_HANDLE_VALUE)  { DisconnectNamedPipe(m_in);  CloseHandle(m_in);  m_in = INVALID_HANDLE_VALUE; }
	if (m_out != INVALID_HANDLE_VALUE) { DisconnectNamedPipe(m_out); CloseHandle(m_out); m_out = INVALID_HANDLE_VALUE; }
	if (m_stop) { CloseHandle(m_stop); m_stop = nullptr; }
}

void xged_window::detach()
{
	if (!m_hwnd)
		return;
	stop_link();
	if (m_proc) {
		// It quits on the message or when the pipes break; wait a little so its
		// window leaves ours before ours is destroyed
		WaitForSingleObject(m_proc, 1500);
		CloseHandle(m_proc);
		m_proc = nullptr;
	}
	KillTimer(m_hwnd, 1);
	KillTimer(m_hwnd, 2);
	SetWindowLongPtrA(m_hwnd, GWLP_USERDATA, 0);
	DestroyWindow(m_hwnd);
	m_hwnd = nullptr;
}

LRESULT CALLBACK xged_window::wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
	auto *self = reinterpret_cast<xged_window *>(GetWindowLongPtrA(h, GWLP_USERDATA));
	if (self && msg == WM_TIMER && wp == 2) {
		const status st = self->m_owner.eng().state();
		if (st == status::loading)
			return 0;
		KillTimer(h, 2);
		if (st == status::ready) {
			self->start_editor();
		} else {
			self->m_note = L"The MU2000 could not start, so XG Editerer was not opened.\n\n" +
			               widen(self->m_owner.eng().message()) +
			               L"\n\nS-MU2000 XGE finds ROMs the same way as S-MU2000, except inside its own "
			               L"folder: ROMs kept inside S-MU2000.vst3 need copying to S-MU2000-XGE.vst3, or "
			               L"better to Documents\\S-MU2000\\roms, where both plug-ins find them.";
			InvalidateRect(h, nullptr, TRUE);
		}
		return 0;
	}
	if (self && msg == WM_TIMER) {
		KillTimer(h, 1);
		if (!self->m_connected) {
			self->m_note = L"XG Editerer did not connect.\n\nIf it opened in a window of its own, start "
			               L"xgedit.pyw once on its own (so it can update its settings), close it, then "
			               L"close and reopen this window.";
			InvalidateRect(h, nullptr, TRUE);
		}
		return 0;
	}
	if (self && msg == WM_PAINT) {
		PAINTSTRUCT ps;
		HDC dc = BeginPaint(h, &ps);
		if (!self->m_note.empty() && GetWindow(h, GW_CHILD) == nullptr) {
			RECT r;
			GetClientRect(h, &r);
			InflateRect(&r, -24, -24);
			SetBkMode(dc, TRANSPARENT);
			SetTextColor(dc, RGB(0x8f, 0xd4, 0xc8));
			HFONT f = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
			                      0, L"Segoe UI");
			HGDIOBJ old = SelectObject(dc, f);
			DrawTextW(dc, self->m_note.c_str(), -1, &r, DT_CENTER | DT_WORDBREAK);
			SelectObject(dc, old);
			DeleteObject(f);
		}
		EndPaint(h, &ps);
		return 0;
	}
	return DefWindowProcA(h, msg, wp, lp);
}

plug_window *xged_window_create(plug_view &owner)
{
	return new xged_window(owner);
}

} // namespace vst3
} // namespace smu2000

#endif // SMU2000_XGED
