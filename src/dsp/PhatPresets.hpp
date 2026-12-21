#pragma once

#include <array>

#include "PhatDynamicsEngine.hpp"

namespace fwt::dsp {

struct PhatFactoryPreset {
    const char* name = "";
    PhatEngineParams params{};
};

inline constexpr int kNumPhatPresets = 6;

inline std::array<PhatFactoryPreset, kNumPhatPresets> GetPhatFactoryPresets() noexcept {
    std::array<PhatFactoryPreset, kNumPhatPresets> list;

    // 0: Exact 1:1 Ableton Live Multiband Dynamics "OTT" Factory Preset
    list[0].name = "OTT (Ableton 1:1)";
    list[0].params = PhatEngineParams::MakeAbletonOttDefault();

    // 1: Tight Synth / Supersaw OTT (45% Amount, clean -78 dB floor tamer, crisp air)
    list[1].name = "Supersaw Glue 45%";
    list[1].params = PhatEngineParams::MakeAbletonOttDefault();
    list[1].params.amount = 0.45f;
    list[1].params.floorGateDb = -78.0f;
    list[1].params.bands[2].outGainDb = 11.5f;

    // 2: Heavy Bass / Tearout Smash (48 dB/oct tight sub split, soft ceiling ON)
    list[2].name = "Bass Smash (48 dB)";
    list[2].params = PhatEngineParams::MakeAbletonOttDefault();
    list[2].params.slope = CrossoverSlope::LR8_48dB;
    list[2].params.lowSplitHz = 95.0f;
    list[2].params.highSplitHz = 2200.0f;
    list[2].params.timeScale = 0.65f;
    list[2].params.softCeiling = true;

    // 3: Punchy Drum Bus (Peak mode + transient snap + parallel 60% LMH Mix)
    list[3].name = "Punchy Drum Bus";
    list[3].params = PhatEngineParams::MakeAbletonOttDefault();
    list[3].params.rmsMode = false;
    list[3].params.upwardMacro = 0.65f;
    list[3].params.lmhMix = 0.60f;
    list[3].params.timeScale = 1.25f;
    list[3].params.softCeiling = true;

    // 4: Modern Pop Vocal Air (Gentle 35% Amount, smooth -72 dB breath gate, 3.0 kHz shimmer)
    list[4].name = "Vocal Air & Presence";
    list[4].params = PhatEngineParams::MakeAbletonOttDefault();
    list[4].params.lowSplitHz = 130.0f;
    list[4].params.highSplitHz = 3000.0f;
    list[4].params.amount = 0.35f;
    list[4].params.upwardMacro = 0.75f;
    list[4].params.floorGateDb = -72.0f;

    // 5: Linear-Phase Mastering OTT (LIN FIR On, 25% subtle density lift, zero phase rotation)
    list[5].name = "Master Polish (LIN)";
    list[5].params = PhatEngineParams::MakeAbletonOttDefault();
    list[5].params.linearPhase = true;
    list[5].params.amount = 0.25f;
    list[5].params.upwardMacro = 0.60f;
    list[5].params.floorGateDb = -85.0f;
    list[5].params.softCeiling = true;

    return list;
}

} // namespace fwt::dsp
