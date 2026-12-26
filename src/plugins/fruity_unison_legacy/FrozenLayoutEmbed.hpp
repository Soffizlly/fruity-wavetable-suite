#pragma once

namespace fwt::plugins::legacy_unison {

// Permanently frozen snapshot of ui/themes/fl_default.fui-theme.json as of v0.1.29 beta.
// DO NOT MODIFY: Fruity Unison (Legacy) must remain visually immutable forever.
inline constexpr const char* kFrozenTheme_fl_default = R"FWT_FROZEN({
  "schema": "fui-theme/1",
  "name": "fl_default",
  "colors": {
    "tabStripBg": "#262B30",
    "panelMain": "#343B41",
    "panelToolbar": "#2E343A",
    "panelFooter": "#2B3137",
    "grooveDark": "#1D2226",
    "bevelLight": "#40484F",
    "graphBg": "#212830",
    "plotBg": "#1D2329",
    "regionBarBg": "#262C33",
    "dropdownBg": "#252B30",
    "dropdownBorder": "#1B1F24",
    "accent": "#F29927",
    "accentBright": "#FFBE3F",
    "textBright": "#E5ECF2",
    "textLabel": "#ABB4BD",
    "textSection": "#939DA7",
    "textMuted": "#6B757F",
    "versionText": "#7D858E",
    "soloYellow": "#E5C84B",
    "band.1": "#E65C5C",
    "band.2": "#F29927",
    "band.3": "#E5C84B",
    "band.4": "#5CC486",
    "band.5": "#52B5E5",
    "band.6": "#A67EE8",
    "curveMaster": "#F2F6FA"
  },
  "fonts": {
    "axis": {
      "face": "OpenSansCondLight",
      "heightPx": 9.5,
      "aspect": 1.0,
      "weight": 0.3499999940395355,
      "italic": 0.0,
      "xSpacing": 0.20000000298023224
    },
    "region": {
      "face": "OpenSansCondLight",
      "heightPx": 9.0,
      "aspect": 1.0,
      "weight": 0.3499999940395355,
      "italic": 0.0,
      "xSpacing": 0.20000000298023224
    },
    "pill": {
      "face": "OpenSansCondLight",
      "heightPx": 9.5,
      "aspect": 1.0,
      "weight": 0.44999998807907104,
      "italic": 0.0,
      "xSpacing": 0.20000000298023224
    },
    "rackNum": {
      "face": "OpenSansCondLight",
      "heightPx": 10.5,
      "aspect": 1.0,
      "weight": 0.550000011920929,
      "italic": 0.0,
      "xSpacing": 0.20000000298023224
    },
    "rackTiny": {
      "face": "OpenSansCondLight",
      "heightPx": 9.0,
      "aspect": 1.0,
      "weight": 0.4000000059604645,
      "italic": 0.0,
      "xSpacing": 0.10000000149011612
    },
    "header": {
      "face": "OpenSansCondLight",
      "heightPx": 11.0,
      "aspect": 1.0,
      "weight": 0.6000000238418579,
      "italic": 0.0,
      "xSpacing": 0.30000001192092896
    },
    "readout": {
      "face": "OpenSansCondLight",
      "heightPx": 9.199999809265137,
      "aspect": 1.0,
      "weight": 0.4000000059604645,
      "italic": 0.0,
      "xSpacing": 0.10000000149011612
    },
    "token": {
      "face": "Arial",
      "heightPx": 10.5,
      "aspect": 1.0,
      "weight": 0.6499999761581421,
      "italic": 0.0,
      "xSpacing": 0.0
    }
  }
})FWT_FROZEN";

// Permanently frozen snapshot of ui/layouts/fruity_unison.fui.json as of v0.1.29 beta.
// DO NOT MODIFY: Fruity Unison (Legacy) must remain visually immutable forever.
inline constexpr const char* kFrozenLayout_fruity_unison_legacy = R"FWT_FROZEN({
  "schema": "fui-layout/1",
  "plugin": "fruity_unison_legacy",
  "canvas": { "w": 520, "h": 322 },
  "theme": "fl_default",
  "widgets": [
    {
      "id": "core_panel",
      "type": "fl.panel",
      "rect": [8, 42, 206, 156],
      "color": "@panelMain",
      "cursor": "Arrow",
      "z": 1,
      "group": "chassis",
      "props": {
        "innerBevel": true
      }
    },
    {
      "id": "stereo_panel",
      "type": "fl.panel",
      "rect": [8, 204, 250, 110],
      "color": "@panelMain",
      "cursor": "Arrow",
      "z": 1,
      "group": "chassis",
      "props": {
        "innerBevel": true
      }
    },
    {
      "id": "motion_panel",
      "type": "fl.panel",
      "rect": [262, 204, 250, 110],
      "color": "@panelMain",
      "cursor": "Arrow",
      "z": 1,
      "group": "chassis",
      "props": {
        "innerBevel": true
      }
    },
    {
      "id": "lbl_cable",
      "type": "fl.text",
      "pos": [8, 10.5],
      "label": "Cable",
      "color": "@textLabel",
      "cursor": "Arrow",
      "z": 5,
      "group": "topbar",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "lbl_stack",
      "type": "fl.text",
      "pos": [158, 10.5],
      "label": "Stack",
      "color": "@textLabel",
      "cursor": "Arrow",
      "z": 5,
      "group": "topbar",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "lbl_mode",
      "type": "fl.text",
      "pos": [278, 10.5],
      "label": "Mode",
      "color": "@textLabel",
      "cursor": "Arrow",
      "z": 5,
      "group": "topbar",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "title_unison",
      "type": "fl.sectionTitle",
      "pos": [18, 47],
      "label": "UNISON )(",
      "color": "@textSection",
      "cursor": "Arrow",
      "z": 5,
      "group": "core",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "title_stereo",
      "type": "fl.sectionTitle",
      "pos": [18, 209],
      "label": "STEREO & PHASE",
      "color": "@textSection",
      "cursor": "Arrow",
      "z": 5,
      "group": "stereo",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "title_motion",
      "type": "fl.sectionTitle",
      "pos": [272, 209],
      "label": "DRIFT & SPREAD",
      "color": "@textSection",
      "cursor": "Arrow",
      "z": 5,
      "group": "motion",
      "props": {
        "align": "left",
        "valign": "top"
      }
    },
    {
      "id": "version_corner",
      "type": "fl.versionCorner",
      "pos": [506, 300],
      "color": "#8C8E92",
      "cursor": "Arrow",
      "z": 5,
      "group": "motion",
      "props": {
        "align": "right",
        "valign": "top"
      }
    },
    {
      "id": "voice_graph",
      "type": "uni.voiceGraph",
      "rect": [218, 42, 294, 156],
      "cursor": "Arrow",
      "z": 10,
      "group": "core"
    },
    {
      "id": "target_drop",
      "type": "fl.dropdown",
      "rect": [38, 7, 114, 22],
      "cursor": "Hand",
      "z": 20,
      "group": "topbar"
    },
    {
      "id": "stack_drop",
      "type": "fl.dropdown",
      "rect": [186, 7, 86, 22],
      "bind": { "param": "Unison Stack", "bipolar": false },
      "cursor": "Hand",
      "z": 20,
      "group": "topbar"
    },
    {
      "id": "mode_drop",
      "type": "fl.dropdown",
      "rect": [306, 7, 76, 22],
      "bind": { "param": "Unison Mode", "bipolar": false },
      "cursor": "Hand",
      "z": 20,
      "group": "topbar"
    },
    {
      "id": "zoom_pill",
      "type": "fl.pill",
      "rect": [390, 7, 44, 22],
      "label": "100%",
      "cursor": "Hand",
      "z": 20,
      "group": "topbar"
    },
    {
      "id": "enable_hit",
      "type": "fl.checkbox",
      "rect": [440, 7, 72, 22],
      "label": "Enable",
      "bind": { "param": "Enable Unison", "bipolar": false },
      "cursor": "Hand",
      "z": 20,
      "group": "topbar"
    },
    {
      "id": "voices_box",
      "type": "fl.ogunReadout",
      "rect": [16, 74, 54, 22],
      "label": "VOICES",
      "bind": { "param": "Unison Voices", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "core"
    },
    {
      "id": "range_box",
      "type": "fl.ogunReadout",
      "rect": [84, 74, 54, 22],
      "label": "RANGE",
      "bind": { "param": "Detune Range", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "core"
    },
    {
      "id": "mix_box",
      "type": "fl.ogunReadout",
      "rect": [152, 74, 54, 22],
      "label": "MIX",
      "bind": { "param": "Dry / Wet Mix", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "core"
    },
    {
      "id": "detune_knob",
      "type": "fl.knob",
      "center": [64, 150],
      "radius": 13.5,
      "label": "DETUNE",
      "arcColor": "@accent",
      "bind": { "param": "Unison Detune", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "core"
    },
    {
      "id": "blend_knob",
      "type": "fl.knob",
      "center": [152, 150],
      "radius": 13.5,
      "label": "UNI BLEND",
      "arcColor": "@accent",
      "bind": { "param": "Unison Blend", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "core"
    },
    {
      "id": "width_knob",
      "type": "fl.knob",
      "center": [50, 260],
      "radius": 13.2,
      "label": "WIDTH",
      "arcColor": "@accent",
      "bind": { "param": "Stereo Width", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "stereo"
    },
    {
      "id": "pan_fan_knob",
      "type": "fl.knob",
      "center": [133, 260],
      "radius": 13.2,
      "label": "PAN FAN",
      "arcColor": "@accent",
      "bind": { "param": "Stereo Pan Fan", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "stereo"
    },
    {
      "id": "phase_rand_knob",
      "type": "fl.knob",
      "center": [216, 260],
      "radius": 13.2,
      "label": "RAND",
      "arcColor": "@accent",
      "bind": { "param": "Phase Scatter", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "stereo"
    },
    {
      "id": "drift_knob",
      "type": "fl.knob",
      "center": [304, 260],
      "radius": 13.2,
      "label": "DRIFT",
      "arcColor": "@accent",
      "bind": { "param": "Analog Drift", "bipolar": false },
      "cursor": "SizeNS",
      "z": 20,
      "group": "motion"
    },
    {
      "id": "warp_spread_knob",
      "type": "fl.knob",
      "center": [387, 260],
      "radius": 13.2,
      "label": "WARP",
      "arcColor": "@accent",
      "bind": { "param": "Unison Warp", "bipolar": true },
      "cursor": "SizeNS",
      "z": 20,
      "group": "motion"
    },
    {
      "id": "wt_pos_spread_knob",
      "type": "fl.knob",
      "center": [470, 260],
      "radius": 13.2,
      "label": "WT POS",
      "arcColor": "@accent",
      "bind": { "param": "Unison WT Pos", "bipolar": true },
      "cursor": "SizeNS",
      "z": 20,
      "group": "motion"
    }
  ]
})FWT_FROZEN";

} // namespace fwt::plugins::legacy_unison
