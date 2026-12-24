#pragma once

#include <string>
#include <string_view>
#include <unordered_map>

#include "LayoutModel.hpp"

namespace fwt::ui::layout {

template <typename T>
struct ParseResult {
    bool ok = false;
    T value{};
    std::string errorMsgEn;
    std::string errorMsgEs;
    int errorLine = 1;
    int errorColumn = 1;
};

struct WidgetLineSpan {
    int startLine = 1; // 1-based inclusive
    int endLine = 1;   // 1-based inclusive
    size_t startByte = 0;
    size_t endByte = 0;
};

struct SerializeOutput {
    std::string jsonText;
    std::unordered_map<std::string, WidgetLineSpan> widgetSpans;
};

ParseResult<ThemeSpec> parseThemeJson(std::string_view text);
ParseResult<LayoutDoc> parseLayoutJson(std::string_view text);

SerializeOutput serializeThemeJson(const ThemeSpec& theme);
SerializeOutput serializeLayoutJson(const LayoutDoc& doc);

} // namespace fwt::ui::layout
