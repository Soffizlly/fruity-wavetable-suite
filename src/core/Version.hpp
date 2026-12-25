#pragma once

namespace fwt::core {

// Strict versioning rule:
// Increment ONLY the third number on each update (0.1.3 -> 0.1.4 -> ... -> 0.1.10 -> 0.1.14)
// until explicitly authorized to advance to 0.2.0.
inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
inline constexpr int kVersionPatch = 20;

inline constexpr const char* kVersionNumber  = "0.1.21";
inline constexpr const char* kVersionDisplay = "v0.1.21 beta";
inline constexpr const char* kReleaseTag     = "v0.1.21-beta";

} // namespace fwt::core
