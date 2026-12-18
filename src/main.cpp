// =====================================================================
//  SuperFast Go  -  by FlyHigh Education Foundation
//  Use your phone's 4G on your computer, and make the computer use data
//  as carefully as a phone does.
//
//  Pure Win32 + GDI+ (both built into every Windows) - no extra DLLs.
//  Released into the public domain (The Unlicense). Do whatever you want.
// =====================================================================
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wlanapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <sddl.h>
#include <objbase.h>
#include <netlistmgr.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <memory>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include "resource.h"

using namespace Gdiplus;

// ---------------------------------------------------------------- canvas
static const float W = 1180.f, H = 760.f;      // logical (96-DPI) size
static const float SBW = 264.f;                // sidebar width
static const float X0 = 304.f, CW = 836.f;     // content area
static HWND   g_hwnd;
static float  S = 1.f;                         // DPI scale
static double g_time = 0;
static bool   g_animating = false;

// ---------------------------------------------------------------- colours
static Color C(uint32_t rgb, int a = 255) { return Color((BYTE)a, (BYTE)((rgb >> 16) & 255), (BYTE)((rgb >> 8) & 255), (BYTE)(rgb & 255)); }
static Color CA(const Color& c, int a) { return Color((BYTE)std::clamp(a, 0, 255), c.GetR(), c.GetG(), c.GetB()); }
static Color Mix(const Color& a, const Color& b, float t) {
    auto m = [t](int x, int y) { return (BYTE)std::clamp((int)std::lround(x + (y - x) * t), 0, 255); };
    return Color(m(a.GetA(), b.GetA()), m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()));
}
enum : uint32_t {
    K_BG = 0x0A0E1A, K_SIDE = 0x0D1222, K_CARD = 0x131930, K_LINE = 0x232B48,
    K_TEXT = 0xEEF1FA, K_MUTED = 0x9AA3C2, K_DIM = 0x5B6587,
    K_A1 = 0x7C5CFF, K_A2 = 0x22D3EE, K_GREEN = 0x34D399, K_AMBER = 0xFBBF24, K_RED = 0xFB7185, K_BRAVE = 0xFB542B
};

// ---------------------------------------------------------------- fonts
static std::wstring g_famUI = L"Segoe UI", g_famSemi = L"Segoe UI Semibold", g_famIcon = L"Segoe Fluent Icons";
enum { FN = 0, FS = 1, FI = 2, FB = 3 };
static bool FamOk(const wchar_t* n) { FontFamily f(n); return f.GetLastStatus() == Ok && f.IsAvailable(); }
static Font* F(float px, int fam = FN) {
    static std::map<std::pair<int, int>, Font*> cache;
    auto key = std::make_pair(fam, (int)(px * 10));
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    const std::wstring& n = fam == FS ? g_famSemi : fam == FI ? g_famIcon : g_famUI;
    Font* f = new Font(n.c_str(), px, fam == FB ? FontStyleBold : FontStyleRegular, UnitPixel);
    cache[key] = f;
    return f;
}

// ---------------------------------------------------------------- drawing helpers
static void Txt(Graphics& g, const std::wstring& s, RectF r, Font* f, Color c, int ha = 0, int va = 0, bool wrap = true) {
    StringFormat sf(StringFormat::GenericTypographic());
    INT flags = sf.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces;
    if (!wrap) flags |= StringFormatFlagsNoWrap;
    sf.SetFormatFlags(flags);
    sf.SetAlignment((StringAlignment)ha);
    sf.SetLineAlignment((StringAlignment)va);
    if (!wrap) sf.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush b(c);
    g.DrawString(s.c_str(), (INT)s.size(), f, r, &sf, &b);
}
static SizeF Meas(Graphics& g, const std::wstring& s, Font* f, float w = 10000.f) {
    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(sf.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces);
    RectF out;
    g.MeasureString(s.c_str(), (INT)s.size(), f, RectF(0, 0, w, 10000.f), &sf, &out);
    return SizeF(out.Width, out.Height);
}
static void Ico(Graphics& g, const wchar_t* gl, float cx, float cy, float px, Color c) {
    Txt(g, gl, RectF(cx - px, cy - px, px * 2, px * 2), F(px, FI), c, 1, 1, false);
}
static void RRPath(GraphicsPath& p, RectF r, float rad) {
    rad = std::min(rad, std::min(r.Width, r.Height) / 2.f);
    if (rad < 0.5f) { p.AddRectangle(r); return; }
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}
static void FillRR(Graphics& g, RectF r, float rad, const Brush& b) { GraphicsPath p; RRPath(p, r, rad); g.FillPath(&b, &p); }
static void FillRR(Graphics& g, RectF r, float rad, Color c) { SolidBrush b(c); FillRR(g, r, rad, b); }
static void StrokeRR(Graphics& g, RectF r, float rad, Color c, float w = 1.f) { Pen pen(c, w); GraphicsPath p; RRPath(p, r, rad); g.DrawPath(&pen, &p); }
static void Dot(Graphics& g, float cx, float cy, float r, Color c) { SolidBrush b(c); g.FillEllipse(&b, cx - r, cy - r, r * 2, r * 2); }
static void RingC(Graphics& g, float cx, float cy, float r, Color c, float w) { Pen p(c, w); g.DrawEllipse(&p, cx - r, cy - r, r * 2, r * 2); }
static void Line(Graphics& g, float x1, float y1, float x2, float y2, Color c, float w = 1.f) {
    Pen p(c, w); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); g.DrawLine(&p, x1, y1, x2, y2);
}
static std::unique_ptr<LinearGradientBrush> Grad(RectF r, Color a, Color b, bool vertical = false) {
    PointF p1(r.X - 1, r.Y - 1);
    PointF p2 = vertical ? PointF(r.X - 1, r.Y + r.Height + 1) : PointF(r.X + r.Width + 1, r.Y + r.Height + 1);
    return std::make_unique<LinearGradientBrush>(p1, p2, a, b);
}
static void Glow(Graphics& g, float cx, float cy, float rx, float ry, Color c) {
    GraphicsPath p; p.AddEllipse(cx - rx, cy - ry, rx * 2, ry * 2);
    PathGradientBrush b(&p);
    b.SetCenterColor(c);
    Color s = CA(c, 0); INT n = 1;
    b.SetSurroundColors(&s, &n);
    g.FillPath(&b, &p);
}
static float Ease(float t) { t = std::clamp(t, 0.f, 1.f); return 1.f - std::pow(1.f - t, 3.f); }
static void Card(Graphics& g, RectF r, float rad = 18, bool hl = false) {
    FillRR(g, r, rad, C(K_CARD));
    StrokeRR(g, r, rad, hl ? C(K_A1) : C(K_LINE), hl ? 1.6f : 1.f);
}
static void Spinner(Graphics& g, float cx, float cy, float r, Color c, float w = 2.5f) {
    g_animating = true;
    float a = (float)std::fmod(g_time * 400.0, 360.0);
    Pen p(c, w); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    g.DrawArc(&p, cx - r, cy - r, r * 2, r * 2, a, 110 + 60 * (float)std::sin(g_time * 3));
}
static void Pulse(Graphics& g, float cx, float cy, float r, Color c) {
    g_animating = true;
    for (int k = 0; k < 2; k++) {
        float ph = (float)std::fmod(g_time * 0.8 + k * 0.5, 1.0);
        RingC(g, cx, cy, r + ph * r * 1.5f, CA(c, (int)(210 * (1 - ph))), 2.5f);
    }
    Dot(g, cx, cy, r * 0.8f, CA(c, 80));
    Dot(g, cx, cy, r * 0.38f, CA(c, 230));
}
static void Badge(Graphics& g, float cx, float cy, const std::wstring& t, float r = 12) {
    RectF rr(cx - r, cy - r, r * 2, r * 2);
    auto br = Grad(rr, C(K_A1), C(K_A2));
    GraphicsPath p; p.AddEllipse(rr);
    g.FillPath(br.get(), &p);
    RingC(g, cx, cy, r, C(0xFFFFFF, 200), 1.5f);
    Txt(g, t, RectF(rr.X, rr.Y + 0.5f, rr.Width, rr.Height), F(r * 1.05f, FB), C(0xFFFFFF), 1, 1, false);
}
static std::wstring FmtRate(float kbps) {
    wchar_t b[64];
    if (kbps >= 1024) swprintf(b, 64, L"%.1f MB/s", kbps / 1024.f);
    else swprintf(b, 64, L"%.0f KB/s", kbps);
    return b;
}
static std::wstring FmtBytes(double bytes) {
    wchar_t b[64];
    if (bytes >= 1073741824.0) swprintf(b, 64, L"%.2f GB", bytes / 1073741824.0);
    else if (bytes >= 1048576.0) swprintf(b, 64, L"%.1f MB", bytes / 1048576.0);
    else swprintf(b, 64, L"%.0f KB", bytes / 1024.0);
    return b;
}

// ---------------------------------------------------------------- interaction (immediate mode)
struct Hit { RectF r; std::string id; std::function<void()> click; std::function<void(float)> drag; RectF track; };
static std::vector<Hit> g_hits;
static std::string g_hot, g_down, g_dragId;
static std::function<void(float)> g_dragFn;
static RectF g_dragTrack;
static std::map<std::string, float> g_anim;

static float Anim(const std::string& id, float target, float speed = 0.22f) {
    float& v = g_anim[id];
    v += (target - v) * speed;
    if (std::fabs(target - v) < 0.004f) v = target; else g_animating = true;
    return v;
}
static void AddHit(RectF r, const std::string& id, std::function<void()> fn) { g_hits.push_back({ r, id, std::move(fn), nullptr, RectF() }); }

enum { BTN_PRIMARY, BTN_SECOND, BTN_GHOST, BTN_DANGER, BTN_BRAVE, BTN_SUCCESS };
static void Button(Graphics& g, const std::string& id, RectF r, const std::wstring& label, int style,
                   std::function<void()> fn, const wchar_t* icon = nullptr, bool enabled = true, float fpx = 14.5f) {
    float h = Anim("hv:" + id, (enabled && g_hot == id) ? 1.f : 0.f);
    RectF rr = r;
    if (enabled && g_down == id && g_hot == id) rr.Inflate(-1.5f, -1.5f);
    float rad = r.Height / 2;
    Color txt = C(0xFFFFFF);
    if (!enabled) {
        FillRR(g, rr, rad, C(0x1C2340)); txt = C(K_DIM);
    } else if (style == BTN_SECOND) {
        FillRR(g, rr, rad, Mix(C(0x1A2140), C(0x262F5C), h));
        StrokeRR(g, rr, rad, Mix(C(0x2E3860), C(K_A1), h), 1.2f);
        txt = C(K_TEXT);
    } else if (style == BTN_GHOST) {
        FillRR(g, rr, rad, C(0xFFFFFF, (int)(16 * h)));
        txt = Mix(C(0xAEB6D3), C(0xFFFFFF), h);
    } else {
        Color a, b;
        if (style == BTN_PRIMARY)      { a = C(K_A1);   b = C(K_A2); }
        else if (style == BTN_BRAVE)   { a = C(K_BRAVE); b = C(0xFF9A3D); }
        else if (style == BTN_SUCCESS) { a = C(0x10B981); b = C(K_GREEN); }
        else                           { a = C(0xE11D48); b = C(K_RED); }
        for (int i = 1; i <= 5; i++) { RectF gr = rr; gr.Inflate(i * 2.f, i * 2.f); FillRR(g, gr, rad + i * 2, CA(a, (int)((10 + 16 * h) * (6 - i) / 5))); }
        auto br = Grad(rr, Mix(a, C(0xFFFFFF), 0.14f * h), Mix(b, C(0xFFFFFF), 0.14f * h));
        FillRR(g, rr, rad, *br);
        FillRR(g, RectF(rr.X + 3, rr.Y + 1.5f, rr.Width - 6, rr.Height * 0.48f), rad, C(0xFFFFFF, 26));
    }
    Font* f = F(fpx, FS);
    float tw = Meas(g, label, f).Width;
    float iw = icon ? fpx + 9 : 0;
    float x = rr.X + (rr.Width - tw - iw) / 2;
    if (icon) Ico(g, icon, x + fpx / 2, rr.Y + rr.Height / 2 + 0.5f, fpx, txt);
    Txt(g, label, RectF(x + iw, rr.Y, tw + 6, rr.Height), f, txt, 0, 1, false);
    if (enabled) AddHit(r, id, std::move(fn));
}
static void Toggle(Graphics& g, const std::string& id, float x, float y, bool* v, bool enabled = true) {
    float t = Anim("tg:" + id, *v ? 1.f : 0.f, 0.3f);
    float h = Anim("hv:" + id, g_hot == id ? 1.f : 0.f);
    RectF r(x, y, 46, 26);
    FillRR(g, r, 13, C(0x2A3459));
    if (t > 0.01f) { auto br = Grad(r, CA(C(K_A1), (int)(255 * t)), CA(C(K_A2), (int)(255 * t))); FillRR(g, r, 13, *br); }
    StrokeRR(g, r, 13, C(0xFFFFFF, (int)(25 + 40 * h)), 1);
    Dot(g, x + 13 + t * 20, y + 13, 9.5f, enabled ? C(0xFFFFFF) : C(0x8C96B5));
    if (enabled) { RectF hr = r; hr.Inflate(6, 6); AddHit(hr, id, [v] { *v = !*v; }); }
}
static void Slider(Graphics& g, const std::string& id, RectF track, float* v) {
    float h = Anim("hv:" + id, (g_hot == id || g_dragId == id) ? 1.f : 0.f);
    float cy = track.Y + track.Height / 2;
    FillRR(g, RectF(track.X, cy - 4, track.Width, 8), 4, C(0x2A3459));
    RectF fill(track.X, cy - 4, std::max(8.f, track.Width * *v), 8);
    auto br = Grad(fill, C(K_BRAVE), C(0xFF9A3D));
    FillRR(g, fill, 4, *br);
    float kx = track.X + track.Width * *v;
    Dot(g, kx, cy, 15 + 3 * h, C(K_BRAVE, 50));
    Dot(g, kx, cy, 11, C(0xFFFFFF));
    Dot(g, kx, cy, 5, C(K_BRAVE));
    RectF hr = track; hr.Inflate(14, 14);
    g_hits.push_back({ hr, id, nullptr, [v](float t) { *v = std::clamp(t, 0.f, 1.f); }, track });
}

// ---------------------------------------------------------------- system helpers
static std::wstring Expand(const wchar_t* s) { wchar_t b[MAX_PATH * 2]; ExpandEnvironmentStringsW(s, b, MAX_PATH * 2); return b; }
static bool FileExists(const std::wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static std::string ReadFileStr(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    std::string s; char buf[65536]; DWORD n = 0;
    while (ReadFile(h, buf, sizeof(buf), &n, nullptr) && n > 0) s.append(buf, n);
    CloseHandle(h);
    return s;
}
static std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static bool RegDw(HKEY root, const wchar_t* path, const wchar_t* name, DWORD& out) {
    DWORD sz = sizeof(DWORD);
    return RegGetValueW(root, path, name, RRF_RT_REG_DWORD, nullptr, &out, &sz) == ERROR_SUCCESS;
}
static bool RegIs(HKEY root, const wchar_t* path, const wchar_t* name, DWORD want) { DWORD v = 0; return RegDw(root, path, name, v) && v == want; }
static std::wstring DataDir() { return Expand(L"%ProgramData%\\SuperFastGo"); }
static std::wstring ExePath() { wchar_t b[MAX_PATH]; GetModuleFileNameW(nullptr, b, MAX_PATH); return b; }
static std::wstring FirstExisting(std::initializer_list<const wchar_t*> list) {
    for (auto p : list) { std::wstring e = Expand(p); if (FileExists(e)) return e; }
    return {};
}
static std::wstring BravePath() {
    return FirstExisting({ L"%ProgramFiles%\\BraveSoftware\\Brave-Browser\\Application\\brave.exe",
                           L"%ProgramFiles(x86)%\\BraveSoftware\\Brave-Browser\\Application\\brave.exe",
                           L"%LOCALAPPDATA%\\BraveSoftware\\Brave-Browser\\Application\\brave.exe" });
}
static std::wstring DetectBrowsers() {
    std::wstring r;
    auto add = [&](const wchar_t* name, std::initializer_list<const wchar_t*> paths) {
        if (!FirstExisting(paths).empty()) { if (!r.empty()) r += L", "; r += name; }
    };
    add(L"Chrome", { L"%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe", L"%ProgramFiles(x86)%\\Google\\Chrome\\Application\\chrome.exe", L"%LOCALAPPDATA%\\Google\\Chrome\\Application\\chrome.exe" });
    add(L"Edge", { L"%ProgramFiles(x86)%\\Microsoft\\Edge\\Application\\msedge.exe", L"%ProgramFiles%\\Microsoft\\Edge\\Application\\msedge.exe" });
    add(L"Firefox", { L"%ProgramFiles%\\Mozilla Firefox\\firefox.exe", L"%ProgramFiles(x86)%\\Mozilla Firefox\\firefox.exe" });
    if (!BravePath().empty()) { if (!r.empty()) r += L", "; r += L"Brave"; }
    add(L"Opera", { L"%LOCALAPPDATA%\\Programs\\Opera\\launcher.exe", L"%LOCALAPPDATA%\\Programs\\Opera GX\\launcher.exe" });
    add(L"Vivaldi", { L"%LOCALAPPDATA%\\Vivaldi\\Application\\vivaldi.exe", L"%ProgramFiles%\\Vivaldi\\Application\\vivaldi.exe" });
    return r.empty() ? L"no browsers found yet" : r;
}

// ---------- live network meter
static std::vector<float> g_downS(120, 0.f), g_upS(120, 0.f);
static ULONG64 g_lastIn = 0, g_lastOut = 0;
static double g_sessIn = 0, g_sessOut = 0;
static bool g_haveLast = false;
static void SampleNet() {
    PMIB_IF_TABLE2 t = nullptr;
    if (GetIfTable2(&t) != NO_ERROR) return;
    ULONG64 in = 0, out = 0;
    for (ULONG i = 0; i < t->NumEntries; i++) {
        auto& r = t->Table[i];
        if (r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface) continue;
        if (r.OperStatus != IfOperStatusUp) continue;
        in += r.InOctets; out += r.OutOctets;
    }
    FreeMibTable(t);
    if (g_haveLast) {
        double di = in >= g_lastIn ? (double)(in - g_lastIn) : 0, dout = out >= g_lastOut ? (double)(out - g_lastOut) : 0;
        g_sessIn += di; g_sessOut += dout;
        g_downS.erase(g_downS.begin()); g_downS.push_back((float)(di / 1024.0));
        g_upS.erase(g_upS.begin());     g_upS.push_back((float)(dout / 1024.0));
    }
    g_lastIn = in; g_lastOut = out; g_haveLast = true;
}

// ---------- connection detection
struct Conn { bool link = false, internet = false; int type = 0; std::wstring name, adapter; };   // type 1 wifi 2 usb-phone 3 cable 4 other
static Conn g_conn;
static bool g_connChecked = false;
static std::wstring WifiSsid() {
    HANDLE h = nullptr; DWORD ver = 0; std::wstring ssid;
    if (WlanOpenHandle(2, nullptr, &ver, &h) != ERROR_SUCCESS) return ssid;
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(h, nullptr, &list) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < list->dwNumberOfItems && ssid.empty(); i++) {
            auto& ii = list->InterfaceInfo[i];
            if (ii.isState != wlan_interface_state_connected) continue;
            DWORD sz = 0; PWLAN_CONNECTION_ATTRIBUTES ca = nullptr; WLAN_OPCODE_VALUE_TYPE vt;
            if (WlanQueryInterface(h, &ii.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &sz, (PVOID*)&ca, &vt) == ERROR_SUCCESS && ca) {
                auto& s = ca->wlanAssociationAttributes.dot11Ssid;
                ssid = Widen(std::string((const char*)s.ucSSID, s.uSSIDLength));
                WlanFreeMemory(ca);
            }
        }
        WlanFreeMemory(list);
    }
    WlanCloseHandle(h, nullptr);
    return ssid;
}
static const GUID kCLSID_NLM = { 0xDCB00C01, 0x570F, 0x4A9B, { 0x8D, 0x69, 0x19, 0x9F, 0xDB, 0xA5, 0x72, 0x3B } };
static const GUID kIID_NLM   = { 0xDCB00000, 0x570F, 0x4A9B, { 0x8D, 0x69, 0x19, 0x9F, 0xDB, 0xA5, 0x72, 0x3B } };
static void CheckConn() {
    Conn c;
    ULONG sz = 32000;
    std::vector<BYTE> buf(sz);
    ULONG fl = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, fl, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
    if (rc == ERROR_BUFFER_OVERFLOW) { buf.resize(sz); rc = GetAdaptersAddresses(AF_UNSPEC, fl, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz); }
    int best = 0;
    if (rc == NO_ERROR) {
        for (auto a = (PIP_ADAPTER_ADDRESSES)buf.data(); a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || !a->FirstGatewayAddress) continue;
            std::wstring d = a->Description ? a->Description : L"";
            std::wstring dl = d; for (auto& ch : dl) ch = (wchar_t)towlower(ch);
            int t = 4, score = 1;
            if (dl.find(L"ndis") != std::wstring::npos || dl.find(L"apple mobile device") != std::wstring::npos ||
                dl.find(L"android") != std::wstring::npos || dl.find(L"usb") != std::wstring::npos) { t = 2; score = 4; }
            else if (a->IfType == IF_TYPE_IEEE80211) { t = 1; score = 3; }
            else if (a->IfType == IF_TYPE_ETHERNET_CSMACD) { t = 3; score = 2; }
            if (score > best) { best = score; c.type = t; c.adapter = d; c.link = true; c.name = a->FriendlyName ? a->FriendlyName : L""; }
        }
    }
    if (c.type == 1) { auto s = WifiSsid(); if (!s.empty()) c.name = s; }
    INetworkListManager* nlm = nullptr;
    if (SUCCEEDED(CoCreateInstance(kCLSID_NLM, nullptr, CLSCTX_ALL, kIID_NLM, (void**)&nlm)) && nlm) {
        VARIANT_BOOL b = VARIANT_FALSE;
        if (SUCCEEDED(nlm->IsConnectedToInternet(&b))) c.internet = (b == VARIANT_TRUE);
        nlm->Release();
    } else c.internet = c.link;
    g_conn = c; g_connChecked = true;
}

// ---------- health check (all readable without admin rights)
struct HealthItem { std::wstring name, detail; int state; };   // 1 ok, 0 needs repair, -1 not used
static std::vector<HealthItem> g_health;
static bool g_applied = false;
static int  g_healthBad = 0;
static std::wstring g_browsers;
static std::wstring g_bravePath;
static void CheckHealth() {
    g_health.clear();
    std::wstring dd = DataDir();
    g_applied = FileExists(dd + L"\\backup.clixml");
    auto add = [](const wchar_t* n, bool ok, const wchar_t* okText, const wchar_t* badText) { g_health.push_back({ n, ok ? okText : badText, ok ? 1 : 0 }); };
    add(L"Metered connections", RegIs(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\DefaultMediaCost", L"WiFi", 2), L"Wi-Fi & USB count as metered", L"Not metered");
    add(L"Update sharing", RegIs(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeliveryOptimization", L"DODownloadMode", 0), L"No uploads to other PCs", L"Sharing is on");
    add(L"Background apps", RegIs(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\AppPrivacy", L"LetAppsRunInBackground", 2), L"Blocked", L"Allowed");
    add(L"Telemetry", RegIs(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\DiagTrack", L"Start", 4), L"Stopped", L"Running");
    if (FileExists(dd + L"\\blocklist.txt")) {
        bool on = ReadFileStr(Expand(L"%SystemRoot%\\System32\\drivers\\etc\\hosts")).find("SuperFastGo ad block") != std::string::npos;
        add(L"Ad & tracker block", on, L"Active for the whole PC", L"Removed");
    } else g_health.push_back({ L"Ad & tracker block", L"Not turned on", -1 });
    std::string last = ReadFileStr(dd + L"\\last-run.txt");
    if (!last.empty()) { std::wstring w = Widen(last.substr(0, 16)); g_health.push_back({ L"Auto-repair", L"Last check " + w, 1 }); }
    else g_health.push_back({ L"Auto-repair", g_applied ? L"Has not run yet" : L"Not installed", g_applied ? 0 : -1 });
    g_bravePath = BravePath();
    if (!g_bravePath.empty()) add(L"Brave low-data lock", RegIs(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\BraveSoftware\\Brave", L"NetworkPredictionOptions", 2), L"Locked", L"Not locked yet");
    else g_health.push_back({ L"Brave low-data lock", L"Brave not installed", -1 });
    g_healthBad = 0;
    if (g_applied) for (auto& h : g_health) if (h.state == 0 && h.name != L"Brave low-data lock") g_healthBad++;
}

// ---------- check-up at sign-in (HKCU Run, no admin needed)
static const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static bool CheckupEnabled() { return RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"SuperFastGo", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS; }
static void SetCheckup(bool on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) { std::wstring v = L"\"" + ExePath() + L"\" --checkup"; RegSetValueExW(k, L"SuperFastGo", 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * 2)); }
    else RegDeleteValueW(k, L"SuperFastGo");
    RegCloseKey(k);
}

// ---------- running the embedded PowerShell scripts (elevated, hidden, progress via log file)
enum { RUN_ENABLE = 1, RUN_UNDO = 2, RUN_BRAVE = 3 };
struct Runner {
    HANDLE proc = nullptr; int kind = 0; bool started = false, done = false, ok = false;
    std::wstring log;
    std::map<std::string, int> st;            // 1 running 2 ok 3 warn 4 fail
    std::map<std::string, std::wstring> msg;
    std::vector<std::wstring> logs;
};
static Runner g_run;
static bool g_optHosts = true, g_optPersist = true, g_optUpdaters = false, g_optCheckup = true;

static std::wstring TempDir() { wchar_t b[MAX_PATH]; GetTempPathW(MAX_PATH, b); std::wstring d = std::wstring(b) + L"SuperFastGo"; CreateDirectoryW(d.c_str(), nullptr); return d; }
static bool Extract(int id, const std::wstring& path) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10) /*RT_RCDATA*/);
    if (!r) return false;
    HGLOBAL hg = LoadResource(nullptr, r); DWORD sz = SizeofResource(nullptr, r);
    const void* p = LockResource(hg);
    if (!p) return false;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; BOOL ok = WriteFile(h, p, sz, &w, nullptr);
    CloseHandle(h);
    return ok && w == sz;
}
static std::wstring UserSid() {
    HANDLE tok; std::wstring r;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return r;
    DWORD sz = 0; GetTokenInformation(tok, TokenUser, nullptr, 0, &sz);
    std::vector<BYTE> b(sz);
    if (GetTokenInformation(tok, TokenUser, b.data(), sz, &sz)) {
        LPWSTR s = nullptr;
        if (ConvertSidToStringSidW(((TOKEN_USER*)b.data())->User.Sid, &s)) { r = s; LocalFree(s); }
    }
    CloseHandle(tok);
    return r;
}
static bool StartRun(int kind) {
    if (g_run.proc) return false;
    // Always say exactly what will change before touching the system, and ask first.
    if (kind == RUN_ENABLE) {
        std::wstring m =
            L"SuperFast Go will now change these Windows settings to save mobile data:\n\n"
            L"  \u2022  Mark Wi-Fi, hotspot and USB connections as metered\n"
            L"  \u2022  Turn off Windows Update sharing (peer-to-peer upload)\n"
            L"  \u2022  Turn off Microsoft Store automatic app updates\n"
            L"  \u2022  Turn off telemetry, Widgets/News, Spotlight, Copilot and web results in Start\n"
            L"  \u2022  Block apps from using the internet in the background\n"
            L"  \u2022  Stop OneDrive and other sync/updater apps from starting by themselves\n"
            L"  \u2022  Put installed browsers into low-data mode (browser policies + shortcut flags)\n";
        if (g_optHosts)     m += L"  \u2022  Block ads and trackers in the Windows hosts file (downloads a 3 MB list from GitHub)\n";
        if (g_optPersist)   m += L"  \u2022  Install a hidden task that re-applies these settings at start-up and on new networks\n";
        if (g_optUpdaters)  m += L"  \u2022  Pause Chrome/Edge/Brave and Office background updaters\n";
        m += L"\nEvery original setting is backed up first. You can undo everything at any time from the Dashboard "
             L"(\"Undo everything\").\n\nWindows will ask for Administrator permission next. Continue?";
        if (MessageBoxW(g_hwnd, m.c_str(), L"SuperFast Go \u2014 changes to your PC", MB_YESNO | MB_ICONINFORMATION | MB_DEFBUTTON1) != IDYES) return false;
    } else if (kind == RUN_BRAVE) {
        if (MessageBoxW(g_hwnd, L"SuperFast Go will add Brave browser policies that turn off page preloading, autoplay, search suggestions, "
                                L"Rewards, Wallet, VPN, Leo AI, Brave News and usage pings, and will add low-data flags to Brave shortcuts.\n\n"
                                L"You can undo this from the Dashboard (\"Undo everything\").\n\nContinue?",
                        L"SuperFast Go \u2014 changes to Brave", MB_YESNO | MB_ICONINFORMATION) != IDYES) return false;
    }
    int res = kind == RUN_ENABLE ? IDR_ENABLE : kind == RUN_UNDO ? IDR_UNDO : IDR_BRAVE;
    const wchar_t* name = kind == RUN_ENABLE ? L"Enable-LowDataMode.ps1" : kind == RUN_UNDO ? L"Undo-LowDataMode.ps1" : L"Lock-Brave.ps1";
    std::wstring dir = TempDir(), script = dir + L"\\" + name, log = dir + L"\\run.log";
    if (!Extract(res, script)) { MessageBoxW(g_hwnd, L"Could not prepare the script in the TEMP folder.", L"SuperFast Go", MB_ICONERROR); return false; }
    DeleteFileW(log.c_str());
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring ps = std::wstring(sys) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring args = L"/c \"\"" + ps + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + script + L"\"";
    if (kind == RUN_ENABLE) {
        std::wstring sid = UserSid();
        if (!sid.empty()) args += L" -UserSid " + sid;
        if (!g_optHosts) args += L" -NoHostsBlock";
        if (!g_optPersist) args += L" -NoPersist";
        if (g_optUpdaters) args += L" -PauseBrowserUpdaters";
    }
    args += L" > \"" + log + L"\" 2>&1\"";
    std::wstring cmd = std::wstring(sys) + L"\\cmd.exe";
    SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = g_hwnd; sei.lpVerb = L"runas"; sei.lpFile = cmd.c_str(); sei.lpParameters = args.c_str(); sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        if (GetLastError() == ERROR_CANCELLED)
            MessageBoxW(g_hwnd, L"Windows permission was not given, so nothing was changed.\n\nClick the button again and choose \"Yes\" when Windows asks.", L"SuperFast Go", MB_ICONINFORMATION);
        return false;
    }
    g_run = Runner();
    g_run.proc = sei.hProcess; g_run.kind = kind; g_run.log = log; g_run.started = true;
    return true;
}
static void PollRun() {
    if (!g_run.started) return;
    std::string s = ReadFileStr(g_run.log);
    size_t pos = 0;
    g_run.logs.clear();
    while (pos < s.size()) {
        size_t e = s.find('\n', pos);
        std::string line = s.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        pos = (e == std::string::npos) ? s.size() : e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t k;
        if ((k = line.find("STEP|")) != std::string::npos) {
            std::string rest = line.substr(k + 5);
            size_t a = rest.find('|'); if (a == std::string::npos) continue;
            size_t b = rest.find('|', a + 1); if (b == std::string::npos) continue;
            std::string id = rest.substr(0, a), stt = rest.substr(a + 1, b - a - 1);
            int v = stt == "RUN" ? 1 : stt == "OK" ? 2 : stt == "WARN" ? 3 : 4;
            g_run.st[id] = v; g_run.msg[id] = Widen(rest.substr(b + 1));
        } else if ((k = line.find("LOG|")) != std::string::npos) {
            g_run.logs.push_back(Widen(line.substr(k + 4)));
        } else if (line.find("DONE|") != std::string::npos) {
            g_run.ok = true;
        }
    }
    if (g_run.proc && WaitForSingleObject(g_run.proc, 0) == WAIT_OBJECT_0) {
        CloseHandle(g_run.proc); g_run.proc = nullptr; g_run.done = true;
        for (auto& kv : g_run.st) if (kv.second == 1) kv.second = g_run.ok ? 2 : 4;
        CheckHealth();
        if (g_run.kind == RUN_ENABLE && g_run.ok) SetCheckup(g_optCheckup);
        if (g_run.kind == RUN_UNDO && g_run.ok) { SetCheckup(false); g_optCheckup = false; }
    }
}

// ---------- Brave install (winget, one click) ----------
static HANDLE g_braveProc = nullptr;
static bool   g_braveTried = false;
static void OpenUrl(const wchar_t* u) { ShellExecuteW(nullptr, L"open", u, nullptr, nullptr, SW_SHOWNORMAL); }
static void InstallBrave() {
    std::wstring wg = Expand(L"%LOCALAPPDATA%\\Microsoft\\WindowsApps\\winget.exe");
    if (!FileExists(wg)) { OpenUrl(L"https://brave.com/download/"); return; }
    std::wstring cmd = L"\"" + wg + L"\" install -e --id Brave.Brave --accept-source-agreements --accept-package-agreements --silent";
    STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        g_braveProc = pi.hProcess; CloseHandle(pi.hThread); g_braveTried = true;
    } else OpenUrl(L"https://brave.com/download/");
}

// ================================================================ app state & navigation
enum { P_WELCOME, P_CHOOSE, P_TUTORIAL, P_CHECK, P_OPTIMIZE, P_BRAVE, P_DASH, P_COUNT };
static int    g_page = 0, g_maxPage = 0;
static double g_pageStart = 0;
static int    g_method = 0, g_os = 0, g_tut = 0, g_answer = -1;
static float  g_browse = 0.24f;
static bool   g_checkupMode = false;

static void Go(int p) {
    p = std::clamp(p, 0, P_COUNT - 1);
    g_page = p; g_maxPage = std::max(g_maxPage, p); g_pageStart = g_time;
    for (auto it = g_anim.begin(); it != g_anim.end();) { if (it->first.rfind("in:", 0) == 0) it = g_anim.erase(it); else ++it; }
    if (p == P_CHECK || p == P_DASH) CheckConn();
    if (p == P_DASH || p == P_BRAVE) CheckHealth();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ================================================================ illustrations
struct PhoneScope {
    Graphics& g; GraphicsState st; RectF scr, full;
    PhoneScope(Graphics& gg, RectF r, bool ios, int bg = 0) : g(gg) {
        for (int i = 0; i < 8; i++) { RectF s = r; s.Inflate(i * 1.5f, i * 1.5f); s.Y += 12; FillRR(g, s, 36 + i * 1.5f, C(0x000000, 12)); }
        auto fr = Grad(r, C(0x4A5578), C(0x161B2C));
        FillRR(g, r, 34, *fr);
        RectF in = r; in.Inflate(-2, -2); FillRR(g, in, 32, C(0x0B0E17));
        full = r; full.Inflate(-8, -8);
        GraphicsPath p; RRPath(p, full, 26);
        st = g.Save();
        g.SetClip(&p, CombineModeIntersect);
        if (bg == 0) { SolidBrush b(C(0xF2F4F9)); g.FillRectangle(&b, full); }
        else if (bg == 1) {
            auto b2 = Grad(full, C(0x6366F1), C(0xEC4899), true); g.FillRectangle(b2.get(), full);
            Glow(g, full.X + full.Width * 0.2f, full.Y + full.Height * 0.8f, full.Width * 0.8f, full.Width * 0.8f, C(0x22D3EE, 150));
        } else { SolidBrush b(C(0x111827)); g.FillRectangle(&b, full); }
        Color tc = bg == 0 ? C(0x111827) : C(0xFFFFFF);
        Txt(g, L"9:41", RectF(full.X + 18, full.Y + 5, 50, 18), F(10.5f, FB), tc, 0, 1, false);
        float sx = full.GetRight() - 62;
        if (full.Width > 150) {
            for (int i = 0; i < 4; i++) { SolidBrush b(tc); g.FillRectangle(&b, sx + i * 4.f, full.Y + 18 - (i + 1) * 2.5f, 2.6f, (i + 1) * 2.5f); }
            Txt(g, L"4G", RectF(sx + 18, full.Y + 5, 18, 18), F(9, FB), tc, 0, 1, false);
        }
        RectF bat(full.GetRight() - 30, full.Y + 10, 16, 8);
        StrokeRR(g, bat, 2, tc, 1); FillRR(g, RectF(bat.X + 1.5f, bat.Y + 1.5f, 10, 5), 1, tc);
        if (ios) FillRR(g, RectF(full.X + full.Width / 2 - 30, full.Y + 6, 60, 17), 9, C(0x000000));
        else Dot(g, full.X + full.Width / 2, full.Y + 14, 5, C(0x000000));
        scr = RectF(full.X, full.Y + 28, full.Width, full.Height - 28);
    }
    ~PhoneScope() { g.Restore(st); }
};
static void MiniSwitch(Graphics& g, float x, float y, bool on, bool ios) {
    RectF r(x, y, 34, 20);
    FillRR(g, r, 10, on ? (ios ? C(0x34C759) : C(0x6D5BFF)) : C(0xC9CED8));
    Dot(g, on ? x + 24 : x + 10, y + 10, 8, C(0xFFFFFF));
}
struct PRow { const wchar_t* ic; uint32_t col; std::wstring t, s; int right; };   // right: 0 chevron 1 on 2 off 3 none
static void ArtList(Graphics& g, RectF a, bool ios, const std::wstring& title, bool back, const std::vector<PRow>& rows, int hl) {
    RectF ph(a.X + (a.Width - 236) / 2, a.Y + 14, 236, 440);
    float pulseX = 0, pulseY = 0;
    {
        PhoneScope ps(g, ph, ios);
        RectF s = ps.scr;
        float y = s.Y + 4;
        if (back) Ico(g, L"\uE72B", s.X + 20, y + 14, 12, ios ? C(0x007AFF) : C(0x1F2937));
        if (ios && !back) Txt(g, title, RectF(s.X + 16, y + 2, s.Width - 20, 30), F(22, FB), C(0x111827), 0, 1, false);
        else Txt(g, title, RectF(s.X + (back ? 38 : 16), y + 2, s.Width - 50, 26), F(16, FS), C(0x111827), ios ? 1 : 0, 1, false);
        y += 40;
        if (!ios && !back) {
            FillRR(g, RectF(s.X + 12, y, s.Width - 24, 30), 15, C(0xE4E8F1));
            Ico(g, L"\uE721", s.X + 30, y + 15, 10, C(0x6B7280));
            Txt(g, L"Search settings", RectF(s.X + 44, y, 140, 30), F(11), C(0x6B7280), 0, 1, false);
            y += 42;
        }
        if (ios) { FillRR(g, RectF(s.X + 10, y - 4, s.Width - 20, rows.size() * 44.f + 8), 12, C(0xFFFFFF)); }
        for (size_t i = 0; i < rows.size(); i++) {
            const PRow& r = rows[i];
            RectF row(s.X + 12, y, s.Width - 24, 42);
            if ((int)i == hl) { FillRR(g, row, 12, C(K_A1, 40)); StrokeRR(g, row, 12, C(K_A1), 1.6f); }
            float ix = row.X + 18, iy = row.Y + 21;
            if (ios) { FillRR(g, RectF(ix - 12, iy - 12, 24, 24), 6, C(r.col)); Ico(g, r.ic, ix, iy, 12, C(0xFFFFFF)); }
            else { Dot(g, ix, iy, 13, CA(C(r.col), 40)); Ico(g, r.ic, ix, iy, 12, C(r.col)); }
            float tx = row.X + 40, tw = row.Width - 40 - (r.right == 1 || r.right == 2 ? 44 : 22);
            if (r.s.empty()) Txt(g, r.t, RectF(tx, row.Y, tw, 42), F(12.5f, FS), C(0x111827), 0, 1, false);
            else {
                Txt(g, r.t, RectF(tx, row.Y + 5, tw, 18), F(12.5f, FS), C(0x111827), 0, 1, false);
                Txt(g, r.s, RectF(tx, row.Y + 22, tw, 16), F(10.5f), C(0x6B7280), 0, 1, false);
            }
            if (r.right == 0) Ico(g, L"\uE76C", row.GetRight() - 12, iy, 9, C(0x9CA3AF));
            if (r.right == 1 || r.right == 2) MiniSwitch(g, row.GetRight() - 42, iy - 10, r.right == 1, ios);
            if ((int)i == hl) { pulseX = (r.right == 1 || r.right == 2) ? row.GetRight() - 18 : row.X + row.Width * 0.62f; pulseY = iy; }
            y += 46;
            if (ios && i + 1 < rows.size()) Line(g, row.X + 40, y - 3, row.GetRight(), y - 3, C(0xE5E7EB), 1);
        }
    }
    if (hl >= 0) Pulse(g, pulseX, pulseY, 11, C(K_A1));
}
static void ArtQuick(Graphics& g, RectF a) {
    RectF ph(a.X + (a.Width - 236) / 2, a.Y + 14, 236, 440);
    float gx = 0, gy = 0;
    {
        PhoneScope ps(g, ph, false, 1);
        RectF f = ps.full;
        RectF pan(f.X, f.Y, f.Width, 270);
        FillRR(g, pan, 24, C(0x1C2030, 245));
        Txt(g, L"9:41", RectF(f.X + 18, f.Y + 26, 120, 40), F(30, FS), C(0xFFFFFF), 0, 1, false);
        Txt(g, L"Mon, 14 Dec", RectF(f.X + 20, f.Y + 64, 120, 18), F(11), C(0xC7CBDA), 0, 1, false);
        gx = f.GetRight() - 28; gy = f.Y + 46;
        Ico(g, L"\uE713", gx, gy, 15, C(0xFFFFFF));
        struct T { const wchar_t* ic; const wchar_t* n; bool on; };
        T tiles[] = { { L"\uE701", L"Wi-Fi", true }, { L"\uE702", L"Bluetooth", false }, { L"\uEC27", L"Data", true },
                      { L"\uE704", L"Hotspot", false }, { L"\uE754", L"Flashlight", false }, { L"\uE709", L"Airplane", false } };
        float tw = (f.Width - 36) / 2;
        for (int i = 0; i < 6; i++) {
            RectF t(f.X + 12 + (i % 2) * (tw + 12), f.Y + 96 + (i / 2) * 52.f, tw, 42);
            FillRR(g, t, 21, tiles[i].on ? C(0xA5B4FC) : C(0x2C3144));
            Ico(g, tiles[i].ic, t.X + 22, t.Y + 21, 11, tiles[i].on ? C(0x1E1B4B) : C(0xE5E7EB));
            Txt(g, tiles[i].n, RectF(t.X + 38, t.Y, t.Width - 40, t.Height), F(10.5f, FS), tiles[i].on ? C(0x1E1B4B) : C(0xE5E7EB), 0, 1, false);
        }
        FillRR(g, RectF(f.X + f.Width / 2 - 20, pan.GetBottom() - 12, 40, 4), 2, C(0x6B7280));
        // swipe hint
        float sx = f.X + f.Width / 2, sy = pan.GetBottom() + 30;
        float ph2 = (float)std::fmod(g_time * 0.7, 1.0);
        Dot(g, sx, sy + ph2 * 50, 14, C(0xFFFFFF, (int)(150 * (1 - ph2))));
        Ico(g, L"\uE74B", sx, sy + 72, 14, C(0xFFFFFF, 220));
        Txt(g, L"swipe down", RectF(f.X, sy + 86, f.Width, 20), F(11, FS), C(0xFFFFFF), 1, 1, false);
    }
    Pulse(g, gx, gy, 13, C(K_A2));
}
static void ArtIosHome(Graphics& g, RectF a) {
    RectF ph(a.X + (a.Width - 236) / 2, a.Y + 14, 236, 440);
    float px = 0, py = 0;
    {
        PhoneScope ps(g, ph, true, 1);
        RectF s = ps.scr;
        uint32_t cols[] = { 0x34C759, 0x0A84FF, 0xFF9F0A, 0xFF375F, 0x5E5CE6, 0x64D2FF, 0xFFD60A, 0x30D158, 0xBF5AF2, 0xFF453A, 0x0A84FF, 0x8E8E93,
                            0xFF9F0A, 0x32D74B, 0x5AC8FA, 0xFF2D55 };
        float iw = 40, gap = (s.Width - 4 * iw) / 5;
        for (int i = 0; i < 16; i++) {
            float x = s.X + gap + (i % 4) * (iw + gap), y = s.Y + 18 + (i / 4) * 70.f;
            bool settings = (i == 6);
            if (settings) {
                RectF r(x, y, iw, iw);
                auto b = Grad(r, C(0xD1D5DB), C(0x6B7280), true); FillRR(g, r, 10, *b);
                Ico(g, L"\uE713", x + iw / 2, y + iw / 2, 15, C(0x374151));
                Txt(g, L"Settings", RectF(x - 14, y + iw + 3, iw + 28, 14), F(9.5f, FS), C(0xFFFFFF), 1, 1, false);
                px = x + iw / 2; py = y + iw / 2;
            } else {
                FillRR(g, RectF(x, y, iw, iw), 10, C(cols[i]));
                FillRR(g, RectF(x + 3, y + 2, iw - 6, iw / 2 - 2), 8, C(0xFFFFFF, 40));
            }
        }
        RectF dock(s.X + 10, s.GetBottom() - 64, s.Width - 20, 54);
        FillRR(g, dock, 20, C(0xFFFFFF, 70));
        for (int i = 0; i < 4; i++) FillRR(g, RectF(dock.X + 10 + i * ((dock.Width - 20) / 4.f) + 4, dock.Y + 8, 38, 38), 10, C(cols[i + 8]));
    }
    Pulse(g, px, py, 14, C(K_A2));
}
static RectF LaptopFrame(Graphics& g, RectF scr, bool tray = true, const wchar_t* trayIcon = L"\uE701") {
    RectF bz = scr; bz.Inflate(9, 9);
    for (int i = 0; i < 6; i++) { RectF s = bz; s.Inflate(i * 2.f, i * 2.f); s.Y += 14; FillRR(g, s, 14 + i * 2.f, C(0x000000, 12)); }
    auto fb = Grad(bz, C(0x3C4566), C(0x1A1F30), true);
    FillRR(g, bz, 12, *fb);
    Dot(g, bz.X + bz.Width / 2, bz.Y + 4.5f, 1.8f, C(0x0B0E17));
    PointF base[4] = { PointF(bz.X - 26, bz.GetBottom() + 1), PointF(bz.GetRight() + 26, bz.GetBottom() + 1),
                       PointF(bz.GetRight() + 40, bz.GetBottom() + 15), PointF(bz.X - 40, bz.GetBottom() + 15) };
    LinearGradientBrush bb(PointF(0, bz.GetBottom()), PointF(0, bz.GetBottom() + 16), C(0x4B5578), C(0x23293D));
    g.FillPolygon(&bb, base, 4);
    FillRR(g, RectF(bz.X + bz.Width / 2 - 30, bz.GetBottom() + 1, 60, 5), 2.5f, C(0x1A1F30));
    auto wp = Grad(scr, C(0x1E3A8A), C(0x6D28D9));
    g.FillRectangle(wp.get(), scr);
    GraphicsState st = g.Save();
    g.SetClip(scr, CombineModeIntersect);
    Glow(g, scr.X + scr.Width * 0.3f, scr.Y + scr.Height * 0.4f, scr.Width * 0.5f, scr.Height * 0.6f, C(0x22D3EE, 90));
    g.Restore(st);
    RectF tb(scr.X, scr.GetBottom() - 20, scr.Width, 20);
    SolidBrush tbb(C(0x0F1320, 235)); g.FillRectangle(&tbb, tb);
    float cx = scr.X + scr.Width / 2 - 40;
    for (int i = 0; i < 5; i++) {
        RectF ic(cx + i * 17.f, tb.Y + 4, 12, 12);
        if (i == 0) { for (int q = 0; q < 4; q++) FillRR(g, RectF(ic.X + (q % 2) * 6.5f, ic.Y + (q / 2) * 6.5f, 5.5f, 5.5f), 1, C(0x60A5FA)); }
        else FillRR(g, ic, 3, C(i == 2 ? 0xFBBF24 : i == 3 ? 0x34D399 : 0x93C5FD, 220));
    }
    if (tray) {
        Ico(g, trayIcon, tb.GetRight() - 64, tb.Y + 10, 8, C(0xFFFFFF));
        Txt(g, L"9:41", RectF(tb.GetRight() - 40, tb.Y, 36, 20), F(9, FS), C(0xFFFFFF), 2, 1, false);
    }
    return tb;
}
static void Caption(Graphics& g, float x, float y, float w, const std::wstring& n, const std::wstring& t) {
    Badge(g, x + 12, y + 12, n, 11);
    Txt(g, t, RectF(x + 30, y + 3, w - 30, 40), F(12.5f, FS), C(K_TEXT));
}
static void ArtLaptopWifi(Graphics& g, RectF a, bool ios) {
    RectF scr(a.X + 20, a.Y + 40, a.Width - 40, 236);
    RectF tb = LaptopFrame(g, scr);
    RectF fl(scr.GetRight() - 206, scr.Y + 12, 198, tb.Y - scr.Y - 18);
    FillRR(g, fl, 10, C(0x202331, 250)); StrokeRR(g, fl, 10, C(0x3A4060), 1);
    Txt(g, L"Wi-Fi", RectF(fl.X + 12, fl.Y + 8, 100, 18), F(12, FS), C(0xFFFFFF), 0, 1, false);
    MiniSwitch(g, fl.GetRight() - 46, fl.Y + 7, true, false);
    RectF r1(fl.X + 6, fl.Y + 34, fl.Width - 12, 92);
    FillRR(g, r1, 8, C(K_A1, 60)); StrokeRR(g, r1, 8, C(K_A1), 1.4f);
    Ico(g, L"\uE701", r1.X + 16, r1.Y + 16, 10, C(0xFFFFFF));
    Txt(g, ios ? L"My iPhone" : L"Galaxy A15", RectF(r1.X + 32, r1.Y + 5, 140, 16), F(11.5f, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"Secured", RectF(r1.X + 32, r1.Y + 20, 140, 14), F(9.5f), C(0xC7CBDA), 0, 1, false);
    StrokeRR(g, RectF(r1.X + 12, r1.Y + 45, 11, 11), 2, C(0xFFFFFF), 1);
    Line(g, r1.X + 14.5f, r1.Y + 50.5f, r1.X + 17, r1.Y + 53, C(0xFFFFFF), 1.4f);
    Line(g, r1.X + 17, r1.Y + 53, r1.X + 21, r1.Y + 47.5f, C(0xFFFFFF), 1.4f);
    Txt(g, L"Connect automatically", RectF(r1.X + 28, r1.Y + 42, 150, 16), F(9.5f), C(0xFFFFFF), 0, 1, false);
    RectF cb(r1.GetRight() - 84, r1.Y + 64, 76, 22);
    auto gb = Grad(cb, C(K_A1), C(K_A2)); FillRR(g, cb, 6, *gb);
    Txt(g, L"Connect", cb, F(10.5f, FS), C(0xFFFFFF), 1, 1, false);
    const wchar_t* others[] = { L"Neighbour_5G", L"CafeNet" };
    for (int i = 0; i < 2; i++) {
        float y = r1.GetBottom() + 6 + i * 24.f;
        Ico(g, L"\uE701", fl.X + 22, y + 10, 9, C(0x8C96B5));
        Txt(g, others[i], RectF(fl.X + 38, y, 140, 20), F(10.5f), C(0x8C96B5), 0, 1, false);
    }
    Pulse(g, tb.GetRight() - 64, tb.Y + 10, 9, C(K_A2));
    Badge(g, tb.GetRight() - 64, tb.Y + 40, L"1");
    Badge(g, r1.X - 4, r1.Y + 14, L"2");
    float y = scr.GetBottom() + 46;
    Caption(g, a.X + 10, y, a.Width - 20, L"1", L"Click the Wi-Fi icon at the bottom-right corner, next to the clock.");
    Caption(g, a.X + 10, y + 46, a.Width - 20, L"2", ios ? L"Choose “My iPhone” (your phone's name), click Connect, type the password."
                                                         : L"Choose your phone's name, click Connect, type the hotspot password.");
    Caption(g, a.X + 10, y + 92, a.Width - 20, L"3", L"Wait a few seconds until it says “Connected, secured”.");
}
static void ArtLaptopUsb(Graphics& g, RectF a, bool ios) {
    RectF scr(a.X + 20, a.Y + 40, a.Width - 40, 236);
    RectF tb = LaptopFrame(g, scr, true, L"\uE839");
    RectF toast(scr.GetRight() - 214, tb.Y - 78, 206, 68);
    FillRR(g, toast, 10, C(0x202331, 250)); StrokeRR(g, toast, 10, C(0x3A4060), 1);
    Dot(g, toast.X + 24, toast.Y + 34, 14, C(K_GREEN, 50));
    Ico(g, L"\uE73E", toast.X + 24, toast.Y + 34, 12, C(K_GREEN));
    Txt(g, L"Network connected", RectF(toast.X + 46, toast.Y + 14, 150, 18), F(11.5f, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, ios ? L"iPhone USB · internet access" : L"Phone via USB · internet access", RectF(toast.X + 46, toast.Y + 33, 156, 18), F(9.5f), C(0xC7CBDA), 0, 1, false);
    Pulse(g, tb.GetRight() - 64, tb.Y + 10, 9, C(K_GREEN));
    float y = scr.GetBottom() + 46;
    Caption(g, a.X + 10, y, a.Width - 20, L"1", L"No password needed — Windows connects by itself in 5–10 seconds.");
    Caption(g, a.X + 10, y + 46, a.Width - 20, L"2", L"The network icon near the clock looks like a small screen with a cable.");
    Caption(g, a.X + 10, y + 92, a.Width - 20, L"3", L"Your phone keeps charging while you use the internet.");
}
// connector end faces
static void FaceUSBA(Graphics& g, float cx, float cy) {
    FillRR(g, RectF(cx - 27, cy - 11, 54, 22), 2, C(0xC9CED8)); FillRR(g, RectF(cx - 23, cy - 7, 46, 14), 1, C(0x111827));
    FillRR(g, RectF(cx - 23, cy - 7, 46, 6), 1, C(0x3B82F6));
}
static void FaceUSBC(Graphics& g, float cx, float cy) {
    FillRR(g, RectF(cx - 22, cy - 8, 44, 16), 8, C(0xC9CED8)); FillRR(g, RectF(cx - 19, cy - 5, 38, 10), 5, C(0x111827));
    FillRR(g, RectF(cx - 12, cy - 1.5f, 24, 3), 1.5f, C(0x9CA3AF));
}
static void FaceMicro(Graphics& g, float cx, float cy) {
    PointF o[4] = { PointF(cx - 21, cy - 7), PointF(cx + 21, cy - 7), PointF(cx + 16, cy + 7), PointF(cx - 16, cy + 7) };
    SolidBrush sb(C(0xC9CED8)); g.FillPolygon(&sb, o, 4);
    PointF in[4] = { PointF(cx - 17, cy - 4), PointF(cx + 17, cy - 4), PointF(cx + 13, cy + 4), PointF(cx - 13, cy + 4) };
    SolidBrush ib(C(0x111827)); g.FillPolygon(&ib, in, 4);
}
static void FaceLightning(Graphics& g, float cx, float cy) {
    FillRR(g, RectF(cx - 22, cy - 6, 44, 12), 5, C(0xC9CED8));
    for (int i = 0; i < 8; i++) FillRR(g, RectF(cx - 15 + i * 4.f, cy - 3.5f, 2.2f, 7), 1, C(0xE8B04B));
}
static void ArtCable(Graphics& g, RectF a, bool ios) {
    float y = a.Y + 92, lx = a.X + 18, rx = a.GetRight() - 18;
    Txt(g, L"YOUR CHARGING CABLE", RectF(a.X, a.Y + 30, a.Width, 18), F(11.5f, FB), C(K_A2), 1, 1, false);
    // cable
    Pen cp(C(0x2B3245), 11); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
    g.DrawBezier(&cp, PointF(lx + 128, y), PointF(lx + 200, y + 46), PointF(rx - 200, y + 46), PointF(rx - 128, y));
    Pen hp(C(0x8C96B5, 120), 2.5f);
    g.DrawBezier(&hp, PointF(lx + 128, y - 3), PointF(lx + 200, y + 43), PointF(rx - 200, y + 43), PointF(rx - 128, y - 3));
    // big end (USB-A)
    RectF m(lx, y - 14, 50, 28); auto mb = Grad(m, C(0xF3F4F6), C(0x9CA3AF), true); FillRR(g, m, 2, *mb);
    FillRR(g, RectF(lx + 10, y - 8, 7, 5), 1, C(0x374151)); FillRR(g, RectF(lx + 28, y - 8, 7, 5), 1, C(0x374151));
    RectF hs(lx + 48, y - 18, 70, 36); auto hb = Grad(hs, C(0x4B5563), C(0x1F2937), true); FillRR(g, hs, 9, *hb);
    FillRR(g, RectF(lx + 116, y - 9, 16, 18), 5, C(0x1F2937));
    Ico(g, L"\uE88E", hs.X + 35, y, 12, C(0xD1D5DB));
    // small end
    RectF hs2(rx - 120, y - 14, 72, 28); auto hb2 = Grad(hs2, C(0x4B5563), C(0x1F2937), true); FillRR(g, hs2, 8, *hb2);
    FillRR(g, RectF(rx - 134, y - 8, 16, 16), 5, C(0x1F2937));
    RectF tip(rx - 50, y - (ios ? 6.f : 9.f), 44, ios ? 12.f : 18.f);
    auto tb = Grad(tip, C(0xF3F4F6), C(0x9CA3AF), true); FillRR(g, tip, ios ? 3.f : 9.f, *tb);
    if (ios) for (int i = 0; i < 6; i++) FillRR(g, RectF(tip.X + 8 + i * 5.f, y - 3, 2.5f, 6), 1, C(0xE8B04B));
    else FillRR(g, RectF(tip.X + 6, y - 2, 30, 4), 2, C(0x6B7280));
    // labels
    RectF l1(a.X + 8, y + 62, 168, 52); FillRR(g, l1, 12, C(K_A1, 40)); StrokeRR(g, l1, 12, C(K_A1, 160), 1);
    Txt(g, L"BIG END", RectF(l1.X + 12, l1.Y + 7, 150, 18), F(12, FB), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"→ goes into the COMPUTER", RectF(l1.X + 12, l1.Y + 26, 156, 18), F(11.5f, FS), C(0xC4B5FD), 0, 1, false);
    RectF l2(a.GetRight() - 176, y + 62, 168, 52); FillRR(g, l2, 12, C(K_A2, 35)); StrokeRR(g, l2, 12, C(K_A2, 160), 1);
    Txt(g, L"SMALL END", RectF(l2.X + 12, l2.Y + 7, 150, 18), F(12, FB), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"→ goes into the PHONE", RectF(l2.X + 12, l2.Y + 26, 156, 18), F(11.5f, FS), C(0xA5F3FC), 0, 1, false);
    // end types
    float ty = a.Y + 236;
    Txt(g, L"Which ends do you have? Look closely at the metal tip:", RectF(a.X, ty, a.Width, 20), F(12.5f, FS), C(K_TEXT), 1, 1, false);
    float tw = (a.Width - 24) / 3;
    struct Tile { int face; const wchar_t* name; const wchar_t* desc; };
    Tile tiles[3];
    if (ios) { tiles[0] = { 3, L"Lightning", L"iPhone 5 – 14\nthin & flat" }; tiles[1] = { 1, L"USB-C", L"iPhone 15 & newer\nsmall oval" }; }
    else { tiles[0] = { 1, L"USB-C", L"most phones\nsince 2018" }; tiles[1] = { 2, L"Micro-USB", L"older Android\nphones" }; }
    tiles[2] = { 0, L"USB-A", L"computer side\nbig rectangle" };
    for (int i = 0; i < 3; i++) {
        RectF t(a.X + i * (tw + 12), ty + 30, tw, 150);
        FillRR(g, t, 14, C(0x1A2140)); StrokeRR(g, t, 14, C(K_LINE), 1);
        float cx = t.X + t.Width / 2, cy = t.Y + 44;
        Dot(g, cx, cy, 30, C(0x0B0E17));
        if (tiles[i].face == 0) FaceUSBA(g, cx, cy); else if (tiles[i].face == 1) FaceUSBC(g, cx, cy);
        else if (tiles[i].face == 2) FaceMicro(g, cx, cy); else FaceLightning(g, cx, cy);
        Txt(g, tiles[i].name, RectF(t.X, t.Y + 82, t.Width, 18), F(13, FS), C(0xFFFFFF), 1, 1, false);
        Txt(g, tiles[i].desc, RectF(t.X + 4, t.Y + 104, t.Width - 8, 40), F(11), C(K_MUTED), 1, 0);
    }
}
static void ArtPlug(Graphics& g, RectF a, bool ios) {
    RectF scr(a.X + 28, a.Y + 52, 190, 118);
    LaptopFrame(g, scr, false);
    // phone
    RectF ph(a.GetRight() - 150, a.Y + 30, 128, 250);
    float trustX = 0, trustY = 0;
    {
        PhoneScope ps(g, ph, ios, ios ? 1 : 2);
        RectF s = ps.scr;
        if (ios) {
            SolidBrush dim(C(0x000000, 90)); g.FillRectangle(&dim, ps.full);
            RectF al(s.X + 6, s.Y + 44, s.Width - 12, 120);
            FillRR(g, al, 12, C(0xF2F2F7, 245));
            Txt(g, L"Trust This Computer?", RectF(al.X + 2, al.Y + 8, al.Width - 4, 18), F(9, FB), C(0x111827), 1, 1, false);
            Txt(g, L"Your settings and data will be accessible from this computer.", RectF(al.X + 8, al.Y + 28, al.Width - 16, 36), F(8.5f), C(0x4B5563), 1, 0);
            Line(g, al.X, al.Y + 70, al.GetRight(), al.Y + 70, C(0xD1D5DB));
            Txt(g, L"Trust", RectF(al.X, al.Y + 70, al.Width, 25), F(11, FB), C(0x007AFF), 1, 1, false);
            Line(g, al.X, al.Y + 95, al.GetRight(), al.Y + 95, C(0xD1D5DB));
            Txt(g, L"Don't Trust", RectF(al.X, al.Y + 95, al.Width, 25), F(10.5f), C(0x007AFF), 1, 1, false);
            trustX = al.X + al.Width / 2 + 30; trustY = al.Y + 82;
        } else {
            Txt(g, L"9:41", RectF(s.X, s.Y + 20, s.Width, 36), F(26, FS), C(0xFFFFFF), 1, 1, false);
            RectF n(s.X + 8, s.Y + 80, s.Width - 16, 50);
            FillRR(g, n, 12, C(0x2C3144));
            Ico(g, L"\uE945", n.X + 16, n.Y + 25, 10, C(K_GREEN));
            Txt(g, L"Charging", RectF(n.X + 30, n.Y + 8, n.Width - 34, 16), F(9.5f, FS), C(0xFFFFFF), 0, 1, false);
            Txt(g, L"USB connected", RectF(n.X + 30, n.Y + 25, n.Width - 34, 16), F(8.5f), C(0xC7CBDA), 0, 1, false);
        }
    }
    if (ios) Pulse(g, trustX, trustY, 9, C(K_A2));
    // magnifier bubble of the laptop's side ports
    float bx = a.X + 112, by = a.Y + 300, br = 74;
    Line(g, scr.X - 18, scr.GetBottom() + 18, bx - 20, by - br + 6, C(0xFFFFFF, 70), 1.5f);
    Dot(g, scr.X - 18, scr.GetBottom() + 12, 5, C(0xFFFFFF, 120));
    Dot(g, bx, by, br, C(0x1B2238));
    {
        GraphicsPath cp; cp.AddEllipse(bx - br, by - br, br * 2, br * 2);
        GraphicsState st = g.Save(); g.SetClip(&cp, CombineModeIntersect);
        RectF side(bx - 90, by - 24, 180, 48); auto sb = Grad(side, C(0x5A6488), C(0x2A3048), true); g.FillRectangle(sb.get(), side);
        FillRR(g, RectF(bx - 46, by - 9, 40, 18), 2, C(0x0B0E17)); FillRR(g, RectF(bx - 44, by - 7, 36, 6), 1, C(0x3B82F6));
        FillRR(g, RectF(bx + 12, by - 6, 26, 12), 6, C(0x0B0E17));
        Txt(g, L"USB-A", RectF(bx - 56, by + 14, 60, 16), F(9.5f, FS), C(0xFFFFFF), 1, 1, false);
        Txt(g, L"USB-C", RectF(bx + 2, by + 14, 46, 16), F(9.5f, FS), C(0xFFFFFF), 1, 1, false);
        Txt(g, L"side of the laptop", RectF(bx - 70, by - 52, 140, 16), F(10, FS), C(0xA5B4FC), 1, 1, false);
        g.Restore(st);
    }
    RingC(g, bx, by, br, C(K_A2, 200), 2.5f);
    Pulse(g, bx - 26, by, 10, C(K_A2));
    // cable from phone to bubble
    Pen cp(C(0x2B3245), 8); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
    float pcx = ph.X + ph.Width / 2;
    g.DrawBezier(&cp, PointF(pcx, ph.GetBottom() + 14), PointF(pcx, ph.GetBottom() + 90), PointF(bx + 140, by + 60), PointF(bx + br - 4, by + 18));
    FillRR(g, RectF(pcx - 9, ph.GetBottom() - 2, 18, 18), 4, C(0x374151));
    Badge(g, bx - br + 4, by - br + 14, L"1");
    Badge(g, pcx + 24, ph.GetBottom() + 14, L"2");
    Caption(g, a.X + 14, a.Y + 390, a.Width - 28, L"1", L"Big end into a USB port on the side of the computer");
    Caption(g, a.X + 14, a.Y + 424, a.Width - 28, L"2", ios ? L"Small end into the iPhone, then tap “Trust”" : L"Small end into the phone's charging port");
}

// ================================================================ tutorial content
struct TStep { std::wstring title; std::vector<std::wstring> lines; std::wstring tip; std::function<void(Graphics&, RectF)> art; };
static std::vector<PRow> RowsAndroidSettings() {
    return { { L"\uE701", 0x2563EB, L"Network & internet", L"Wi-Fi, mobile, hotspot", 0 }, { L"\uE702", 0x7C3AED, L"Connected devices", L"Bluetooth", 0 },
             { L"\uE74C", 0x059669, L"Apps", L"Recent apps", 0 }, { L"\uEA8F", 0xDB2777, L"Notifications", L"", 0 },
             { L"\uE83F", 0xD97706, L"Battery", L"82%", 0 }, { L"\uE7F4", 0x0891B2, L"Display", L"", 0 } };
}
static std::vector<PRow> RowsAndroidNetwork() {
    return { { L"\uE701", 0x2563EB, L"Internet", L"Jio 4G", 0 }, { L"\uE8EA", 0x7C3AED, L"SIMs", L"", 0 },
             { L"\uE709", 0x64748B, L"Airplane mode", L"", 2 }, { L"\uE704", 0x059669, L"Hotspot & tethering", L"Off", 0 },
             { L"\uEC48", 0xD97706, L"Data Saver", L"Off", 0 }, { L"\uE72E", 0x0891B2, L"VPN", L"None", 0 } };
}
static std::vector<PRow> RowsIosSettings() {
    return { { L"\uE709", 0xFF9500, L"Airplane Mode", L"", 2 }, { L"\uE701", 0x007AFF, L"Wi-Fi", L"Not Connected", 0 },
             { L"\uE702", 0x007AFF, L"Bluetooth", L"On", 0 }, { L"\uEC27", 0x34C759, L"Mobile Data", L"", 0 },
             { L"\uE71B", 0x34C759, L"Personal Hotspot", L"Off", 0 }, { L"\uE83F", 0x34C759, L"Battery", L"", 0 } };
}
static std::vector<PRow> RowsIosHotspot() {
    return { { L"\uE71B", 0x34C759, L"Allow Others to Join", L"", 1 }, { L"\uE72E", 0x8E8E93, L"Wi-Fi Password", L"abcd1234", 0 },
             { L"\uE7F8", 0x007AFF, L"Maximise Compatibility", L"for older computers", 2 } };
}
static std::vector<TStep> Tutorial() {
    bool ios = g_os == 1;
    std::vector<TStep> v;
    auto computerWifi = TStep{ L"Connect your computer to the phone",
        { L"On the computer, click the Wi-Fi icon at the bottom-right of the screen, next to the clock.",
          L"Click the small arrow › next to the Wi-Fi symbol to see the list of networks.",
          ios ? L"Choose your iPhone's name, tick “Connect automatically” and click Connect." : L"Choose your phone's hotspot name, tick “Connect automatically” and click Connect.",
          L"Type the hotspot password you wrote down and press Enter." },
        L"Keep the phone on its charger if you can — sharing internet uses a lot of battery.",
        [ios](Graphics& g, RectF a) { ArtLaptopWifi(g, a, ios); } };
    auto computerUsb = TStep{ L"Your computer connects by itself",
        { L"Wait 5 to 10 seconds. You do NOT need a password.",
          L"A small screen-with-cable icon appears next to the clock.",
          L"If Windows asks whether this PC should be discoverable, choose No." },
        ios ? L"Nothing happens? Install the free “Apple Devices” app from the Microsoft Store once (it contains the iPhone driver), then plug in again."
            : L"Windows treats USB tethering like a network cable. SuperFast Go will still mark it as metered so it saves data.",
        [ios](Graphics& g, RectF a) { ArtLaptopUsb(g, a, ios); } };
    if (g_method == 0 && !ios) {
        v.push_back({ L"Open Settings on your phone",
            { L"Swipe down from the very top of the phone screen with one finger.", L"Tap the gear icon ⚙ in the top-right corner.",
              L"You can also tap the “Settings” app on your home screen." },
            L"Mobile data must be ON — the hotspot shares your phone's 4G with the computer.", [](Graphics& g, RectF a) { ArtQuick(g, a); } });
        v.push_back({ L"Tap “Network & internet”",
            { L"It's usually the first item in the list.", L"Samsung phones call it “Connections”.", L"Xiaomi / Redmi / POCO: “Connection & sharing”." },
            L"Names differ a little between phone brands — look for “network”, “connections” or “hotspot”. You can also type “hotspot” in the search bar.",
            [](Graphics& g, RectF a) { ArtList(g, a, false, L"Settings", false, RowsAndroidSettings(), 0); } });
        v.push_back({ L"Open “Hotspot & tethering”",
            { L"Tap “Hotspot & tethering”.", L"Then tap “Wi-Fi hotspot”.", L"Samsung: “Mobile Hotspot and Tethering” → “Mobile Hotspot”." },
            L"The same screen also has “USB tethering” — that's the cable method, if you prefer it.",
            [](Graphics& g, RectF a) { ArtList(g, a, false, L"Network & internet", true, RowsAndroidNetwork(), 3); } });
        v.push_back({ L"Switch the hotspot ON",
            { L"Turn “Use Wi-Fi hotspot” ON.", L"Look at the Hotspot name — this is the name the computer will show.", L"Tap Hotspot password to see it. Write both down." },
            L"Old laptop can't find the phone? Set “AP band” to 2.4 GHz — older Wi-Fi cards cannot see 5 GHz.",
            [](Graphics& g, RectF a) {
                ArtList(g, a, false, L"Wi-Fi hotspot", true,
                    { { L"\uE704", 0x6D5BFF, L"Use Wi-Fi hotspot", L"", 1 }, { L"\uE8EA", 0x2563EB, L"Hotspot name", L"Galaxy A15", 3 },
                      { L"\uE72E", 0x059669, L"Hotspot password", L"••••••••", 3 }, { L"\uEA18", 0x64748B, L"Security", L"WPA2-Personal", 0 },
                      { L"\uE701", 0xD97706, L"AP band", L"2.4 GHz", 0 } }, 0); } });
        v.push_back(computerWifi);
    } else if (g_method == 0 && ios) {
        v.push_back({ L"Open Settings on your iPhone",
            { L"Find the grey “Settings” app with the gear ⚙.", L"Tap it once to open it." },
            L"Mobile data must be ON: Settings → Mobile Data (called “Cellular” in some countries).", [](Graphics& g, RectF a) { ArtIosHome(g, a); } });
        v.push_back({ L"Tap “Personal Hotspot”",
            { L"It's near the top, right under Mobile Data.", L"Can't see it? Open Mobile Data → Personal Hotspot." },
            L"If Personal Hotspot is missing completely, ask your mobile network to switch it on for your plan.",
            [](Graphics& g, RectF a) { ArtList(g, a, true, L"Settings", false, RowsIosSettings(), 4); } });
        v.push_back({ L"Turn on “Allow Others to Join”",
            { L"Switch “Allow Others to Join” ON (it turns green).", L"Remember the Wi-Fi Password shown below it.",
              L"The hotspot name is your iPhone's name, for example “My iPhone”." },
            L"Older laptop can't find it? Turn on “Maximise Compatibility”. Keep this screen open while the computer connects.",
            [](Graphics& g, RectF a) { ArtList(g, a, true, L"Personal Hotspot", true, RowsIosHotspot(), 0); } });
        v.push_back(computerWifi);
    } else if (g_method == 1 && !ios) {
        v.push_back({ L"Find your phone's charging cable",
            { L"Use the cable that came with your phone — the one you charge it with.", L"The BIG end goes into the computer.", L"The SMALL end goes into the phone." },
            L"Some very cheap cables can only charge and cannot carry internet. If nothing happens later, try a different cable.",
            [](Graphics& g, RectF a) { ArtCable(g, a, false); } });
        v.push_back({ L"Plug the cable in",
            { L"Take the cable out of the wall charger.", L"Push the big end into a USB port on the side or back of the computer.",
              L"Push the small end into the phone, where you normally charge it." },
            L"If the phone asks “Allow access to phone data?”, you can tap Deny — sharing internet still works.",
            [](Graphics& g, RectF a) { ArtPlug(g, a, false); } });
        v.push_back({ L"Open “Hotspot & tethering”",
            { L"On the phone: Settings → Network & internet → Hotspot & tethering.", L"Samsung: Settings → Connections → Mobile Hotspot and Tethering." },
            L"“USB tethering” greyed out? The cable isn't pushed in fully, or it is a charge-only cable.",
            [](Graphics& g, RectF a) { ArtList(g, a, false, L"Network & internet", true, RowsAndroidNetwork(), 3); } });
        v.push_back({ L"Switch “USB tethering” ON",
            { L"Turn “USB tethering” ON.", L"The phone now shares its 4G through the cable.", L"Leave the Wi-Fi hotspot OFF — you don't need both." },
            L"Bonus: the phone charges while you browse, and a cable is often faster and steadier than Wi-Fi.",
            [](Graphics& g, RectF a) {
                ArtList(g, a, false, L"Hotspot & tethering", true,
                    { { L"\uE704", 0x6D5BFF, L"Wi-Fi hotspot", L"Off", 0 }, { L"\uE88E", 0x059669, L"USB tethering", L"", 1 },
                      { L"\uE702", 0x2563EB, L"Bluetooth tethering", L"", 2 }, { L"\uE839", 0x64748B, L"Ethernet tethering", L"", 2 } }, 1); } });
        v.push_back(computerUsb);
    } else {
        v.push_back({ L"Find your iPhone charging cable",
            { L"Use the cable you charge your iPhone with.", L"iPhone 5 to 14: the small end is flat (Lightning). iPhone 15 and newer: small oval (USB-C).",
              L"The BIG end goes into the computer." },
            L"For USB internet on Windows, install the free “Apple Devices” app (or iTunes) once — it adds the iPhone driver.",
            [](Graphics& g, RectF a) { ArtCable(g, a, true); } });
        v.push_back({ L"Plug in and tap “Trust”",
            { L"Big end into the computer, small end into the iPhone.", L"Unlock the iPhone. When it asks “Trust This Computer?”, tap Trust.",
              L"Type your iPhone passcode if it asks." },
            L"Missed the question? Unplug the cable and plug it back in.", [](Graphics& g, RectF a) { ArtPlug(g, a, true); } });
        v.push_back({ L"Turn on Personal Hotspot",
            { L"Settings → Personal Hotspot.", L"Switch “Allow Others to Join” ON.", L"The iPhone now shares its 4G through the cable." },
            L"A blue bubble at the top of the iPhone means the computer is using its internet.",
            [](Graphics& g, RectF a) { ArtList(g, a, true, L"Personal Hotspot", true, RowsIosHotspot(), 0); } });
        v.push_back(computerUsb);
    }
    return v;
}

// ================================================================ page chrome
static void Header(Graphics& g, const std::wstring& title, const std::wstring& sub) {
    Txt(g, L"STEP " + std::to_wstring(g_page + 1) + L" OF 7", RectF(X0, 36, 300, 18), F(12, FB), C(0x9D8BFF), 0, 1, false);
    Txt(g, title, RectF(X0, 56, CW - 250, 44), F(29, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, sub, RectF(X0, 102, CW - 60, 46), F(14.5f), C(K_MUTED));
}
static void Footer(Graphics& g, bool back, const std::wstring& next, std::function<void()> fn, bool enabled = true) {
    if (back) Button(g, "back", RectF(X0, H - 68, 120, 44), L"Back", BTN_GHOST, [] { Go(g_page - 1); }, L"\uE72B");
    if (!next.empty()) Button(g, "next", RectF(X0 + CW - 250, H - 68, 250, 44), next, BTN_PRIMARY, std::move(fn), nullptr, enabled);
}
static void Sidebar(Graphics& g) {
    SolidBrush sb(C(K_SIDE)); g.FillRectangle(&sb, 0.f, 0.f, SBW, H);
    Glow(g, 40, 40, 200, 160, C(K_A1, 40));
    Line(g, SBW, 0, SBW, H, C(0x1C2440));
    RectF lg(22, 26, 46, 46);
    auto br = Grad(lg, C(K_A1), C(K_A2)); FillRR(g, lg, 14, *br);
    FillRR(g, RectF(lg.X + 2, lg.Y + 2, lg.Width - 4, 20), 12, C(0xFFFFFF, 30));
    Ico(g, L"\uE945", lg.X + 23, lg.Y + 24, 22, C(0xFFFFFF));
    Txt(g, L"SuperFast Go", RectF(80, 26, 180, 26), F(19, FB), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"by FlyHigh Education Foundation", RectF(80, 51, 182, 18), F(10.5f), C(K_MUTED), 0, 1, false);
    const wchar_t* names[] = { L"Welcome", L"Choose connection", L"Set up your phone", L"Check connection", L"Save data", L"Brave browser", L"Dashboard" };
    const wchar_t* subs[] = { L"What this app does", L"Hotspot OR cable", L"Step-by-step pictures", L"Are you online?", L"One-click optimizer", L"Save even more", L"Live data meter" };
    float y0 = 108;
    for (int i = 0; i < P_COUNT; i++) {
        float y = y0 + i * 62.f;
        std::string id = "nav" + std::to_string(i);
        bool cur = i == g_page, reach = i <= g_maxPage;
        float h = Anim("hv:" + id, (g_hot == id && !cur) ? 1.f : 0.f);
        RectF row(12, y - 4, SBW - 24, 54);
        if (cur) { FillRR(g, row, 14, C(K_A1, 40)); FillRR(g, RectF(row.X, row.Y + 14, 3.5f, 26), 2, C(K_A2)); }
        else if (h > 0.01f) FillRR(g, row, 14, C(0xFFFFFF, (int)(12 * h)));
        if (i < P_COUNT - 1) Line(g, 40, y + 37, 40, y + 66, i < g_maxPage ? C(K_A1, 160) : C(0x2A3459), 2);
        float cx = 40, cy = y + 23;
        if (cur) { RectF cr(cx - 14, cy - 14, 28, 28); auto cb = Grad(cr, C(K_A1), C(K_A2)); GraphicsPath p; p.AddEllipse(cr); g.FillPath(cb.get(), &p);
                   Txt(g, std::to_wstring(i + 1), cr, F(12.5f, FB), C(0xFFFFFF), 1, 1, false); }
        else if (i < g_maxPage) { Dot(g, cx, cy, 14, C(0x123A33)); RingC(g, cx, cy, 13, C(K_GREEN), 1.5f); Ico(g, L"\uE73E", cx, cy, 10, C(K_GREEN)); }
        else { Dot(g, cx, cy, 14, C(K_SIDE)); RingC(g, cx, cy, 13, reach ? C(K_A1) : C(0x2E3860), 1.5f);
               Txt(g, std::to_wstring(i + 1), RectF(cx - 14, cy - 14, 28, 28), F(12, FS), reach ? C(K_TEXT) : C(K_DIM), 1, 1, false); }
        Txt(g, names[i], RectF(66, y + 4, 180, 20), F(14, FS), cur ? C(0xFFFFFF) : reach ? C(0xD5DAEC) : C(0x6B7596), 0, 1, false);
        Txt(g, subs[i], RectF(66, y + 24, 180, 18), F(11), cur ? C(0xB9C2E0) : C(K_DIM), 0, 1, false);
        if (reach) AddHit(row, id, [i] { Go(i); });
    }
    // live mini meter
    RectF lc(14, H - 112, SBW - 28, 96);
    Card(g, lc, 16);
    Txt(g, L"LIVE DATA USE", RectF(lc.X + 14, lc.Y + 10, 150, 16), F(10.5f, FB), C(K_A2), 0, 1, false);
    Dot(g, lc.GetRight() - 18, lc.Y + 18, 4, C(K_GREEN, (int)(150 + 100 * std::sin(g_time * 4))));
    g_animating = true;
    Txt(g, FmtRate(g_downS.back()), RectF(lc.X + 14, lc.Y + 28, 200, 26), F(20, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"this session: " + FmtBytes(g_sessIn + g_sessOut), RectF(lc.X + 14, lc.Y + 54, 200, 16), F(10.5f), C(K_MUTED), 0, 1, false);
    float mx = 8; for (int i = 80; i < 120; i++) mx = std::max(mx, g_downS[i]);
    std::vector<PointF> pts;
    for (int i = 80; i < 120; i++) pts.push_back(PointF(lc.X + 12 + (i - 80) * ((lc.Width - 24) / 39.f), lc.GetBottom() - 8 - g_downS[i] / mx * 16));
    Pen sp(C(K_A2, 200), 1.6f); g.DrawLines(&sp, pts.data(), (INT)pts.size());
}

// ================================================================ pages
static void PageWelcome(Graphics& g) {
    Header(g, L"Fast internet on your computer — from your phone", L"No Wi-Fi router or fibre at home? No problem. SuperFast Go shows you, step by step, how to share your phone's 4G with your computer — then makes the computer use data as carefully as a phone does.");
    RectF hero(X0, 162, CW, 250);
    Card(g, hero, 22);
    {
        GraphicsState st = g.Save();
        GraphicsPath hp; RRPath(hp, hero, 22); g.SetClip(&hp, CombineModeIntersect);
        Glow(g, hero.X + 160, hero.Y + 130, 220, 160, C(K_A1, 70));
        Glow(g, hero.GetRight() - 200, hero.Y + 120, 260, 170, C(K_A2, 50));
        g.Restore(st);
    }
    RectF ph(hero.X + 90, hero.Y + 22, 112, 210);
    float px = ph.GetRight() + 6, pyc = ph.Y + ph.Height / 2;
    {
        PhoneScope ps(g, ph, false, 2);
        RectF s = ps.scr;
        RectF ci(s.X + s.Width / 2 - 30, s.Y + 36, 60, 60);
        auto cb = Grad(ci, C(K_A1), C(K_A2)); GraphicsPath p; p.AddEllipse(ci); g.FillPath(cb.get(), &p);
        Ico(g, L"\uE701", ci.X + 30, ci.Y + 30, 22, C(0xFFFFFF));
        Txt(g, L"4G sharing ON", RectF(s.X, s.Y + 106, s.Width, 18), F(10.5f, FS), C(0xFFFFFF), 1, 1, false);
        Txt(g, L"hotspot or USB", RectF(s.X, s.Y + 122, s.Width, 16), F(9), C(K_MUTED), 1, 1, false);
    }
    RectF ls(hero.GetRight() - 330, hero.Y + 48, 236, 140);
    LaptopFrame(g, ls, true, L"\uE701");
    RectF win(ls.X + 14, ls.Y + 12, ls.Width - 28, ls.Height - 40);
    FillRR(g, win, 6, C(0xF4F6FB));
    FillRR(g, RectF(win.X, win.Y, win.Width, 14), 6, C(0xE2E6EF));
    for (int i = 0; i < 3; i++) Dot(g, win.X + 8 + i * 7.f, win.Y + 7, 2.2f, C(i == 0 ? 0xF87171 : i == 1 ? 0xFBBF24 : 0x34D399));
    FillRR(g, RectF(win.X + 8, win.Y + 22, win.Width * 0.55f, 8), 4, C(0x1F2937));
    for (int i = 0; i < 3; i++) FillRR(g, RectF(win.X + 8, win.Y + 38 + i * 11.f, win.Width - 16 - i * 30, 5), 2.5f, C(0xC7CCD9));
    RectF chip(win.GetRight() - 92, win.GetBottom() - 22, 84, 16);
    FillRR(g, chip, 8, C(0x10B981)); Txt(g, L"Data saver ON", chip, F(9, FS), C(0xFFFFFF), 1, 1, false);
    float lx = ls.X - 22, lyc = ls.Y + ls.Height / 2;
    for (int k = 0; k < 7; k++) {
        float t = (float)std::fmod(g_time * 0.45 + k / 7.0, 1.0);
        float x = px + (lx - px) * t, y = pyc + (lyc - pyc) * t - std::sin(t * 3.14159f) * 46;
        Dot(g, x, y, 5.5f, CA(Mix(C(K_A1), C(K_A2), t), (int)(255 * std::sin(t * 3.14159f))));
    }
    g_animating = true;
    RectF tag(hero.X + (hero.Width - 250) / 2 - 20, hero.GetBottom() - 46, 250, 30);
    FillRR(g, tag, 15, C(0xFFFFFF, 16)); StrokeRR(g, tag, 15, C(0xFFFFFF, 40));
    Txt(g, L"Wi-Fi hotspot  OR  USB cable", tag, F(12.5f, FS), C(0xFFFFFF), 1, 1, false);

    struct Feat { const wchar_t* ic; const wchar_t* t; const wchar_t* d; uint32_t c1, c2; };
    Feat fs[3] = { { L"\uE8EA", L"Connect in 2 minutes", L"Picture-by-picture guide for Android and iPhone, using a hotspot OR your charging cable.", K_A1, K_A2 },
                   { L"\uEA18", L"Stop hidden data use", L"Updates, cloud sync, background apps, autoplay and ads stop eating your data pack.", 0x10B981, K_A2 },
                   { L"\uE9D2", L"See every megabyte", L"A live data meter, a health check and a smarter browser that saves even more.", K_BRAVE, 0xFFB86B } };
    float fw = (CW - 32) / 3;
    for (int i = 0; i < 3; i++) {
        RectF r(X0 + i * (fw + 16), 432, fw, 168);
        float ap = Ease(Anim("in:f" + std::to_string(i), 1.f, 0.10f - i * 0.02f));
        r.Y += (1 - ap) * 24;
        Card(g, r, 18);
        RectF ic(r.X + 20, r.Y + 20, 44, 44);
        auto b = Grad(ic, C(fs[i].c1), C(fs[i].c2)); FillRR(g, ic, 13, *b);
        Ico(g, fs[i].ic, ic.X + 22, ic.Y + 22, 19, C(0xFFFFFF));
        Txt(g, fs[i].t, RectF(r.X + 20, r.Y + 76, r.Width - 40, 22), F(16.5f, FS), C(0xFFFFFF), 0, 1, false);
        Txt(g, fs[i].d, RectF(r.X + 20, r.Y + 102, r.Width - 40, 60), F(13), C(K_MUTED));
    }
    Ico(g, L"\uE73E", X0 + 8, 626, 9, C(K_GREEN));
    Txt(g, L"Free & open source  ·  Made for students in remote areas  ·  Everything can be undone with one click", RectF(X0 + 22, 616, CW, 20), F(12.5f), C(K_MUTED), 0, 1, false);
    Footer(g, false, L"Let's start  →", [] { Go(P_CHOOSE); });
}

static void PageChoose(Graphics& g) {
    Header(g, L"How will you connect your phone?", L"Pick ONE of the two ways below. You do not need both — a Wi-Fi hotspot OR a USB cable is enough. Not sure? Start with the hotspot.");
    float cw = (CW - 96) / 2;
    for (int m = 0; m < 2; m++) {
        RectF r(X0 + m * (cw + 96), 164, cw, 492);
        std::string id = "card" + std::to_string(m);
        float h = Anim("hv:" + id, (g_hot == id || g_hot == "use" + std::to_string(m)) ? 1.f : 0.f);
        r.Y -= 4 * h;
        Card(g, r, 22, g_method == m && g_maxPage > P_CHOOSE);
        if (h > 0.01f) StrokeRR(g, r, 22, C(K_A1, (int)(200 * h)), 1.6f);
        AddHit(r, id, [m] { g_method = m; g_tut = 0; Go(P_TUTORIAL); });
        RectF art(r.X + 18, r.Y + 18, r.Width - 36, 156);
        auto ab = Grad(art, C(m == 0 ? 0x24206B : 0x0E3B4A), C(0x111733)); FillRR(g, art, 16, *ab);
        float ay = art.Y + art.Height / 2;
        float pxp = art.X + 70, lxp = art.GetRight() - 70;
        Dot(g, pxp, ay, 34, C(0xFFFFFF, 16)); Ico(g, L"\uE8EA", pxp, ay, 30, C(0xFFFFFF));
        Dot(g, lxp, ay, 34, C(0xFFFFFF, 16)); Ico(g, L"\uE7F8", lxp, ay, 30, C(0xFFFFFF));
        if (m == 0) {
            for (int k = 0; k < 3; k++) {
                float ph = (float)std::fmod(g_time * 0.6 + k / 3.0, 1.0);
                Pen wp(C(K_A2, (int)(230 * (1 - ph))), 3); wp.SetStartCap(LineCapRound); wp.SetEndCap(LineCapRound);
                float rr = 12 + ph * 46;
                g.DrawArc(&wp, pxp + 20 - rr, ay - rr, rr * 2, rr * 2, -40, 80);
            }
        } else {
            Pen cp(C(0x9CA3AF), 5); cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
            g.DrawBezier(&cp, PointF(pxp + 28, ay + 14), PointF(pxp + 90, ay + 60), PointF(lxp - 90, ay + 60), PointF(lxp - 30, ay + 14));
            for (int k = 0; k < 4; k++) {
                float t = (float)std::fmod(g_time * 0.5 + k / 4.0, 1.0);
                float u = 1 - t;
                float x = u * u * u * (pxp + 28) + 3 * u * u * t * (pxp + 90) + 3 * u * t * t * (lxp - 90) + t * t * t * (lxp - 30);
                float y = u * u * u * (ay + 14) + 3 * u * u * t * (ay + 60) + 3 * u * t * t * (ay + 60) + t * t * t * (ay + 14);
                Dot(g, x, y, 4, C(K_A2));
            }
        }
        g_animating = true;
        Txt(g, m == 0 ? L"Wi-Fi Hotspot" : L"USB Cable", RectF(r.X + 24, r.Y + 192, 260, 30), F(23, FS), C(0xFFFFFF), 0, 1, false);
        RectF tag(r.GetRight() - 110, r.Y + 196, 88, 24);
        FillRR(g, tag, 12, m == 0 ? C(K_A1, 50) : C(K_A2, 40));
        Txt(g, m == 0 ? L"Wireless" : L"With cable", tag, F(11, FS), m == 0 ? C(0xC4B5FD) : C(0xA5F3FC), 1, 1, false);
        Txt(g, m == 0 ? L"Your phone becomes a small Wi-Fi router. The computer joins it like any Wi-Fi network."
                      : L"Use the same cable you charge your phone with. Internet flows through the cable.",
            RectF(r.X + 24, r.Y + 228, r.Width - 48, 44), F(13.5f), C(K_MUTED));
        const wchar_t* pros0[] = { L"No cable needed", L"Phone can be anywhere in the room", L"Works on every laptop with Wi-Fi" };
        const wchar_t* pros1[] = { L"Charges your phone at the same time", L"Often faster and more stable", L"Works on desktop PCs without Wi-Fi" };
        for (int i = 0; i < 3; i++) {
            float y = r.Y + 290 + i * 30.f;
            Dot(g, r.X + 34, y + 10, 10, C(K_GREEN, 40)); Ico(g, L"\uE73E", r.X + 34, y + 10, 8, C(K_GREEN));
            Txt(g, m == 0 ? pros0[i] : pros1[i], RectF(r.X + 54, y, r.Width - 70, 20), F(13.5f), C(K_TEXT), 0, 1, false);
        }
        float y = r.Y + 380;
        Dot(g, r.X + 34, y + 10, 10, C(K_AMBER, 40)); Txt(g, L"–", RectF(r.X + 24, y, 20, 20), F(14, FB), C(K_AMBER), 1, 1, false);
        Txt(g, m == 0 ? L"Uses more phone battery" : L"Needs a cable that carries data", RectF(r.X + 54, y, r.Width - 70, 20), F(13.5f), C(K_TEXT), 0, 1, false);
        Button(g, "use" + std::to_string(m), RectF(r.X + 24, r.GetBottom() - 68, r.Width - 48, 46),
               m == 0 ? L"Use Wi-Fi Hotspot  →" : L"Use USB Cable  →", m == g_method ? BTN_PRIMARY : BTN_SECOND,
               [m] { g_method = m; g_tut = 0; Go(P_TUTORIAL); });
    }
    float ocx = X0 + cw + 48, ocy = 410;
    Dot(g, ocx, ocy, 44, C(K_BG));
    RectF orr(ocx - 34, ocy - 34, 68, 68);
    auto ob = Grad(orr, C(K_A1), C(K_A2)); GraphicsPath op; op.AddEllipse(orr); g.FillPath(ob.get(), &op);
    RingC(g, ocx, ocy, 40, C(K_A1, (int)(120 + 80 * std::sin(g_time * 3))), 2);
    Txt(g, L"OR", orr, F(22, FB), C(0xFFFFFF), 1, 1, false);
    Txt(g, L"only one\nis needed", RectF(ocx - 50, ocy + 46, 100, 40), F(11.5f, FS), C(K_MUTED), 1, 0);
    Footer(g, true, L"", nullptr);
}

static void PageTutorial(Graphics& g) {
    auto steps = Tutorial();
    g_tut = std::clamp(g_tut, 0, (int)steps.size() - 1);
    Header(g, g_method == 0 ? L"Turn on your phone's hotspot" : L"Connect with your USB cable",
           g_method == 0 ? L"Follow the pictures. It takes about two minutes, and you only need to learn it once."
                         : L"Your phone shares its 4G through the charging cable — no Wi-Fi needed, and the phone charges too.");
    // OS segmented control
    RectF seg(X0 + CW - 240, 60, 240, 40);
    FillRR(g, seg, 20, C(0x161C33)); StrokeRR(g, seg, 20, C(K_LINE));
    float sx = Anim("segx", (float)g_os, 0.25f);
    RectF knob(seg.X + 4 + sx * 116, seg.Y + 4, 116, 32);
    auto kb = Grad(knob, C(K_A1), C(K_A2)); FillRR(g, knob, 16, *kb);
    const wchar_t* osn[] = { L"Android", L"iPhone" };
    for (int i = 0; i < 2; i++) {
        RectF r(seg.X + 4 + i * 116, seg.Y + 4, 116, 32);
        Txt(g, osn[i], r, F(13.5f, FS), g_os == i ? C(0xFFFFFF) : C(K_MUTED), 1, 1, false);
        AddHit(r, "os" + std::to_string(i), [i] { g_os = i; g_tut = 0; });
    }
    RectF card(X0, 160, CW, 508);
    Card(g, card, 22);
    RectF art(X0 + 14, 174, 410, 480);
    auto ab = Grad(art, C(0x1A1F45), C(0x0E1328), true); FillRR(g, art, 18, *ab);
    {
        GraphicsState st = g.Save(); GraphicsPath ap; RRPath(ap, art, 18); g.SetClip(&ap, CombineModeIntersect);
        Glow(g, art.X + art.Width / 2, art.Y + 120, 220, 180, C(K_A1, 60));
        float ap2 = Ease(Anim("in:art" + std::to_string(g_tut) + std::to_string(g_os) + std::to_string(g_method), 1.f, 0.12f));
        g.TranslateTransform(0, (1 - ap2) * 16);
        steps[g_tut].art(g, RectF(art.X + 4, art.Y + 6, art.Width - 8, art.Height - 12));
        g.Restore(st);
    }
    float tx = X0 + 452, tw = CW - 452 - 28;
    int n = (int)steps.size();
    float sw = std::min(64.f, tw / n);
    for (int i = 0; i < n; i++) {
        float cx = tx + 14 + i * sw, cy = 196;
        if (i + 1 < n) Line(g, cx + 16, cy, cx + sw - 16, cy, i < g_tut ? C(K_A1) : C(0x2A3459), 2);
        std::string id = "ts" + std::to_string(i);
        if (i == g_tut) { RectF cr(cx - 14, cy - 14, 28, 28); auto cb = Grad(cr, C(K_A1), C(K_A2)); GraphicsPath p; p.AddEllipse(cr); g.FillPath(cb.get(), &p); }
        else if (i < g_tut) { Dot(g, cx, cy, 14, C(0x123A33)); RingC(g, cx, cy, 13, C(K_GREEN), 1.5f); }
        else { RingC(g, cx, cy, 13, g_hot == id ? C(K_A1) : C(0x3A4570), 1.5f); }
        if (i < g_tut) Ico(g, L"\uE73E", cx, cy, 10, C(K_GREEN));
        else Txt(g, std::to_wstring(i + 1), RectF(cx - 14, cy - 14, 28, 28), F(12.5f, FB), C(0xFFFFFF), 1, 1, false);
        AddHit(RectF(cx - 16, cy - 16, 32, 32), id, [i] { g_tut = i; });
    }
    Txt(g, L"STEP " + std::to_wstring(g_tut + 1) + L" OF " + std::to_wstring(n), RectF(tx, 226, 200, 18), F(11.5f, FB), C(K_A2), 0, 1, false);
    Txt(g, steps[g_tut].title, RectF(tx, 246, tw, 64), F(22, FS), C(0xFFFFFF));
    float y = 246 + Meas(g, steps[g_tut].title, F(22, FS), tw).Height + 14;
    for (size_t i = 0; i < steps[g_tut].lines.size(); i++) {
        const std::wstring& l = steps[g_tut].lines[i];
        float lh = Meas(g, l, F(14.5f), tw - 34).Height;
        RectF nb(tx, y + 1, 22, 22); FillRR(g, nb, 7, C(K_A1, 50));
        Txt(g, std::wstring(1, (wchar_t)(L'a' + i)), nb, F(11.5f, FB), C(0xC4B5FD), 1, 1, false);
        Txt(g, l, RectF(tx + 34, y + 1, tw - 34, lh + 4), F(14.5f), C(0xD5DAEC));
        y += lh + 14;
    }
    float tipH = Meas(g, steps[g_tut].tip, F(12.5f), tw - 56).Height + 26;
    RectF tip(tx, 596 - tipH - 10, tw, tipH);
    FillRR(g, tip, 14, C(K_A2, 20)); StrokeRR(g, tip, 14, C(K_A2, 70));
    Ico(g, L"\uE82F", tip.X + 22, tip.Y + 21, 12, C(K_A2));
    Txt(g, steps[g_tut].tip, RectF(tip.X + 42, tip.Y + 13, tw - 56, tipH), F(12.5f), C(0xCFFAFE));
    if (g_tut > 0) Button(g, "tprev", RectF(tx, 606, 130, 42), L"Previous", BTN_GHOST, [] { g_tut--; }, L"\uE76B", true, 13.5f);
    if (g_tut < n - 1) Button(g, "tnext", RectF(tx + tw - 170, 606, 170, 42), L"Next picture  ›", BTN_SECOND, [] { g_tut++; }, nullptr, true, 13.5f);
    else Button(g, "tdone", RectF(tx + tw - 200, 606, 200, 42), L"I did it — check  ›", BTN_SUCCESS, [] { Go(P_CHECK); }, nullptr, true, 13.5f);
    Button(g, "switchm", RectF(X0 + 140, H - 68, 280, 44), g_method == 0 ? L"Use the USB cable instead" : L"Use the Wi-Fi hotspot instead", BTN_GHOST,
           [] { g_method = 1 - g_method; g_tut = 0; }, g_method == 0 ? L"\uE88E" : L"\uE701", true, 13.5f);
    Footer(g, true, L"Check my connection  →", [] { Go(P_CHECK); });
}

static void PageCheck(Graphics& g) {
    Header(g, L"Did your computer connect?", L"We check automatically every few seconds. Then tell us what you see — if it didn't work, that's okay, you can still continue.");
    RectF st(X0, 164, CW, 168);
    Card(g, st, 22);
    float cx = st.X + 86, cy = st.Y + st.Height / 2;
    Color col = g_conn.internet ? C(K_GREEN) : g_conn.link ? C(K_AMBER) : C(0x8C96B5);
    Dot(g, cx, cy, 56, CA(col, 22)); Dot(g, cx, cy, 42, CA(col, 40));
    if (!g_connChecked) Spinner(g, cx, cy, 26, col, 4);
    else Ico(g, g_conn.internet ? L"\uE73E" : g_conn.link ? L"\uE7BA" : L"\uE871", cx, cy, 30, col);
    if (g_conn.internet) Pulse(g, cx, cy, 26, col);
    std::wstring title, detail;
    if (!g_connChecked) { title = L"Checking…"; detail = L"Looking for your phone's connection."; }
    else if (g_conn.internet) {
        title = L"You're online!";
        if (g_conn.type == 2) detail = L"Connected through the USB cable  (" + g_conn.adapter + L")";
        else if (g_conn.type == 1) detail = L"Connected to Wi-Fi  “" + g_conn.name + L"”";
        else if (g_conn.type == 3) detail = L"Connected with a network cable";
        else detail = L"Connected through " + g_conn.name;
    } else if (g_conn.link) { title = L"Connected, but no internet yet"; detail = L"Check that mobile data is ON on the phone and that you have data left in your pack."; }
    else { title = L"No connection found yet"; detail = L"Turn on the hotspot or USB tethering and connect — this box updates by itself."; }
    Txt(g, title, RectF(st.X + 168, st.Y + 44, CW - 400, 34), F(24, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, detail, RectF(st.X + 168, st.Y + 82, CW - 420, 44), F(13.5f), C(K_MUTED));
    RectF chip(st.GetRight() - 220, st.Y + 22, 198, 30);
    FillRR(g, chip, 15, C(0xFFFFFF, 12));
    Spinner(g, chip.X + 18, chip.Y + 15, 6, C(K_A2), 2);
    Txt(g, L"Auto-checking every 2 s", RectF(chip.X + 32, chip.Y, 166, 30), F(11.5f, FS), C(K_MUTED), 0, 1, false);
    if (g_conn.internet) {
        RectF sp(st.GetRight() - 220, st.Y + 70, 198, 76);
        FillRR(g, sp, 14, C(0xFFFFFF, 8));
        Txt(g, L"RIGHT NOW", RectF(sp.X + 14, sp.Y + 10, 120, 16), F(10, FB), C(K_A2), 0, 1, false);
        Txt(g, L"↓ " + FmtRate(g_downS.back()), RectF(sp.X + 14, sp.Y + 28, 180, 22), F(16, FS), C(0xFFFFFF), 0, 1, false);
        Txt(g, L"↑ " + FmtRate(g_upS.back()), RectF(sp.X + 14, sp.Y + 50, 180, 18), F(12), C(K_MUTED), 0, 1, false);
    }
    RectF q(X0, 350, CW, 112);
    Card(g, q, 22);
    Txt(g, g_method == 0 ? L"Did the Wi-Fi hotspot connection work?" : L"Did the USB cable connection work?", RectF(q.X + 28, q.Y + 24, 460, 28), F(18, FS), C(0xFFFFFF), 0, 1, false);
    Txt(g, L"Can you open a website on the computer?", RectF(q.X + 28, q.Y + 56, 460, 24), F(13.5f), C(K_MUTED), 0, 1, false);
    Button(g, "yes", RectF(q.GetRight() - 380, q.Y + 34, 190, 46), L"Yes, it works", g_answer == 1 ? BTN_SUCCESS : BTN_SECOND, [] { g_answer = 1; }, L"\uE73E");
    Button(g, "no", RectF(q.GetRight() - 178, q.Y + 34, 154, 46), L"No, not yet", g_answer == 0 ? BTN_DANGER : BTN_SECOND, [] { g_answer = 0; }, L"\uE711");
    if (g_answer == 0) {
        RectF w(X0, 480, CW, 186);
        FillRR(g, w, 20, C(K_AMBER, 22)); StrokeRR(g, w, 20, C(K_AMBER, 110));
        Ico(g, L"\uE7BA", w.X + 34, w.Y + 34, 18, C(K_AMBER));
        Txt(g, L"That's okay — you can keep going", RectF(w.X + 62, w.Y + 20, 500, 28), F(17, FS), C(0xFFE8A3), 0, 1, false);
        Txt(g, L"The data-saving settings will still be applied now, and they will work as soon as your phone is connected.", RectF(w.X + 62, w.Y + 48, CW - 90, 22), F(13), C(0xF5DFA6), 0, 1, false);
        const wchar_t* tips[] = { L"Check that Mobile data is ON and your pack has data left.", L"Turn the hotspot / USB tethering off and on again.",
                                  L"Hotspot: move the phone closer, or set the band to 2.4 GHz.", L"Cable: push both ends in fully, or try another cable.",
                                  L"Turn the computer's Wi-Fi off and on again.", L"Still stuck? Restart both the phone and the computer." };
        for (int i = 0; i < 6; i++) {
            float x = w.X + 62 + (i % 2) * ((CW - 90) / 2), y = w.Y + 82 + (i / 2) * 30.f;
            Dot(g, x + 4, y + 10, 3, C(K_AMBER));
            Txt(g, tips[i], RectF(x + 16, y, (CW - 110) / 2, 22), F(12.5f), C(0xF8E7BD), 0, 1, false);
        }
    } else if (g_answer == 1) {
        RectF w(X0, 480, CW, 90);
        FillRR(g, w, 20, C(K_GREEN, 22)); StrokeRR(g, w, 20, C(K_GREEN, 110));
        Ico(g, L"\uE73E", w.X + 34, w.Y + 45, 18, C(K_GREEN));
        Txt(g, L"Great! Next, we'll make your computer use far less of your data.", RectF(w.X + 62, w.Y + 20, CW - 90, 26), F(16, FS), C(0xC6F6E0), 0, 1, false);
        Txt(g, L"Tip: Windows remembers this connection — next time it connects by itself as soon as the hotspot is on.", RectF(w.X + 62, w.Y + 48, CW - 90, 22), F(13), C(0xA7E8CC), 0, 1, false);
    }
    Footer(g, true, g_answer == 0 ? L"Continue anyway  →" : L"Continue to data saving  →", [] { Go(P_OPTIMIZE); });
}

struct OptRow { const char* id; const wchar_t* ic; uint32_t col; const wchar_t* title; const wchar_t* sub; bool* opt; };
static void PageOptimize(Graphics& g) {
    Header(g, L"Make your computer use data like a phone", L"One click turns off the hidden things that silently eat mobile data: update sharing, cloud sync, background apps, autoplay and ads. Everything can be undone later.");
    OptRow rows[] = {
        { "metered", L"\uE701", 0x60A5FA, L"Mark connections as metered", L"Hotspot, USB and Wi-Fi — Windows then holds back big downloads", nullptr },
        { "p2p", L"\uE898", 0xF472B6, L"Stop sharing updates with other PCs", L"Windows can upload gigabytes of updates to strangers", nullptr },
        { "store", L"\uE719", 0xA78BFA, L"Stop Store apps updating by themselves", L"Apps update only when you choose", nullptr },
        { "telemetry", L"\uE9D9", 0x2DD4BF, L"Stop telemetry, Widgets, Copilot & web search", L"Hidden uploads, news feeds and Bing results in Start", nullptr },
        { "bgapps", L"\uE7F4", 0xFBBF24, L"Block apps from using data in the background", L"Apps only go online while you use them", nullptr },
        { "sync", L"\uE753", 0x38BDF8, L"Stop OneDrive & sync apps starting by themselves", L"OneDrive, Dropbox, Steam, Teams, Spotify, torrents…", nullptr },
        { "browsers", L"\uE774", 0x34D399, L"Low-data mode for your browsers", nullptr, nullptr },
        { "hosts", L"\uEA18", 0xF87171, L"Block ads & trackers for the whole PC", L"One-time download of about 3 MB", &g_optHosts },
        { "persist", L"\uE72E", 0x818CF8, L"Keep it permanent (auto-repair)", L"Re-applies after restarts, updates and new networks", &g_optPersist },
        { "updaters", L"\uE896", 0xFB923C, L"Also pause browser & Office updaters", L"Saves more — but run Undo monthly on free Wi-Fi for security updates", &g_optUpdaters },
    };
    bool running = g_run.proc != nullptr && g_run.kind == RUN_ENABLE;
    bool finished = g_run.done && g_run.kind == RUN_ENABLE;
    bool touched = g_run.started && g_run.kind == RUN_ENABLE;
    RectF lc(X0, 160, 528, 510);
    Card(g, lc, 22);
    int total = 0, doneN = 0;
    for (int i = 0; i < 10; i++) {
        const OptRow& r = rows[i];
        float y = lc.Y + 10 + i * 49.f;
        bool enabled = !r.opt || *r.opt;
        if (enabled) { total++; auto it = g_run.st.find(r.id); if (touched && it != g_run.st.end() && it->second >= 2) doneN++; }
        if (i > 0) Line(g, lc.X + 18, y, lc.GetRight() - 18, y, C(0xFFFFFF, 10));
        RectF ic(lc.X + 18, y + 8, 33, 33);
        FillRR(g, ic, 10, CA(C(r.col), enabled ? 36 : 14));
        Ico(g, r.ic, ic.X + 16.5f, ic.Y + 16.5f, 14, enabled ? C(r.col) : C(K_DIM));
        std::wstring sub = r.sub ? r.sub : (L"Found: " + g_browsers);
        int stt = 0;
        if (touched) { auto it = g_run.st.find(r.id); if (it != g_run.st.end()) { stt = it->second; if (!g_run.msg[r.id].empty() && stt >= 2) sub = g_run.msg[r.id]; } }
        Txt(g, r.title, RectF(lc.X + 64, y + 7, 380, 20), F(13.5f, FS), enabled ? C(0xFFFFFF) : C(K_DIM), 0, 1, false);
        Txt(g, sub, RectF(lc.X + 64, y + 26, 384, 18), F(11), stt == 3 ? C(K_AMBER) : C(K_MUTED), 0, 1, false);
        float sx = lc.GetRight() - 34, sy = y + 24.5f;
        if (stt == 1) Spinner(g, sx, sy, 9, C(K_A2), 2.5f);
        else if (stt == 2) { Dot(g, sx, sy, 12, C(K_GREEN, 40)); Ico(g, L"\uE73E", sx, sy, 10, C(K_GREEN)); }
        else if (stt == 3) { Dot(g, sx, sy, 12, C(K_AMBER, 40)); Ico(g, L"\uE7BA", sx, sy, 10, C(K_AMBER)); }
        else if (stt == 4) { Dot(g, sx, sy, 12, C(K_RED, 40)); Ico(g, L"\uE711", sx, sy, 9, C(K_RED)); }
        else if (r.opt && !running) Toggle(g, std::string("opt_") + r.id, sx - 34, sy - 13, r.opt);
        else if (running && enabled) Dot(g, sx, sy, 4, C(K_DIM));
        else Ico(g, L"\uE73E", sx, sy, 10, enabled ? C(0x6E7AA3) : C(0x3A4466));
    }
    RectF rc(X0 + 544, 160, CW - 544, 510);
    Card(g, rc, 22);
    float frac = total ? (float)doneN / total : 0.f;
    if (finished && g_run.ok) frac = 1.f;
    float fa = Anim("ring", frac, 0.08f);
    float cx = rc.X + rc.Width / 2, cy = rc.Y + 118, rr = 76;
    Glow(g, cx, cy, 120, 120, C(finished && g_run.ok ? K_GREEN : K_A1, 40));
    RingC(g, cx, cy, rr, C(0x232B48), 13);
    if (fa > 0.002f) {
        LinearGradientBrush pb(PointF(cx - rr, cy - rr), PointF(cx + rr, cy + rr), C(K_A1), C(K_A2));
        Pen pen(&pb, 13); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        g.DrawArc(&pen, cx - rr, cy - rr, rr * 2, rr * 2, -90, 360 * fa);
    }
    if (finished && g_run.ok) { Ico(g, L"\uE73E", cx, cy - 8, 30, C(K_GREEN)); Txt(g, L"Done", RectF(cx - 60, cy + 20, 120, 24), F(16, FS), C(0xFFFFFF), 1, 1, false); }
    else if (running) { Txt(g, std::to_wstring((int)std::lround(fa * 100)) + L"%", RectF(cx - 70, cy - 26, 140, 44), F(34, FS), C(0xFFFFFF), 1, 1, false);
                        Txt(g, std::to_wstring(doneN) + L" of " + std::to_wstring(total), RectF(cx - 60, cy + 18, 120, 20), F(12), C(K_MUTED), 1, 1, false); }
    else { Ico(g, L"\uE945", cx, cy - 10, 32, C(0xFFFFFF)); Txt(g, L"Ready", RectF(cx - 60, cy + 22, 120, 22), F(14, FS), C(K_MUTED), 1, 1, false); }
    std::wstring t1, t2;
    if (running) { t1 = L"Working… keep the computer on"; std::wstring cur; for (auto& kv : g_run.st) if (kv.second == 1) cur = g_run.msg[kv.first]; t2 = cur.empty() ? L"Starting…" : cur + L"…"; }
    else if (finished && g_run.ok) { t1 = L"Your PC now saves data!"; t2 = L"Restart the computer once so every change takes effect. You can undo everything from the Dashboard."; }
    else if (finished) { t1 = L"It stopped early"; t2 = L"Nothing harmful happened. Click the button to try again."; }
    else { t1 = L"Ready when you are"; t2 = L"Windows will ask “Do you want to allow this app to make changes?” — click Yes."; }
    Txt(g, t1, RectF(rc.X + 22, rc.Y + 218, rc.Width - 44, 26), F(17, FS), C(0xFFFFFF), 1, 1, false);
    Txt(g, t2, RectF(rc.X + 26, rc.Y + 250, rc.Width - 52, 90), F(12.5f), C(K_MUTED), 1, 0);
    if (finished && g_run.ok) {
        Button(g, "tobrave", RectF(rc.X + 22, rc.GetBottom() - 120, rc.Width - 44, 48), L"Next: save even more  →", BTN_PRIMARY, [] { Go(P_BRAVE); });
        Button(g, "again", RectF(rc.X + 22, rc.GetBottom() - 62, rc.Width - 44, 40), L"Run again", BTN_GHOST, [] { StartRun(RUN_ENABLE); }, L"\uE72C", true, 13);
    } else {
        Button(g, "apply", RectF(rc.X + 22, rc.GetBottom() - 120, rc.Width - 44, 52), running ? L"Applying…" : L"Apply SuperFast Go", BTN_PRIMARY,
               [] { StartRun(RUN_ENABLE); }, running ? nullptr : L"\uE945", !running, 15.5f);
        Ico(g, L"\uEA18", rc.X + 34, rc.GetBottom() - 40, 10, C(K_DIM));
        Txt(g, L"Safe: every change is backed up first", RectF(rc.X + 48, rc.GetBottom() - 52, rc.Width - 60, 24), F(11.5f), C(K_DIM), 0, 1, false);
    }
    Footer(g, true, L"", nullptr);
    if (!running) Button(g, "next", RectF(X0 + CW - 250, H - 68, 250, 44), finished ? L"Continue  →" : L"Skip for now  →", finished ? BTN_PRIMARY : BTN_GHOST, [] { Go(P_BRAVE); });
}

static void PageBrave(Graphics& g) {
    Header(g, L"Browse with Brave and save even more", L"Most of the data a website uses is not the article you're reading — it's ads, trackers and autoplay videos. Brave blocks them before they ever download.");
    struct Cat { const wchar_t* n; float a, b; };
    Cat cats[] = { { L"News sites", 4.2f, 2.2f }, { L"Blogs & recipes", 3.4f, 2.0f }, { L"Shopping", 3.0f, 2.1f }, { L"Video sites", 6.0f, 4.5f }, { L"Wikipedia & search", 1.2f, 1.1f } };
    RectF ch(X0, 160, 516, 332);
    Card(g, ch, 22);
    Txt(g, L"Data used per page visit", RectF(ch.X + 22, ch.Y + 18, 300, 24), F(16, FS), C(0xFFFFFF), 0, 1, false);
    Dot(g, ch.GetRight() - 178, ch.Y + 30, 5, C(0x6B7596)); Txt(g, L"Chrome / Edge", RectF(ch.GetRight() - 168, ch.Y + 20, 90, 20), F(11.5f), C(K_MUTED), 0, 1, false);
    Dot(g, ch.GetRight() - 66, ch.Y + 30, 5, C(K_BRAVE)); Txt(g, L"Brave", RectF(ch.GetRight() - 56, ch.Y + 20, 50, 20), F(11.5f), C(K_MUTED), 0, 1, false);
    float bx = ch.X + 150, bw = ch.Width - 150 - 90;
    for (int i = 0; i < 5; i++) {
        float y = ch.Y + 62 + i * 46.f;
        float t = Ease(Anim("in:bar" + std::to_string(i), 1.f, 0.05f + i * 0.006f));
        Txt(g, cats[i].n, RectF(ch.X + 22, y, 126, 34), F(12.5f, FS), C(K_TEXT), 0, 1, false);
        float wa = bw * cats[i].a / 6.f * t, wb = bw * cats[i].b / 6.f * t;
        FillRR(g, RectF(bx, y + 2, std::max(wa, 6.f), 13), 6.5f, C(0x3A4466));
        RectF bb(bx, y + 19, std::max(wb, 6.f), 13);
        auto gb = Grad(bb, C(K_BRAVE), C(0xFF9A3D)); FillRR(g, bb, 6.5f, *gb);
        wchar_t v[32]; swprintf(v, 32, L"%.1f MB", cats[i].a);
        Txt(g, v, RectF(bx + wa + 6, y, 60, 17), F(10.5f), C(K_DIM), 0, 1, false);
        swprintf(v, 32, L"%.1f MB", cats[i].b);
        Txt(g, v, RectF(bx + wb + 6, y + 17, 60, 17), F(10.5f), C(0xFDBA9A), 0, 1, false);
        int pct = (int)std::lround((1 - cats[i].b / cats[i].a) * 100);
        RectF pc(ch.GetRight() - 70, y + 6, 52, 22);
        FillRR(g, pc, 11, C(K_GREEN, 36));
        Txt(g, L"−" + std::to_wstring(pct) + L"%", pc, F(11.5f, FB), C(K_GREEN), 1, 1, false);
    }
    Txt(g, L"* Estimates from the typical share of ads, trackers and autoplay media on popular sites. Your savings depend on the sites you visit.",
        RectF(ch.X + 22, ch.GetBottom() - 40, ch.Width - 44, 34), F(10.5f), C(K_DIM));
    // ring card
    RectF rc(X0 + 532, 160, CW - 532, 332);
    Card(g, rc, 22);
    float avg = 0.32f;
    float fa = Ease(Anim("in:ring", 1.f, 0.035f));
    float cx = rc.X + rc.Width / 2, cy = rc.Y + 88, rr = 58;
    Glow(g, cx, cy, 110, 100, C(K_BRAVE, 50));
    RingC(g, cx, cy, rr, C(0x2A2438), 12);
    LinearGradientBrush pb(PointF(cx - rr, cy - rr), PointF(cx + rr, cy + rr), C(K_BRAVE), C(0xFFB86B));
    Pen pen(&pb, 12); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
    g.DrawArc(&pen, cx - rr, cy - rr, rr * 2, rr * 2, -90, 360 * avg * fa);
    Txt(g, std::to_wstring((int)std::lround(avg * 100 * fa)) + L"%", RectF(cx - 60, cy - 24, 120, 40), F(30, FS), C(0xFFFFFF), 1, 1, false);
    Txt(g, L"less data", RectF(cx - 60, cy + 12, 120, 18), F(11.5f), C(K_MUTED), 1, 1, false);
    Txt(g, L"on average, plus no autoplay and faster pages", RectF(rc.X + 18, rc.Y + 158, rc.Width - 36, 36), F(12.5f), C(K_MUTED), 1, 0);
    bool installed = !g_bravePath.empty();
    bool locked = installed && RegIs(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\BraveSoftware\\Brave", L"NetworkPredictionOptions", 2);
    bool lockRunning = g_run.proc && g_run.kind == RUN_BRAVE;
    RectF b1(rc.X + 20, rc.GetBottom() - 116, rc.Width - 40, 48), b2(rc.X + 20, rc.GetBottom() - 60, rc.Width - 40, 40);
    if (g_braveProc) {
        Button(g, "bi", b1, L"Installing Brave…", BTN_BRAVE, nullptr, nullptr, false);
        Spinner(g, b1.X + 26, b1.Y + 24, 9, C(K_BRAVE), 2.5f);
        Txt(g, L"Downloading about 120 MB — please wait", b2, F(11.5f), C(K_MUTED), 1, 1, false);
    } else if (!installed) {
        Button(g, "bi", b1, L"Install Brave (free)", BTN_BRAVE, [] { InstallBrave(); }, L"\uE896", true, 15);
        Button(g, "bw", b2, L"or download from brave.com", BTN_GHOST, [] { OpenUrl(L"https://brave.com/download/"); }, L"\uE8A7", true, 12.5f);
    } else if (!locked) {
        Button(g, "bl", b1, lockRunning ? L"Locking…" : L"Lock Brave in low-data mode", BTN_BRAVE, [] { StartRun(RUN_BRAVE); }, lockRunning ? nullptr : L"\uE72E", !lockRunning, 14);
        Button(g, "bo", b2, L"Open Brave", BTN_GHOST, [] { ShellExecuteW(nullptr, L"open", g_bravePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }, L"\uE8A7", true, 12.5f);
    } else {
        RectF ok(b1.X, b1.Y, b1.Width, 48);
        FillRR(g, ok, 24, C(K_GREEN, 30)); StrokeRR(g, ok, 24, C(K_GREEN, 120));
        Ico(g, L"\uE73E", ok.X + 26, ok.Y + 24, 12, C(K_GREEN));
        Txt(g, L"Brave is locked in low-data mode", RectF(ok.X + 44, ok.Y, ok.Width - 50, 48), F(12.5f, FS), C(0xC6F6E0), 0, 1, false);
        Button(g, "bo", b2, L"Open Brave", BTN_BRAVE, [] { ShellExecuteW(nullptr, L"open", g_bravePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }, L"\uE8A7", true, 13);
    }
    // calculator
    RectF calc(X0, 508, CW, 160);
    Card(g, calc, 22);
    Txt(g, L"How much do you browse each day?", RectF(calc.X + 24, calc.Y + 18, 360, 24), F(16, FS), C(0xFFFFFF), 0, 1, false);
    int mb = (int)(100 + std::round(g_browse * 2900 / 50.f) * 50);
    std::wstring mbs = mb >= 1000 ? (std::to_wstring(mb / 1000) + L"." + std::to_wstring((mb % 1000) / 100) + L" GB / day") : (std::to_wstring(mb) + L" MB / day");
    Txt(g, mbs, RectF(calc.X + 24, calc.Y + 44, 300, 32), F(24, FS), C(0xFFB86B), 0, 1, false);
    Slider(g, "slider", RectF(calc.X + 30, calc.Y + 104, 300, 24), &g_browse);
    Txt(g, L"100 MB", RectF(calc.X + 24, calc.Y + 128, 80, 18), F(10.5f), C(K_DIM), 0, 1, false);
    Txt(g, L"3 GB", RectF(calc.X + 276, calc.Y + 128, 60, 18), F(10.5f), C(K_DIM), 2, 1, false);
    double savedMonth = mb * 30.0 * avg / 1024.0, savedYear = savedMonth * 12;
    wchar_t a[64], b[64], c[64];
    swprintf(a, 64, L"%.1f GB", savedMonth); swprintf(b, 64, L"%.1f GB", savedYear); swprintf(c, 64, L"≈ %.0f days", 30.0 * avg);
    struct Stat { std::wstring v, l; } stats[3] = { { a, L"saved every month" }, { c, L"of free browsing every month" }, { b, L"saved every year" } };
    float sw = (CW - 380 - 24) / 3;
    for (int i = 0; i < 3; i++) {
        RectF s(calc.X + 370 + i * sw, calc.Y + 26, sw - 12, 110);
        FillRR(g, s, 16, C(0xFFFFFF, 7));
        Txt(g, stats[i].v, RectF(s.X, s.Y + 22, s.Width, 36), F(25, FS), i == 1 ? C(K_GREEN) : C(0xFFFFFF), 1, 1, false);
        Txt(g, stats[i].l, RectF(s.X + 8, s.Y + 62, s.Width - 16, 36), F(11.5f), C(K_MUTED), 1, 0);
    }
    Footer(g, true, L"Go to my dashboard  →", [] { Go(P_DASH); });
}

static void PageDash(Graphics& g) {
    Header(g, L"Your data dashboard", L"A live view of how much data your computer is using right now, and whether every data-saving setting is still switched on.");
    RectF lc(X0, 160, CW, 262);
    Card(g, lc, 22);
    Txt(g, L"Live network usage", RectF(lc.X + 24, lc.Y + 18, 300, 24), F(16, FS), C(0xFFFFFF), 0, 1, false);
    std::wstring how = !g_connChecked ? L"" : !g_conn.link ? L"Not connected" :
        g_conn.type == 2 ? L"via USB cable" : g_conn.type == 1 ? (L"via Wi-Fi “" + g_conn.name + L"”") : L"via " + g_conn.name;
    Txt(g, how, RectF(lc.X + 24, lc.Y + 42, 360, 18), F(12), C(K_MUTED), 0, 1, false);
    struct Big { std::wstring v, l; uint32_t c; } bigs[3] = { { FmtRate(g_downS.back()), L"download now", K_A2 }, { FmtRate(g_upS.back()), L"upload now", K_A1 },
                                                             { FmtBytes(g_sessIn + g_sessOut), L"used since app opened", 0xFFFFFF } };
    for (int i = 0; i < 3; i++) {
        float x = lc.GetRight() - 470 + i * 156.f;
        Txt(g, bigs[i].v, RectF(x, lc.Y + 14, 150, 30), F(20, FS), C(bigs[i].c), 0, 1, false);
        Txt(g, bigs[i].l, RectF(x, lc.Y + 42, 150, 18), F(11.5f), C(K_MUTED), 0, 1, false);
    }
    RectF ca(lc.X + 60, lc.Y + 76, lc.Width - 84, 162);
    float mx = 32; for (auto v : g_downS) mx = std::max(mx, v); for (auto v : g_upS) mx = std::max(mx, v);
    float nice[] = { 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536 };
    for (float n : nice) if (mx <= n) { mx = n; break; }
    for (int i = 0; i <= 4; i++) {
        float y = ca.GetBottom() - ca.Height * i / 4;
        Pen gp(C(0xFFFFFF, i == 0 ? 30 : 10), 1); if (i) gp.SetDashStyle(DashStyleDash);
        g.DrawLine(&gp, ca.X, y, ca.GetRight(), y);
        Txt(g, FmtRate(mx * i / 4), RectF(lc.X + 4, y - 9, 52, 18), F(9.5f), C(K_DIM), 2, 1, false);
    }
    auto series = [&](const std::vector<float>& s, Color c, bool fill) {
        std::vector<PointF> p;
        for (int i = 0; i < 120; i++) p.push_back(PointF(ca.X + ca.Width * i / 119.f, ca.GetBottom() - std::min(s[i], mx) / mx * ca.Height));
        if (fill) {
            GraphicsPath fp; fp.AddCurve(p.data(), (INT)p.size(), 0.35f);
            fp.AddLine(p.back(), PointF(ca.GetRight(), ca.GetBottom())); fp.AddLine(PointF(ca.GetRight(), ca.GetBottom()), PointF(ca.X, ca.GetBottom()));
            fp.CloseFigure();
            LinearGradientBrush fb(PointF(0, ca.Y), PointF(0, ca.GetBottom()), CA(c, 110), CA(c, 0));
            g.FillPath(&fb, &fp);
        }
        Pen lp(c, 2.2f); lp.SetLineJoin(LineJoinRound);
        g.DrawCurve(&lp, p.data(), (INT)p.size(), 0.35f);
    };
    GraphicsState st = g.Save(); g.SetClip(RectF(ca.X, ca.Y - 4, ca.Width, ca.Height + 5), CombineModeIntersect);
    series(g_downS, C(K_A2), true);
    series(g_upS, C(K_A1), false);
    g.Restore(st);
    Dot(g, ca.GetRight(), ca.GetBottom() - std::min(g_downS.back(), mx) / mx * ca.Height, 4.5f, C(K_A2));
    Txt(g, L"last 2 minutes", RectF(ca.X, ca.GetBottom() + 4, 200, 16), F(10), C(K_DIM), 0, 1, false);
    Dot(g, ca.GetRight() - 150, ca.GetBottom() + 12, 4, C(K_A2)); Txt(g, L"download", RectF(ca.GetRight() - 142, ca.GetBottom() + 4, 70, 16), F(10), C(K_MUTED), 0, 1, false);
    Dot(g, ca.GetRight() - 70, ca.GetBottom() + 12, 4, C(K_A1)); Txt(g, L"upload", RectF(ca.GetRight() - 62, ca.GetBottom() + 4, 60, 16), F(10), C(K_MUTED), 0, 1, false);
    // health
    RectF hc(X0, 438, 520, 232);
    Card(g, hc, 22);
    Txt(g, L"Data-saving protection", RectF(hc.X + 22, hc.Y + 16, 260, 24), F(16, FS), C(0xFFFFFF), 0, 1, false);
    RectF chip(hc.GetRight() - 196, hc.Y + 16, 176, 26);
    if (!g_applied) { FillRR(g, chip, 13, C(0xFFFFFF, 14)); Txt(g, L"Not applied yet", chip, F(11.5f, FS), C(K_MUTED), 1, 1, false); }
    else if (g_healthBad == 0) { FillRR(g, chip, 13, C(K_GREEN, 36)); Txt(g, L"All protections on", chip, F(11.5f, FS), C(K_GREEN), 1, 1, false); }
    else { FillRR(g, chip, 13, C(K_RED, 40)); Txt(g, std::to_wstring(g_healthBad) + L" need repair", chip, F(11.5f, FS), C(K_RED), 1, 1, false); }
    for (size_t i = 0; i < g_health.size(); i++) {
        float x = hc.X + 22 + (i % 2) * 248.f, y = hc.Y + 54 + (i / 2) * 42.f;
        const HealthItem& h = g_health[i];
        Color c = h.state == 1 ? C(K_GREEN) : h.state == 0 ? (g_applied ? C(K_RED) : C(K_DIM)) : C(K_DIM);
        Dot(g, x + 10, y + 16, 10, CA(c, 36));
        Ico(g, h.state == 1 ? L"\uE73E" : h.state == 0 ? L"\uE711" : L"\uE738", x + 10, y + 16, 8, c);
        Txt(g, h.name, RectF(x + 28, y + 2, 210, 18), F(12.5f, FS), C(K_TEXT), 0, 1, false);
        Txt(g, h.detail, RectF(x + 28, y + 19, 210, 16), F(10.5f), C(K_MUTED), 0, 1, false);
    }
    // actions
    RectF ac(X0 + 536, 438, CW - 536, 232);
    Card(g, ac, 22);
    bool running = g_run.proc != nullptr;
    Button(g, "reapply", RectF(ac.X + 20, ac.Y + 20, ac.Width - 40, 46), running ? L"Working…" : (g_applied ? L"Re-apply now" : L"Apply SuperFast Go"), BTN_PRIMARY,
           [] { StartRun(RUN_ENABLE); }, running ? nullptr : L"\uE72C", !running, 14);
    if (running) Spinner(g, ac.X + 46, ac.Y + 43, 8, C(0xFFFFFF), 2.5f);
    Button(g, "undo", RectF(ac.X + 20, ac.Y + 76, ac.Width - 40, 40), L"Undo everything", BTN_SECOND, [] {
        if (MessageBoxW(g_hwnd, L"This puts every Windows, browser and update setting back the way it was before SuperFast Go.\n\n"
                               L"Use it when you are on unlimited Wi-Fi (for example to install updates), then apply SuperFast Go again before going back to mobile data.\n\n"
                               L"Undo now?", L"SuperFast Go", MB_YESNO | MB_ICONQUESTION) == IDYES) StartRun(RUN_UNDO);
    }, L"\uE7A7", !running, 13);
    Txt(g, L"Check-up every time I sign in", RectF(ac.X + 22, ac.Y + 130, ac.Width - 90, 20), F(12.5f, FS), C(K_TEXT), 0, 1, false);
    Txt(g, L"Opens this app only if Windows switched something back on", RectF(ac.X + 22, ac.Y + 150, ac.Width - 90, 32), F(10.5f), C(K_MUTED));
    Toggle(g, "checkup", ac.GetRight() - 66, ac.Y + 134, &g_optCheckup);
    static int s_last = -1;   // write the sign-in entry only when the toggle actually changes
    if (s_last != (int)g_optCheckup) { if (s_last != -1 && g_applied) SetCheckup(g_optCheckup); s_last = (int)g_optCheckup; }
    Txt(g, L"Auto-repair also runs at every start and every new network.", RectF(ac.X + 22, ac.GetBottom() - 44, ac.Width - 44, 34), F(10.5f), C(K_DIM));
    Footer(g, true, L"", nullptr);
    Txt(g, L"SuperFast Go is free and open source — a FlyHigh Education Foundation project", RectF(X0 + 140, H - 68, CW - 140, 44), F(11.5f), C(K_DIM), 2, 1, false);
}

// ================================================================ render
static void Render(Graphics& g) {
    g_hits.clear();
    g_animating = false;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetCompositingQuality(CompositingQualityHighQuality);
    SolidBrush bg(C(K_BG)); g.FillRectangle(&bg, 0.f, 0.f, W, H);
    Glow(g, 1060, 40, 420, 260, C(K_A1, 55));
    Glow(g, 620, 800, 460, 240, C(K_A2, 30));
    Sidebar(g);
    float e = Ease((float)(g_time - g_pageStart) / 0.38f);
    if (e < 1) g_animating = true;
    GraphicsState st = g.Save();
    g.TranslateTransform((1 - e) * 26, 0);
    switch (g_page) {
    case P_WELCOME: PageWelcome(g); break;
    case P_CHOOSE: PageChoose(g); break;
    case P_TUTORIAL: PageTutorial(g); break;
    case P_CHECK: PageCheck(g); break;
    case P_OPTIMIZE: PageOptimize(g); break;
    case P_BRAVE: PageBrave(g); break;
    case P_DASH: PageDash(g); break;
    }
    g.Restore(st);
    if (e < 1) { SolidBrush ov(C(K_BG, (int)(235 * (1 - e)))); g.FillRectangle(&ov, SBW + 1, 0.f, W - SBW, H); }
}

// ================================================================ window
static HDC g_memDC = nullptr; static HBITMAP g_memBmp = nullptr, g_oldBmp = nullptr; static int g_bw = 0, g_bh = 0; static void* g_bits = nullptr;
static const DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

static void SizeWindowForDpi(HWND hwnd, UINT dpi, const RECT* suggested) {
    HMONITOR mon = suggested ? MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST) : MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) }; GetMonitorInfoW(mon, &mi);
    // Small laptop screens (e.g. 1366x768, or 1080p at 150%): shrink the whole UI so it always fits.
    RECT fr{ 0, 0, 0, 0 }; AdjustWindowRectExForDpi(&fr, kStyle, FALSE, 0, dpi);
    float availW = (float)(mi.rcWork.right - mi.rcWork.left - (fr.right - fr.left)) - 8;
    float availH = (float)(mi.rcWork.bottom - mi.rcWork.top - (fr.bottom - fr.top)) - 8;
    S = std::min(dpi / 96.f, std::min(availW / W, availH / H));
    S = std::max(S, 0.5f);
    RECT r{ 0, 0, (LONG)std::lround(W * S), (LONG)std::lround(H * S) };
    AdjustWindowRectExForDpi(&r, kStyle, FALSE, 0, dpi);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (suggested) SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    else {
        int x = mi.rcWork.left + std::max(0, (int)(mi.rcWork.right - mi.rcWork.left - w) / 2);
        int y = mi.rcWork.top + std::max(0, (int)(mi.rcWork.bottom - mi.rcWork.top - h) / 2);
        SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
static const Hit* HitAt(float x, float y) {
    for (auto it = g_hits.rbegin(); it != g_hits.rend(); ++it) if (it->r.Contains(x, y)) return &*it;
    return nullptr;
}
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        BOOL dark = TRUE; DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        COLORREF cap = RGB(0x0D, 0x12, 0x22); DwmSetWindowAttribute(hwnd, 35, &cap, sizeof(cap));
        COLORREF txt = RGB(0xEE, 0xF1, 0xFA); DwmSetWindowAttribute(hwnd, 36, &txt, sizeof(txt));
        int corner = 2; DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
        SetTimer(hwnd, 1, 16, nullptr);
        SetTimer(hwnd, 2, 1000, nullptr);
        SetTimer(hwnd, 3, 300, nullptr);
        return 0;
    }
    case WM_DPICHANGED: SizeWindowForDpi(hwnd, HIWORD(wp), (RECT*)lp); InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        int w = std::max(1L, rc.right), h = std::max(1L, rc.bottom);
        if (w != g_bw || h != g_bh || !g_memDC) {
            if (g_memDC) { SelectObject(g_memDC, g_oldBmp); DeleteObject(g_memBmp); DeleteDC(g_memDC); }
            g_memDC = CreateCompatibleDC(hdc);
            BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            g_memBmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &g_bits, nullptr, 0);
            g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_memBmp);
            g_bw = w; g_bh = h;
        }
        g_time = GetTickCount64() / 1000.0;
        {
            // Draw through a premultiplied-alpha GDI+ bitmap that shares the DIB's memory,
            // so semi-transparent fills blend correctly; then blit the DIB to the window.
            Bitmap target(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)g_bits);
            Graphics g(&target);
            g.ScaleTransform(S, S);
            Render(g);
        }
        BitBlt(hdc, 0, 0, w, h, g_memDC, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) { if (g_animating || !g_dragId.empty()) InvalidateRect(hwnd, nullptr, FALSE); }
        else if (wp == 2) {
            static int tick = 0; tick++;
            SampleNet();
            if (g_page == P_CHECK && tick % 2 == 0) CheckConn();
            if (g_page == P_DASH && tick % 3 == 0) CheckConn();
            if (g_page == P_DASH && tick % 5 == 0) CheckHealth();
            if (g_page == P_BRAVE && tick % 2 == 0) g_bravePath = BravePath();
            if (g_braveProc && WaitForSingleObject(g_braveProc, 0) == WAIT_OBJECT_0) {
                CloseHandle(g_braveProc); g_braveProc = nullptr;
                g_bravePath = BravePath();
                if (g_bravePath.empty()) {
                    if (MessageBoxW(hwnd, L"Brave could not be installed automatically.\n\nOpen the Brave download page instead?", L"SuperFast Go", MB_YESNO | MB_ICONINFORMATION) == IDYES)
                        OpenUrl(L"https://brave.com/download/");
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        } else if (wp == 3) {
            if (g_run.proc) { PollRun(); InvalidateRect(hwnd, nullptr, FALSE); }
        }
        return 0;
    case WM_MOUSEMOVE: {
        float x = GET_X_LPARAM(lp) / S, y = GET_Y_LPARAM(lp) / S;
        if (!g_dragId.empty()) { if (g_dragFn) g_dragFn((x - g_dragTrack.X) / g_dragTrack.Width); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        const Hit* h = HitAt(x, y);
        std::string hot = h ? h->id : std::string();
        if (hot != g_hot) { g_hot = hot; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 }; TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_dragId.empty()) { g_hot.clear(); InvalidateRect(hwnd, nullptr, FALSE); } return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(nullptr, (g_hot.empty() && g_dragId.empty()) ? IDC_ARROW : IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: {
        float x = GET_X_LPARAM(lp) / S, y = GET_Y_LPARAM(lp) / S;
        const Hit* h = HitAt(x, y);
        if (h) {
            g_down = h->id;
            if (h->drag) { g_dragId = h->id; g_dragFn = h->drag; g_dragTrack = h->track; g_dragFn((x - g_dragTrack.X) / g_dragTrack.Width); }
            SetCapture(hwnd);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        float x = GET_X_LPARAM(lp) / S, y = GET_Y_LPARAM(lp) / S;
        ReleaseCapture();
        std::string d = g_down; g_down.clear();
        bool wasDrag = !g_dragId.empty(); g_dragId.clear(); g_dragFn = nullptr;
        if (!wasDrag && !d.empty()) {
            const Hit* h = HitAt(x, y);
            if (h && h->id == d && h->click) { auto fn = h->click; fn(); }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_RIGHT && g_page == P_TUTORIAL) { g_tut++; InvalidateRect(hwnd, nullptr, FALSE); }
        if (wp == VK_LEFT && g_page == P_TUTORIAL && g_tut > 0) { g_tut--; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_CLOSE:
        if (g_run.proc && MessageBoxW(hwnd, L"SuperFast Go is still applying changes. Close anyway? (The changes keep running in the background.)", L"SuperFast Go", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HICON MakeIcon(int size) {
    Bitmap bmp(size, size, PixelFormat32bppARGB);
    {
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        float s = size / 64.f;
        g.ScaleTransform(s, s);
        RectF r(2, 2, 60, 60);
        auto br = Grad(r, C(K_A1), C(K_A2)); FillRR(g, r, 16, *br);
        Ico(g, L"\uE945", 32, 33, 26, C(0xFFFFFF));
    }
    HICON h = nullptr; bmp.GetHICON(&h);
    return h;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int nShow) {
    g_checkupMode = cmdLine && wcsstr(cmdLine, L"--checkup") != nullptr;
    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"Local\\SuperFastGo.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"SuperFastGoWnd", nullptr);
        if (other && !g_checkupMode) { ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    GdiplusStartupInput gsi; ULONG_PTR tok; GdiplusStartup(&tok, &gsi, nullptr);
    if (!FamOk(L"Segoe Fluent Icons")) g_famIcon = L"Segoe MDL2 Assets";
    if (!FamOk(L"Segoe UI Semibold")) g_famSemi = L"Segoe UI";

    CheckHealth();
    g_browsers = DetectBrowsers();
    g_optCheckup = !g_applied || CheckupEnabled();
    if (g_checkupMode && (!g_applied || g_healthBad == 0)) return 0;   // all good: stay invisible

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc; wc.hInstance = hInst; wc.lpszClassName = L"SuperFastGoWnd";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    if (!wc.hIcon) wc.hIcon = MakeIcon(64);
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"SuperFast Go — by FlyHigh Education Foundation", kStyle,
                             CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, hInst, nullptr);
    SizeWindowForDpi(g_hwnd, GetDpiForWindow(g_hwnd), nullptr);
    if (g_applied) { g_maxPage = P_COUNT - 1; g_page = P_DASH; CheckConn(); }
    // preview switches (used for screenshots): --page N --method M --os O --step S --answer A
    auto argi = [&](const wchar_t* k, int def) { const wchar_t* p = cmdLine ? wcsstr(cmdLine, k) : nullptr; return p ? _wtoi(p + wcslen(k)) : def; };
    if (cmdLine && wcsstr(cmdLine, L"--page ")) {
        g_page = std::clamp(argi(L"--page ", 0), 0, P_COUNT - 1); g_maxPage = std::max(g_maxPage, g_page);
        g_method = argi(L"--method ", 0); g_os = argi(L"--os ", 0); g_tut = argi(L"--step ", 0); g_answer = argi(L"--answer ", -1);
        if (g_page == P_CHECK || g_page == P_DASH) CheckConn();
    }
    g_time = GetTickCount64() / 1000.0; g_pageStart = g_time - 1;
    SampleNet();
    ShowWindow(g_hwnd, nShow);
    UpdateWindow(g_hwnd);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { TranslateMessage(&m); DispatchMessageW(&m); }
    CoUninitialize();
    if (mtx) CloseHandle(mtx);
    return 0;
}
