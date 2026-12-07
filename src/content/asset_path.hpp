#pragma once

#include "core/result.hpp"

#include <string>

namespace h3d {

/// Sets the base directory for runtime assets (e.g. "/assets" on web or exe-relative on native).
void set_assets_root(std::string root);

/// Returns the configured assets root directory (without trailing slash).
const std::string& assets_root();

/// Resolves a relative asset path like "shaders/triangle.vert" against the active assets root.
std::string asset_path(const std::string& relative_path);

/// Reads an entire UTF-8/text file without throwing exceptions.
Result<std::string> read_text_file(const std::string& path);

} // namespace h3d
