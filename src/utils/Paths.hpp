#pragma once

#include <asp/fs/Path.hpp>
#include <string>
#include <string_view>

namespace paths {

bool ensureParentDir(asp::fs::PathView p);

asp::fs::Path platformDefaultExportDir();

asp::fs::Path resolveExportDir();

std::string makeExportFileName(std::string_view extension);

#ifdef _WIN32
std::string showFolderPickerDialog();

asp::fs::Path picturesFolder();
#endif

}
