#include "export/ExportPipeline.hpp"

#include "export/ObjectCollection.hpp"
#include "export/Renderer.hpp"
#include "export/SceneBuilder.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;
using namespace cocos2d;

void exportSelectedObjects(int width, int height, bool transparentBg, bool cropToVisible,
    ExportFormat format, int quality, std::string const& path,
    std::function<void(bool, std::string const&)> const& onDone) {
    try {
        auto* lel = LevelEditorLayer::get();
        if (!lel) {
            onDone(false, path);
            return;
        }

        auto* ui = lel->m_editorUI;
        CCArray* selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            onDone(false, path);
            return;
        }

        auto const& ids22 = get22ObjectIDs();
        auto [originalData, exportWorldBounds] = collectObjectData(selected, lel, ids22);

        auto settings = loadExportSettings();

        std::vector<BorrowedNode> borrowedNodes;
        AdditiveParts additive;
        BorrowGuard borrowGuard{borrowedNodes};
        CCSprite* sprite = buildExportSprite(originalData, lel, borrowedNodes, additive, settings.includeGradients);

        ExportRequest request;
        request.width = width;
        request.height = height;
        request.transparentBg = transparentBg;
        request.cropToVisible = cropToVisible;
        request.includeGradients = settings.includeGradients;
        request.includeShaders = settings.includeShaders;
        request.format = format;
        request.quality = quality;

        if (!renderAndSave(sprite, request, additive, exportWorldBounds, selected, lel, path, onDone)) {
            onDone(false, path);
        }
    } catch (std::exception const& e) {
        geode::log::error("Export failed: {}", e.what());
        onDone(false, path);
    } catch (...) {
        geode::log::error("Export failed: unknown exception");
        onDone(false, path);
    }
}
