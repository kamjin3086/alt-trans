#include "core/text_layout.h"

#include <algorithm>
#include <cmath>

namespace alttrans {

std::vector<OverlayBlock> layoutTranslations(const SelectionContext &selection,
                                              const std::vector<TextBlock> &blocks) {
    std::vector<OverlayBlock> result;
    result.reserve(blocks.size());

    for (const auto &block : blocks) {
        if (block.translation.empty()) {
            continue;
        }

        OverlayBlock overlay;
        overlay.id = block.id;
        overlay.bounds = block.bounds;
        overlay.text = block.translation;

        // Keep the original visual scale, while allowing a long translation to
        // wrap inside its source box.  The QML delegate performs the final
        // font metrics calculation; this value is the shared lower-bound hint.
        const double sourceScale = std::max(0.75, std::min(2.0, block.bounds.height / 24.0));
        overlay.fontSize = std::max(12.0, std::round(14.0 * sourceScale));

        if (selection.width > 0 && selection.height > 0) {
            const double right = std::clamp(overlay.bounds.x + overlay.bounds.width,
                                             0.0, static_cast<double>(selection.width));
            const double bottom = std::clamp(overlay.bounds.y + overlay.bounds.height,
                                              0.0, static_cast<double>(selection.height));
            overlay.bounds.x = std::clamp(overlay.bounds.x, 0.0, static_cast<double>(selection.width));
            overlay.bounds.y = std::clamp(overlay.bounds.y, 0.0, static_cast<double>(selection.height));
            overlay.bounds.width = std::max(0.0, right - overlay.bounds.x);
            overlay.bounds.height = std::max(0.0, bottom - overlay.bounds.y);
        }
        result.push_back(std::move(overlay));
    }
    return result;
}

} // namespace alttrans
