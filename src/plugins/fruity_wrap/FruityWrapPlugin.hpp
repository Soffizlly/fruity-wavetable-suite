#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/WarpFunctions.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

enum FruityWrapParamId : int {
    kWrapParam_Sync = 0,
    kWrapParam_Bend,
    kWrapParam_Formant,
    kWrapParam_PWM,
    kWrapParam_Asym,
    kWrapParam_Flip,
    kWrapParam_Mirror,
    kWrapParam_Quantize,
    kWrapParam_FmFrom,
    kWrapParam_FmSelf,
    kWrapParam_AmFrom,
    kWrapParam_AmSelf,
    kWrapParam_RmFrom,
    kWrapParam_RmSelf,
    kWrapParam_Enabled,
    kWrapParam_Count
};

class FruityWrapPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth = 500;
    static constexpr int kEditorHeight = 352;

    FruityWrapPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityWrapPlugin() override;

    void _stdcall DestroyObject() override;
    intptr_t _stdcall Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) override;
    void _stdcall Idle_Public() override;
    void _stdcall SaveRestoreState(IStream* Stream, BOOL Save) override;
    void _stdcall GetName(int Section, int Index, int Value, char* Name) override;
    int _stdcall ProcessEvent(int EventID, int EventValue, int Flags) override;
    int _stdcall ProcessParam(int Index, int Value, int RECFlags) override;
    void _stdcall Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) override;
    void _stdcall Gen_Render(PWAV32FS DestBuffer, int& Length) override;
    TVoiceHandle _stdcall TriggerVoice(PVoiceParams VoiceParams, intptr_t SetTag) override;
    void _stdcall Voice_Release(TVoiceHandle Handle) override;
    void _stdcall Voice_Kill(TVoiceHandle Handle) override;
    int _stdcall Voice_ProcessEvent(TVoiceHandle Handle, intptr_t EventID, intptr_t EventValue, intptr_t Flags) override;
    int _stdcall Voice_Render(TVoiceHandle Handle, PWAV32FS DestBuffer, int& Length) override;
    void _stdcall NewTick() override;
    void _stdcall MIDITick() override;
    void _stdcall MIDIIn(int& Msg) override;
    void _stdcall MsgIn(intptr_t Msg) override;
    int _stdcall OutputVoice_ProcessEvent(TOutVoiceHandle Handle, intptr_t EventID, intptr_t EventValue, intptr_t Flags) override;
    void _stdcall OutputVoice_Kill(TVoiceHandle Handle) override;

    int preferredWidth() const noexcept override { return kEditorWidth; }
    int preferredHeight() const noexcept override { return kEditorHeight; }
    void onRender(ui::VectorCanvas& canvas) override;
    void onTimerTick() override;
    void onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) override;
    void onMouseMove(int x, int y, ui::KeyModifiers mods) override;
    void onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers mods) override;
    void onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) override;
    void onMouseLeave() override;

    void setLinkedTargetUid(uint64_t targetUid) noexcept;
    void setModFromUid(uint64_t fromUid) noexcept;
    uint64_t linkedTargetUid() const noexcept { return m_targetWtUid; }
    uint64_t modFromUid() const noexcept { return m_modFromWtUid; }
    void setPatcherWindowIdForTest(uint64_t wndId) noexcept { m_patcherWindowId = wndId; ensureAutoLink(); }
    bool isFromModAvailable() const noexcept;

private:
    TFruityPlugHost* m_host = nullptr;
    bool m_inPatcher = false;
    uint64_t m_patcherWindowId = 0;
    int m_mixerTrackIdx = -1;

    uint64_t m_instanceUid = 0;
    int m_hubSlot = -1;
    uint64_t m_targetWtUid = 0;
    uint64_t m_modFromWtUid = 0;

    std::array<std::atomic<int>, kWrapParam_Count> m_params{};
    std::unique_ptr<dsp::IWarpAudioProcessor> m_futureMixerAudioProcessor;

    ui::PlatformWindow m_window;
    ui::RectI m_enableHitRect{};
    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;

    static bool isFromParam(int paramIdx) noexcept;
    dsp::WarpParams buildWarpParams() const noexcept;
    void ensureAutoLink() noexcept;
    void syncToLinkHub() noexcept;
    std::string resolveScopedLabel(uint64_t uid, const char* fallback) const;
    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestKnob(int x, int y) const noexcept;
};

} // namespace fwt::plugins
