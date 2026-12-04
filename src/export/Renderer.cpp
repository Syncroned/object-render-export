#include "export/Renderer.hpp"

#include "export/Shading.hpp"
#include "image/ImageExport.hpp"
#include "image/PixelOps.hpp"
#include "utils/MediaScan.hpp"
#include "utils/NodeTree.hpp"
#include "utils/Paths.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <filesystem>
#include <thread>
#include <utility>
#include <vector>

using namespace geode::prelude;
using namespace cocos2d;

namespace {

bool encodePendingSave(PendingSave& job) {
    geode::Ref<CCImage> image = job.image;
    if (!image || !image->getData()) return false;

    if (job.cropToVisible) {
        CCImage* boundsSrc = job.transparentBg
            ? image.data()
            : (job.coverage ? job.coverage.data() : image.data());
        int x = 0, y = 0, w = 0, h = 0;
        if (boundsSrc && findVisibleBounds(boundsSrc, x, y, w, h) && w > 0 && h > 0) {
            if (auto sub = geode::Ref<CCImage>::adopt(cropImage(image, x, y, w, h))) {
                image = sub;
            }
        }
    }

    bool saved;
    if (job.alphaMaskOutput) {
        pixelops::alphaToGrayscale(image->getData(), image->getWidth() * image->getHeight());
        saved = image->saveToFile(job.path.c_str(), false);
    } else {
        if (job.transparentBg) {
            pixelops::unpremultiply(image->getData(), image->getWidth() * image->getHeight());
        }
        saved = saveImage(image, job.format, job.quality, job.transparentBg, job.path);
    }

    if (saved) media::triggerMediaScan(job.path);
    return saved;
}

}

bool renderAndSave(CCSprite* sprite, ExportRequest const& request, AdditiveParts const& additive,
    CCRect const& worldBounds, CCArray* selected, LevelEditorLayer* lel, std::string const& path,
    std::function<void(bool, std::string const&)> const& onSaved) {
    if (!sprite) return false;

    CCSize contentSize = sprite->getContentSize();
    sprite->setPosition(contentSize / 2);

    float csf = CCDirector::get()->getContentScaleFactor();
    CCSize rtPoints = {static_cast<float>(request.width) / csf, static_cast<float>(request.height) / csf};

    auto rt = geode::Ref<CCRenderTexture>(CCRenderTexture::create(
        rtPoints.width, rtPoints.height, kCCTexture2DPixelFormat_RGBA8888));
    if (!rt) return false;

    float scale = 1.f;
    if (contentSize.width > 0.f && contentSize.height > 0.f) {
        scale = std::min(rtPoints.width / contentSize.width, rtPoints.height / contentSize.height);
    }

    rt->beginWithClear(0, 0, 0, request.transparentBg ? 0 : 1);
    sprite->setScale(scale);
    sprite->setPosition(rtPoints / 2);
    sprite->visit();
    rt->end();

    auto img = geode::Ref<CCImage>::adopt(rt->newCCImage(true));

    auto renderTransparent = [&]() -> geode::Ref<CCImage> {
        auto pass = geode::Ref<CCRenderTexture>(CCRenderTexture::create(
            rtPoints.width, rtPoints.height, kCCTexture2DPixelFormat_RGBA8888));
        if (!pass) return {};
        pass->beginWithClear(0, 0, 0, 0);
        sprite->setScale(scale);
        sprite->setPosition(rtPoints / 2);
        sprite->visit();
        pass->end();
        return geode::Ref<CCImage>::adopt(pass->newCCImage(true));
    };

    auto fixupAdditiveAlpha = [&](geode::Ref<CCImage>& target) {
        if (!target) return;

        std::vector<CCSprite*> allSprites;
        nodetree::collectSprites(sprite, {}, allSprites);

        const ccBlendFunc noOp = {GL_ZERO, GL_ONE};
        std::vector<std::pair<CCSprite*, ccBlendFunc>> masked;
        for (auto* s : allSprites) {
            if (additive.sprites.count(s)) {
                masked.push_back({s, s->getBlendFunc()});
                s->setBlendFunc(noOp);
            }
        }

        for (auto* ps : additive.particles) ps->setVisible(false);
        for (auto* g : additive.gradients) g->setVisible(false);

        auto covImg = renderTransparent();

        for (auto& [s, func] : masked) s->setBlendFunc(func);
        for (auto* ps : additive.particles) ps->setVisible(true);
        for (auto* g : additive.gradients) g->setVisible(true);

        if (covImg && covImg->getWidth() == target->getWidth() && covImg->getHeight() == target->getHeight()) {
            pixelops::reconstructAlpha(target->getData(), covImg->getData(),
                target->getWidth() * target->getHeight());
        }
    };

    if (img && request.transparentBg) {
        fixupAdditiveAlpha(img);
    }

    if (img && request.includeShaders && lel->m_shaderLayer) {
        applyShadersGPU(img, lel->m_shaderLayer, selected, worldBounds);
    }

    if (!img || !img->getData() || !paths::ensureParentDir(path)) return false;

    std::vector<PendingSave> jobs;

    PendingSave mainJob;
    mainJob.image = img;
    mainJob.path = path;
    mainJob.format = request.format;
    mainJob.quality = request.quality;
    mainJob.transparentBg = request.transparentBg;
    mainJob.cropToVisible = request.cropToVisible;
    if (request.cropToVisible && !request.transparentBg) {
        if (auto cov = renderTransparent()) {
            fixupAdditiveAlpha(cov);
            mainJob.coverage = cov;
        }
    }
    jobs.push_back(mainJob);

    if (Mod::get()->getSettingValue<bool>("export-alpha-mask")) {
        geode::Ref<CCImage> maskImg = img;
        if (!request.transparentBg) {
            maskImg = renderTransparent();
            if (maskImg) fixupAdditiveAlpha(maskImg);
        }

        if (maskImg && maskImg->getData()) {
            std::filesystem::path srcPath = path;
            PendingSave maskJob;
            maskJob.image = maskImg;
            maskJob.coverage = maskImg;
            maskJob.path = (srcPath.parent_path() / (srcPath.stem().string() + "_alpha.png")).string();
            maskJob.cropToVisible = request.cropToVisible;
            maskJob.alphaMaskOutput = true;
            jobs.push_back(maskJob);
        }
    }

    std::thread([jobs = std::move(jobs), onSaved]() mutable {
        bool ok = false;
        std::string savedPath;
        try {
            for (size_t i = 0; i < jobs.size(); ++i) {
                bool jobOk = encodePendingSave(jobs[i]);
                if (i == 0) {
                    ok = jobOk;
                    savedPath = jobs[i].path;
                }
            }
        } catch (std::exception const& e) {
            geode::log::error("Failed to write export file: {}", e.what());
        } catch (...) {
            geode::log::error("Failed to write export file: unknown exception");
        }
        geode::Loader::get()->queueInMainThread([onSaved, ok, savedPath]() mutable {
            onSaved(ok, savedPath);
        });
    }).detach();

    return true;
}
