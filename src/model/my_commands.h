/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace model {

// The operator's own Proxmark3 commands, in their chosen order.
// Stored one command per line in ~/.config/cardpmzero/my_commands.txt
// (or $XDG_CONFIG_HOME/cardpmzero/my_commands.txt).
class MyCommands {
public:
    static std::string default_path();

    explicit MyCommands(std::string path = default_path());

    void load();
    bool save(std::string* error = nullptr) const;

    const std::vector<std::string>& items() const;
    const std::string& path() const;

    bool add(const std::string& command);    // false if empty
    bool remove(std::size_t index);
    bool move(std::size_t index, int delta); // false at the ends

private:
    std::string path_;
    std::vector<std::string> items_;
};

} // namespace model
