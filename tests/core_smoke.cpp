#include "core/text_layout.h"

#include <cassert>
#include <iostream>

int main() {
    alttrans::SelectionContext selection;
    selection.width = 800;
    selection.height = 600;

    alttrans::TextBlock block;
    block.id = "one";
    block.bounds = {20, 30, 200, 28};
    block.source = "Hello";
    block.translation = "你好";

    const auto overlays = alttrans::layoutTranslations(selection, {block});
    assert(overlays.size() == 1);
    assert(overlays.front().fontSize >= 12.0);
    assert(overlays.front().bounds.x == 20);

    block.id = "clamped";
    block.bounds = {790, 590, 80, 80};
    const auto clamped = alttrans::layoutTranslations(selection, {block});
    assert(clamped.front().bounds.x == 790);
    assert(clamped.front().bounds.width == 10);
    assert(clamped.front().bounds.height == 10);

    block.id = "outside";
    block.bounds = {900, 900, 20, 20};
    const auto outside = alttrans::layoutTranslations(selection, {block});
    assert(outside.front().bounds.x == 800);
    assert(outside.front().bounds.y == 600);
    assert(outside.front().bounds.width == 0);
    assert(outside.front().bounds.height == 0);
    std::cout << "core smoke ok\n";
}
