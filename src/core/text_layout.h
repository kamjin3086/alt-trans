#pragma once

#include "core/types.h"

#include <vector>

namespace alttrans {

// Computes a readable overlay without shrinking text below 12 logical pixels.
// The function is deliberately UI-toolkit independent so the same geometry is
// used by QML rendering and exported translated screenshots.
std::vector<OverlayBlock> layoutTranslations(const SelectionContext &selection,
                                              const std::vector<TextBlock> &blocks);

} // namespace alttrans
