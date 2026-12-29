#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "VectorCanvas.hpp"

namespace fwt::ui {

enum class MouseButton {
    Left,
    Right,
    Middle
};

enum class CursorKind {
    Arrow = 0,
    SizeNS,   // Vertical drag (knobs, DigiWheels, vertical sliders, numeric cells)
    SizeWE,   // Horizontal drag (threshold edges, frame scrubbers)
    SizeNWSE, // Bottom-right / top-left diagonal window resize grip
    Hand,     // Clickable switches, dropdowns, tabs, checkboxes, polarity toggles
    SizeNESW  // Bottom-left / top-right diagonal window resize grip
};

enum class ResizeHitZone : uint8_t {
    None        = 0,
    Left        = 1 << 0,
    Right       = 1 << 1,
    Top         = 1 << 2,
    Bottom      = 1 << 3,
    TopLeft     = Top | Left,
    TopRight    = Top | Right,
    BottomLeft  = Bottom | Left,
    BottomRight = Bottom | Right
};

inline constexpr bool hasResizeZoneFlag(ResizeHitZone z, ResizeHitZone flag) noexcept {
    return (static_cast<uint8_t>(z) & static_cast<uint8_t>(flag)) != 0;
}

struct KeyModifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
};

// Hierarchical FL Studio / Sytrus-style popup menu node (supports nested folder submenus)
struct PopupMenuNode {
    std::string label;
    int commandId = -1;                  // Returned if clicked (>= 0)
    bool isSeparator = false;
    bool checked = false;                // Thin FL checkmark in left gutter
    bool bold = false;                   // Bold text (for active preset/folder, like 'Default' in Sytrus)
    bool enabled = true;
    std::vector<PopupMenuNode> children; // Non-empty => cascading folder submenu ('>')
};

// Implemented by each plugin's custom Editor UI controller (coordinates are always in LOGICAL design units!)
class IEditorView {
public:
    virtual ~IEditorView() = default;

    virtual int preferredWidth() const noexcept = 0;
    virtual int preferredHeight() const noexcept = 0;

    // True FL Studio responsive vectorial resizing (like Maximus / Sytrus):
    // when true, controls stay crisp at 1:1 OS DPI scale and displays expand to fill extra W x H.
    virtual bool supportsResponsiveLayout() const noexcept { return false; }
    virtual int minViewportWidth() const noexcept { return preferredWidth(); }
    virtual int minViewportHeight() const noexcept { return preferredHeight(); }
    virtual int maxViewportWidth() const noexcept { return 3840; }
    virtual int maxViewportHeight() const noexcept { return 2160; }
    virtual int currentViewportWidth() const noexcept { return preferredWidth(); }
    virtual int currentViewportHeight() const noexcept { return preferredHeight(); }
    virtual void onViewportResized(int logicalW, int logicalH) noexcept {
        (void)logicalW;
        (void)logicalH;
    }

    virtual void onRender(VectorCanvas& canvas) = 0;
    virtual void onTimerTick() {}

    virtual void onMouseDown(int x, int y, MouseButton button, KeyModifiers mods, bool doubleClick) = 0;
    virtual void onMouseMove(int x, int y, KeyModifiers mods) = 0;
    virtual void onMouseUp(int x, int y, MouseButton button, KeyModifiers mods) = 0;
    virtual void onMouseWheel(int x, int y, float deltaSteps, KeyModifiers mods) = 0;
    virtual void onMouseLeave() {}

    // Native FL Studio dynamic hover cursor query (in logical coordinates)
    virtual CursorKind onQueryCursor(int x, int y) const noexcept {
        (void)x;
        (void)y;
        return CursorKind::Arrow;
    }

    // True while user is pressing & dragging a continuous control (hides & locks mouse cursor like native FL Studio!)
    virtual bool isContinuousDragActive() const noexcept {
        return false;
    }

    // Accent color for the bottom-right resize corner grip when hovered
    virtual Color resizeGripAccentColor() const noexcept {
        return FLTheme::kFLAmber;
    }

    // Whether to paint the visible 3-line corner resize grip (VFX plugins keep clean native corners)
    virtual bool showResizeCornerGripVisual() const noexcept {
        return true;
    }

    // Called when the user resizes the plugin editor (so plugin can notify host via FHD_EditorResized)
    virtual void onUserScaleChanged(float newUserScale) {
        (void)newUserScale;
    }

    // File Drag & Drop (from FL Studio Browser or OS Explorer / Finder)
    virtual bool canAcceptDrop() const noexcept { return false; }
    virtual void onDragHover(bool hovering) { (void)hovering; }
    virtual void onFileDropped(const std::string& utf8FilePath) { (void)utf8FilePath; }
};

class PlatformWindow {
public:
    static constexpr float kMinUserScale = 0.75f;
    static constexpr float kMaxUserScale = 2.50f;
    static constexpr int kResizeGripLogicalPx = 14;
    static constexpr int kResizeEdgeLogicalPx = 5;
    static constexpr int kResizeCornerLogicalPx = 12;

    PlatformWindow();
    ~PlatformWindow();

    PlatformWindow(const PlatformWindow&) = delete;
    PlatformWindow& operator=(const PlatformWindow&) = delete;

    // parentHandle is HWND on Windows (NSView* on macOS when FPF_MacNeedsNSView is set) passed via FPD_ShowEditor
    bool attach(intptr_t parentHandle, IEditorView* view);
    void detach();

    intptr_t nativeHandle() const noexcept { return m_nativeHandle; }
    bool isOpen() const noexcept { return m_nativeHandle != 0; }

    void requestRepaint() noexcept;
    void applyEditorDimensions() noexcept { applyNativeWindowSize(); }

    // Vector UI Zoom & High-DPI Scaling
    void setUserScale(float userScale, bool notifyView = false) noexcept;
    float userScale() const noexcept { return m_userScale; }
    float dpiScale() const noexcept { return m_dpiScale; }
    float uiLayoutScale() const noexcept {
#ifdef __APPLE__
        // On macOS, NSView frame is in logical Cocoa points while m_dpiScale is the Retina backingScaleFactor (2.0x)
        return m_userScale;
#else
        // On Windows, HWND client rect is in physical pixels (m_userScale * m_dpiScale)
        return m_userScale * m_dpiScale;
#endif
    }
    float effectiveLayoutScale() const noexcept;
    float renderScale() const noexcept { return m_userScale * m_dpiScale; }

    int windowClientWidth() const noexcept;
    int windowClientHeight() const noexcept;
    int viewportWidth() const noexcept;
    int viewportHeight() const noexcept;
    void setViewportSize(int logicalW, int logicalH, bool notifyView = false) noexcept;
    ResizeHitZone hitTestResizeZone(int logicalX, int logicalY) const noexcept;
    static CursorKind cursorForResizeZone(ResizeHitZone zone) noexcept;
    bool isInResizeGrip(int logicalX, int logicalY) const noexcept;

    // Populates FL Studio's FPD_WindowMinMax (PRect in minMaxRectPtr, PPoint in snapPointPtr)
    void fillWindowMinMax(intptr_t buildBaseW, intptr_t buildBaseH, intptr_t minMaxRectPtr, intptr_t snapPointPtr, bool responsive = false) const noexcept;

    // Shows an authentic FL Studio / Sytrus-styled popup menu (supports nested folder submenus).
    // Coordinates (x, y) are in logical editor units. Returns commandId (>= 0), or -1 if cancelled.
    int showPopupMenu(int x, int y, const std::vector<PopupMenuNode>& nodes);

    // Convenience flat popup selection menu at (x, y) in logical editor units.
    int showPopupList(int x, int y, const std::vector<std::string>& items, int currentIndex = -1);

    // Shows a quick Vector UI Zoom menu (75% .. 200%) at (x, y) in logical editor units. Returns true if changed.
    bool showZoomPopup(int x, int y);

    // Opens a native file picker dialog for .wav files
    std::string openWavFileDialog(const std::string& initialDir);

private:
    intptr_t m_nativeHandle = 0;
    intptr_t m_parentHandle = 0;
    IEditorView* m_view = nullptr;
    VectorCanvas m_canvas;
    void* m_dropTarget = nullptr;

    float m_userScale = 1.0f;
    float m_dpiScale  = 1.0f;
    bool m_resizingGrip = false;
    bool m_mouseDragging = false;
    bool m_hoveringGrip = false;
    bool m_inInternalResize = false;
    int m_resizeStartScreenX = 0;
    int m_resizeStartScreenY = 0;
    float m_resizeStartScale = 1.0f;
    int m_viewportW = 0;
    int m_viewportH = 0;
    int m_resizeStartViewportW = 0;
    int m_resizeStartViewportH = 0;
    ResizeHitZone m_resizeZone = ResizeHitZone::None;
    intptr_t m_subclassedParent = 0;
    intptr_t m_resizeHostForm = 0;
    int m_resizeStartFormX = 0;
    int m_resizeStartFormY = 0;
    int m_resizeStartPhysW = 0;
    int m_resizeStartPhysH = 0;
    CursorKind m_activeCursor = CursorKind::Arrow;

    bool m_cursorHidden = false;
    int m_dragAnchorScreenX = 0;
    int m_dragAnchorScreenY = 0;
    float m_virtualDragX = 0.0f;
    float m_virtualDragY = 0.0f;

    int toLogicalX(float clientX) const noexcept;
    int toLogicalY(float clientY) const noexcept;
    void applyNativeWindowSize() noexcept;
    void syncToParentClientRect(bool immediateRepaint) noexcept;
    void beginHiddenParameterDrag(int startLogicalX, int startLogicalY) noexcept;
    void endHiddenParameterDrag() noexcept;

    friend struct Win32Bridge;
    friend struct MacBridge;
};

} // namespace fwt::ui
