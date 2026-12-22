#pragma once

#include <array>

#include "PhatDynamicsEngine.hpp"

namespace fwt::dsp {

struct PhatFactoryPreset {
    const char* name = "";
    PhatEngineParams params{};
};

inline constexpr int kNumPhatPresets = 7;

inline std::array<PhatFactoryPreset, kNumPhatPresets> GetPhatFactoryPresets() noexcept {
    std::array<PhatFactoryPreset, kNumPhatPresets> list;

    // 0: Classic "OTT" Upward/Downward Multiband Preset (loaded by default on Multiband Dynamics!)
    list[0].name = "OTT";
    list[0].params = PhatEngineParams::MakeOttPreset();

    // 1: Clean, balanced general-purpose Multiband Dynamics preset
    list[1].name = "Balanced";
    list[1].params = PhatEngineParams::MakeMultibandDefault();

    // 2: Tight Synth / Supersaw Glue (45% Amount, clean -78 dB floor tamer, crisp air)
    list[2].name = "Supersaw Glue";
    list[2].params = PhatEngineParams::MakeOttPreset();
    list[2].params.amount = 0.45f;
    list[2].params.floorGateDb = -78.0f;
    list[2].params.bands[2].outGainDb = 11.5f;

    // 3: Heavy Bass Control (48 dB/oct tight sub split, soft ceiling ON)
    list[3].name = "Bass Control (48 dB)";
    list[3].params = PhatEngineParams::MakeOttPreset();
    list[3].params.slope = CrossoverSlope::LR8_48dB;
    list[3].params.lowSplitHz = 95.0f;
    list[3].params.highSplitHz = 2200.0f;
    list[3].params.timeScale = 0.65f;
    list[3].params.softCeiling = true;

    // 4: Punchy Drum Bus (Peak mode + transient snap + parallel 60% LMH Mix)
    list[4].name = "Punchy Drum Bus";
    list[4].params = PhatEngineParams::MakeOttPreset();
    list[4].params.rmsMode = false;
    list[4].params.upwardMacro = 0.65f;
    list[4].params.lmhMix = 0.60f;
    list[4].params.timeScale = 1.25f;
    list[4].params.softCeiling = true;

    // 5: Modern Pop Vocal Air (Gentle 35% Amount, smooth -72 dB breath gate, 3.0 kHz shimmer)
    list[5].name = "Vocal Air & Presence";
    list[5].params = PhatEngineParams::MakeOttPreset();
    list[5].params.lowSplitHz = 130.0f;
    list[5].params.highSplitHz = 3000.0f;
    list[5].params.amount = 0.35f;
    list[5].params.upwardMacro = 0.75f;
    list[5].params.floorGateDb = -72.0f;

    // 6: Linear-Phase Mastering (LIN FIR On, 25% subtle density lift, zero phase rotation)
    list[6].name = "Master Polish (LIN)";
    list[6].params = PhatEngineParams::MakeOttPreset();
    list[6].params.linearPhase = true;
    list[6].params.amount = 0.25f;
    list[6].params.upwardMacro = 0.60f;
    list[6].params.floorGateDb = -85.0f;
    list[6].params.softCeiling = true;

    return list;
}

} // namespace fwt::dsp
