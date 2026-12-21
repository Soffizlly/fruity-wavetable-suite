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

#include <atomic>
#include <cstring>
#include <memory>

namespace fwt::ui {

namespace {

constexpr UINT_PTR kRepaintTimerId = 0x46575401;

// Authentic FL Studio / Sytrus Popup Menu Palette (#ABB4BC slate surface + #525E67 hover bar)
constexpr COLORREF kFLMenuBgCol       = RGB(171, 180, 188);
constexpr COLORREF kFLMenuHoverCol    = RGB(82, 94, 103);
constexpr COLORREF kFLMenuTextCol     = RGB(18, 22, 26);
constexpr COLORREF kFLMenuTextHovCol  = RGB(230, 235, 240);
constexpr COLORREF kFLMenuTextDisCol  = RGB(112, 120, 128);
constexpr COLORREF kFLMenuSepCol      = RGB(142, 151, 160);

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
    HFONT fontRegular = nullptr;
    HFONT fontBold = nullptr;

    FLMenuGdiResources() {
        bgBrush = CreateSolidBrush(kFLMenuBgCol);
        hoverBrush = CreateSolidBrush(kFLMenuHoverCol);
        fontRegular = CreateFontW(
            -12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        fontBold = CreateFontW(
            -12, 0, 0, 0, FW_semibold_or_bold(), FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    }

    static int FW_semibold_or_bold() noexcept { return FW_BOLD; }

    ~FLMenuGdiResources() {
        if (bgBrush) DeleteObject(bgBrush);
        if (hoverBrush) DeleteObject(hoverBrush);
        if (fontRegular) DeleteObject(fontRegular);
        if (fontBold) DeleteObject(fontBold);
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

// OLE IDropTarget supporting CF_HDROP + Unicode/ANSI text file paths (for FL Browser & Explorer)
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

        // 1. Standard CF_HDROP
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

        // 2. CF_UNICODETEXT path fallback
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
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<PlatformWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self || !self->m_view) {
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        IEditorView* view = self->m_view;

        switch (msg) {
            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT rc{};
                GetClientRect(hwnd, &rc);
                int w = std::max(1, static_cast<int>(rc.right - rc.left));
                int h = std::max(1, static_cast<int>(rc.bottom - rc.top));
                if (self->m_canvas.width() != w || self->m_canvas.height() != h) {
                    self->m_canvas.resize(w, h);
                }

                view->onRender(self->m_canvas);

                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = w;
                bmi.bmiHeader.biHeight = -h; // Top-down 32-bit DIB
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;

                SetDIBitsToDevice(
                    hdc, 0, 0, static_cast<DWORD>(w), static_cast<DWORD>(h),
                    0, 0, 0, static_cast<UINT>(h),
                    self->m_canvas.pixels(), &bmi, DIB_RGB_COLORS);

                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_TIMER:
                if (wParam == kRepaintTimerId) {
                    view->onTimerTick();
                }
                return 0;

            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                SetCapture(hwnd);
                view->onMouseDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam),
                                  MouseButton::Left, currentMods(), msg == WM_LBUTTONDBLCLK);
                return 0;

            case WM_RBUTTONDOWN:
                view->onMouseDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam),
                                  MouseButton::Right, currentMods(), false);
                return 0;

            case WM_MBUTTONDOWN:
                view->onMouseDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam),
                                  MouseButton::Middle, currentMods(), false);
                return 0;

            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                view->onMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), currentMods());
                return 0;
            }

            case WM_MOUSELEAVE:
                view->onMouseLeave();
                return 0;

            case WM_LBUTTONUP:
                if (GetCapture() == hwnd) ReleaseCapture();
                view->onMouseUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), MouseButton::Left, currentMods());
                return 0;

            case WM_RBUTTONUP:
                view->onMouseUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), MouseButton::Right, currentMods());
                return 0;

            case WM_MBUTTONUP:
                view->onMouseUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), MouseButton::Middle, currentMods());
                return 0;

            case WM_MOUSEWHEEL: {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &pt);
                float steps = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
                view->onMouseWheel(pt.x, pt.y, steps, currentMods());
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
                    if (item->isSeparator) {
                        mis->itemWidth = 48;
                        mis->itemHeight = 7;
                    } else {
                        const auto& res = FLMenuGdiResources::Instance();
                        HDC hdc = GetDC(hwnd);
                        HGDIOBJ oldFont = SelectObject(hdc, item->bold ? res.fontBold : res.fontRegular);
                        SIZE sz{};
                        if (!item->wLabel.empty()) {
                            GetTextExtentPoint32W(hdc, item->wLabel.c_str(),
                                                  static_cast<int>(item->wLabel.size()), &sz);
                        }
                        SelectObject(hdc, oldFont);
                        ReleaseDC(hwnd, hdc);

                        mis->itemWidth = static_cast<UINT>(20 + sz.cx + (item->hasSubmenu ? 24 : 14));
                        mis->itemHeight = 20;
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

                    // Draw thin FL / Sytrus checkmark in left gutter if checked
                    if (item->checked) {
                        int cx = rc.left + 6;
                        int cy = (rc.top + rc.bottom) / 2;
                        HPEN chkPen = CreatePen(PS_SOLID, 1, txtCol);
                        HGDIOBJ oldPen = SelectObject(hdc, chkPen);
                        MoveToEx(hdc, cx, cy, nullptr);
                        LineTo(hdc, cx + 3, cy + 3);
                        LineTo(hdc, cx + 8, cy - 3);
                        MoveToEx(hdc, cx, cy + 1, nullptr);
                        LineTo(hdc, cx + 3, cy + 4);
                        LineTo(hdc, cx + 8, cy - 2);
                        SelectObject(hdc, oldPen);
                        DeleteObject(chkPen);
                    }

                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, txtCol);
                    HGDIOBJ oldFont = SelectObject(hdc, item->bold ? res.fontBold : res.fontRegular);

                    RECT textRc{rc.left + 20, rc.top, rc.right - (item->hasSubmenu ? 18 : 6), rc.bottom};
                    DrawTextW(hdc, item->wLabel.c_str(), static_cast<int>(item->wLabel.size()),
                              &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                    SelectObject(hdc, oldFont);

                    // Draw Sytrus-style crisp '>' chevron for folder submenus & block Windows default arrow
                    if (item->hasSubmenu) {
                        int ax = rc.right - 11;
                        int ay = (rc.top + rc.bottom) / 2;
                        HPEN arrPen = CreatePen(PS_SOLID, 1, txtCol);
                        HGDIOBJ oldPen = SelectObject(hdc, arrPen);
                        MoveToEx(hdc, ax, ay - 4, nullptr);
                        LineTo(hdc, ax + 4, ay);
                        LineTo(hdc, ax - 1, ay + 5);
                        SelectObject(hdc, oldPen);
                        DeleteObject(arrPen);

                        ExcludeClipRect(hdc, rc.right - 20, rc.top, rc.right, rc.bottom);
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

PlatformWindow::PlatformWindow() = default;

PlatformWindow::~PlatformWindow() {
    detach();
}

bool PlatformWindow::attach(intptr_t parentHandle, IEditorView* view) {
    detach();
    if (!parentHandle || !view) return false;

    m_view = view;
    const int w = view->preferredWidth();
    const int h = view->preferredHeight();
    m_canvas.resize(w, h);

    HINSTANCE hInst = nullptr;
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&Win32Bridge::WndProc),
        &hInst);
    if (!hInst) hInst = GetModuleHandleW(nullptr);
    // Unique class name per module address so 3 different plugin DLLs never collide in FL64.exe
    wchar_t className[96]{};
    std::swprintf(className, 96, L"FruityWTVectorWnd_%p", reinterpret_cast<void*>(&Win32Bridge::WndProc));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    if (!GetClassInfoExW(hInst, className, &wc)) {
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.style = CS_DBLCLKS | CS_OWNDC;
        wc.lpfnWndProc = &Win32Bridge::WndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
        wc.lpszClassName = className;
        RegisterClassExW(&wc);
    }

    HWND hwnd = CreateWindowExW(
        0, className, L"FruityEditor",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        0, 0, w, h,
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

    SetTimer(hwnd, kRepaintTimerId, 16, nullptr); // ~60 FPS live sync + immediate 0ms push on interaction
    InvalidateRect(hwnd, nullptr, FALSE);
    return true;
}

void PlatformWindow::detach() {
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
    m_view = nullptr;
}

void PlatformWindow::requestRepaint() noexcept {
    if (m_nativeHandle) {
        InvalidateRect(reinterpret_cast<HWND>(m_nativeHandle), nullptr, FALSE);
    }
}

int PlatformWindow::showPopupMenu(int x, int y, const std::vector<PopupMenuNode>& nodes) {
    if (!m_nativeHandle || nodes.empty()) return -1;
    HWND hwnd = reinterpret_cast<HWND>(m_nativeHandle);

    std::vector<std::unique_ptr<Win32OwnerDrawMenuItem>> drawPool;
    std::vector<int> idToCommand; // 1-based win32 menu ID -> node.commandId
    idToCommand.push_back(-1);    // index 0 unused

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

    POINT pt{x, y};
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
