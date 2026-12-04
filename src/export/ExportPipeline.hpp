#pragma once
#include "export/ExportSettings.hpp"
#include <functional>
#include <string>

void exportSelectedObjects(int width, int height, bool transparentBg, bool cropToVisible,
    ExportFormat format, int quality, std::string const& path,
    std::function<void(bool, std::string const&)> const& onDone);
