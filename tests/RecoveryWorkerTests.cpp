#include "core/BackgroundTransfer.h"
#include "core/DocumentCommands.h"
#include "core/RecoveryWrite.h"
#include <chrono>
#include <iostream>
#include <random>
#include <thread>

namespace {
using namespace core;
namespace fs = std::filesystem;

void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

class Temp {
public:
    Temp() {
        std::random_device random;
        for (int n = 0; n < 16; ++n) {
            path = fs::temp_directory_path() / ("graphite-recovery-worker-" + std::to_string(random()));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("Could not create recovery fixture directory.");
    }
    ~Temp() { std::error_code ignored; fs::remove_all(path, ignored); }
    fs::path path;
};

RecoveryWrite::Result Finish(RecoveryWrite& worker, bool publishes, std::string& error) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
        const auto result = worker.Poll(publishes, error);
        if (result != RecoveryWrite::Result::Pending) return result;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < until);
    throw std::runtime_error("Recovery worker did not finish.");
}

void TestRecovery() {
    Temp temp;
    auto doc = Document::Create("Background fixture", 131, 130, {12, 32, 57, 255});
    Check(bool(doc), "Create fixture");
    const auto path = temp.path / "checkpoint.gsp";
    std::string error;
    Check(doc->SaveCopy(path, error), "Seed previous checkpoint");
    Check(commands::SetCanvasCrop(*doc, {2, 3, 47, 61}), "Change document");
    {
        RecoveryWrite obsolete(path, doc->CaptureSaveSnapshot());
        Check(Finish(obsolete, false, error) == RecoveryWrite::Result::Discarded, "Discard checkpoint for closed or saved tab");
    }
    auto older = Document::Recover(path, error);
    Check(older && older->layers.CanvasBounds() == older->layers.SourceBounds(), "Discard leaves old checkpoint intact");
    {
        RecoveryWrite writer(path, doc->CaptureSaveSnapshot());
        Check(commands::SetCanvasCrop(*doc, {3, 4, 19, 21}), "Edit while recovery writes");
        Check(Finish(writer, true, error) == RecoveryWrite::Result::Published, "Publish older consistent checkpoint");
    }
    auto recovered = Document::Recover(path, error);
    Check(recovered && recovered->Dirty() && recovered->Path().empty() &&
        recovered->layers.CanvasBounds() == Rect{2, 3, 47, 61} &&
        recovered->layers.At(0)->image->Pixels()[0] == 12, "Recover captured source, not subsequent edit");
    fs::remove(path);
    {
        RecoveryWrite writer(path, doc->CaptureSaveSnapshot());
        writer.Cancel();
        Check(Finish(writer, true, error) == RecoveryWrite::Result::Discarded, "Cancelled recovery stays cancelled");
    }
    Check(!fs::exists(path) && fs::is_empty(temp.path), "Close leaves no zombie checkpoint or staging.");
}
}

int main() {
    try {
        TestRecovery();
        core::BackgroundTransfer cancelled;
        Check(cancelled.Checkpoint({35, false}) && cancelled.Cancel() &&
            !cancelled.Checkpoint({98, true}), "Cancel before publication blocks output.");
        core::BackgroundTransfer published;
        Check(published.Checkpoint({98, true}) && !published.Cancel(), "Publication wins atomically.");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
