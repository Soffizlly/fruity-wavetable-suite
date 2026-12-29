#include "PlatformWindow.hpp"

#ifndef __APPLE__

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <commdlg.h>
#include <oleidl.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace fwt::ui {

namespace {

constexpr UINT_PTR kRepaintTimerId = 0x46575401;
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef WM_DPICHANGED_AFTERPARENT
#define WM_DPICHANGED_AFTERPARENT 0x02E3
#endif

// Authentic FL Studio / Sytrus Popup Menu Palette (#ABB4BC slate surface + #525E67 hover bar)
constexpr COLORREF kFLMenuBgCol      = RGB(171, 180, 188);
constexpr COLORREF kFLMenuHoverCol   = RGB(82, 94, 103);
constexpr COLORREF kFLMenuTextCol    = RGB(18, 22, 26);
constexpr COLORREF kFLMenuTextHovCol = RGB(230, 235, 240);
constexpr COLORREF kFLMenuTextDisCol = RGB(112, 120, 128);
constexpr COLORREF kFLMenuSepCol     = RGB(142, 151, 160);

float queryWindowDpiScale(HWND hwnd) noexcept {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static GetDpiForWindowFn s_fn = []() -> GetDpiForWindowFn {
        HMODULE hUser = GetModuleHandleW(L"user32.dll");
        if (!hUser) return nullptr;
        return reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(hUser, "GetDpiForWindow"));
    }();
    if (s_fn && hwnd) {
        UINT dpi = s_fn(hwnd);
        if (dpi >= 72 && dpi <= 480) {
            return static_cast<float>(dpi) / 96.0f;
        }
    }
    HDC screenDc = GetDC(nullptr);
    float scale = 1.0f;
    if (screenDc) {
        int dpiX = GetDeviceCaps(screenDc, LOGPIXELSX);
        if (dpiX >= 72 && dpiX <= 480) scale = static_cast<float>(dpiX) / 96.0f;
        ReleaseDC(nullptr, screenDc);
    }
    return scale;
}

HCURSOR resolveWin32Cursor(CursorKind kind) noexcept {
    switch (kind) {
        case CursorKind::SizeNS:   return LoadCursorA(nullptr, IDC_SIZENS);
        case CursorKind::SizeWE:   return LoadCursorA(nullptr, IDC_SIZEWE);
        case CursorKind::SizeNWSE: return LoadCursorA(nullptr, IDC_SIZENWSE);
        case CursorKind::SizeNESW: return LoadCursorA(nullptr, IDC_SIZENESW);
        case CursorKind::Hand:     return LoadCursorA(nullptr, IDC_HAND);
        case CursorKind::Arrow:
        default:                   return LoadCursorA(nullptr, IDC_ARROW);
    }
}

using SubclassProcFn = LRESULT(CALLBACK*)(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
using SetWindowSubclassFn = BOOL(WINAPI*)(HWND, SubclassProcFn, UINT_PTR, DWORD_PTR);
using RemoveWindowSubclassFn = BOOL(WINAPI*)(HWND, SubclassProcFn, UINT_PTR);
using DefSubclassProcFn = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);

struct ComCtlSubclassApi {
    SetWindowSubclassFn setFn = nullptr;
    RemoveWindowSubclassFn removeFn = nullptr;
    DefSubclassProcFn defFn = nullptr;

    static const ComCtlSubclassApi& Instance() noexcept {
        static ComCtlSubclassApi s_api = []() {
            ComCtlSubclassApi api{};
            if (HMODULE hMod = LoadLibraryW(L"comctl32.dll")) {
                api.setFn = reinterpret_cast<SetWindowSubclassFn>(GetProcAddress(hMod, "SetWindowSubclass"));
                api.removeFn = reinterpret_cast<RemoveWindowSubclassFn>(GetProcAddress(hMod, "RemoveWindowSubclass"));
                api.defFn = reinterpret_cast<DefSubclassProcFn>(GetProcAddress(hMod, "DefSubclassProc"));
            }
            return api;
        }();
        return s_api;
    }
};

HWND findHostPluginFormWindow(HWND hParent) noexcept {
    if (!hParent || !IsWindow(hParent)) return nullptr;
    if ((GetWindowLongW(hParent, GWL_STYLE) & WS_CHILD) == 0) {
        return hParent;
    }
    HWND cand = GetParent(hParent);
    if (!cand || !IsWindow(cand)) return nullptr;
    RECT prc{}, crc{};
    if (!GetWindowRect(hParent, &prc) || !GetWindowRect(cand, &crc)) return nullptr;
    const int dW = (crc.right - crc.left) - (prc.right - prc.left);
    const int dH = (crc.bottom - crc.top) - (prc.bottom - prc.top);
    if (dW >= 0 && dW <= 48 && dH >= 0 && dH <= 96) {
        return cand;
    }
    return nullptr;
}

struct Win32OwnerDrawMenuItem {
    std::wstring wLabel;
    bool isSeparator = false;
    bool checked = false;
    bool bold = false;
    bool enabled = true;
    bool hasSubmenu = false;
    bool hasColumnBreak = false;
};

struct FLMenuGdiResources {
    HBRUSH bgBrush = nullptr;
    HBRUSH hoverBrush = nullptr;
    mutable std::mutex fontMutex;
    mutable std::unordered_map<int, HFONT> fonts;

    FLMenuGdiResources() {
        bgBrush = CreateSolidBrush(kFLMenuBgCol);
        hoverBrush = CreateSolidBrush(kFLMenuHoverCol);
    }

    ~FLMenuGdiResources() {
        if (bgBrush) DeleteObject(bgBrush);
        if (hoverBrush) DeleteObject(hoverBrush);
        for (auto& kv : fonts) {
            if (kv.second) DeleteObject(kv.second);
        }
    }

    HFONT getFont(int pxHeight, bool bold) const {
        pxHeight = std::clamp(pxHeight, 10, 36);
        const int key = (pxHeight << 1) | (bold ? 1 : 0);
        std::lock_guard<std::mutex> lock(fontMutex);
        auto it = fonts.find(key);
        if (it != fonts.end()) return it->second;
        HFONT f = CreateFontW(
            -pxHeight, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        fonts.emplace(key, f);
        return f;
    }

    static const FLMenuGdiResources& Instance() {
        static FLMenuGdiResources s_res;
        return s_res;
    }
};

std::string wideToUtf8(const wchar_t* wstr) {
    if (!wstr || !wstr[0]) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& str) {
    if (str.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (needed <= 1) return {};
    std::wstring out(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, out.data(), needed);
    return out;
}

KeyModifiers currentMods() noexcept {
    KeyModifiers m;
    m.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    m.ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    m.alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
    return m;
}

// OLE IDropTarget supporting CF_HDROP + Unicode text file paths (for FL Browser & Explorer)
class Win32FileDropTarget final : public IDropTarget {
public:
    explicit Win32FileDropTarget(PlatformWindow* owner, IEditorView* view)
        : m_owner(owner), m_view(view) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *ppvObject = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(m_refCount.fetch_add(1, std::memory_order_relaxed) + 1);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = static_cast<ULONG>(m_refCount.fetch_sub(1, std::memory_order_acq_rel) - 1);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override {
        if (!m_view || !m_view->canAcceptDrop()) {
            *pdwEffect = DROPEFFECT_NONE;
            return S_OK;
        }
        std::string path = extractPath(pDataObj);
        if (!path.empty()) {
            *pdwEffect = DROPEFFECT_COPY;
            m_view->onDragHover(true);
            m_owner->requestRepaint();
        } else {
            *pdwEffect = DROPEFFECT_NONE;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* pdwEffect) override {
        *pdwEffect = (m_view && m_view->canAcceptDrop()) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (m_view) {
            m_view->onDragHover(false);
            m_owner->requestRepaint();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) override {
        if (m_view) {
            m_view->onDragHover(false);
            std::string path = extractPath(pDataObj);
            if (!path.empty()) {
                m_view->onFileDropped(path);
                *pdwEffect = DROPEFFECT_COPY;
            } else {
                *pdwEffect = DROPEFFECT_NONE;
            }
            m_owner->requestRepaint();
        }
        return S_OK;
    }

private:
    static std::string extractPath(IDataObject* dataObj) {
        if (!dataObj) return {};

        FORMATETC fmtDrop{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg{};
        if (SUCCEEDED(dataObj->GetData(&fmtDrop, &stg))) {
            HDROP hDrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
            std::string result;
            if (hDrop) {
                wchar_t fileBuf[MAX_PATH * 2]{};
                if (DragQueryFileW(hDrop, 0, fileBuf, MAX_PATH * 2) > 0) {
                    result = wideToUtf8(fileBuf);
                }
                GlobalUnlock(stg.hGlobal);
            }
            ReleaseStgMedium(&stg);
            if (!result.empty()) return result;
        }

        FORMATETC fmtText{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        if (SUCCEEDED(dataObj->GetData(&fmtText, &stg))) {
            const wchar_t* txt = static_cast<const wchar_t*>(GlobalLock(stg.hGlobal));
            std::string result;
            if (txt) {
                result = wideToUtf8(txt);
                GlobalUnlock(stg.hGlobal);
            }
            ReleaseStgMedium(&stg);
            if (result.size() > 4 && result.find(".wav") != std::string::npos) {
                return result;
            }
        }
        return {};
    }

    std::atomic<int32_t> m_refCount{1};
    PlatformWindow* m_owner = nullptr;
    IEditorView* m_view = nullptr;
};

} // namespace

struct Win32Bridge {
    static LRESULT CALLBACK ParentSubclassProc(
        HWND hParent, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uId, DWORD_PTR dwRefData)
    {
        auto* self = reinterpret_cast<PlatformWindow*>(dwRefData);
        const auto& api = ComCtlSubclassApi::Instance();
        if (msg == WM_NCDESTROY) {
            if (api.removeFn) {
                api.removeFn(hParent, &Win32Bridge::ParentSubclassProc, uId);
            }
            if (self) {
                self->m_subclassedParent = 0;
            }
            return api.defFn ? api.defFn(hParent, msg, wParam, lParam)
                             : DefWindowProcW(hParent, msg, wParam, lParam);
        }
        LRESULT res = api.defFn ? api.defFn(hParent, msg, wParam, lParam)
                                : DefWindowProcW(hParent, msg, wParam, lParam);
        if (self && (msg == WM_SIZE || msg == WM_WINDOWPOSCHANGED)) {
            self->syncToParentClientRect(true);
        }
        return res;
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<PlatformWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self || !self->m_view) {
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        IEditorView* view = self->m_view;

        switch (msg) {
            case WM_ERASEBKGND:
                return 1;

            case WM_SETCURSOR: {
                if (LOWORD(lParam) == HTCLIENT) {
                    if (self->m_cursorHidden) {
                        SetCursor(nullptr);
                        return TRUE;
                    }
                    if (!self->m_resizingGrip && !self->m_mouseDragging) {
                        POINT pt{};
                        if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
                            const int lx = self->toLogicalX(static_cast<float>(pt.x));
                            const int ly = self->toLogicalY(static_cast<float>(pt.y));
                            const ResizeHitZone zone = self->hitTestResizeZone(lx, ly);
                            const bool hovGrip = (zone == ResizeHitZone::BottomRight);
                            if (hovGrip != self->m_hoveringGrip) {
                                self->m_hoveringGrip = hovGrip;
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            self->m_activeCursor = (zone != ResizeHitZone::None)
                                ? PlatformWindow::cursorForResizeZone(zone)
                                : view->onQueryCursor(lx, ly);
                        }
                    }
                    SetCursor(resolveWin32Cursor(self->m_activeCursor));
                    return TRUE;
                }
                break;
            }

            case WM_DPICHANGED:
            case WM_DPICHANGED_AFTERPARENT: {
                float newDpi = queryWindowDpiScale(hwnd);
                if (std::fabs(newDpi - self->m_dpiScale) > 0.01f) {
                    self->m_dpiScale = newDpi;
                    self->applyNativeWindowSize();
                    view->onUserScaleChanged(self->m_userScale);
                }
                return 0;
            }

            case WM_SIZE: {
                if (!self->m_inInternalResize && !self->m_resizingGrip) {
                    int cw = std::max(1, static_cast<int>(LOWORD(lParam)));
                    int ch = std::max(1, static_cast<int>(HIWORD(lParam)));
                    if (view->supportsResponsiveLayout()) {
                        const float sc = std::max(0.5f, self->uiLayoutScale());
                        const int minW = std::max(1, view->minViewportWidth());
                        const int minH = std::max(1, view->minViewportHeight());
                        const int maxW = std::max(minW, view->maxViewportWidth());
                        const int maxH = std::max(minH, view->maxViewportHeight());
                        const int lw = std::clamp(static_cast<int>(std::lround(static_cast<float>(cw) / sc)), minW, maxW);
                        const int lh = std::clamp(static_cast<int>(std::lround(static_cast<float>(ch) / sc)), minH, maxH);
                        if (lw != self->m_viewportW || lh != self->m_viewportH) {
                            self->m_viewportW = lw;
                            self->m_viewportH = lh;
                            view->onViewportResized(lw, lh);
                        }
                    } else {
                        const int baseW = std::max(1, view->preferredWidth());
                        const int baseH = std::max(1, view->preferredHeight());
                        float scaleX = static_cast<float>(cw) / (static_cast<float>(baseW) * self->m_dpiScale);
                        float scaleY = static_cast<float>(ch) / (static_cast<float>(baseH) * self->m_dpiScale);
                        float newUser = std::clamp(std::min(scaleX, scaleY), PlatformWindow::kMinUserScale, PlatformWindow::kMaxUserScale);
                        if (std::fabs(newUser - self->m_userScale) > 0.01f) {
                            self->m_userScale = newUser;
                        }
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                const int baseW = std::max(1, view->preferredWidth());
                const int baseH = std::max(1, view->preferredHeight());
                RECT rc{};
                GetClientRect(hwnd, &rc);
                const int clientW = std::max(1, static_cast<int>(rc.right - rc.left));
                const int clientH = std::max(1, static_cast<int>(rc.bottom - rc.top));

                if (view->supportsResponsiveLayout()) {
                    const int targetW = (self->m_viewportW > 0) ? self->m_viewportW : baseW;
                    const int targetH = (self->m_viewportH > 0) ? self->m_viewportH : baseH;
                    const float effScale = std::clamp(self->renderScale(), 0.5f, 4.0f);
                    if (self->m_canvas.width() != targetW ||
                        self->m_canvas.height() != targetH ||
                        std::fabs(self->m_canvas.scale() - effScale) > 0.002f) {
                        self->m_canvas.resizeLogical(targetW, targetH, effScale);
                    }
                } else {
                    const float effScale = std::clamp(
                        std::min(static_cast<float>(clientW) / static_cast<float>(baseW),
                                 static_cast<float>(clientH) / static_cast<float>(baseH)),
                        0.5f, 4.0f);

                    if (self->m_canvas.width() != baseW ||
                        self->m_canvas.height() != baseH ||
                        std::fabs(self->m_canvas.scale() - effScale) > 0.002f) {
                        self->m_canvas.resizeLogical(baseW, baseH, effScale);
                    }
                }

                view->onRender(self->m_canvas);
                if (view->showResizeCornerGripVisual()) {
                    self->m_canvas.drawResizeCornerGrip(self->m_hoveringGrip || self->m_resizingGrip,
                                                        view->resizeGripAccentColor());
                }

                const int bmpW = self->m_canvas.physWidth();
                const int bmpH = self->m_canvas.physHeight();

                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = bmpW;
                bmi.bmiHeader.biHeight = -bmpH; // Top-down 32-bit DIB
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;

                SetDIBitsToDevice(
                    hdc, 0, 0, static_cast<DWORD>(bmpW), static_cast<DWORD>(bmpH),
                    0, 0, 0, static_cast<UINT>(bmpH),
                    self->m_canvas.pixels(), &bmi, DIB_RGB_COLORS);

                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_TIMER:
                if (wParam == kRepaintTimerId) {
                    // Safety net in case the host resized the parent without subclass delivery
                    self->syncToParentClientRect(false);
                    view->onTimerTick();
                }
                return 0;

            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK: {
                self->endHiddenParameterDrag();
                SetCapture(hwnd);
                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                const ResizeHitZone zone = self->hitTestResizeZone(lx, ly);

                if (zone != ResizeHitZone::None) {
                    if (msg == WM_LBUTTONDBLCLK) {
                        if (GetCapture() == hwnd) ReleaseCapture();
                        if (view->supportsResponsiveLayout()) {
                            self->m_userScale = 1.0f;
                            self->setViewportSize(view->preferredWidth(), view->preferredHeight(), true);
                        } else {
                            self->setUserScale(1.0f, true);
                        }
                        return 0;
                    }
                    POINT spt{};
                    GetCursorPos(&spt);
                    self->m_resizingGrip = true;
                    self->m_resizeZone = zone;
                    self->m_resizeStartScreenX = spt.x;
                    self->m_resizeStartScreenY = spt.y;
                    self->m_resizeStartScale   = self->m_userScale;
                    self->m_resizeStartViewportW = self->viewportWidth();
                    self->m_resizeStartViewportH = self->viewportHeight();
                    RECT crc{};
                    GetClientRect(hwnd, &crc);
                    self->m_resizeStartPhysW = std::max(1, static_cast<int>(crc.right - crc.left));
                    self->m_resizeStartPhysH = std::max(1, static_cast<int>(crc.bottom - crc.top));
                    HWND hForm = findHostPluginFormWindow(reinterpret_cast<HWND>(self->m_parentHandle));
                    self->m_resizeHostForm = reinterpret_cast<intptr_t>(hForm);
                    if (hForm && IsWindow(hForm)) {
                        RECT frc{};
                        GetWindowRect(hForm, &frc);
                        if ((GetWindowLongW(hForm, GWL_STYLE) & WS_CHILD) != 0) {
                            HWND formParent = GetParent(hForm);
                            if (formParent) {
                                MapWindowPoints(HWND_DESKTOP, formParent, reinterpret_cast<POINT*>(&frc), 2);
                            }
                        }
                        self->m_resizeStartFormX = frc.left;
                        self->m_resizeStartFormY = frc.top;
                    }
                    self->m_activeCursor = PlatformWindow::cursorForResizeZone(zone);
                    SetCursor(resolveWin32Cursor(self->m_activeCursor));
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }

                self->m_mouseDragging = true;
                self->m_activeCursor  = view->onQueryCursor(lx, ly);
                view->onMouseDown(lx, ly, MouseButton::Left, currentMods(), msg == WM_LBUTTONDBLCLK);

                if (view->isContinuousDragActive()) {
                    // Hide & lock mouse cursor immediately on parameter press (exact native FL Studio feel!)
                    self->beginHiddenParameterDrag(lx, ly);
                } else {
                    // Popup menus or single-click buttons may have consumed the click synchronously
                    if (!view->isContinuousDragActive() && GetCapture() != hwnd) {
                        self->m_mouseDragging = false;
                    }
                    SetCursor(resolveWin32Cursor(self->m_activeCursor));
                }
                return 0;
            }

            case WM_RBUTTONDOWN: {
                self->endHiddenParameterDrag();
                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                view->onMouseDown(lx, ly, MouseButton::Right, currentMods(), false);
                return 0;
            }

            case WM_MBUTTONDOWN: {
                self->endHiddenParameterDrag();
                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                view->onMouseDown(lx, ly, MouseButton::Middle, currentMods(), false);
                return 0;
            }

            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);

                if (self->m_resizingGrip) {
                    POINT spt{};
                    GetCursorPos(&spt);
                    const float dx = static_cast<float>(spt.x - self->m_resizeStartScreenX);
                    const float dy = static_cast<float>(spt.y - self->m_resizeStartScreenY);
                    const ResizeHitZone z = self->m_resizeZone;
                    if (view->supportsResponsiveLayout()) {
                        const float sc = std::max(0.5f, self->uiLayoutScale());
                        const int minW = std::max(1, view->minViewportWidth());
                        const int minH = std::max(1, view->minViewportHeight());
                        const int maxW = std::max(minW, view->maxViewportWidth());
                        const int maxH = std::max(minH, view->maxViewportHeight());
                        int newW = self->m_resizeStartViewportW;
                        int newH = self->m_resizeStartViewportH;
                        if (hasResizeZoneFlag(z, ResizeHitZone::Right)) {
                            newW = self->m_resizeStartViewportW + static_cast<int>(std::lround(dx / sc));
                        } else if (hasResizeZoneFlag(z, ResizeHitZone::Left)) {
                            newW = self->m_resizeStartViewportW - static_cast<int>(std::lround(dx / sc));
                        }
                        if (hasResizeZoneFlag(z, ResizeHitZone::Bottom)) {
                            newH = self->m_resizeStartViewportH + static_cast<int>(std::lround(dy / sc));
                        } else if (hasResizeZoneFlag(z, ResizeHitZone::Top)) {
                            newH = self->m_resizeStartViewportH - static_cast<int>(std::lround(dy / sc));
                        }
                        newW = std::clamp(newW, minW, maxW);
                        newH = std::clamp(newH, minH, maxH);

                        const int newPhysW = std::max(1, static_cast<int>(std::lround(static_cast<float>(newW) * sc)));
                        const int newPhysH = std::max(1, static_cast<int>(std::lround(static_cast<float>(newH) * sc)));
                        self->m_viewportW = newW;
                        self->m_viewportH = newH;
                        view->onViewportResized(newW, newH);
                        self->applyNativeWindowSize();

                        self->m_inInternalResize = true;
                        view->onUserScaleChanged(1.0f);
                        self->m_inInternalResize = false;

                        if ((hasResizeZoneFlag(z, ResizeHitZone::Left) || hasResizeZoneFlag(z, ResizeHitZone::Top)) &&
                            self->m_resizeHostForm != 0) {
                            HWND hForm = reinterpret_cast<HWND>(self->m_resizeHostForm);
                            if (IsWindow(hForm)) {
                                int targetX = self->m_resizeStartFormX;
                                int targetY = self->m_resizeStartFormY;
                                if (hasResizeZoneFlag(z, ResizeHitZone::Left)) {
                                    targetX = self->m_resizeStartFormX + (self->m_resizeStartPhysW - newPhysW);
                                }
                                if (hasResizeZoneFlag(z, ResizeHitZone::Top)) {
                                    targetY = self->m_resizeStartFormY + (self->m_resizeStartPhysH - newPhysH);
                                    if ((GetWindowLongW(hForm, GWL_STYLE) & WS_CHILD) != 0 && targetY < 0) {
                                        targetY = 0;
                                    }
                                }
                                SetWindowPos(hForm, nullptr, targetX, targetY, 0, 0,
                                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                            }
                        }
                        UpdateWindow(hwnd);
                    } else {
                        float basePhysW = static_cast<float>(std::max(1, view->preferredWidth())) * self->m_dpiScale;
                        float basePhysH = static_cast<float>(std::max(1, view->preferredHeight())) * self->m_dpiScale;
                        float sdx = hasResizeZoneFlag(z, ResizeHitZone::Left) ? -dx : (hasResizeZoneFlag(z, ResizeHitZone::Right) ? dx : 0.0f);
                        float sdy = hasResizeZoneFlag(z, ResizeHitZone::Top) ? -dy : (hasResizeZoneFlag(z, ResizeHitZone::Bottom) ? dy : 0.0f);
                        float deltaScale = 0.5f * ((sdx / basePhysW) + (sdy / basePhysH));
                        self->setUserScale(self->m_resizeStartScale + deltaScale, true);
                    }
                    self->m_activeCursor = PlatformWindow::cursorForResizeZone(z);
                    SetCursor(resolveWin32Cursor(self->m_activeCursor));
                    return 0;
                }

                if (self->m_cursorHidden && view->isContinuousDragActive()) {
                    POINT spt{};
                    if (GetCursorPos(&spt)) {
                        const int dx = spt.x - self->m_dragAnchorScreenX;
                        const int dy = spt.y - self->m_dragAnchorScreenY;
                        if (dx != 0 || dy != 0) {
                            const float sc = self->effectiveLayoutScale();
                            self->m_virtualDragX += static_cast<float>(dx) / sc;
                            self->m_virtualDragY += static_cast<float>(dy) / sc;
                            SetCursorPos(self->m_dragAnchorScreenX, self->m_dragAnchorScreenY);
                            view->onMouseMove(
                                static_cast<int>(std::lround(self->m_virtualDragX)),
                                static_cast<int>(std::lround(self->m_virtualDragY)),
                                currentMods());
                        }
                    }
                    SetCursor(nullptr);
                    return 0;
                }

                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                const ResizeHitZone zone = !self->m_mouseDragging ? self->hitTestResizeZone(lx, ly) : ResizeHitZone::None;
                const bool hovGrip = (zone == ResizeHitZone::BottomRight);
                if (hovGrip != self->m_hoveringGrip) {
                    self->m_hoveringGrip = hovGrip;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }

                view->onMouseMove(lx, ly, currentMods());

                if (!self->m_mouseDragging) {
                    self->m_activeCursor = (zone != ResizeHitZone::None)
                        ? PlatformWindow::cursorForResizeZone(zone)
                        : view->onQueryCursor(lx, ly);
                }
                SetCursor(resolveWin32Cursor(self->m_activeCursor));
                return 0;
            }

            case WM_MOUSELEAVE:
                if (!self->m_cursorHidden) {
                    if (self->m_hoveringGrip) {
                        self->m_hoveringGrip = false;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    if (!self->m_mouseDragging && !self->m_resizingGrip) {
                        self->m_activeCursor = CursorKind::Arrow;
                    }
                    view->onMouseLeave();
                }
                return 0;

            case WM_CAPTURECHANGED:
            case WM_CANCELMODE: {
                const bool wasHidden = self->m_cursorHidden;
                const int endLx = wasHidden ? static_cast<int>(std::lround(self->m_virtualDragX)) : 0;
                const int endLy = wasHidden ? static_cast<int>(std::lround(self->m_virtualDragY)) : 0;
                self->endHiddenParameterDrag();
                if (self->m_resizingGrip) {
                    self->m_resizingGrip = false;
                    self->m_resizeZone = ResizeHitZone::None;
                    self->m_resizeHostForm = 0;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                if (self->m_mouseDragging) {
                    self->m_mouseDragging = false;
                    view->onMouseUp(endLx, endLy, MouseButton::Left, currentMods());
                }
                return 0;
            }

            case WM_LBUTTONUP: {
                const bool wasHidden = self->m_cursorHidden;
                int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                if (wasHidden) {
                    lx = static_cast<int>(std::lround(self->m_virtualDragX));
                    ly = static_cast<int>(std::lround(self->m_virtualDragY));
                }
                self->endHiddenParameterDrag();
                if (GetCapture() == hwnd) ReleaseCapture();

                if (self->m_resizingGrip) {
                    self->m_resizingGrip = false;
                    self->m_resizeZone = ResizeHitZone::None;
                    self->m_resizeHostForm = 0;
                    const ResizeHitZone zNow = self->hitTestResizeZone(lx, ly);
                    self->m_hoveringGrip = (zNow == ResizeHitZone::BottomRight);
                    self->m_activeCursor = (zNow != ResizeHitZone::None)
                        ? PlatformWindow::cursorForResizeZone(zNow)
                        : view->onQueryCursor(lx, ly);
                    SetCursor(resolveWin32Cursor(self->m_activeCursor));
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                self->m_mouseDragging = false;
                view->onMouseUp(lx, ly, MouseButton::Left, currentMods());

                // Refresh hover state & cursor at the restored anchor position
                POINT cpt{};
                if (GetCursorPos(&cpt) && ScreenToClient(hwnd, &cpt)) {
                    const int hlx = self->toLogicalX(static_cast<float>(cpt.x));
                    const int hly = self->toLogicalY(static_cast<float>(cpt.y));
                    const ResizeHitZone zNow = self->hitTestResizeZone(hlx, hly);
                    self->m_hoveringGrip = (zNow == ResizeHitZone::BottomRight);
                    view->onMouseMove(hlx, hly, currentMods());
                    self->m_activeCursor = (zNow != ResizeHitZone::None)
                        ? PlatformWindow::cursorForResizeZone(zNow)
                        : view->onQueryCursor(hlx, hly);
                } else {
                    const ResizeHitZone zNow = self->hitTestResizeZone(lx, ly);
                    self->m_activeCursor = (zNow != ResizeHitZone::None)
                        ? PlatformWindow::cursorForResizeZone(zNow)
                        : view->onQueryCursor(lx, ly);
                }
                SetCursor(resolveWin32Cursor(self->m_activeCursor));
                return 0;
            }

            case WM_RBUTTONUP: {
                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                view->onMouseUp(lx, ly, MouseButton::Right, currentMods());
                return 0;
            }

            case WM_MBUTTONUP: {
                const int lx = self->toLogicalX(static_cast<float>(GET_X_LPARAM(lParam)));
                const int ly = self->toLogicalY(static_cast<float>(GET_Y_LPARAM(lParam)));
                view->onMouseUp(lx, ly, MouseButton::Middle, currentMods());
                return 0;
            }

            case WM_MOUSEWHEEL: {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &pt);
                const int lx = self->toLogicalX(static_cast<float>(pt.x));
                const int ly = self->toLogicalY(static_cast<float>(pt.y));
                float steps = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
                view->onMouseWheel(lx, ly, steps, currentMods());
                return 0;
            }

            case WM_DROPFILES: {
                HDROP hDrop = reinterpret_cast<HDROP>(wParam);
                wchar_t fileBuf[MAX_PATH * 2]{};
                if (DragQueryFileW(hDrop, 0, fileBuf, MAX_PATH * 2) > 0) {
                    view->onFileDropped(wideToUtf8(fileBuf));
                    self->requestRepaint();
                }
                DragFinish(hDrop);
                return 0;
            }

            case WM_MEASUREITEM: {
                auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                if (mis && mis->CtlType == ODT_MENU && mis->itemData != 0) {
                    const auto* item = reinterpret_cast<const Win32OwnerDrawMenuItem*>(mis->itemData);
                    const float mScale = std::clamp(self->m_dpiScale, 1.0f, 2.5f);
                    if (item->isSeparator) {
                        mis->itemWidth = static_cast<UINT>(std::lround(48.0f * mScale));
                        mis->itemHeight = static_cast<UINT>(std::max(6, static_cast<int>(std::lround(7.0f * mScale))));
                    } else {
                        const auto& res = FLMenuGdiResources::Instance();
                        const int fontPx = static_cast<int>(std::lround(12.0f * mScale));
                        HDC hdc = GetDC(hwnd);
                        HGDIOBJ oldFont = SelectObject(hdc, res.getFont(fontPx, item->bold));
                        SIZE sz{};
                        if (!item->wLabel.empty()) {
                            GetTextExtentPoint32W(hdc, item->wLabel.c_str(),
                                                  static_cast<int>(item->wLabel.size()), &sz);
                        }
                        SelectObject(hdc, oldFont);
                        ReleaseDC(hwnd, hdc);

                        const int leftGutter = static_cast<int>(std::lround(22.0f * mScale));
                        const int rightGutter = static_cast<int>(std::lround((item->hasSubmenu ? 24.0f : 14.0f) * mScale));
                        mis->itemWidth = static_cast<UINT>(leftGutter + sz.cx + rightGutter);
                        mis->itemHeight = static_cast<UINT>(std::max(18, static_cast<int>(std::lround(20.0f * mScale))));
                    }
                    return TRUE;
                }
                break;
            }

            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
                if (dis && dis->CtlType == ODT_MENU && dis->itemData != 0) {
                    const auto* item = reinterpret_cast<const Win32OwnerDrawMenuItem*>(dis->itemData);
                    const auto& res = FLMenuGdiResources::Instance();
                    const float mScale = std::clamp(self->m_dpiScale, 1.0f, 2.5f);
                    const int fontPx = static_cast<int>(std::lround(12.0f * mScale));
                    const int leftGutter = static_cast<int>(std::lround(22.0f * mScale));
                    HDC hdc = dis->hDC;
                    RECT rc = dis->rcItem;

                    const bool hovered = ((dis->itemState & ODS_SELECTED) != 0) &&
                                         !item->isSeparator && (item->enabled || item->hasSubmenu);

                    FillRect(hdc, &rc, hovered ? res.hoverBrush : res.bgBrush);

                    if (item->hasColumnBreak) {
                        HPEN divPen = CreatePen(PS_SOLID, 1, kFLMenuSepCol);
                        HGDIOBJ oldP = SelectObject(hdc, divPen);
                        MoveToEx(hdc, rc.left, rc.top, nullptr);
                        LineTo(hdc, rc.left, rc.bottom);
                        SelectObject(hdc, oldP);
                        DeleteObject(divPen);
                    }

                    if (item->isSeparator) {
                        int midY = (rc.top + rc.bottom) / 2;
                        HPEN sepPen = CreatePen(PS_SOLID, 1, kFLMenuSepCol);
                        HGDIOBJ oldPen = SelectObject(hdc, sepPen);
                        MoveToEx(hdc, rc.left + 4, midY, nullptr);
                        LineTo(hdc, rc.right - 4, midY);
                        SelectObject(hdc, oldPen);
                        DeleteObject(sepPen);
                        return TRUE;
                    }

                    COLORREF txtCol = !item->enabled
                        ? kFLMenuTextDisCol
                        : (hovered ? kFLMenuTextHovCol : kFLMenuTextCol);

                    if (item->checked) {
                        int cx = rc.left + static_cast<int>(std::lround(6.0f * mScale));
                        int cy = (rc.top + rc.bottom) / 2;
                        int d1 = static_cast<int>(std::lround(3.0f * mScale));
                        int d2 = static_cast<int>(std::lround(8.0f * mScale));
                        HPEN chkPen = CreatePen(PS_SOLID, std::max(1, static_cast<int>(std::lround(mScale))), txtCol);
                        HGDIOBJ oldPen = SelectObject(hdc, chkPen);
                        MoveToEx(hdc, cx, cy, nullptr);
                        LineTo(hdc, cx + d1, cy + d1);
                        LineTo(hdc, cx + d2, cy - d1);
                        SelectObject(hdc, oldPen);
                        DeleteObject(chkPen);
                    }

                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, txtCol);
                    HGDIOBJ oldFont = SelectObject(hdc, res.getFont(fontPx, item->bold));

                    const int rightPad = static_cast<int>(std::lround((item->hasSubmenu ? 18.0f : 6.0f) * mScale));
                    RECT textRc{rc.left + leftGutter, rc.top, rc.right - rightPad, rc.bottom};
                    DrawTextW(hdc, item->wLabel.c_str(), static_cast<int>(item->wLabel.size()),
                              &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                    SelectObject(hdc, oldFont);

                    if (item->hasSubmenu) {
                        int ax = rc.right - static_cast<int>(std::lround(11.0f * mScale));
                        int ay = (rc.top + rc.bottom) / 2;
                        int ar = static_cast<int>(std::lround(4.0f * mScale));
                        HPEN arrPen = CreatePen(PS_SOLID, std::max(1, static_cast<int>(std::lround(mScale))), txtCol);
                        HGDIOBJ oldPen = SelectObject(hdc, arrPen);
                        MoveToEx(hdc, ax, ay - ar, nullptr);
                        LineTo(hdc, ax + ar, ay);
                        LineTo(hdc, ax - 1, ay + ar + 1);
                        SelectObject(hdc, oldPen);
                        DeleteObject(arrPen);

                        ExcludeClipRect(hdc, rc.right - static_cast<int>(std::lround(20.0f * mScale)), rc.top, rc.right, rc.bottom);
                    }
                    return TRUE;
                }
                break;
            }

            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
};

PlatformWindow::PlatformWindow() {
    m_dpiScale = queryWindowDpiScale(nullptr);
}

PlatformWindow::~PlatformWindow() {
    detach();
}

int PlatformWindow::viewportWidth() const noexcept {
    if (!m_view) return 1;
    if (m_view->supportsResponsiveLayout() && m_viewportW > 0) return m_viewportW;
    return std::max(1, m_view->preferredWidth());
}

int PlatformWindow::viewportHeight() const noexcept {
    if (!m_view) return 1;
    if (m_view->supportsResponsiveLayout() && m_viewportH > 0) return m_viewportH;
    return std::max(1, m_view->preferredHeight());
}

void PlatformWindow::setViewportSize(int logicalW, int logicalH, bool notifyView) noexcept {
    if (!m_view || !m_view->supportsResponsiveLayout()) return;
    const int minW = std::max(1, m_view->minViewportWidth());
    const int minH = std::max(1, m_view->minViewportHeight());
    const int maxW = std::max(minW, m_view->maxViewportWidth());
    const int maxH = std::max(minH, m_view->maxViewportHeight());
    const int cw = std::clamp(logicalW, minW, maxW);
    const int ch = std::clamp(logicalH, minH, maxH);
    if (cw == m_viewportW && ch == m_viewportH && !notifyView) return;
    m_viewportW = cw;
    m_viewportH = ch;
    m_view->onViewportResized(cw, ch);
    applyNativeWindowSize();
    if (notifyView) {
        m_inInternalResize = true;
        m_view->onUserScaleChanged(1.0f);
        m_inInternalResize = false;
    }
}

int PlatformWindow::windowClientWidth() const noexcept {
    if (!m_view) return 1;
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(viewportWidth()) * uiLayoutScale())));
}

int PlatformWindow::windowClientHeight() const noexcept {
    if (!m_view) return 1;
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(viewportHeight()) * uiLayoutScale())));
}

float PlatformWindow::effectiveLayoutScale() const noexcept {
    if (m_view && m_view->supportsResponsiveLayout()) {
        return std::max(0.25f, uiLayoutScale());
    }
    if (m_nativeHandle && m_view) {
        RECT rc{};
        if (GetClientRect(reinterpret_cast<HWND>(m_nativeHandle), &rc)) {
            const int cw = rc.right - rc.left;
            const int ch = rc.bottom - rc.top;
            const int bw = std::max(1, m_view->preferredWidth());
            const int bh = std::max(1, m_view->preferredHeight());
            if (cw > 16 && ch > 16) {
                return std::clamp(
                    std::min(static_cast<float>(cw) / static_cast<float>(bw),
                             static_cast<float>(ch) / static_cast<float>(bh)),
                    0.25f, 4.0f);
            }
        }
    }
    return std::max(0.25f, uiLayoutScale());
}

int PlatformWindow::toLogicalX(float clientX) const noexcept {
    const float sc = effectiveLayoutScale();
    return static_cast<int>(std::floor(clientX / sc));
}

int PlatformWindow::toLogicalY(float clientY) const noexcept {
    const float sc = effectiveLayoutScale();
    return static_cast<int>(std::floor(clientY / sc));
}

void PlatformWindow::beginHiddenParameterDrag(int startLogicalX, int startLogicalY) noexcept {
    if (m_cursorHidden) return;
    POINT spt{};
    if (GetCursorPos(&spt)) {
        m_dragAnchorScreenX = spt.x;
        m_dragAnchorScreenY = spt.y;
    }
    m_virtualDragX = static_cast<float>(startLogicalX);
    m_virtualDragY = static_cast<float>(startLogicalY);
    m_cursorHidden = true;
    ShowCursor(FALSE);
    SetCursor(nullptr);
}

void PlatformWindow::endHiddenParameterDrag() noexcept {
    if (!m_cursorHidden) return;
    m_cursorHidden = false;
    SetCursorPos(m_dragAnchorScreenX, m_dragAnchorScreenY);
    ShowCursor(TRUE);
    SetCursor(resolveWin32Cursor(m_activeCursor));
}

CursorKind PlatformWindow::cursorForResizeZone(ResizeHitZone zone) noexcept {
    switch (zone) {
        case ResizeHitZone::TopLeft:
        case ResizeHitZone::BottomRight:
            return CursorKind::SizeNWSE;
        case ResizeHitZone::TopRight:
        case ResizeHitZone::BottomLeft:
            return CursorKind::SizeNESW;
        case ResizeHitZone::Left:
        case ResizeHitZone::Right:
            return CursorKind::SizeWE;
        case ResizeHitZone::Top:
        case ResizeHitZone::Bottom:
            return CursorKind::SizeNS;
        case ResizeHitZone::None:
        default:
            return CursorKind::Arrow;
    }
}

ResizeHitZone PlatformWindow::hitTestResizeZone(int logicalX, int logicalY) const noexcept {
    if (!m_view) return ResizeHitZone::None;
    if (m_view->onQueryCursor(logicalX, logicalY) != CursorKind::Arrow) {
        return ResizeHitZone::None;
    }
    const int bw = viewportWidth();
    const int bh = viewportHeight();
    if (logicalX < -4 || logicalY < -4 || logicalX > bw + 4 || logicalY > bh + 4) {
        return ResizeHitZone::None;
    }

    // Check 4 corners first
    if (logicalX >= bw - kResizeGripLogicalPx && logicalY >= bh - kResizeGripLogicalPx) {
        return ResizeHitZone::BottomRight;
    }
    if (logicalX < kResizeCornerLogicalPx && logicalY >= bh - kResizeCornerLogicalPx) {
        return ResizeHitZone::BottomLeft;
    }
    if (logicalX >= bw - kResizeCornerLogicalPx && logicalY < kResizeCornerLogicalPx) {
        return ResizeHitZone::TopRight;
    }
    if (logicalX < kResizeCornerLogicalPx && logicalY < kResizeCornerLogicalPx) {
        return ResizeHitZone::TopLeft;
    }

    // Check 4 edges
    if (logicalX < kResizeEdgeLogicalPx) return ResizeHitZone::Left;
    if (logicalX >= bw - kResizeEdgeLogicalPx) return ResizeHitZone::Right;
    if (logicalY < kResizeEdgeLogicalPx) return ResizeHitZone::Top;
    if (logicalY >= bh - kResizeEdgeLogicalPx) return ResizeHitZone::Bottom;
    return ResizeHitZone::None;
}

bool PlatformWindow::isInResizeGrip(int logicalX, int logicalY) const noexcept {
    return hitTestResizeZone(logicalX, logicalY) == ResizeHitZone::BottomRight;
}

void PlatformWindow::syncToParentClientRect(bool immediateRepaint) noexcept {
    if (!m_nativeHandle || !m_parentHandle || !m_view || m_inInternalResize || m_resizingGrip) return;
    HWND hwnd = reinterpret_cast<HWND>(m_nativeHandle);
    HWND hParent = reinterpret_cast<HWND>(m_parentHandle);
    if (!IsWindow(hwnd) || !IsWindow(hParent)) return;

    RECT prc{}, crc{};
    if (!GetClientRect(hParent, &prc) || !GetClientRect(hwnd, &crc)) return;
    const int pw = prc.right - prc.left;
    const int ph = prc.bottom - prc.top;
    const int cw = crc.right - crc.left;
    const int ch = crc.bottom - crc.top;
    if (pw < 64 || ph < 64) return;

    const float newDpi = queryWindowDpiScale(hwnd);
    if (std::fabs(newDpi - m_dpiScale) > 0.01f) {
        m_dpiScale = newDpi;
    }

    bool changed = false;
    if (m_view->supportsResponsiveLayout()) {
        const float sc = std::max(0.5f, uiLayoutScale());
        const int minW = std::max(1, m_view->minViewportWidth());
        const int minH = std::max(1, m_view->minViewportHeight());
        const int maxW = std::max(minW, m_view->maxViewportWidth());
        const int maxH = std::max(minH, m_view->maxViewportHeight());
        const int lw = std::clamp(static_cast<int>(std::lround(static_cast<float>(pw) / sc)), minW, maxW);
        const int lh = std::clamp(static_cast<int>(std::lround(static_cast<float>(ph) / sc)), minH, maxH);
        if (lw != m_viewportW || lh != m_viewportH) {
            m_viewportW = lw;
            m_viewportH = lh;
            m_view->onViewportResized(lw, lh);
            changed = true;
        }
    } else {
        const float sx = static_cast<float>(pw) / (static_cast<float>(std::max(1, m_view->preferredWidth())) * m_dpiScale);
        const float sy = static_cast<float>(ph) / (static_cast<float>(std::max(1, m_view->preferredHeight())) * m_dpiScale);
        const float targetUser = std::clamp(std::min(sx, sy), kMinUserScale, kMaxUserScale);
        if (std::fabs(targetUser - m_userScale) > 0.008f) {
            m_userScale = targetUser;
            changed = true;
        }
    }

    if (pw != cw || ph != ch) {
        m_inInternalResize = true;
        SetWindowPos(hwnd, nullptr, 0, 0, pw, ph, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOCOPYBITS);
        m_inInternalResize = false;
        changed = true;
    }

    if (changed) {
        InvalidateRect(hwnd, nullptr, FALSE);
        if (immediateRepaint) {
            UpdateWindow(hwnd);
        }
    }
}

void PlatformWindow::fillWindowMinMax(
    intptr_t buildBaseW,
    intptr_t buildBaseH,
    intptr_t minMaxRectPtr,
    intptr_t snapPointPtr,
    bool responsive) const noexcept
{
    if (minMaxRectPtr != 0) {
        auto* rc = reinterpret_cast<RECT*>(minMaxRectPtr);
        const float d = std::max(1.0f, (m_nativeHandle || m_parentHandle) ? m_dpiScale : queryWindowDpiScale(nullptr));
        if (responsive || (m_view && m_view->supportsResponsiveLayout())) {
            const int minW = m_view ? std::max(1, m_view->minViewportWidth()) : static_cast<int>(buildBaseW);
            const int minH = m_view ? std::max(1, m_view->minViewportHeight()) : static_cast<int>(buildBaseH);
            const int maxW = m_view ? std::max(minW, m_view->maxViewportWidth()) : 3840;
            const int maxH = m_view ? std::max(minH, m_view->maxViewportHeight()) : 2160;
            rc->left   = static_cast<LONG>(std::lround(static_cast<float>(minW) * d));
            rc->top    = static_cast<LONG>(std::lround(static_cast<float>(minH) * d));
            rc->right  = static_cast<LONG>(std::lround(static_cast<float>(maxW) * d));
            rc->bottom = static_cast<LONG>(std::lround(static_cast<float>(maxH) * d));
        } else {
            rc->left   = static_cast<LONG>(std::lround(static_cast<float>(buildBaseW) * kMinUserScale * d));
            rc->top    = static_cast<LONG>(std::lround(static_cast<float>(buildBaseH) * kMinUserScale * d));
            rc->right  = static_cast<LONG>(std::lround(static_cast<float>(buildBaseW) * kMaxUserScale * d));
            rc->bottom = static_cast<LONG>(std::lround(static_cast<float>(buildBaseH) * kMaxUserScale * d));
        }
    }
    if (snapPointPtr != 0) {
        auto* pt = reinterpret_cast<POINT*>(snapPointPtr);
        pt->x = 1;
        pt->y = 1;
    }
}

void PlatformWindow::applyNativeWindowSize() noexcept {
    if (!m_nativeHandle || !m_view) return;
    HWND hwnd = reinterpret_cast<HWND>(m_nativeHandle);
    const int w = windowClientWidth();
    const int h = windowClientHeight();
    m_inInternalResize = true;
    SetWindowPos(hwnd, nullptr, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOCOPYBITS);
    m_inInternalResize = false;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void PlatformWindow::setUserScale(float userScale, bool notifyView) noexcept {
    if (m_view && m_view->supportsResponsiveLayout()) {
        m_userScale = 1.0f;
        if (notifyView) {
            applyNativeWindowSize();
            m_view->onUserScaleChanged(1.0f);
        }
        return;
    }
    float clamped = std::clamp(userScale, kMinUserScale, kMaxUserScale);
    if (std::fabs(clamped - m_userScale) < 0.002f && !notifyView) return;
    m_userScale = clamped;
    applyNativeWindowSize();
    if (notifyView && m_view) {
        m_view->onUserScaleChanged(m_userScale);
    }
}

bool PlatformWindow::attach(intptr_t parentHandle, IEditorView* view) {
    detach();
    if (!parentHandle || !view) return false;

    HWND hParent = reinterpret_cast<HWND>(parentHandle);
    m_parentHandle = parentHandle;
    m_view = view;
    m_dpiScale = queryWindowDpiScale(hParent);
    if (view->supportsResponsiveLayout()) {
        m_userScale = 1.0f;
        m_viewportW = std::max(view->minViewportWidth(), view->currentViewportWidth());
        m_viewportH = std::max(view->minViewportHeight(), view->currentViewportHeight());
        RECT prc{};
        if (GetClientRect(hParent, &prc)) {
            const float sc = std::max(0.5f, uiLayoutScale());
            const int pw = prc.right - prc.left;
            const int ph = prc.bottom - prc.top;
            if (pw >= windowClientWidth() || ph >= windowClientHeight()) {
                const int lw = std::clamp(static_cast<int>(std::lround(static_cast<float>(pw) / sc)),
                                          std::max(1, view->minViewportWidth()),
                                          std::max(view->minViewportWidth(), view->maxViewportWidth()));
                const int lh = std::clamp(static_cast<int>(std::lround(static_cast<float>(ph) / sc)),
                                          std::max(1, view->minViewportHeight()),
                                          std::max(view->minViewportHeight(), view->maxViewportHeight()));
                if (lw >= m_viewportW && lh >= m_viewportH) {
                    m_viewportW = lw;
                    m_viewportH = lh;
                }
            }
        }
        view->onViewportResized(m_viewportW, m_viewportH);
    } else {
        m_viewportW = std::max(1, view->preferredWidth());
        m_viewportH = std::max(1, view->preferredHeight());
    }

    const int clientW = windowClientWidth();
    const int clientH = windowClientHeight();
    m_canvas.resizeLogical(viewportWidth(), viewportHeight(), renderScale());

    HINSTANCE hInst = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&Win32Bridge::WndProc),
        &hInst);
    if (!hInst) hInst = GetModuleHandleW(nullptr);
    wchar_t className[96]{};
    std::swprintf(className, 96, L"FruityWTVectorWnd_%p", reinterpret_cast<void*>(&Win32Bridge::WndProc));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    if (!GetClassInfoExW(hInst, className, &wc)) {
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.style = CS_DBLCLKS | CS_OWNDC;
        wc.lpfnWndProc = &Win32Bridge::WndProc;
        wc.hInstance = hInst;
        wc.hCursor = nullptr; // Managed dynamically via WM_SETCURSOR for native FL SizeNS/SizeWE/Hand cursors!
        wc.lpszClassName = className;
        RegisterClassExW(&wc);
    }

    HWND hwnd = CreateWindowExW(
        0, className, L"FruityEditor",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        0, 0, clientW, clientH,
        reinterpret_cast<HWND>(parentHandle),
        nullptr, hInst, nullptr);

    if (!hwnd) {
        m_view = nullptr;
        return false;
    }

    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    m_nativeHandle = reinterpret_cast<intptr_t>(hwnd);

    if (view->canAcceptDrop()) {
        DragAcceptFiles(hwnd, TRUE);
        OleInitialize(nullptr);
        auto* dt = new Win32FileDropTarget(this, view);
        if (SUCCEEDED(RegisterDragDrop(hwnd, dt))) {
            m_dropTarget = dt;
        } else {
            dt->Release();
        }
    }

    SetTimer(hwnd, kRepaintTimerId, 33, nullptr);

    if (IsWindow(hParent) && GetWindowThreadProcessId(hParent, nullptr) == GetCurrentThreadId()) {
        const auto& api = ComCtlSubclassApi::Instance();
        if (api.setFn && api.setFn(hParent, &Win32Bridge::ParentSubclassProc,
                                   reinterpret_cast<UINT_PTR>(this),
                                   reinterpret_cast<DWORD_PTR>(this))) {
            m_subclassedParent = parentHandle;
        }
    }

    InvalidateRect(hwnd, nullptr, FALSE);
    return true;
}

void PlatformWindow::detach() {
    endHiddenParameterDrag();
    if (m_subclassedParent) {
        HWND hParent = reinterpret_cast<HWND>(m_subclassedParent);
        const auto& api = ComCtlSubclassApi::Instance();
        if (IsWindow(hParent) && api.removeFn) {
            api.removeFn(hParent, &Win32Bridge::ParentSubclassProc, reinterpret_cast<UINT_PTR>(this));
        }
        m_subclassedParent = 0;
    }
    if (m_nativeHandle) {
        HWND hwnd = reinterpret_cast<HWND>(m_nativeHandle);
        KillTimer(hwnd, kRepaintTimerId);
        if (m_dropTarget) {
            RevokeDragDrop(hwnd);
            static_cast<Win32FileDropTarget*>(m_dropTarget)->Release();
            m_dropTarget = nullptr;
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
        m_nativeHandle = 0;
    }
    m_parentHandle = 0;
    m_resizingGrip = false;
    m_resizeZone = ResizeHitZone::None;
    m_resizeHostForm = 0;
    m_mouseDragging = false;
    m_hoveringGrip = false;
    m_view = nullptr;
}

void PlatformWindow::requestRepaint() noexcept {
    if (m_nativeHandle) {
        InvalidateRect(reinterpret_cast<HWND>(m_nativeHandle), nullptr, FALSE);
    }
}

int PlatformWindow::showPopupMenu(int x, int y, const std::vector<PopupMenuNode>& nodes) {
    if (!m_nativeHandle || nodes.empty()) return -1;
    endHiddenParameterDrag();
    HWND hwnd = reinterpret_cast<HWND>(m_nativeHandle);

    std::vector<std::unique_ptr<Win32OwnerDrawMenuItem>> drawPool;
    std::vector<int> idToCommand;
    idToCommand.push_back(-1);

    const auto& gdiRes = FLMenuGdiResources::Instance();

    auto buildWin32Menu = [&](auto& selfRef, const std::vector<PopupMenuNode>& list, bool allowMultiCol) -> HMENU {
        HMENU hMenu = CreatePopupMenu();
        if (!hMenu) return nullptr;

        MENUINFO mi{};
        mi.cbSize = sizeof(MENUINFO);
        mi.fMask = MIM_BACKGROUND;
        mi.hbrBack = gdiRes.bgBrush;
        SetMenuInfo(hMenu, &mi);

        constexpr size_t kMaxRowsPerCol = 32;
        size_t rowInCol = 0;

        for (size_t i = 0; i < list.size(); ++i) {
            const auto& n = list[i];
            auto drawItem = std::make_unique<Win32OwnerDrawMenuItem>();
            drawItem->wLabel = utf8ToWide(n.label);
            drawItem->isSeparator = n.isSeparator;
            drawItem->checked = n.checked;
            drawItem->bold = n.bold;
            drawItem->enabled = n.enabled;
            drawItem->hasSubmenu = !n.children.empty();

            bool breakCol = allowMultiCol && !n.isSeparator && (rowInCol >= kMaxRowsPerCol);
            if (breakCol) {
                rowInCol = 0;
                drawItem->hasColumnBreak = true;
            }
            if (!n.isSeparator) {
                ++rowInCol;
            }

            MENUITEMINFOW mii{};
            mii.cbSize = sizeof(MENUITEMINFOW);
            mii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_STATE;
            mii.fType = MFT_OWNERDRAW | (breakCol ? MFT_MENUBARBREAK : 0);
            mii.fState = n.enabled ? MFS_ENABLED : MFS_DISABLED;
            mii.dwItemData = reinterpret_cast<ULONG_PTR>(drawItem.get());

            if (n.isSeparator) {
                mii.fState = MFS_DISABLED;
            } else if (!n.children.empty()) {
                HMENU hSub = selfRef(selfRef, n.children, true);
                if (hSub) {
                    mii.fMask |= MIIM_SUBMENU;
                    mii.hSubMenu = hSub;
                }
            } else if (n.commandId >= 0 && n.enabled) {
                UINT winId = static_cast<UINT>(idToCommand.size());
                idToCommand.push_back(n.commandId);
                mii.fMask |= MIIM_ID;
                mii.wID = winId;
            }

            drawPool.push_back(std::move(drawItem));
            InsertMenuItemW(hMenu, static_cast<UINT>(i), TRUE, &mii);
        }
        return hMenu;
    };

    HMENU hRoot = buildWin32Menu(buildWin32Menu, nodes, nodes.size() > 40);
    if (!hRoot) return -1;

    const float sc = effectiveLayoutScale();
    POINT pt{
        static_cast<LONG>(std::lround(static_cast<float>(x) * sc)),
        static_cast<LONG>(std::lround(static_cast<float>(y) * sc))
    };
    ClientToScreen(hwnd, &pt);
    int winCmd = static_cast<int>(TrackPopupMenu(
        hRoot, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
        pt.x, pt.y, 0, hwnd, nullptr));
    DestroyMenu(hRoot);

    if (winCmd > 0 && winCmd < static_cast<int>(idToCommand.size())) {
        return idToCommand[static_cast<size_t>(winCmd)];
    }
    return -1;
}

int PlatformWindow::showPopupList(int x, int y, const std::vector<std::string>& items, int currentIndex) {
    if (items.empty()) return -1;
    std::vector<PopupMenuNode> nodes;
    nodes.reserve(items.size());
    for (size_t i = 0; i < items.size(); ++i) {
        PopupMenuNode n;
        if (items[i] == "-") {
            n.isSeparator = true;
        } else {
            n.label = items[i];
            n.commandId = static_cast<int>(i);
            n.checked = (static_cast<int>(i) == currentIndex);
            n.bold = (static_cast<int>(i) == currentIndex);
        }
        nodes.push_back(std::move(n));
    }
    return showPopupMenu(x, y, nodes);
}

bool PlatformWindow::showZoomPopup(int x, int y) {
    static constexpr float kScales[6] = {0.75f, 1.00f, 1.25f, 1.50f, 1.75f, 2.00f};
    static const char* kLabels[6] = {
        "UI Size: 75%", "UI Size: 100% (Default)", "UI Size: 125%",
        "UI Size: 150%", "UI Size: 175%", "UI Size: 200%"
    };
    int curIdx = -1;
    for (int i = 0; i < 6; ++i) {
        if (std::fabs(m_userScale - kScales[i]) < 0.04f) curIdx = i;
    }
    std::vector<std::string> items(kLabels, kLabels + 6);
    int sel = showPopupList(x, y, items, curIdx);
    if (sel >= 0 && sel < 6) {
        setUserScale(kScales[sel], true);
        return true;
    }
    return false;
}

std::string PlatformWindow::openWavFileDialog(const std::string& initialDir) {
    if (!m_nativeHandle) return {};
    wchar_t fileBuf[MAX_PATH * 2]{};
    std::wstring initW = utf8ToWide(initialDir);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = reinterpret_cast<HWND>(m_nativeHandle);
    ofn.lpstrFilter = L"Wavetable Audio (*.wav)\0*.wav\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrInitialDir = initW.empty() ? nullptr : initW.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) {
        return wideToUtf8(fileBuf);
    }
    return {};
}

} // namespace fwt::ui

#endif // !__APPLE__
