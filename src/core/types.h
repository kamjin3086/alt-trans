#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace alttrans {

struct Rect {
    double x{0};
    double y{0};
    double width{0};
    double height{0};
};

struct TextBlock {
    std::string id;
    Rect bounds;
    std::string source;
    std::string translation;
    double confidence{0};
    int order{0};
};

struct SelectionContext {
    int width{0};
    int height{0};
    Rect screenBounds;
    std::string sourcePath;
    std::string targetLanguage{"zh-Hans"};
};

struct OverlayBlock {
    std::string id;
    Rect bounds;
    std::string text;
    double fontSize{14};
};

} // namespace alttrans
