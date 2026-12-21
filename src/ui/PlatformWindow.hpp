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

// Implemented by each plugin's custom Editor UI controller
class IEditorView {
public:
    virtual ~IEditorView() = default;

    virtual int preferredWidth() const noexcept = 0;
    virtual int preferredHeight() const noexcept = 0;

    virtual void onRender(VectorCanvas& canvas) = 0;
    virtual void onTimerTick() {}

    virtual void onMouseDown(int x, int y, MouseButton button, KeyModifiers mods, bool doubleClick) = 0;
    virtual void onMouseMove(int x, int y, KeyModifiers mods) = 0;
    virtual void onMouseUp(int x, int y, MouseButton button, KeyModifiers mods) = 0;
    virtual void onMouseWheel(int x, int y, float deltaSteps, KeyModifiers mods) = 0;
    virtual void onMouseLeave() {}

    // File Drag & Drop (from FL Studio Browser or OS Explorer)
    virtual bool canAcceptDrop() const noexcept { return false; }
    virtual void onDragHover(bool hovering) { (void)hovering; }
    virtual void onFileDropped(const std::string& utf8FilePath) { (void)utf8FilePath; }
};

class PlatformWindow {
public:
    PlatformWindow();
    ~PlatformWindow();

    PlatformWindow(const PlatformWindow&) = delete;
    PlatformWindow& operator=(const PlatformWindow&) = delete;

    // parentHandle is HWND on Windows (NSView* on macOS) passed via FPD_ShowEditor
    bool attach(intptr_t parentHandle, IEditorView* view);
    void detach();

    intptr_t nativeHandle() const noexcept { return m_nativeHandle; }
    bool isOpen() const noexcept { return m_nativeHandle != 0; }

    void requestRepaint() noexcept;

    // Shows an authentic FL Studio / Sytrus-styled popup menu (supports nested folder submenus).
    // Returns the clicked node's commandId (>= 0), or -1 if cancelled.
    int showPopupMenu(int x, int y, const std::vector<PopupMenuNode>& nodes);

    // Convenience flat popup selection menu at (x, y) in editor coordinates.
    // Returns selected 0-based index, or -1 if cancelled.
    int showPopupList(int x, int y, const std::vector<std::string>& items, int currentIndex = -1);

    // Opens a native file picker dialog for .wav files
    std::string openWavFileDialog(const std::string& initialDir);

private:
    intptr_t m_nativeHandle = 0;
    IEditorView* m_view = nullptr;
    VectorCanvas m_canvas;
    void* m_dropTarget = nullptr;

    friend struct Win32Bridge;
};

} // namespace fwt::ui
