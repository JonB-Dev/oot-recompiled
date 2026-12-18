#include "main/places.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <shlobj.h>

#include <cstdio>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace oot::places {

    namespace {

        // The folder under the user's own application data. A display name rather than a slug,
        // because a person opening their AppData folder is reading it, and the protected name is
        // not in it (CLAUDE.md, "A SHAPE is not a NAME").
        constexpr const wchar_t* DATA_FOLDER = L"OoT Recompiled";

        // The program's own files, kept apart from the user's so an update can replace all of one
        // and none of the other (the user, 2026-09-20: the DLLs "under like a bin folder" for
        // "the actual game files that are needed versus sitting next to the mods and saves").
        constexpr const wchar_t* BIN_FOLDER = L"bin";

        // Written into bin\ by the setup stub, holding the version it installed. Its PRESENCE is
        // what makes this an installed run rather than a portable one.
        constexpr const wchar_t* MARKER = L".installed";

        // The saves folder the person chose, one line in the data folder (places.h, SavesMove).
        constexpr const wchar_t* CHOICE_FILE = L"saves-folder.txt";

        // Longer than any path Windows will hand back, and short enough that a file of junk in
        // its place is never read whole.
        constexpr size_t CHOICE_MAX = 4096;

        Mode g_mode = Mode::Portable;
        std::filesystem::path g_program;
        std::filesystem::path g_data;
        std::filesystem::path g_unsaved;   // this run's folder while playing without saving
        std::filesystem::path g_chosen;    // the chosen saves folder; empty for the data folder's

        // UTF-8 for a sentence the interface shows: string() would use the code page and can
        // throw on a name that does not fit it.
        std::string text(const std::filesystem::path& path) {
            const std::u8string utf8 = path.u8string();
            return std::string(utf8.begin(), utf8.end());
        }
        std::string g_version;

        std::filesystem::path executable_directory() {
            wchar_t buffer[MAX_PATH * 4] = {};
            const DWORD length = GetModuleFileNameW(nullptr, buffer,
                                                    static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
            if (length == 0) {
                return std::filesystem::current_path();
            }
            return std::filesystem::path(std::wstring(buffer, length)).parent_path();
        }

        std::string read_line(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            if (!in) {
                return {};
            }
            std::string text;
            std::getline(in, text);
            while (!text.empty() && (text.back() == '\r' || text.back() == '\n')) {
                text.pop_back();
            }
            return text;
        }

        std::wstring lowered(std::wstring text) {
            for (wchar_t& c : text) {
                c = static_cast<wchar_t>(std::towlower(c));
            }
            return text;
        }

        // A picked path with its trailing separator taken off, so "D:\saves\" names saves.
        std::filesystem::path trimmed(const std::filesystem::path& path) {
            const std::filesystem::path normal = path.lexically_normal();
            return !normal.has_filename() && normal.has_relative_path() ? normal.parent_path() : normal;
        }

        bool named_saves(const std::filesystem::path& path) {
            return lowered(trimmed(path).filename().wstring()) == L"saves";
        }

        // The same folder, by what Windows says when both are there and by their spelling,
        // ignoring case, when one cannot be reached.
        bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b) {
            std::error_code ec;
            const bool same = std::filesystem::equivalent(a, b, ec);
            if (!ec) {
                return same;
            }
            return lowered(trimmed(a).wstring()) == lowered(trimmed(b).wstring());
        }

        // `path` is `folder` or anywhere under it, tried one parent at a time, so a link to it or
        // another spelling of it counts as well as the same text, and a sibling whose name only
        // begins the same (bin-old beside bin) does not.
        bool inside(const std::filesystem::path& path, const std::filesystem::path& folder) {
            if (folder.empty()) {
                return false;
            }
            for (std::filesystem::path at = trimmed(path);; at = at.parent_path()) {
                if (same_folder(at, folder)) {
                    return true;
                }
                if (!at.has_relative_path()) {
                    return false;
                }
            }
        }

        // The choice as its file holds it, or empty. Hostile input like every file a person can
        // edit: a line that is too long, not UTF-8, not absolute or not a folder named saves is
        // no choice at all, and the data folder's own saves\ is used.
        std::filesystem::path read_choice(const std::filesystem::path& data) {
            std::ifstream in(data / CHOICE_FILE, std::ios::binary);
            if (!in) {
                return {};
            }
            std::string line(CHOICE_MAX + 1, '\0');
            in.read(line.data(), static_cast<std::streamsize>(line.size()));
            line.resize(static_cast<size_t>(in.gcount()));
            if (const size_t end = line.find_first_of("\r\n"); end != std::string::npos) {
                line.resize(end);
            }
            else if (line.size() > CHOICE_MAX) {
                return {};
            }
            while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) {
                line.pop_back();
            }
            if (line.empty()) {
                return {};
            }
            try {
                const std::filesystem::path chosen(std::u8string(line.begin(), line.end()));
                if (chosen.is_absolute() && named_saves(chosen)) {
                    return trimmed(chosen);
                }
            }
            catch (const std::exception&) {
                // Not UTF-8: the conversion to the system's wide names refuses it.
            }
            std::fprintf(stderr, "[places] %s is not a saves folder; using the data folder's own\n",
                         text(data / CHOICE_FILE).c_str());
            return {};
        }

        // The choice written, or its file removed when the choice is the data folder's own saves\.
        // Written beside itself and moved into place, so a failed write never leaves half a path.
        bool write_choice(const std::filesystem::path& data, const std::filesystem::path& folder) {
            const std::filesystem::path file = data / CHOICE_FILE;
            std::error_code ec;
            if (folder.empty() || same_folder(folder, data / "saves")) {
                std::filesystem::remove(file, ec);
                return !ec;
            }
            const std::filesystem::path partial = data / L"saves-folder.partial";
            {
                std::ofstream out(partial, std::ios::binary | std::ios::trunc);
                const std::u8string utf8 = trimmed(folder).u8string();
                out.write(reinterpret_cast<const char*>(utf8.data()), static_cast<std::streamsize>(utf8.size()));
                out << "\n";
                if (!out) {
                    std::filesystem::remove(partial, ec);
                    return false;
                }
            }
            std::filesystem::rename(partial, file, ec);
            if (ec) {
                std::filesystem::remove(partial, ec);
                return false;
            }
            return true;
        }

        // Any file at all anywhere inside: a folder holding only empty folders holds no files.
        bool holds_files(const std::filesystem::path& folder) {
            std::error_code ec;
            if (!std::filesystem::is_directory(folder, ec)) {
                return false;
            }
            const std::filesystem::recursive_directory_iterator end;
            for (std::filesystem::recursive_directory_iterator it(folder, ec); !ec && it != end; it.increment(ec)) {
                std::error_code kind;
                if (!it->is_directory(kind)) {
                    return true;
                }
            }
            return false;
        }

        // Makes `folder` and any missing folder above it, naming each one made so a failure can
        // take back exactly those and nothing that was there before.
        bool make_folders(const std::filesystem::path& folder, std::vector<std::filesystem::path>& made,
                          std::error_code& ec) {
            std::vector<std::filesystem::path> missing;
            for (std::filesystem::path at = folder; !at.empty(); at = at.parent_path()) {
                std::error_code there;
                if (std::filesystem::exists(at, there) || at == at.parent_path()) {
                    break;
                }
                missing.push_back(at);
            }
            for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
                if (!std::filesystem::create_directory(*it, ec) && ec) {
                    return false;
                }
                made.push_back(*it);
            }
            return true;
        }

        // Removes what a change made, newest first. A folder goes only when empty, so a file
        // someone put there meanwhile keeps it.
        void undo(std::vector<std::filesystem::path>& made) {
            for (auto it = made.rbegin(); it != made.rend(); ++it) {
                std::error_code ec;
                std::filesystem::remove(*it, ec);
            }
            made.clear();
        }

        // Every file under `from` into `to`, the folders beneath kept. NEVER REPLACES A FILE: one
        // already in `to` is skipped, which is the owner's rule held by the copy itself rather
        // than by the check before it. The count copied, or -1 with `error` said; what was made
        // is in `made` either way for the caller to keep or take back.
        int copy_tree(const std::filesystem::path& from, const std::filesystem::path& to,
                      std::vector<std::filesystem::path>& made, std::string& error) {
            // Listed whole before the first copy, so a `to` inside `from` is never copied into itself.
            std::vector<std::filesystem::path> files;
            std::error_code ec;
            const std::filesystem::recursive_directory_iterator end;
            for (std::filesystem::recursive_directory_iterator it(from, ec); !ec && it != end; it.increment(ec)) {
                std::error_code kind;
                if (!it->is_directory(kind)) {
                    files.push_back(it->path());
                }
            }
            if (ec) {
                error = "the saves in " + text(from) + " could not be listed: " + ec.message();
                return -1;
            }
            int copied = 0;
            for (const std::filesystem::path& file : files) {
                const std::filesystem::path into = to / file.lexically_relative(from);
                if (!make_folders(into.parent_path(), made, ec)) {
                    error = text(into.parent_path()) + " could not be made: " + ec.message();
                    return -1;
                }
                std::error_code there;
                const bool was_there = std::filesystem::exists(into, there);
                // False with no error is a file already there, skipped: it is not ours to take back.
                const bool copied_now = std::filesystem::copy_file(file, into, std::filesystem::copy_options::skip_existing, ec);
                if (copied_now) {
                    made.push_back(into);
                    ++copied;
                }
                if (ec) {
                    // A copy that failed partway may have left part of a file, which is ours.
                    if (!was_there && std::filesystem::exists(into, there) &&
                        (made.empty() || made.back() != into)) {
                        made.push_back(into);
                    }
                    error = text(file) + " could not be copied: " + ec.message();
                    return -1;
                }
            }
            return copied;
        }

    } // namespace

    // %LOCALAPPDATA%, from the shell rather than from the environment. CLAUDE.md rules out reading
    // configuration from environment variables, and the shell answer is also the correct one on a
    // machine whose profile has been redirected.
    std::filesystem::path local_app_data() {
        PWSTR raw = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw) != S_OK) {
            CoTaskMemFree(raw);
            return {};
        }
        std::filesystem::path result(raw);
        CoTaskMemFree(raw);
        return result;
    }

    void init() {
        const std::filesystem::path here = executable_directory();

        std::error_code ec;
        if (std::filesystem::is_regular_file(here / MARKER, ec)) {
            g_mode = Mode::Installed;
            g_program = here;
            g_data = here.parent_path();
            g_version = read_line(here / MARKER);
            g_chosen = read_choice(g_data);
            return;
        }

        g_mode = Mode::Portable;
        g_program = here;
        g_data = here;
        g_version.clear();
        g_chosen = read_choice(g_data);
    }

    std::filesystem::path default_install_root() {
        const std::filesystem::path root = local_app_data();
        if (root.empty()) {
            return {};
        }
        return root / DATA_FOLDER;
    }

    bool adopt_installed() {
        return adopt_install_root(default_install_root());
    }

    bool adopt_install_root(const std::filesystem::path& data) {
        if (data.empty() || !data.is_absolute()) {
            return false;
        }
        g_mode = Mode::Installed;
        g_data = data;
        g_program = g_data / BIN_FOLDER;
        g_chosen = read_choice(g_data);

        std::error_code ec;
        std::filesystem::create_directories(g_program, ec);
        if (ec) {
            return false;
        }
        std::filesystem::create_directories(g_data / "saves", ec);
        std::filesystem::create_directories(g_data / "mods", ec);
        return true;
    }

    std::filesystem::path installed_program() {
        return g_data / BIN_FOLDER;
    }

    bool mark_installed(const std::string& version) {
        std::ofstream out(g_program / MARKER, std::ios::binary | std::ios::trunc);
        out << version << "\n";
        if (!out) {
            return false;
        }
        g_version = version;
        return true;
    }

    Mode mode() {
        return g_mode;
    }

    const char* mode_word() {
        return g_mode == Mode::Portable ? "portable" : "installed";
    }

    const std::filesystem::path& program() {
        return g_program;
    }

    const std::filesystem::path& data() {
        return g_data;
    }

    std::filesystem::path assets() {
        return g_program / "assets";
    }

    std::filesystem::path settings_file() {
        return g_data / "settings.txt";
    }

    std::filesystem::path controls_file() {
        return g_data / "controls.txt";
    }

    std::filesystem::path saves() {
        if (!g_unsaved.empty()) {
            return g_unsaved / "saves";
        }
        return g_chosen.empty() ? g_data / "saves" : g_chosen;
    }

    std::filesystem::path saves_root() {
        return saves().parent_path();
    }

    std::filesystem::path moments() {
        return saves() / "moments";
    }

    std::string reach_problem(const std::filesystem::path& folder) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        std::error_code kind_ec;
        if (!ec && std::filesystem::is_directory(folder, kind_ec)) {
            return {};
        }
        std::string where = text(folder);
        std::error_code link_ec;
        const std::filesystem::path target = std::filesystem::read_symlink(folder, link_ec);
        if (!link_ec && !target.empty()) {
            where += ", which points to " + text(target);
        }
        return where + ": " + (ec ? ec.message() : std::string("it is not a folder"));
    }

    std::string saves_problem() {
        return reach_problem(saves());
    }

    std::filesystem::path begin_unsaved_session() {
        if (!g_unsaved.empty()) {
            return g_unsaved;
        }
        std::error_code ec;
        const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
        if (ec) {
            return {};
        }
        const std::filesystem::path root = temp / ("oot-recompiled-unsaved-" + std::to_string(GetCurrentProcessId()));
        std::filesystem::create_directories(root / "saves", ec);
        if (ec) {
            return {};
        }
        g_unsaved = root;
        std::fprintf(stderr, "[places] playing without saving: saves go to %s and are removed at the end\n",
                     text(root).c_str());
        return root;
    }

    bool unsaved_session() {
        return !g_unsaved.empty();
    }

    void end_unsaved_session() {
        if (g_unsaved.empty()) {
            return;
        }
        std::error_code ec;
        std::filesystem::remove_all(g_unsaved, ec);
        g_unsaved.clear();
    }

    int saves_selftest() {
        int failures = 0;
        const auto expect = [&failures](bool ok, const char* what) {
            if (!ok) {
                std::fprintf(stderr, "SAVES_REACH_SELFTEST: %s\n", what);
                ++failures;
            }
        };
        std::error_code ec;
        const std::filesystem::path scratch = std::filesystem::temp_directory_path(ec) /
                                              ("oot-saves-selftest-" + std::to_string(GetCurrentProcessId()));
        std::filesystem::remove_all(scratch, ec);

        expect(reach_problem(scratch / "saves").empty(), "a folder that can be made is in reach");

        std::ofstream(scratch / "a-file") << "x";
        expect(!reach_problem(scratch / "a-file").empty(), "a file where the folder should be is not");

        // A drive letter nothing is mounted on, as a disconnected drive is.
        const DWORD drives = GetLogicalDrives();
        for (char letter = 'Z'; letter >= 'D'; --letter) {
            if ((drives & (1u << (letter - 'A'))) == 0) {
                const std::filesystem::path gone = std::string(1, letter) + ":\\oot-saves-selftest\\saves";
                expect(!reach_problem(gone).empty(), "a folder on a drive that is not there is not");
                break;
            }
        }

        const std::filesystem::path before = saves();
        const std::filesystem::path root = begin_unsaved_session();
        expect(!root.empty(), "a session folder is made");
        expect(saves() == root / "saves" && moments() == root / "saves" / "moments",
               "the saves and moments move into it");
        expect(saves_problem().empty(), "and are in reach there");
        end_unsaved_session();
        expect(saves() == before, "the saves come back when it ends");
        expect(!std::filesystem::exists(root, ec), "and its folder is removed");

        std::filesystem::remove_all(scratch, ec);
        if (failures == 0) {
            std::printf("SAVES_REACH_SELFTEST_OK\n");
        }
        return failures == 0 ? 0 : 1;
    }

    std::filesystem::path saves_target(const std::filesystem::path& picked) {
        const std::filesystem::path folder = trimmed(picked);
        return named_saves(folder) ? folder : folder / "saves";
    }

    SavesMove plan_saves_move(const std::filesystem::path& picked) {
        SavesMove move;
        move.from = saves();
        move.to = saves_target(picked);
        move.made_inside = !named_saves(picked);
        move.same = same_folder(move.from, move.to);
        move.from_problem = reach_problem(move.from);
        move.from_has_files = move.from_problem.empty() && holds_files(move.from);

        std::error_code ec;
        if (picked.empty() || !picked.is_absolute()) {
            move.to_problem = "it is not a full path to a folder";
        }
        // NEVER INSIDE A FOLDER THIS PROGRAM TAKES AWAY (found 2026-12-03, reviewing the merge): the
        // Program files row sits right above Saves in Your files, and a saves folder picked inside
        // it, or inside updates\, went with the program at the next Uninstall, whose own words say
        // the saves stay. The program's folder counts only where it is not also the data folder, as
        // in a portable copy, and an installed copy's bin\ counts from a test copy run beside it.
        else if ((!same_folder(g_program, g_data) && inside(move.to, g_program)) ||
                 (g_mode == Mode::Installed && inside(move.to, installed_program()))) {
            move.to_problem = text(move.to) + " is inside the program's own folder, which an update replaces and "
                              "Uninstall removes";
        }
        else if (inside(move.to, updates())) {
            move.to_problem = text(move.to) + " is inside the updates folder, which Uninstall removes";
        }
        else if (!std::filesystem::is_directory(picked, ec)) {
            move.to_problem = text(picked) + ": " + (ec ? ec.message() : std::string("it is not a folder"));
        }
        else if (std::filesystem::exists(move.to, ec) && !std::filesystem::is_directory(move.to, ec)) {
            move.to_problem = text(move.to) + " is a file, not a folder";
        }
        move.to_has_files = move.to_problem.empty() && holds_files(move.to);
        return move;
    }

    bool apply_saves_move(const std::filesystem::path& picked, std::string& said, std::string& note) {
        const SavesMove move = plan_saves_move(picked);
        if (!move.to_problem.empty()) {
            said = "Your saves folder was not changed";
            note = "That folder cannot be used: " + move.to_problem + ".";
            return false;
        }
        if (move.same) {
            said = "That is already your saves folder";
            note = text(move.to);
            return true;
        }

        std::vector<std::filesystem::path> made;
        std::error_code ec;
        std::string error;
        if (!make_folders(move.to, made, ec)) {
            error = text(move.to) + " could not be made: " + ec.message();
        }
        const int copied = error.empty() && move.copies() ? copy_tree(move.from, move.to, made, error) : 0;
        if (error.empty() && !write_choice(g_data, move.to)) {
            error = "the choice could not be written to " + text(g_data / CHOICE_FILE);
        }
        if (!error.empty()) {
            undo(made);
            said = "Your saves folder was not changed";
            note = "Your saves are still in " + text(move.from) + ", as they were. " + error +
                   (copied != 0 || move.copies() ? ", so the copies already made were removed." : ".");
            return false;
        }

        g_chosen = same_folder(move.to, g_data / "saves") ? std::filesystem::path() : trimmed(move.to);
        said = "Your saves are now in " + text(move.to);
        if (copied > 0) {
            note = "Copied " + std::to_string(copied) + (copied == 1 ? " file" : " files") +
                   " of your saves and moments. The originals in " + text(move.from) +
                   " were left as they were.";
        }
        else if (move.to_has_files) {
            note = "It already held files, so it is used as it is and nothing was copied into it. " +
                   text(move.from) + " was left as it was.";
        }
        else if (!move.from_problem.empty()) {
            note = "Nothing was copied, because " + text(move.from) + " cannot be reached. It is "
                   "left as it was, and nothing is copied into it when it is back.";
        }
        else {
            note = "There were no saves to copy yet.";
        }
        std::fprintf(stderr, "[places] saves folder: %s (%d copied)\n", text(move.to).c_str(), copied);
        return true;
    }

    int saves_folder_selftest() {
        int failures = 0;
        const auto expect = [&failures](bool ok, const char* what) {
            if (!ok) {
                std::fprintf(stderr, "SAVES_FOLDER_SELFTEST: %s\n", what);
                ++failures;
            }
        };
        const auto write = [](const std::filesystem::path& file, const std::string& body) {
            std::error_code ec;
            std::filesystem::create_directories(file.parent_path(), ec);
            std::ofstream(file, std::ios::binary | std::ios::trunc) << body;
        };
        const auto read = [](const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        };

        std::error_code ec;
        const std::filesystem::path scratch = std::filesystem::temp_directory_path(ec) /
                                              ("oot-saves-folder-selftest-" + std::to_string(GetCurrentProcessId()));
        std::filesystem::remove_all(scratch, ec);
        // The test's own data folder for the length of the test, put back at the end.
        const std::filesystem::path kept_data = g_data;
        const std::filesystem::path kept_chosen = g_chosen;
        const std::filesystem::path kept_unsaved = g_unsaved;
        const std::filesystem::path kept_program = g_program;
        const Mode kept_mode = g_mode;
        g_data = scratch / "data";
        g_chosen.clear();
        g_unsaved.clear();
        const std::filesystem::path home = g_data / "saves";
        write(home / "game.bin", "A");
        write(home / "moments" / "slot-1.bin", "M");

        expect(saves_target(scratch / "x" / "saves") == scratch / "x" / "saves", "a folder named saves is used as it is");
        expect(saves_target(scratch / "x" / "Saves") == scratch / "x" / "Saves", "whatever its case");
        expect(saves_target(scratch / "x" / "game") == scratch / "x" / "game" / "saves", "any other gets saves inside it");
        expect(saves_target(std::filesystem::path(scratch.wstring() + L"\\x\\saves\\")) == scratch / "x" / "saves",
               "a trailing separator still names saves");

        // An empty folder: the saves and moments copied in, the originals left as they were.
        std::filesystem::create_directories(scratch / "new", ec);
        const SavesMove first = plan_saves_move(scratch / "new");
        expect(first.copies() && first.made_inside && first.to == scratch / "new" / "saves", "an empty folder is planned as a copy");
        std::string said;
        std::string note;
        expect(apply_saves_move(scratch / "new", said, note), "the copy is made");
        expect(read(scratch / "new" / "saves" / "game.bin") == "A" &&
               read(scratch / "new" / "saves" / "moments" / "slot-1.bin") == "M", "the saves and moments are in the new folder");
        expect(read(home / "game.bin") == "A" && read(home / "moments" / "slot-1.bin") == "M", "the originals are left as they were");
        expect(saves() == scratch / "new" / "saves" && moments() == scratch / "new" / "saves" / "moments", "the game saves there now");
        expect(saves_root() == scratch / "new", "and the runtime is given its parent");
        expect(read_choice(g_data) == scratch / "new" / "saves", "the choice is remembered");

        // A folder already holding a save: used as it is, nothing written over.
        write(scratch / "other" / "saves" / "game.bin", "B");
        expect(!plan_saves_move(scratch / "other" / "saves").copies(), "a folder with saves is not copied into");
        expect(apply_saves_move(scratch / "other" / "saves", said, note), "a folder with saves is used");
        expect(read(scratch / "other" / "saves" / "game.bin") == "B", "its save is not written over");
        expect(!std::filesystem::exists(scratch / "other" / "saves" / "moments", ec), "nothing is copied into it");

        // Back to the data folder's own: its saves as they are, nothing copied back, no file left.
        write(scratch / "other" / "saves" / "game.bin", "C");
        expect(apply_saves_move(home, said, note), "the data folder's own saves can be chosen again");
        expect(read(home / "game.bin") == "A", "nothing is copied back into a folder that was left");
        expect(saves() == home && !std::filesystem::exists(g_data / CHOICE_FILE, ec), "and choosing it removes the choice");

        // The same folder again: nothing changes.
        const SavesMove again = plan_saves_move(home);
        expect(again.same && !again.copies(), "the folder in use is the same folder");

        // A file where the folder would be.
        write(scratch / "blocked" / "saves", "not a folder");
        expect(!plan_saves_move(scratch / "blocked").to_problem.empty(), "a file named saves cannot be used");
        expect(!apply_saves_move(scratch / "blocked", said, note) && saves() == home, "and nothing changes");

        // Never inside a folder the program takes away: an installed copy's bin\ and updates\, by any
        // spelling, while a folder beside them whose name only begins the same is fine.
        g_mode = Mode::Installed;
        g_program = g_data / "bin";
        std::filesystem::create_directories(g_program / "assets", ec);
        std::filesystem::create_directories(g_data / "updates", ec);
        std::filesystem::create_directories(g_data / "bin-old", ec);
        expect(!plan_saves_move(g_program).to_problem.empty(), "the program's own folder cannot be used");
        expect(!plan_saves_move(g_program / "assets").to_problem.empty(), "nor a folder inside it");
        expect(!plan_saves_move(g_data / "BIN").to_problem.empty(), "whatever its case");
        expect(!plan_saves_move(g_data / "updates").to_problem.empty(), "nor the updates folder");
        expect(!apply_saves_move(g_program, said, note) && saves() == home &&
                   !std::filesystem::exists(g_program / "saves", ec),
               "and nothing changes or is made there");
        expect(plan_saves_move(g_data / "bin-old").to_problem.empty(), "a folder beside it whose name begins the same can");
        g_program = g_data / "bin-test";
        std::filesystem::create_directories(g_program, ec);
        expect(!plan_saves_move(g_data / "bin").to_problem.empty(), "a test copy beside the program refuses its folder too");
        expect(!plan_saves_move(g_program).to_problem.empty(), "and its own");
        // A portable copy's program folder is its data folder, where the saves belong.
        g_mode = Mode::Portable;
        g_program = g_data;
        expect(plan_saves_move(g_data).to_problem.empty(), "a portable copy's own folder can be chosen");

        // The copy never replaces a file, whatever called it.
        write(scratch / "pair" / "from" / "game.bin", "new");
        write(scratch / "pair" / "to" / "game.bin", "old");
        std::vector<std::filesystem::path> made;
        std::string error;
        expect(copy_tree(scratch / "pair" / "from", scratch / "pair" / "to", made, error) == 0 && made.empty() &&
               read(scratch / "pair" / "to" / "game.bin") == "old", "the copy never replaces a file");

        // All or nothing: a file Windows will not let us read stops the copy, and what was copied
        // before it is taken back.
        write(home / "a-first.bin", "1");
        const std::filesystem::path locked_file = home / "z-locked.bin";
        write(locked_file, "2");
        const HANDLE lock = CreateFileW(locked_file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        std::filesystem::create_directories(scratch / "fails", ec);
        expect(lock != INVALID_HANDLE_VALUE, "a file can be held for the failure");
        expect(!apply_saves_move(scratch / "fails", said, note), "a copy that fails does not change the folder");
        if (lock != INVALID_HANDLE_VALUE) {
            CloseHandle(lock);
        }
        expect(!holds_files(scratch / "fails") && !std::filesystem::exists(scratch / "fails" / "saves", ec),
               "and the copies made before it are taken back");
        expect(saves() == home && read(home / "game.bin") == "A", "and the saves are where they were");

        // A saves folder on a drive that is not there: nothing can be copied, the choice still made.
        const DWORD drives = GetLogicalDrives();
        for (char letter = 'Z'; letter >= 'D'; --letter) {
            if ((drives & (1u << (letter - 'A'))) == 0) {
                g_chosen = std::string(1, letter) + ":\\oot-saves-folder-selftest\\saves";
                std::filesystem::create_directories(scratch / "fresh", ec);
                const SavesMove away = plan_saves_move(scratch / "fresh");
                expect(!away.from_problem.empty() && !away.copies(), "an out of reach folder is not copied from");
                expect(apply_saves_move(scratch / "fresh", said, note) && saves() == scratch / "fresh" / "saves" &&
                       !holds_files(scratch / "fresh"), "the new folder is used, empty");
                break;
            }
        }

        // The choice file as hostile input.
        const auto choice_reads = [&](const std::string& body) {
            write(g_data / CHOICE_FILE, body);
            return read_choice(g_data);
        };
        expect(choice_reads("relative\\saves\n").empty(), "a relative path is no choice");
        expect(choice_reads("C:\\somewhere\\else\n").empty(), "a folder not named saves is no choice");
        expect(choice_reads(std::string(CHOICE_MAX + 10, 'x')).empty(), "a line too long is no choice");
        expect(choice_reads("C:\\\xff\xfe\\saves\n").empty(), "a line that is not UTF-8 is no choice");
        expect(choice_reads("\r\n").empty(), "a blank line is no choice");
        expect(choice_reads("C:\\Games\\saves  \r\n") == std::filesystem::path("C:\\Games\\saves"), "a good line is read");

        g_data = kept_data;
        g_chosen = kept_chosen;
        g_unsaved = kept_unsaved;
        g_program = kept_program;
        g_mode = kept_mode;
        std::filesystem::remove_all(scratch, ec);
        if (failures == 0) {
            std::printf("SAVES_FOLDER_SELFTEST_OK\n");
        }
        return failures == 0 ? 0 : 1;
    }

    std::filesystem::path mods() {
        return g_data / "mods";
    }

    // Where a person puts a texture pack (2026-09-30). Their own material, like the saves and
    // unlike anything in bin\: an update never touches it. The program only ever READS from here
    // and only ever the pack the person selected.
    std::filesystem::path texture_packs() {
        return g_data / "texture-packs";
    }

    std::filesystem::path updates() {
        return g_data / "updates";
    }

    std::filesystem::path roms() {
        return g_data / "rom";
    }

    std::filesystem::path captures() {
        // THE ONE PLACE THIS PROGRAM WRITES THAT IS NEITHER ITS OWN FOLDER NOR THE USER'S DATA
        // FOLDER, and it is deliberate rather than an oversight. A recording is the person's own
        // material: they asked for it, they will open it in whatever they use to look at pictures,
        // and they will delete it when they are done. Burying it under the application's data
        // folder would make all three harder for no gain.
        //
        // It is also the one place that must NEVER be inside the repository, whatever shape the
        // program is running in. A frame of this game is a picture of its assets and is Restricted
        // in exactly the way the ROM is (see .gitignore's captures section and
        // .scaffold/security/pre-app.md); the portable build runs from the build tree, so a
        // captures folder resolved relative to the executable would put hundreds of them one
        // `git add -f` away from being committed. The user's own Pictures folder cannot be.
        //
        // The shell's own answer is asked for rather than a path built from a profile directory,
        // for the same reason local_app_data does it: this is correct on a machine whose Pictures
        // folder has been redirected to another drive or to a network share, and reading an
        // environment variable is forbidden here anyway.
        PWSTR raw = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &raw) != S_OK) {
            CoTaskMemFree(raw);
            // No Pictures folder is not a reason to lose a recording, and it is not a reason to
            // write into the program's folder either. The data folder is the honest fallback:
            // the user has already been shown where it is on the files surface.
            return g_data / "captures";
        }
        std::filesystem::path result(raw);
        CoTaskMemFree(raw);
        return result / "OoT-Recomp";
    }

    std::filesystem::path videos() {
        // THE VIDEO RECORDER'S FILES (2026-10-09), for the reasons captures gives, in the folder a
        // video belongs in: the person's own Videos folder, as the shell answers it.
        PWSTR raw = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &raw) != S_OK) {
            CoTaskMemFree(raw);
            return captures();
        }
        std::filesystem::path result(raw);
        CoTaskMemFree(raw);
        return result / "OoT-Recomp";
    }

    std::string installed_version() {
        return g_version;
    }

} // namespace oot::places
