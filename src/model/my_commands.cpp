/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#include "my_commands.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

namespace model {
namespace {

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

} // namespace

std::string MyCommands::default_path() {
    std::filesystem::path root;
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && xdg[0] != '\0') {
        root = xdg;
    }
    else if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
        root = std::filesystem::path(home) / ".config";
    }
    else {
        root = ".";
    }
    return (root / "cardpmzero" / "my_commands.txt").string();
}

MyCommands::MyCommands(std::string path) : path_(std::move(path)) {}

void MyCommands::load() {
    items_.clear();
    std::ifstream file(path_);
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (!line.empty() && line[0] != '#') {
            items_.push_back(line);
        }
    }
}

bool MyCommands::save(std::string* error) const {
    std::error_code ec;
    const std::filesystem::path path(path_);
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    // Write a temporary file, then rename, so a power cut never leaves half a list.
    const std::string temp = path_ + ".tmp";
    {
        std::ofstream file(temp, std::ios::trunc);
        if (!file) {
            if (error) *error = "cannot write " + temp;
            return false;
        }
        file << "# Card_PM_Zero - my commands, one per line, in display order\n";
        for (const auto& item : items_) {
            file << item << '\n';
        }
        if (!file) {
            if (error) *error = "write failed: " + temp;
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        if (error) *error = "cannot save " + path_ + ": " + ec.message();
        return false;
    }
    return true;
}

const std::vector<std::string>& MyCommands::items() const {
    return items_;
}

const std::string& MyCommands::path() const {
    return path_;
}

bool MyCommands::add(const std::string& command) {
    const std::string clean = trim(command);
    if (clean.empty()) {
        return false;
    }
    items_.push_back(clean);
    return true;
}

bool MyCommands::remove(std::size_t index) {
    if (index >= items_.size()) {
        return false;
    }
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool MyCommands::move(std::size_t index, int delta) {
    if (index >= items_.size()) {
        return false;
    }
    const long target = static_cast<long>(index) + delta;
    if (target < 0 || target >= static_cast<long>(items_.size())) {
        return false;
    }
    std::swap(items_[index], items_[static_cast<std::size_t>(target)]);
    return true;
}

} // namespace model
