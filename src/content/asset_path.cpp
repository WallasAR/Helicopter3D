#include "content/asset_path.hpp"

#include <fstream>
#include <sstream>
#include <utility>

namespace h3d {

namespace {
#ifdef __EMSCRIPTEN__
std::string& root_storage() {
    static std::string root = "/assets";
    return root;
}
#else
std::string& root_storage() {
    static std::string root = "assets";
    return root;
}
#endif
} // namespace

void set_assets_root(std::string root) {
    while (root.size() > 1 && (root.back() == '/' || root.back() == '\\')) {
        root.pop_back();
    }
    if (root.empty()) {
        root = ".";
    }
    root_storage() = std::move(root);
}

const std::string& assets_root() {
    return root_storage();
}

std::string asset_path(const std::string& relative_path) {
    std::string rel = relative_path;
    for (char& ch : rel) {
        if (ch == '\\') {
            ch = '/';
        }
    }
    while (!rel.empty() && rel.front() == '/') {
        rel.erase(rel.begin());
    }
    const std::string& root = root_storage();
    if (rel.empty()) {
        return root;
    }
    if (root == "/") {
        return "/" + rel;
    }
    return root + "/" + rel;
}

Result<std::string> read_text_file(const std::string& path) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        return Result<std::string>::err("Failed to open file: " + path);
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    if (file.bad()) {
        return Result<std::string>::err("Failed while reading file: " + path);
    }
    return Result<std::string>::ok(ss.str());
}

} // namespace h3d
