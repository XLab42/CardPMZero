/*
 * SPDX-FileCopyrightText: 2026 XLab42
 *
 * SPDX-License-Identifier: MIT
 */

// Unit test for src/model/my_commands.cpp (the saved "My commands" list), run by CI
// (see tests/CMakeLists.txt). Works in a scratch folder under the system temp directory.
#include "my_commands.h"

#include "check.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace model;

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "cardpmzero-test-my-commands";
    fs::remove_all(dir);
    // A folder that doesn't exist yet: save() must create it.
    const std::string path = (dir / "config" / "my_commands.txt").string();

    {
        // No file yet: an empty list, no error.
        MyCommands commands(path);
        commands.load();
        CHECK(commands.items().empty());
        CHECK(commands.path() == path);
    }
    {
        MyCommands commands(path);
        CHECK(commands.add("  hw version  "));  // trimmed
        CHECK(commands.add("hf mf autopwn"));
        CHECK(commands.add("lf search"));
        CHECK(!commands.add("   "));            // blank: refused
        CHECK(commands.items().size() == 3);
        CHECK(commands.items()[0] == "hw version");

        // move(): one step, never past either end.
        CHECK(commands.move(2, -1));
        CHECK(commands.items()[1] == "lf search" && commands.items()[2] == "hf mf autopwn");
        CHECK(!commands.move(0, -1));
        CHECK(!commands.move(2, 1));
        CHECK(!commands.move(9, 1));
        CHECK(commands.items().size() == 3);

        CHECK(commands.remove(0));
        CHECK(!commands.remove(9));

        std::string error;
        CHECK(commands.save(&error));
        CHECK(error.empty());
        CHECK(fs::exists(path));
        CHECK(!fs::exists(path + ".tmp"));  // written to a temp file, then renamed
    }
    {
        // Round trip, in order; the header comment is not read back as a command.
        MyCommands commands(path);
        commands.load();
        CHECK(commands.items().size() == 2);
        CHECK(commands.items()[0] == "lf search");
        CHECK(commands.items()[1] == "hf mf autopwn");
    }
    {
        // A hand-edited file: comments, blank lines, CRLF and stray spaces are tolerated.
        {
            std::ofstream file(path, std::ios::trunc);
            file << "# mine\r\n\r\n  hf search \r\n#hw ping\nhw status\n";
        }
        MyCommands commands(path);
        commands.load();
        CHECK(commands.items().size() == 2);
        CHECK(commands.items()[0] == "hf search");
        CHECK(commands.items()[1] == "hw status");
    }

    fs::remove_all(dir);
    return test::report("my_commands");
}
