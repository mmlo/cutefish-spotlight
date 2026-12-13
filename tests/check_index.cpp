// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include "index.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using cutefish::spotlight::SpotlightAction;
using cutefish::spotlight::SpotlightEntry;
using cutefish::spotlight::SpotlightKind;
using cutefish::spotlight::discoverBundles;
using cutefish::spotlight::evaluateArithmetic;
using cutefish::spotlight::evaluateUnitConversion;
using cutefish::spotlight::spotlightQuery;
using cutefish::spotlight::walkHome;

namespace {

int g_failures = 0;

void expect(bool condition, const char *text, int line)
{
    if (condition)
        return;
    std::cerr << "FAIL " << line << ": " << text << "\n";
    ++g_failures;
}

std::string answer(const std::optional<std::pair<std::string, std::string>> &value)
{
    return value ? value->first : std::string();
}

SpotlightEntry app(std::string title)
{
    SpotlightEntry entry;
    entry.title = std::move(title);
    entry.kind = SpotlightKind::Application;
    entry.action = SpotlightAction::LaunchDesktop;
    return entry;
}

} // namespace

#define EXPECT(condition) expect(static_cast<bool>(condition), #condition, __LINE__)

int main()
{
    EXPECT(answer(evaluateArithmetic("2+2")) == "4");
    EXPECT(answer(evaluateArithmetic("2*3+1")) == "7");
    EXPECT(answer(evaluateArithmetic("2^3")) == "8");
    EXPECT(answer(evaluateArithmetic("(2+3)*4")) == "20");
    EXPECT(answer(evaluateArithmetic("10/2")) == "5");
    EXPECT(answer(evaluateArithmetic("2,5*2")) == "5");
    EXPECT(answer(evaluateArithmetic("6×7")) == "42");
    EXPECT(answer(evaluateArithmetic("8÷2")) == "4");
    EXPECT(!evaluateArithmetic("hello"));
    EXPECT(!evaluateArithmetic("2+"));
    EXPECT(!evaluateArithmetic("1/0"));

    EXPECT(answer(evaluateUnitConversion("10 km to mi")) == "6.2137 mi");
    EXPECT(answer(evaluateUnitConversion("10km to mi")) == "6.2137 mi");
    EXPECT(answer(evaluateUnitConversion("10 quilômetros em milhas")) == "6.2137 mi");
    EXPECT(answer(evaluateUnitConversion("5 kg to lb")) == "11.0231 lb");
    EXPECT(answer(evaluateUnitConversion("100 c to f")) == "212 f");
    EXPECT(answer(evaluateUnitConversion("100°c to f")) == "212 f");
    EXPECT(answer(evaluateUnitConversion("1 gb to mb")) == "1024 mb");
    EXPECT(answer(evaluateUnitConversion("1 GB para MB")) == "1024 mb");
    EXPECT(!evaluateUnitConversion("12 bananas to apples"));

    SpotlightEntry settings;
    settings.title = "Appearance";
    settings.keywords = "theme";
    settings.kind = SpotlightKind::Settings;
    settings.action = SpotlightAction::OpenSettings;
    settings.target = "appearance";

    SpotlightEntry files = app("Files");
    files.target = "cutefish-files";
    SpotlightEntry extra = app("Files Extra");
    std::vector<SpotlightEntry> catalog = {extra, files, settings};
    for (int i = 0; i < 6; ++i)
        catalog.push_back(app("App " + std::to_string(i)));

    const auto empty = spotlightQuery(catalog, {}, "  ");
    EXPECT(empty.size() == 5);
    EXPECT(empty.front().score == 500);
    for (const auto &result : empty)
        EXPECT(result.entry.kind == SpotlightKind::Application);

    const auto ranked = spotlightQuery(catalog, {}, "files");
    EXPECT(!ranked.empty());
    EXPECT(ranked.front().entry.title == "Files");
    EXPECT(ranked.front().score > 1000);

    const auto calculated = spotlightQuery(catalog, {}, "2+2");
    EXPECT(!calculated.empty());
    EXPECT(calculated.front().entry.kind == SpotlightKind::Calculator);
    EXPECT(calculated.front().entry.title == "4");
    EXPECT(calculated.front().entry.action == SpotlightAction::CopyText);
    EXPECT(calculated.front().entry.target == "4");
    EXPECT(calculated.front().score == 2000);
    EXPECT(calculated.front().entry.detail == "2+2 = 4");

    const auto converted = spotlightQuery(catalog, {}, "100 c to f");
    EXPECT(converted.front().entry.kind == SpotlightKind::Converter);
    EXPECT(converted.front().entry.title == "212 f");
    EXPECT(converted.front().score == 1950);

    const auto site = spotlightQuery(catalog, {}, "example.com");
    EXPECT(site.front().entry.kind == SpotlightKind::Web);
    EXPECT(site.front().entry.action == SpotlightAction::OpenUrl);
    EXPECT(site.front().entry.target == "https://example.com");
    EXPECT(site.front().entry.title == "https://example.com");
    EXPECT(site.front().score == 2100);
    EXPECT(spotlightQuery(catalog, {}, "https://example.com/docs").front().entry.target == "https://example.com/docs");
    EXPECT(spotlightQuery(catalog, {}, "www.example.com/a").front().entry.target == "https://www.example.com/a");
    EXPECT(spotlightQuery(catalog, {}, "são.com").front().entry.target == "https://são.com");
    EXPECT(spotlightQuery(catalog, {}, "127.0.0.1:8080/app").front().entry.target == "http://127.0.0.1:8080/app");
    EXPECT(spotlightQuery(catalog, {}, "HTTP://localhost:3000").front().entry.target == "HTTP://localhost:3000");

    const auto search = spotlightQuery(catalog, {}, "google: cutefish");
    EXPECT(search.front().entry.title == "Google");
    EXPECT(search.front().entry.detail == "cutefish");
    EXPECT(search.front().entry.icon == "site:google");
    EXPECT(search.front().entry.target == "https://www.google.com/search?q=cutefish");
    EXPECT(spotlightQuery(catalog, {}, "google:a&b").front().entry.target == "https://www.google.com/search?q=a%26b");
    EXPECT(spotlightQuery(catalog, {}, "chatgpt: hi there").front().entry.target == "https://chatgpt.com/?q=hi%20there");
    EXPECT(spotlightQuery(catalog, {}, "chatgpt: hi there").front().entry.icon == "site:chatgpt");
    EXPECT(spotlightQuery(catalog, {}, "grok: hello").front().entry.target == "https://grok.com/?q=hello");
    EXPECT(spotlightQuery(catalog, {}, "grok: hello").front().entry.icon == "site:grok");
    EXPECT(spotlightQuery(catalog, {}, "Claude: hello").front().entry.target == "https://claude.ai/new?q=hello");
    EXPECT(spotlightQuery(catalog, {}, "Claude: hello").front().entry.icon == "site:claude-ai");
    EXPECT(spotlightQuery(catalog, {}, "deepseek: hello").front().entry.target == "https://chat.deepseek.com/?q=hello");
    EXPECT(spotlightQuery(catalog, {}, "deepseek: hello").front().entry.icon == "site:deepseek");
    EXPECT(spotlightQuery(catalog, {}, "qwen: hello").front().entry.target == "https://chat.qwen.ai/?q=hello");
    EXPECT(spotlightQuery(catalog, {}, "qwen: hello").front().entry.icon == "site:qwen");
    EXPECT(spotlightQuery(catalog, {}, "gemini: hello").front().entry.target == "https://gemini.google.com/app?q=hello");
    EXPECT(spotlightQuery(catalog, {}, "gemini: hello").front().entry.icon == "site:google-gemini");
    EXPECT(site.front().entry.icon == "web-browser");
    EXPECT(spotlightQuery(catalog, {}, "gemini:").front().entry.target == "https://gemini.google.com/app");
    EXPECT(spotlightQuery(catalog, {}, "gemini:").front().entry.detail.empty());
    EXPECT(spotlightQuery(catalog, {}, "google: á").front().entry.target == "https://www.google.com/search?q=%C3%A1");

    auto sawWeb = [](const std::vector<cutefish::spotlight::SpotlightResult> &results) {
        for (const auto &result : results) {
            if (result.entry.kind == SpotlightKind::Web)
                return true;
        }
        return false;
    };
    EXPECT(!sawWeb(spotlightQuery(catalog, {}, "user@gmail.com")));
    EXPECT(!sawWeb(spotlightQuery(catalog, {}, "notes.txt")));
    EXPECT(spotlightQuery(catalog, {}, "2+2").front().entry.kind == SpotlightKind::Calculator);

    cutefish::spotlight::SpotlightFile readme;
    readme.title = "Readme.txt";
    readme.titleFolded = "README.TXT";
    readme.path = "/home/cutefish/Readme.txt";
    const auto found = spotlightQuery(catalog, {readme}, "readme");
    bool sawFile = false;
    for (const auto &result : found) {
        if (result.entry.kind != SpotlightKind::File)
            continue;
        sawFile = true;
        EXPECT(result.entry.target == readme.path);
        EXPECT(result.entry.action == SpotlightAction::OpenPath);
        EXPECT(result.entry.detail == readme.path);
    }
    EXPECT(sawFile);

    const auto capped = spotlightQuery(catalog, {}, "app");
    EXPECT(int(capped.size()) <= cutefish::spotlight::kResultLimit);

    SpotlightEntry actions = app("Ações");
    catalog.push_back(actions);
    const auto accented = spotlightQuery(catalog, {}, "ações");
    EXPECT(!accented.empty());
    EXPECT(accented.front().entry.title == "Ações");

    const fs::path root = fs::temp_directory_path() / "cutefish-spotlight-check";
    fs::remove_all(root);
    fs::create_directories(root / "dir");
    fs::create_directories(root / "node_modules");
    {
        std::ofstream a(root / "a.txt");
        std::ofstream b(root / "dir" / "b.txt");
        std::ofstream hidden(root / ".hidden");
        std::ofstream cached(root / "node_modules" / "c.txt");
    }
    std::error_code linkError;
    fs::create_symlink(root / "a.txt", root / "link.txt", linkError);

    const auto shallow = walkHome(root, 1, 100);
    auto namesOf = [](const std::vector<cutefish::spotlight::SpotlightFile> &files) {
        std::vector<std::string> names;
        for (const auto &file : files)
            names.push_back(file.title);
        return names;
    };
    const auto shallowNames = namesOf(shallow);
    auto contains = [](const std::vector<std::string> &names, const std::string &name) {
        return std::find(names.begin(), names.end(), name) != names.end();
    };
    EXPECT(contains(shallowNames, "a.txt"));
    EXPECT(contains(shallowNames, "dir"));
    EXPECT(!contains(shallowNames, "b.txt"));
    EXPECT(!contains(shallowNames, ".hidden"));
    EXPECT(!contains(shallowNames, "node_modules"));
    EXPECT(!contains(shallowNames, "c.txt"));
    EXPECT(!contains(shallowNames, "link.txt"));
    for (const auto &file : shallow) {
        if (file.title == "a.txt")
            EXPECT(file.titleFolded == "A.TXT");
    }

    const auto deep = walkHome(root, 4, 100);
    const auto deepNames = namesOf(deep);
    EXPECT(contains(deepNames, "b.txt"));
    EXPECT(!contains(deepNames, "c.txt"));

    const auto cappedFiles = walkHome(root, 4, 1);
    EXPECT(cappedFiles.size() == 1);
    EXPECT(walkHome(root / "missing", 2, 10).empty());

    fs::create_directories(root / "Applications" / "Demo.app");
    fs::create_directories(root / "Applications" / "Skip.txt");
    std::error_code bundleLink;
    fs::create_directory_symlink(root / "Applications" / "Demo.app", root / "Applications" / "Link.app", bundleLink);
    const auto bundles = discoverBundles({root / "Applications", root / "missing"});
    EXPECT(bundles.size() == 1);
    EXPECT(bundles.front().ends_with("Demo.app"));

    fs::remove_all(root);

    if (g_failures != 0) {
        std::cerr << g_failures << " failed\n";
        return 1;
    }
    std::cout << "ALL PASSED\n";
    return 0;
}
