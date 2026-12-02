#include "render2d/Compositor.h"
#include "core/Image.h"
#include "core/StagedFile.h"
#include <algorithm>
#include <exception>
#include <utility>

namespace render2d {
using core::CheckTransfer;
using core::Image;
using core::StagedFile;
using core::PathText;
using core::LayerStack;
using core::TransferCallback;


bool WriteCompositeFile(CompositePreview preview, int ppi, const std::filesystem::path& path,
                        std::string& error, bool replace, const TransferCallback& callback) {
    try {
        CheckTransfer(callback, 35);
        Image image(preview.width, preview.height, std::move(preview.pixels));
        StagedFile staging(path);
        CheckTransfer(callback, 50);
        if (!image.SaveToFile(PathText(staging.Temporary()), ppi)) {
            error = "Could not export. Check the path and image extension.";
            return false;
        }
        CheckTransfer(callback, 98, true);
        staging.Publish(replace);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Compositor::Export(const LayerStack& stack, const std::filesystem::path& path, bool replace) {
    const auto bounds = stack.CanvasBounds();
    auto rendered = ReadPreview(stack, std::max(bounds.w, bounds.h));
    if (rendered.pixels.empty()) return false;
    std::string error;
    return WriteCompositeFile(std::move(rendered), stack.ResolutionPpi(), path, error, replace);
}

} // namespace render2d
