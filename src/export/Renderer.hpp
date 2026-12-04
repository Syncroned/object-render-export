#pragma once


#include "export/ExportSettings.hpp"
#include "export/SceneBuilder.hpp"

#include <Geode/Geode.hpp>
#include <cocos2d.h>

#include <functional>
#include <string>

struct ExportRequest {
    int width = 0;
    int height = 0;
    bool transparentBg = false;
    bool cropToVisible = false;
    bool includeGradients = false;
    bool includeShaders = false;
    ExportFormat format = ExportFormat::PNG;
    int quality = 90;
};

struct PendingSave {
    geode::Ref<cocos2d::CCImage> image;
    geode::Ref<cocos2d::CCImage> coverage;
    std::string path;
    ExportFormat format = ExportFormat::PNG;
    int quality = 90;
    bool transparentBg = false;
    bool cropToVisible = false;
    bool alphaMaskOutput = false;
};

bool renderAndSave(cocos2d::CCSprite* sprite, ExportRequest const& request, AdditiveParts const& additive,
    cocos2d::CCRect const& worldBounds, cocos2d::CCArray* selected, LevelEditorLayer* lel,
    std::string const& path, std::function<void(bool, std::string const&)> const& onSaved);
