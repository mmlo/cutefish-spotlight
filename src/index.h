// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#ifndef CUTEFISH_SPOTLIGHT_INDEX_H_
#define CUTEFISH_SPOTLIGHT_INDEX_H_

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cutefish::spotlight {

inline constexpr int kResultLimit = 8;
inline constexpr int kEmptyApplications = 5;
inline constexpr int kFileLimit = 20000;
inline constexpr int kFileDepth = 4;

enum class SpotlightKind {
    Application,
    BundleApp,
    Settings,
    File,
    Calculator,
    Converter,
    Web,
};

enum class SpotlightAction {
    LaunchDesktop,
    OpenBundle,
    OpenSettings,
    OpenPath,
    OpenUrl,
    CopyText,
};

struct SpotlightEntry {
    std::string title;
    std::string keywords;
    std::string icon;
    SpotlightKind kind = SpotlightKind::Application;
    SpotlightAction action = SpotlightAction::LaunchDesktop;
    // Desktop id, settings module, path, URL, or the text a calculator copies.
    std::string target;
    bool directory = false;
    // Second line: a comment, a path, the expression, or the text sent to a site.
    std::string detail;
};

struct SpotlightResult {
    SpotlightEntry entry;
    int score = 0;
};

struct SpotlightFile {
    std::string title;
    // Folded once while indexing, so a query does not walk the text again.
    std::string titleFolded;
    std::string path;
    bool directory = false;
};

// Answer, then a description such as "2+2 = 4". Empty when it is not an expression.
std::optional<std::pair<std::string, std::string>> evaluateArithmetic(std::string_view raw);
std::optional<std::pair<std::string, std::string>> evaluateUnitConversion(std::string_view raw);

// At most kResultLimit rows. An empty query is the first applications, scored 500.
std::vector<SpotlightResult> spotlightQuery(const std::vector<SpotlightEntry> &catalog,
                                            const std::vector<SpotlightFile> &files, std::string_view query);

// Names starting with '.' are skipped, and so are node_modules, target and __pycache__.
// Symlinks are not followed. `depth` counts components below `root`.
std::vector<SpotlightFile> walkHome(const std::filesystem::path &root, int depth = kFileDepth,
                                    size_t cap = kFileLimit);

// Immediate children named *.app. Missing directories yield nothing.
std::vector<std::string> discoverBundles(const std::vector<std::filesystem::path> &directories);

} // namespace cutefish::spotlight

#endif // CUTEFISH_SPOTLIGHT_INDEX_H_
