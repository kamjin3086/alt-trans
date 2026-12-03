#pragma once

#include "core/types.h"

#include <functional>
#include <string>
#include <vector>

namespace alttrans {

class OcrProvider {
public:
    virtual ~OcrProvider() = default;
    virtual std::vector<TextBlock> recognize(const SelectionContext &selection) = 0;
};

class TranslationProvider {
public:
    using Callback = std::function<void(std::vector<TextBlock>, std::string error)>;
    virtual ~TranslationProvider() = default;
    virtual void translate(std::vector<TextBlock> blocks, const std::string &targetLanguage,
                           Callback callback) = 0;
    virtual void cancel() = 0;
};

class ActionHandler {
public:
    virtual ~ActionHandler() = default;
    virtual void run(const SelectionContext &selection, const std::string &action) = 0;
};

} // namespace alttrans
