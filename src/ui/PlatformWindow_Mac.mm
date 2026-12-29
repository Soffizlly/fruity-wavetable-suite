#include "PlatformWindow.hpp"

#ifdef __APPLE__

#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#include <mach/mach_time.h>
#import <objc/message.h>
#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fp_plugclass.h"

namespace fwt::ui {

namespace {

struct MacRectI {
    int32_t left, top, right, bottom;
};
struct MacPointI {
    int32_t x, y;
};

uint64_t macMonotonicMs() noexcept {
    static mach_timebase_info_data_t s_tb{};
    if (s_tb.denom == 0) mach_timebase_info(&s_tb);
    const uint64_t ns = (mach_absolute_time() * s_tb.numer) / std::max<uint32_t>(1u, s_tb.denom);
    return ns / 1000000ULL;
}

KeyModifiers macModsFromEvent(NSEvent* ev) noexcept {
    KeyModifiers m;
    NSEventModifierFlags flags = ev ? [ev modifierFlags] : [NSEvent modifierFlags];
    m.shift = (flags & NSEventModifierFlagShift) != 0;
    // On macOS M1, Cmd is the fine-precision / magnet-bypass modifier; bare Ctrl+Click opens context menu.
    m.ctrl  = (flags & NSEventModifierFlagCommand) != 0;
    m.alt   = (flags & NSEventModifierFlagOption) != 0;
    return m;
}

void applyMacCursor(CursorKind kind) {
    switch (kind) {
        case CursorKind::SizeNS:
            [[NSCursor resizeUpDownCursor] set];
            break;
        case CursorKind::SizeWE:
            [[NSCursor resizeLeftRightCursor] set];
            break;
        case CursorKind::SizeNWSE:
            if (@available(macOS 15.0, *)) {
                [[NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionBottomRight
                                            inDirections:NSCursorFrameResizeDirectionsAll] set];
            } else {
                [[NSCursor crosshairCursor] set];
            }
            break;
        case CursorKind::SizeNESW:
            if (@available(macOS 15.0, *)) {
                [[NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionBottomLeft
                                            inDirections:NSCursorFrameResizeDirectionsAll] set];
            } else {
                [[NSCursor crosshairCursor] set];
            }
            break;
        case CursorKind::Hand:
            [[NSCursor pointingHandCursor] set];
            break;
        case CursorKind::Arrow:
        default:
            [[NSCursor arrowCursor] set];
            break;
    }
}

} // namespace

struct MacBridge {
    static constexpr const char* kAssocKey = "fwt_platform_window_ptr";

    static PlatformWindow* getOwner(id self) noexcept {
        NSValue* val = objc_getAssociatedObject(self, kAssocKey);
        return val ? static_cast<PlatformWindow*>([val pointerValue]) : nullptr;
    }

    static BOOL viewIsFlipped(id, SEL) {
        return YES; // Top-down Y coordinates matching Win32 & FL Studio!
    }

    static BOOL viewAcceptsFirstResponder(id, SEL) {
        return YES;
    }

    static BOOL viewAcceptsFirstMouse(id, SEL, NSEvent*) {
        return YES;
    }

    static void viewUpdateTrackingAreas(id self, SEL _cmd) {
        NSView* v = (NSView*)self;
        struct objc_super sup{self, [NSView class]};
        ((void (*)(struct objc_super*, SEL))objc_msgSendSuper)(&sup, _cmd);

        for (NSTrackingArea* ta in [[v trackingAreas] copy]) {
            [v removeTrackingArea:ta];
        }
        NSTrackingAreaOptions opts = NSTrackingMouseMoved |
                                     NSTrackingMouseEnteredAndExited |
                                     NSTrackingCursorUpdate |
                                     NSTrackingActiveAlways |
                                     NSTrackingInVisibleRect;
        NSTrackingArea* area = [[NSTrackingArea alloc] initWithRect:[v bounds] options:opts owner:v userInfo:nil];
        [v addTrackingArea:area];
    }

    static void viewSetFrameSize(id self, SEL _cmd, NSSize newSize) {
        struct objc_super sup{self, [NSView class]};
        ((void (*)(struct objc_super*, SEL, NSSize))objc_msgSendSuper)(&sup, _cmd, newSize);
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view || pw->m_inInternalResize || pw->m_resizingGrip) return;
        pw->syncToParentClientRect(true);
    }

    static void viewDrawRect(id self, SEL, NSRect) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;

        CGFloat backing = 1.0;
        if ([v window]) {
            backing = std::max<CGFloat>(1.0, [[v window] backingScaleFactor]);
        } else if ([NSScreen mainScreen]) {
            backing = std::max<CGFloat>(1.0, [[NSScreen mainScreen] backingScaleFactor]);
        }
        pw->m_dpiScale = static_cast<float>(backing);

        const int baseW = std::max(1, pw->m_view->preferredWidth());
        const int baseH = std::max(1, pw->m_view->preferredHeight());
        NSRect b = [v bounds];
        if (pw->m_view->supportsResponsiveLayout()) {
            const float sc = std::clamp(pw->uiLayoutScale(), 0.5f, 3.0f);
            const int minW = std::max(1, pw->m_view->minViewportWidth());
            const int minH = std::max(1, pw->m_view->minViewportHeight());
            const int maxW = std::max(minW, pw->m_view->maxViewportWidth());
            const int maxH = std::max(minH, pw->m_view->maxViewportHeight());
            const int logicalW = std::clamp(static_cast<int>(std::lround(static_cast<float>(b.size.width) / sc)), minW, maxW);
            const int logicalH = std::clamp(static_cast<int>(std::lround(static_cast<float>(b.size.height) / sc)), minH, maxH);
            if (!pw->m_resizingGrip && !pw->m_inInternalResize &&
                (logicalW != pw->m_viewportW || logicalH != pw->m_viewportH)) {
                pw->m_viewportW = logicalW;
                pw->m_viewportH = logicalH;
                pw->m_view->onViewportResized(logicalW, logicalH);
            }
            const int targetW = (pw->m_viewportW > 0) ? pw->m_viewportW : baseW;
            const int targetH = (pw->m_viewportH > 0) ? pw->m_viewportH : baseH;
            const float totalSc = std::clamp(sc * pw->m_dpiScale, 0.5f, 4.0f);
            if (pw->m_canvas.width() != targetW ||
                pw->m_canvas.height() != targetH ||
                std::fabs(pw->m_canvas.scale() - totalSc) > 0.002f) {
                pw->m_canvas.resizeLogical(targetW, targetH, totalSc);
            }
        } else {
            const float ptScaleX = static_cast<float>(b.size.width) / static_cast<float>(baseW);
            const float ptScaleY = static_cast<float>(b.size.height) / static_cast<float>(baseH);
            const float effUser  = std::clamp(std::min(ptScaleX, ptScaleY), 0.5f, 3.0f);
            if (!pw->m_resizingGrip && !pw->m_inInternalResize) {
                const float clampedUser = std::clamp(effUser, PlatformWindow::kMinUserScale, PlatformWindow::kMaxUserScale);
                if (std::fabs(clampedUser - pw->m_userScale) > 0.01f) {
                    pw->m_userScale = clampedUser;
                }
            }
            const float totalSc  = std::clamp(effUser * pw->m_dpiScale, 0.5f, 4.0f);

            if (pw->m_canvas.width() != baseW ||
                pw->m_canvas.height() != baseH ||
                std::fabs(pw->m_canvas.scale() - totalSc) > 0.002f) {
                pw->m_canvas.resizeLogical(baseW, baseH, totalSc);
            }
        }

        pw->m_view->onRender(pw->m_canvas);
        if (pw->m_view->showResizeCornerGripVisual()) {
            pw->m_canvas.drawResizeCornerGrip(pw->m_hoveringGrip || pw->m_resizingGrip,
                                              pw->m_view->resizeGripAccentColor());
        }

        const int physW = pw->m_canvas.physWidth();
        const int physH = pw->m_canvas.physHeight();

        static CGColorSpaceRef s_rgbCs = CGColorSpaceCreateDeviceRGB();
        CGContextRef bmpCtx = CGBitmapContextCreate(
            pw->m_canvas.pixels(),
            static_cast<size_t>(physW),
            static_cast<size_t>(physH),
            8,
            static_cast<size_t>(physW) * 4,
            s_rgbCs,
            static_cast<uint32_t>(kCGImageAlphaNoneSkipFirst) | static_cast<uint32_t>(kCGBitmapByteOrder32Little));

        if (bmpCtx) {
            CGImageRef img = CGBitmapContextCreateImage(bmpCtx);
            if (img) {
                CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
                CGContextSaveGState(ctx);
                // Flip CoreGraphics image draw Inside flipped NSView so top-down image renders upright!
                CGContextTranslateCTM(ctx, 0.0, b.size.height);
                CGContextScaleCTM(ctx, 1.0, -1.0);
                const bool exact1to1 =
                    (std::abs(physW - static_cast<int>(std::lround(b.size.width * backing))) <= 1) &&
                    (std::abs(physH - static_cast<int>(std::lround(b.size.height * backing))) <= 1);
                CGContextSetInterpolationQuality(ctx, exact1to1 ? kCGInterpolationNone : kCGInterpolationHigh);
                CGContextDrawImage(ctx, CGRectMake(0, 0, b.size.width, b.size.height), img);
                CGContextRestoreGState(ctx);
                CGImageRelease(img);
            }
            CGContextRelease(bmpCtx);
        }
    }

    static NSPoint localPoint(NSView* v, NSEvent* ev) {
        return [v convertPoint:[ev locationInWindow] fromView:nil];
    }

    static void viewMouseDown(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        const int lx = pw->toLogicalX(static_cast<float>(pt.x));
        const int ly = pw->toLogicalY(static_cast<float>(pt.y));
        const bool dbl = ([ev clickCount] >= 2);

        const ResizeHitZone zone = pw->hitTestResizeZone(lx, ly);
        if (zone != ResizeHitZone::None) {
            if (dbl) {
                if (pw->m_view->supportsResponsiveLayout()) {
                    pw->m_userScale = 1.0f;
                    pw->setViewportSize(pw->m_view->preferredWidth(), pw->m_view->preferredHeight(), true);
                } else {
                    pw->setUserScale(1.0f, true);
                }
                return;
            }
            NSPoint screenPt = [NSEvent mouseLocation];
            pw->m_resizingGrip = true;
            pw->m_resizeZone = zone;
            pw->m_resizeStartScreenX = static_cast<int>(std::lround(screenPt.x));
            pw->m_resizeStartScreenY = static_cast<int>(std::lround(screenPt.y));
            pw->m_resizeStartScale   = pw->m_userScale;
            pw->m_resizeStartViewportW = pw->viewportWidth();
            pw->m_resizeStartViewportH = pw->viewportHeight();
            pw->m_resizeStartPhysW = static_cast<int>(std::lround([v bounds].size.width));
            pw->m_resizeStartPhysH = static_cast<int>(std::lround([v bounds].size.height));
            pw->m_resizeHostForm = 0;
            if ([v window]) {
                NSRect wf = [[v window] frame];
                NSRect pf = [v bounds];
                if (std::fabs(wf.size.width - pf.size.width) <= 48.0 &&
                    std::fabs(wf.size.height - pf.size.height) <= 96.0) {
                    pw->m_resizeHostForm = reinterpret_cast<intptr_t>((__bridge void*)[v window]);
                    pw->m_resizeStartFormX = static_cast<int>(std::lround(wf.origin.x));
                    pw->m_resizeStartFormY = static_cast<int>(std::lround(wf.origin.y));
                }
            }
            pw->m_activeCursor = PlatformWindow::cursorForResizeZone(zone);
            applyMacCursor(pw->m_activeCursor);
            [v setNeedsDisplay:YES];
            return;
        }

        // Standard MacBook trackpad Control+Click -> context menu (without drag)
        const NSEventModifierFlags rawFlags = ev ? [ev modifierFlags] : 0;
        if ((rawFlags & NSEventModifierFlagControl) != 0 && (rawFlags & NSEventModifierFlagCommand) == 0) {
            viewRightMouseDown(self, nullptr, ev);
            return;
        }

        pw->endHiddenParameterDrag();
        pw->m_mouseDragging = true;
        pw->m_activeCursor  = pw->m_view->onQueryCursor(lx, ly);
        pw->m_view->onMouseDown(lx, ly, MouseButton::Left, macModsFromEvent(ev), dbl);
        if (pw->m_view->isContinuousDragActive()) {
            pw->beginHiddenParameterDrag(lx, ly);
        } else {
            applyMacCursor(pw->m_activeCursor);
        }
    }

    static void viewRightMouseDown(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        pw->endHiddenParameterDrag();
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        const int lx = pw->toLogicalX(static_cast<float>(pt.x));
        const int ly = pw->toLogicalY(static_cast<float>(pt.y));
        pw->m_view->onMouseDown(lx, ly, MouseButton::Right, macModsFromEvent(ev), false);
    }

    static void viewOtherMouseDown(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        pw->endHiddenParameterDrag();
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        pw->m_view->onMouseDown(pw->toLogicalX(static_cast<float>(pt.x)),
                                pw->toLogicalY(static_cast<float>(pt.y)),
                                MouseButton::Middle, macModsFromEvent(ev), false);
    }

    static void viewMouseDragged(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;

        if (pw->m_resizingGrip) {
            NSPoint screenPt = [NSEvent mouseLocation];
            const float dx = static_cast<float>(screenPt.x - pw->m_resizeStartScreenX);
            // macOS screen Y grows upward, so dragging corner down gives negative dy
            const float dy = static_cast<float>(pw->m_resizeStartScreenY - screenPt.y);
            const ResizeHitZone z = pw->m_resizeZone;
            if (pw->m_view->supportsResponsiveLayout()) {
                const float sc = std::max(0.5f, pw->uiLayoutScale());
                const int minW = std::max(1, pw->m_view->minViewportWidth());
                const int minH = std::max(1, pw->m_view->minViewportHeight());
                const int maxW = std::max(minW, pw->m_view->maxViewportWidth());
                const int maxH = std::max(minH, pw->m_view->maxViewportHeight());
                int newW = pw->m_resizeStartViewportW;
                int newH = pw->m_resizeStartViewportH;
                if (hasResizeZoneFlag(z, ResizeHitZone::Right)) {
                    newW = pw->m_resizeStartViewportW + static_cast<int>(std::lround(dx / sc));
                } else if (hasResizeZoneFlag(z, ResizeHitZone::Left)) {
                    newW = pw->m_resizeStartViewportW - static_cast<int>(std::lround(dx / sc));
                }
                if (hasResizeZoneFlag(z, ResizeHitZone::Bottom)) {
                    newH = pw->m_resizeStartViewportH + static_cast<int>(std::lround(dy / sc));
                } else if (hasResizeZoneFlag(z, ResizeHitZone::Top)) {
                    newH = pw->m_resizeStartViewportH - static_cast<int>(std::lround(dy / sc));
                }
                newW = std::clamp(newW, minW, maxW);
                newH = std::clamp(newH, minH, maxH);

                const int newPtW = std::max(1, static_cast<int>(std::lround(static_cast<float>(newW) * sc)));
                const int newPtH = std::max(1, static_cast<int>(std::lround(static_cast<float>(newH) * sc)));
                pw->m_viewportW = newW;
                pw->m_viewportH = newH;
                pw->m_view->onViewportResized(newW, newH);
                pw->applyNativeWindowSize();

                pw->m_inInternalResize = true;
                pw->m_view->onUserScaleChanged(1.0f);
                pw->m_inInternalResize = false;

                if ((hasResizeZoneFlag(z, ResizeHitZone::Left) || hasResizeZoneFlag(z, ResizeHitZone::Bottom)) &&
                    pw->m_resizeHostForm != 0) {
                    NSWindow* win = (__bridge NSWindow*)reinterpret_cast<void*>(pw->m_resizeHostForm);
                    if (win) {
                        CGFloat originX = static_cast<CGFloat>(pw->m_resizeStartFormX);
                        CGFloat originY = static_cast<CGFloat>(pw->m_resizeStartFormY);
                        if (hasResizeZoneFlag(z, ResizeHitZone::Left)) {
                            originX += static_cast<CGFloat>(pw->m_resizeStartPhysW - newPtW);
                        }
                        if (hasResizeZoneFlag(z, ResizeHitZone::Bottom)) {
                            originY += static_cast<CGFloat>(pw->m_resizeStartPhysH - newPtH);
                        }
                        [win setFrameOrigin:NSMakePoint(originX, originY)];
                    }
                }
            } else {
                float baseW = static_cast<float>(std::max(1, pw->m_view->preferredWidth()));
                float baseH = static_cast<float>(std::max(1, pw->m_view->preferredHeight()));
                float sdx = hasResizeZoneFlag(z, ResizeHitZone::Left) ? -dx : (hasResizeZoneFlag(z, ResizeHitZone::Right) ? dx : 0.0f);
                float sdy = hasResizeZoneFlag(z, ResizeHitZone::Top) ? -dy : (hasResizeZoneFlag(z, ResizeHitZone::Bottom) ? dy : 0.0f);
                float deltaScale = 0.5f * ((sdx / baseW) + (sdy / baseH));
                pw->setUserScale(pw->m_resizeStartScale + deltaScale, true);
            }
            pw->m_activeCursor = PlatformWindow::cursorForResizeZone(z);
            applyMacCursor(pw->m_activeCursor);
            return;
        }

        if (pw->m_cursorHidden && pw->m_view->isContinuousDragActive()) {
            const float sc = pw->effectiveLayoutScale();
            pw->m_virtualDragX += static_cast<float>([ev deltaX]) / sc;
            pw->m_virtualDragY += static_cast<float>([ev deltaY]) / sc;
            pw->m_view->onMouseMove(
                static_cast<int>(std::lround(pw->m_virtualDragX)),
                static_cast<int>(std::lround(pw->m_virtualDragY)),
                macModsFromEvent(ev));
            return;
        }

        NSPoint pt = localPoint(v, ev);
        pw->m_view->onMouseMove(pw->toLogicalX(static_cast<float>(pt.x)),
                                pw->toLogicalY(static_cast<float>(pt.y)),
                                macModsFromEvent(ev));
        applyMacCursor(pw->m_activeCursor);
    }

    static void viewMouseMoved(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view || pw->m_cursorHidden) return;
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        const int lx = pw->toLogicalX(static_cast<float>(pt.x));
        const int ly = pw->toLogicalY(static_cast<float>(pt.y));

        const ResizeHitZone zone = pw->hitTestResizeZone(lx, ly);
        const bool hovGrip = (zone == ResizeHitZone::BottomRight);
        if (hovGrip != pw->m_hoveringGrip) {
            pw->m_hoveringGrip = hovGrip;
            [v setNeedsDisplay:YES];
        }
        pw->m_view->onMouseMove(lx, ly, macModsFromEvent(ev));
        pw->m_activeCursor = (zone != ResizeHitZone::None)
            ? PlatformWindow::cursorForResizeZone(zone)
            : pw->m_view->onQueryCursor(lx, ly);
        applyMacCursor(pw->m_activeCursor);
    }

    static void viewCursorUpdate(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view || pw->m_cursorHidden) return;
        NSView* v = (NSView*)self;
        if (ev && !pw->m_mouseDragging && !pw->m_resizingGrip) {
            NSPoint pt = localPoint(v, ev);
            const int lx = pw->toLogicalX(static_cast<float>(pt.x));
            const int ly = pw->toLogicalY(static_cast<float>(pt.y));
            const ResizeHitZone zone = pw->hitTestResizeZone(lx, ly);
            pw->m_activeCursor = (zone != ResizeHitZone::None)
                ? PlatformWindow::cursorForResizeZone(zone)
                : pw->m_view->onQueryCursor(lx, ly);
        }
        applyMacCursor(pw->m_activeCursor);
    }

    static void viewMouseUp(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;
        const bool wasHidden = pw->m_cursorHidden;
        NSPoint pt = localPoint(v, ev);
        int lx = pw->toLogicalX(static_cast<float>(pt.x));
        int ly = pw->toLogicalY(static_cast<float>(pt.y));
        if (wasHidden) {
            lx = static_cast<int>(std::lround(pw->m_virtualDragX));
            ly = static_cast<int>(std::lround(pw->m_virtualDragY));
        }
        pw->endHiddenParameterDrag();

        if (pw->m_resizingGrip) {
            pw->m_resizingGrip = false;
            pw->m_resizeZone = ResizeHitZone::None;
            pw->m_resizeHostForm = 0;
            const ResizeHitZone zNow = pw->hitTestResizeZone(lx, ly);
            pw->m_hoveringGrip = (zNow == ResizeHitZone::BottomRight);
            pw->m_activeCursor = (zNow != ResizeHitZone::None)
                ? PlatformWindow::cursorForResizeZone(zNow)
                : pw->m_view->onQueryCursor(lx, ly);
            applyMacCursor(pw->m_activeCursor);
            [v setNeedsDisplay:YES];
            return;
        }
        pw->m_mouseDragging = false;
        pw->m_view->onMouseUp(lx, ly, MouseButton::Left, macModsFromEvent(ev));

        if ([v window]) {
            NSPoint winPt = [[v window] mouseLocationOutsideOfEventStream];
            NSPoint curLocal = [v convertPoint:winPt fromView:nil];
            const int hlx = pw->toLogicalX(static_cast<float>(curLocal.x));
            const int hly = pw->toLogicalY(static_cast<float>(curLocal.y));
            const ResizeHitZone zNow = pw->hitTestResizeZone(hlx, hly);
            pw->m_hoveringGrip = (zNow == ResizeHitZone::BottomRight);
            pw->m_view->onMouseMove(hlx, hly, macModsFromEvent(ev));
            pw->m_activeCursor = (zNow != ResizeHitZone::None)
                ? PlatformWindow::cursorForResizeZone(zNow)
                : pw->m_view->onQueryCursor(hlx, hly);
        } else {
            const ResizeHitZone zNow = pw->hitTestResizeZone(lx, ly);
            pw->m_activeCursor = (zNow != ResizeHitZone::None)
                ? PlatformWindow::cursorForResizeZone(zNow)
                : pw->m_view->onQueryCursor(lx, ly);
        }
        applyMacCursor(pw->m_activeCursor);
    }

    static void viewRightMouseUp(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        pw->m_view->onMouseUp(pw->toLogicalX(static_cast<float>(pt.x)),
                              pw->toLogicalY(static_cast<float>(pt.y)),
                              MouseButton::Right, macModsFromEvent(ev));
    }

    static void viewOtherMouseUp(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        pw->m_view->onMouseUp(pw->toLogicalX(static_cast<float>(pt.x)),
                              pw->toLogicalY(static_cast<float>(pt.y)),
                              MouseButton::Middle, macModsFromEvent(ev));
    }

    static void viewMouseExited(id self, SEL, NSEvent*) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view || pw->m_cursorHidden) return;
        pw->m_hoveringGrip = false;
        if (!pw->m_mouseDragging && !pw->m_resizingGrip) {
            pw->m_activeCursor = CursorKind::Arrow;
            applyMacCursor(CursorKind::Arrow);
        }
        pw->m_view->onMouseLeave();
        [(NSView*)self setNeedsDisplay:YES];
    }

    static void viewScrollWheel(id self, SEL, NSEvent* ev) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        NSView* v = (NSView*)self;
        NSPoint pt = localPoint(v, ev);
        float dy = static_cast<float>([ev scrollingDeltaY]);
        if ([ev hasPreciseScrollingDeltas]) dy *= 0.12f;
        if (std::fabs(dy) > 0.001f) {
            pw->m_view->onMouseWheel(pw->toLogicalX(static_cast<float>(pt.x)),
                                     pw->toLogicalY(static_cast<float>(pt.y)),
                                     dy, macModsFromEvent(ev));
        }
    }

    static NSDragOperation viewDraggingEntered(id self, SEL, id<NSDraggingInfo> sender) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view || !pw->m_view->canAcceptDrop()) return NSDragOperationNone;
        NSPasteboard* pb = [sender draggingPasteboard];
        NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[[NSURL class]]
                                                  options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
        if (urls && [urls count] > 0) {
            pw->m_view->onDragHover(true);
            pw->requestRepaint();
            return NSDragOperationCopy;
        }
        return NSDragOperationNone;
    }

    static void viewDraggingExited(id self, SEL, id<NSDraggingInfo>) {
        PlatformWindow* pw = getOwner(self);
        if (pw && pw->m_view) {
            pw->m_view->onDragHover(false);
            pw->requestRepaint();
        }
    }

    static BOOL viewPerformDragOperation(id self, SEL, id<NSDraggingInfo> sender) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return NO;
        pw->m_view->onDragHover(false);
        NSPasteboard* pb = [sender draggingPasteboard];
        NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[[NSURL class]]
                                                  options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
        if (urls && [urls count] > 0) {
            NSString* path = [[urls firstObject] path];
            if (path) {
                pw->m_view->onFileDropped([path UTF8String]);
                pw->requestRepaint();
                return YES;
            }
        }
        pw->requestRepaint();
        return NO;
    }

    static void viewOnTimer(id self, SEL, NSTimer*) {
        PlatformWindow* pw = getOwner(self);
        if (!pw || !pw->m_view) return;
        pw->syncToParentClientRect(false);
        pw->m_view->onTimerTick();
    }

    static void viewMenuPick(id self, SEL, NSMenuItem* sender) {
        objc_setAssociatedObject(self, "fwt_picked_menu_tag", @([sender tag]), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }

    static Class ensureUniqueViewClass() {
        static Class s_cls = nullptr;
        if (s_cls) return s_cls;

        char clsName[96]{};
        std::snprintf(clsName, sizeof(clsName), "FWTVectorNSView_%p", reinterpret_cast<void*>(&ensureUniqueViewClass));
        Class existing = objc_getClass(clsName);
        if (existing) {
            s_cls = existing;
            return s_cls;
        }

        Class cls = objc_allocateClassPair([NSView class], clsName, 0);
        class_addMethod(cls, @selector(isFlipped), (IMP)&viewIsFlipped, "c@:");
        class_addMethod(cls, @selector(acceptsFirstResponder), (IMP)&viewAcceptsFirstResponder, "c@:");
        class_addMethod(cls, @selector(acceptsFirstMouse:), (IMP)&viewAcceptsFirstMouse, "c@:@");
        class_addMethod(cls, @selector(updateTrackingAreas), (IMP)&viewUpdateTrackingAreas, "v@:");
        class_addMethod(cls, @selector(setFrameSize:), (IMP)&viewSetFrameSize, "v@:{CGSize=dd}");
        class_addMethod(cls, @selector(drawRect:), (IMP)&viewDrawRect, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
        class_addMethod(cls, @selector(mouseDown:), (IMP)&viewMouseDown, "v@:@");
        class_addMethod(cls, @selector(rightMouseDown:), (IMP)&viewRightMouseDown, "v@:@");
        class_addMethod(cls, @selector(otherMouseDown:), (IMP)&viewOtherMouseDown, "v@:@");
        class_addMethod(cls, @selector(mouseDragged:), (IMP)&viewMouseDragged, "v@:@");
        class_addMethod(cls, @selector(mouseMoved:), (IMP)&viewMouseMoved, "v@:@");
        class_addMethod(cls, @selector(cursorUpdate:), (IMP)&viewCursorUpdate, "v@:@");
        class_addMethod(cls, @selector(mouseUp:), (IMP)&viewMouseUp, "v@:@");
        class_addMethod(cls, @selector(rightMouseUp:), (IMP)&viewRightMouseUp, "v@:@");
        class_addMethod(cls, @selector(otherMouseUp:), (IMP)&viewOtherMouseUp, "v@:@");
        class_addMethod(cls, @selector(mouseExited:), (IMP)&viewMouseExited, "v@:@");
        class_addMethod(cls, @selector(scrollWheel:), (IMP)&viewScrollWheel, "v@:@");
        class_addMethod(cls, @selector(draggingEntered:), (IMP)&viewDraggingEntered, "Q@:@");
        class_addMethod(cls, @selector(draggingExited:), (IMP)&viewDraggingExited, "v@:@");
        class_addMethod(cls, @selector(performDragOperation:), (IMP)&viewPerformDragOperation, "c@:@");
        class_addMethod(cls, sel_registerName("fwtOnTimer:"), (IMP)&viewOnTimer, "v@:@");
        class_addMethod(cls, sel_registerName("fwtMenuPick:"), (IMP)&viewMenuPick, "v@:@");
        objc_registerClassPair(cls);
        s_cls = cls;
        return s_cls;
    }
};

PlatformWindow::PlatformWindow() = default;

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
        NSView* v = (__bridge NSView*)reinterpret_cast<void*>(m_nativeHandle);
        NSRect b = [v bounds];
        const int bw = std::max(1, m_view->preferredWidth());
        const int bh = std::max(1, m_view->preferredHeight());
        if (b.size.width > 16.0 && b.size.height > 16.0) {
            return std::clamp(
                std::min(static_cast<float>(b.size.width) / static_cast<float>(bw),
                         static_cast<float>(b.size.height) / static_cast<float>(bh)),
                0.25f, 4.0f);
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
    CGEventRef evRef = CGEventCreate(nullptr);
    if (evRef) {
        CGPoint cgPt = CGEventGetLocation(evRef);
        m_dragAnchorScreenX = static_cast<int>(std::lround(cgPt.x));
        m_dragAnchorScreenY = static_cast<int>(std::lround(cgPt.y));
        CFRelease(evRef);
    }
    m_virtualDragX = static_cast<float>(startLogicalX);
    m_virtualDragY = static_cast<float>(startLogicalY);
    m_cursorHidden = true;
    [NSCursor hide];
    CGAssociateMouseAndMouseCursorPosition(false);
}

void PlatformWindow::endHiddenParameterDrag() noexcept {
    if (!m_cursorHidden) return;
    m_cursorHidden = false;
    CGAssociateMouseAndMouseCursorPosition(true);
    CGWarpMouseCursorPosition(CGPointMake(static_cast<CGFloat>(m_dragAnchorScreenX),
                                          static_cast<CGFloat>(m_dragAnchorScreenY)));
    [NSCursor unhide];
    applyMacCursor(m_activeCursor);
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
    NSView* parentView = (__bridge NSView*)reinterpret_cast<void*>(m_parentHandle);
    NSView* childView  = (__bridge NSView*)reinterpret_cast<void*>(m_nativeHandle);
    if (!parentView || !childView) return;
    NSRect pb = [parentView bounds];
    NSRect cb = [childView bounds];
    if (pb.size.width < 64.0 || pb.size.height < 64.0) return;

    bool changed = false;
    if (m_view->supportsResponsiveLayout()) {
        const float sc = std::clamp(uiLayoutScale(), 0.5f, 3.0f);
        const int minW = std::max(1, m_view->minViewportWidth());
        const int minH = std::max(1, m_view->minViewportHeight());
        const int maxW = std::max(minW, m_view->maxViewportWidth());
        const int maxH = std::max(minH, m_view->maxViewportHeight());
        const int lw = std::clamp(static_cast<int>(std::lround(static_cast<float>(pb.size.width) / sc)), minW, maxW);
        const int lh = std::clamp(static_cast<int>(std::lround(static_cast<float>(pb.size.height) / sc)), minH, maxH);
        if (lw != m_viewportW || lh != m_viewportH) {
            m_viewportW = lw;
            m_viewportH = lh;
            m_view->onViewportResized(lw, lh);
            changed = true;
        }
    }
    if (pb.size.width != cb.size.width || pb.size.height != cb.size.height) {
        m_inInternalResize = true;
        [childView setFrameSize:pb.size];
        m_inInternalResize = false;
        changed = true;
    }
    if (changed) {
        [childView setNeedsDisplay:YES];
        if (immediateRepaint) {
            [childView displayIfNeeded];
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
        auto* rc = reinterpret_cast<MacRectI*>(minMaxRectPtr);
        if (responsive || (m_view && m_view->supportsResponsiveLayout())) {
            const int minW = m_view ? std::max(1, m_view->minViewportWidth()) : static_cast<int>(buildBaseW);
            const int minH = m_view ? std::max(1, m_view->minViewportHeight()) : static_cast<int>(buildBaseH);
            const int maxW = m_view ? std::max(minW, m_view->maxViewportWidth()) : 3840;
            const int maxH = m_view ? std::max(minH, m_view->maxViewportHeight()) : 2160;
            rc->left   = static_cast<int32_t>(minW);
            rc->top    = static_cast<int32_t>(minH);
            rc->right  = static_cast<int32_t>(maxW);
            rc->bottom = static_cast<int32_t>(maxH);
        } else {
            rc->left   = static_cast<int32_t>(std::lround(static_cast<float>(buildBaseW) * kMinUserScale));
            rc->top    = static_cast<int32_t>(std::lround(static_cast<float>(buildBaseH) * kMinUserScale));
            rc->right  = static_cast<int32_t>(std::lround(static_cast<float>(buildBaseW) * kMaxUserScale));
            rc->bottom = static_cast<int32_t>(std::lround(static_cast<float>(buildBaseH) * kMaxUserScale));
        }
    }
    if (snapPointPtr != 0) {
        auto* pt = reinterpret_cast<MacPointI*>(snapPointPtr);
        pt->x = 1;
        pt->y = 1;
    }
}

void PlatformWindow::applyNativeWindowSize() noexcept {
    if (!m_nativeHandle || !m_view) return;
    NSView* v = (__bridge NSView*)reinterpret_cast<void*>(m_nativeHandle);
    m_inInternalResize = true;
    [v setFrameSize:NSMakeSize(windowClientWidth(), windowClientHeight())];
    m_inInternalResize = false;
    [v setNeedsDisplay:YES];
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

    @autoreleasepool {
        NSView* parentView = (__bridge NSView*)reinterpret_cast<void*>(parentHandle);
        m_parentHandle = parentHandle;
        m_view = view;
        if (view->supportsResponsiveLayout()) {
            m_userScale = 1.0f;
            m_viewportW = std::max(view->minViewportWidth(), view->currentViewportWidth());
            m_viewportH = std::max(view->minViewportHeight(), view->currentViewportHeight());
            NSRect pb = [parentView bounds];
            if (pb.size.width >= m_viewportW || pb.size.height >= m_viewportH) {
                const int lw = std::clamp(static_cast<int>(std::lround(pb.size.width)),
                                          std::max(1, view->minViewportWidth()),
                                          std::max(view->minViewportWidth(), view->maxViewportWidth()));
                const int lh = std::clamp(static_cast<int>(std::lround(pb.size.height)),
                                          std::max(1, view->minViewportHeight()),
                                          std::max(view->minViewportHeight(), view->maxViewportHeight()));
                if (lw >= m_viewportW && lh >= m_viewportH) {
                    m_viewportW = lw;
                    m_viewportH = lh;
                }
            }
            view->onViewportResized(m_viewportW, m_viewportH);
        } else {
            m_viewportW = std::max(1, view->preferredWidth());
            m_viewportH = std::max(1, view->preferredHeight());
        }

        CGFloat backing = 2.0;
        if ([parentView window]) {
            backing = std::max<CGFloat>(1.0, [[parentView window] backingScaleFactor]);
        } else if ([NSScreen mainScreen]) {
            backing = std::max<CGFloat>(1.0, [[NSScreen mainScreen] backingScaleFactor]);
        }
        m_dpiScale = static_cast<float>(backing);

        Class cls = MacBridge::ensureUniqueViewClass();
        NSRect frame = NSMakeRect(0, 0, windowClientWidth(), windowClientHeight());
        NSView* child = [[cls alloc] initWithFrame:frame];
        if (!child) {
            m_view = nullptr;
            return false;
        }

        objc_setAssociatedObject(child, MacBridge::kAssocKey, [NSValue valueWithPointer:this], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [child setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        if (view->canAcceptDrop()) {
            [child registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
        }

        [parentView addSubview:child];
        m_nativeHandle = reinterpret_cast<intptr_t>((__bridge_retained void*)child);

        NSTimer* timer = [NSTimer timerWithTimeInterval:(1.0 / 30.0)
                                                 target:child
                                               selector:sel_registerName("fwtOnTimer:")
                                               userInfo:nil
                                                repeats:YES];
        [[NSRunLoop mainRunLoop] addTimer:timer forMode:NSRunLoopCommonModes];
        m_dropTarget = (__bridge_retained void*)timer;

        [child updateTrackingAreas];
        [child setNeedsDisplay:YES];
    }
    return true;
}

void PlatformWindow::detach() {
    endHiddenParameterDrag();
    @autoreleasepool {
        if (m_dropTarget) {
            NSTimer* timer = (__bridge_transfer NSTimer*)m_dropTarget;
            [timer invalidate];
            m_dropTarget = nullptr;
        }
        if (m_nativeHandle) {
            NSView* child = (__bridge_transfer NSView*)reinterpret_cast<void*>(m_nativeHandle);
            objc_setAssociatedObject(child, MacBridge::kAssocKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            [child removeFromSuperview];
            m_nativeHandle = 0;
        }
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
        @autoreleasepool {
            NSView* child = (__bridge NSView*)reinterpret_cast<void*>(m_nativeHandle);
            [child setNeedsDisplay:YES];
        }
    }
}

int PlatformWindow::showPopupMenu(int x, int y, const std::vector<PopupMenuNode>& nodes) {
    if (!m_nativeHandle || nodes.empty()) return -1;
    endHiddenParameterDrag();
    int resultCmd = -1;
    @autoreleasepool {
        NSView* child = (__bridge NSView*)reinterpret_cast<void*>(m_nativeHandle);
        objc_setAssociatedObject(child, "fwt_picked_menu_tag", nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);

        auto buildNsMenu = [&](auto& selfRef, const std::vector<PopupMenuNode>& list) -> NSMenu* {
            NSMenu* menu = [[NSMenu alloc] initWithTitle:@""];
            [menu setAutoenablesItems:NO];
            for (const auto& n : list) {
                if (n.isSeparator) {
                    [menu addItem:[NSMenuItem separatorItem]];
                    continue;
                }
                NSString* title = [NSString stringWithUTF8String:n.label.c_str()];
                if (!title) title = @"";
                NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title
                                                              action:nil
                                                       keyEquivalent:@""];
                [item setEnabled:(n.enabled ? YES : NO)];
                if (n.checked) [item setState:NSControlStateValueOn];
                if (!n.children.empty()) {
                    [item setSubmenu:selfRef(selfRef, n.children)];
                } else if (n.commandId >= 0 && n.enabled) {
                    [item setTarget:child];
                    [item setAction:sel_registerName("fwtMenuPick:")];
                    [item setTag:n.commandId];
                }
                [menu addItem:item];
            }
            return menu;
        };

        NSMenu* root = buildNsMenu(buildNsMenu, nodes);
        const float sc = effectiveLayoutScale();
        NSPoint loc = NSMakePoint(static_cast<CGFloat>(x * sc), static_cast<CGFloat>(y * sc));
        [root popUpMenuPositioningItem:nil atLocation:loc inView:child];

        NSNumber* picked = objc_getAssociatedObject(child, "fwt_picked_menu_tag");
        if (picked) {
            resultCmd = [picked intValue];
        }
        objc_setAssociatedObject(child, "fwt_picked_menu_tag", nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return resultCmd;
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
    std::string chosen;
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        [panel setCanChooseFiles:YES];
        [panel setCanChooseDirectories:NO];
        [panel setAllowsMultipleSelection:NO];
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [panel setAllowedFileTypes:@[@"wav", @"WAV"]];
        #pragma clang diagnostic pop
        if (!initialDir.empty()) {
            NSString* dirStr = [NSString stringWithUTF8String:initialDir.c_str()];
            if (dirStr) [panel setDirectoryURL:[NSURL fileURLWithPath:dirStr]];
        }
        if ([panel runModal] == NSModalResponseOK) {
            NSURL* url = [[panel URLs] firstObject];
            if (url && [url path]) {
                chosen = [[url path] UTF8String];
            }
        }
    }
    return chosen;
}

} // namespace fwt::ui

namespace fwt::core {

static const char* kFwtMenuHandlerAssocKey = "fwt_picked_menu_idx";

static void fwtMenuPickImp(id self, SEL, id sender) {
    if (sender && [sender respondsToSelector:@selector(tag)]) {
        NSInteger idx = [sender tag];
        objc_setAssociatedObject(self, kFwtMenuHandlerAssocKey, @(idx), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
}

static id fwtCreateMenuHandler() {
    static Class s_cls = nullptr;
    if (!s_cls) {
        char clsName[96]{};
        std::snprintf(clsName, sizeof(clsName), "FWTParamMenuHandler_%p", reinterpret_cast<void*>(&fwtMenuPickImp));
        Class cls = objc_getClass(clsName);
        if (!cls) {
            cls = objc_allocateClassPair([NSObject class], clsName, 0);
            if (cls) {
                class_addMethod(cls, @selector(onMenuPick:), reinterpret_cast<IMP>(fwtMenuPickImp), "v@:@");
                objc_registerClassPair(cls);
            }
        }
        s_cls = cls;
    }
    if (!s_cls) return nil;
    id inst = [[s_cls alloc] init];
    objc_setAssociatedObject(inst, kFwtMenuHandlerAssocKey, @(-1), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return inst;
}

void ShowMacFallbackParamMenu(TFruityPlugHost* host, TPluginTag tag, int paramIndex) noexcept {
    if (!host) return;
    @autoreleasepool {
        NSMenu* menu = [[NSMenu alloc] initWithTitle:@""];
        [menu setAutoenablesItems:NO];
        id handler = fwtCreateMenuHandler();
        if (!handler) return;

        int n = 0;
        while (n < 128) {
            auto* entry = reinterpret_cast<PParamMenuEntry>(
                host->Dispatcher(tag, FHD_GetParamMenuEntry, paramIndex, n));
            if (!entry || !entry->Name) break;

            if (std::strcmp(entry->Name, "-") == 0) {
                [menu addItem:[NSMenuItem separatorItem]];
            } else {
                NSString* title = [NSString stringWithUTF8String:entry->Name];
                if (!title) title = @"?";
                NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title
                                                              action:sel_registerName("onMenuPick:")
                                                       keyEquivalent:@""];
                [item setTarget:handler];
                [item setTag:n];
                [item setEnabled:((entry->Flags & FHP_Disabled) == 0)];
                if (entry->Flags & FHP_Checked) {
                    [item setState:NSControlStateValueOn];
                }
                [menu addItem:item];
            }
            ++n;
        }

        if (n > 0) {
            const NSPoint screenPt = [NSEvent mouseLocation];
            [menu popUpMenuPositioningItem:nil atLocation:screenPt inView:nil];
            NSNumber* picked = objc_getAssociatedObject(handler, kFwtMenuHandlerAssocKey);
            if (picked && [picked integerValue] >= 0) {
                host->Dispatcher(tag, FHD_ParamMenu, paramIndex, static_cast<intptr_t>([picked integerValue]));
            }
        }
    }
}

} // namespace fwt::core

#endif // __APPLE__
