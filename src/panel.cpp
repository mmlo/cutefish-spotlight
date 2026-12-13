// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include "panel.h"

#include "index.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/application_registry.h"
#include "base/i18n.h"
#include "base/paths.h"
#include "base/process.h"
#include "base/thread_pool.h"
#include "ui/application.h"
#include "ui/clipboard.h"
#include "ui/color_id.h"
#include "ui/icon.h"
#include "ui/image.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/popup_glass.h"
#include "ui/status_item.h"
#include "ui/text_field.h"
#include "ui/theme.h"

namespace cutefish::spotlight {
namespace {

class PanelView;
class QueryField;

} // namespace

struct Controller::State {
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    std::unique_ptr<ui::StatusItem> status;
    std::unique_ptr<ui::Window> window;
    PanelView *panel = nullptr;
    QueryField *field = nullptr;
    std::vector<SpotlightEntry> catalog;
    std::vector<SpotlightFile> files;
    std::vector<SpotlightResult> results;
    int selected = -1;
    bool haveFiles = false;
    bool seenActive = false;
    bool blockClose = false;
    bool started = false;
    std::chrono::steady_clock::time_point walkedAt{};
    std::chrono::steady_clock::time_point closedAt{};
    base::Job walkJob;
    base::Subscription appsChanged;
    base::Subscription languageChanged;

    ~State() { *alive = false; }

    void start();
    void toggle();
    void show();
    void hide();
    void closeSoon();
    void handleActive();
    void rebuildCatalog();
    void refreshFiles(bool force);
    void applyQuery();
    bool handleKey(const ui::KeyEvent &event);
    void moveSelection(int delta);
    void activateIndex(int index);
    void launch(const SpotlightEntry &entry);
    ui::RectF workArea() const;
    double panelWidth() const;
    ui::SizeF panelSize() const;
    ui::PlacementAnchor placement(ui::SizeF size) const;
    void resizePanel();
};

namespace {

struct SettingModule {
    const char *id;
    const char *title;
};

constexpr SettingModule kSettings[] = {
    {"wlan", "WLAN"},
    {"bluetooth", "Bluetooth"},
    {"sound", "Sound"},
    {"battery", "Battery"},
    {"vpn", "VPN"},
    {"about", "About"},
    {"appearance", "Appearance"},
    {"display", "Display"},
    {"dock", "Dock"},
    {"menubar", "Menu Bar"},
    {"wallpaper", "Wallpaper"},
    {"keyboard", "Keyboard"},
    {"mouse", "Mouse"},
    {"touchpad", "Touchpad"},
    {"language", "Language"},
    {"datetime", "Date and Time"},
    {"power", "Power"},
    {"network", "Network"},
    {"notifications", "Notifications"},
    {"accounts", "Accounts"},
    {"defaultapps", "Default Applications"},
    {"shortcuts", "Shortcuts"},
    {"general", "General"},
};

std::string kindLabel(const SpotlightEntry &entry)
{
    switch (entry.kind) {
    case SpotlightKind::Application:
    case SpotlightKind::BundleApp:
        return i18n::tr("Application");
    case SpotlightKind::Settings:
        return i18n::tr("Settings");
    case SpotlightKind::File:
        return entry.directory ? i18n::tr("Folder") : i18n::tr("File");
    case SpotlightKind::Calculator:
        return i18n::tr("Calculation");
    case SpotlightKind::Converter:
        return i18n::tr("Conversion");
    case SpotlightKind::Web:
        return i18n::tr("Web");
    }
    return {};
}

// The macOS Spotlight card: a wide, centred slab of frosted material, not a
// clear window. The compositor blur sits behind this fill. The interior
// matches the desktop Spotlight: an 18px magnifier, a 22px field, a hairline,
// then 50px rows with a 26px icon.
constexpr double kPanelRadius = 20;
constexpr double kPanelMaxWidth = 680;
constexpr double kHeaderTop = 16;
constexpr double kFieldHeight = 41;
constexpr double kHeaderBottom = 8;
constexpr double kSideInset = 16;
constexpr double kSearchIconSize = 18;
constexpr double kSearchGap = 10;
constexpr double kLineLead = 2;
constexpr double kLineTrail = 8;
constexpr double kListInset = 6;
constexpr double kListBottom = 10;
constexpr double kRowHeight = 50;
constexpr double kEmptyBand = 42;

double rowsOrigin()
{
    return kHeaderTop + kFieldHeight + kHeaderBottom + kLineLead + 1 + kLineTrail;
}

ui::GlassMaterial spotlightMaterial(bool dark)
{
    ui::GlassMaterial glass;
    glass.blurSigma = 32;
    glass.bevel = 0;
    glass.depth = 0;
    glass.displacement = 0;
    glass.chroma = 0;
    glass.specularIntensity = 0;
    glass.sheen = 0;
    glass.ambientOcclusion = 0;
    glass.saturation = 1.15;
    glass.rim = 0;
    if (dark) {
        glass.tintRed = 0.14;
        glass.tintGreen = 0.14;
        glass.tintBlue = 0.15;
        glass.tintAlpha = 0.9;
    } else {
        glass.tintRed = 0.97;
        glass.tintGreen = 0.97;
        glass.tintBlue = 0.98;
        glass.tintAlpha = 0.9;
    }
    return glass;
}

ui::Color panelFill(bool dark)
{
    return dark ? ui::Color{32, 32, 34, 236} : ui::Color{246, 246, 248, 240};
}

std::string joined(const std::vector<std::string> &parts)
{
    std::string text;
    for (const std::string &part : parts) {
        if (part.empty())
            continue;
        if (!text.empty())
            text.push_back(' ');
        text += part;
    }
    return text;
}

class QueryField : public ui::TextField
{
public:
    using TextField::TextField;

    std::function<bool(const ui::KeyEvent &)> onCommandKey;

protected:
    bool keyPress(const ui::KeyEvent &event) override
    {
        const uint32_t key = event.key;
        if (key == ui::key::Up || key == ui::key::Down || key == ui::key::Escape || key == ui::key::Return
            || key == ui::key::KeypadEnter) {
            if (onCommandKey && onCommandKey(event))
                return true;
        }
        return ui::TextField::keyPress(event);
    }
};

std::string siteIconPath(const std::string &name, bool dark)
{
    std::string file = name == "grok" && dark ? "grok-dark" : name;
    file += ".png";
    const std::filesystem::path installed = std::filesystem::path(SPOTLIGHT_SITE_DIR) / file;
    if (std::filesystem::is_regular_file(installed))
        return installed.string();
    const std::filesystem::path source = std::filesystem::path(SPOTLIGHT_SOURCE_DIR) / "data" / "sites" / file;
    if (std::filesystem::is_regular_file(source))
        return source.string();
    return {};
}

// A site logo from Dashboard Icons. Grok is black or white so it stays visible.
class SiteIcon : public ui::View
{
public:
    explicit SiteIcon(std::string name)
        : m_name(std::move(name))
    {
    }

protected:
    void paint(ui::Painter &painter) override
    {
        const bool dark = ui::Theme::current().darkMode;
        if (m_image.isNull() || m_dark != dark) {
            m_dark = dark;
            const std::string path = siteIconPath(m_name, dark);
            m_image = path.empty() ? ui::Image() : ui::Image::fromFile(path);
        }
        if (!m_image.isNull())
            painter.drawImage(m_image, localRect());
    }

private:
    std::string m_name;
    ui::Image m_image;
    bool m_dark = false;
};

class ResultRow : public ui::View
{
public:
    ResultRow(const SpotlightEntry &entry, int index)
        : m_index(index)
    {
        setTracksHover(true);
        if (entry.icon.rfind("site:", 0) == 0)
            m_site = addChild<SiteIcon>(entry.icon.substr(5));
        else {
            const std::string icon = entry.icon.empty() ? std::string("application-x-executable") : entry.icon;
            m_icon = addChild<ui::ThemeIcon>(icon, 26);
        }
        m_title = addChild<ui::Label>(entry.title);
        m_title->setElide(ui::Label::Elide::Right);
        m_title->setVerticallyCentered(true);
        m_detail = addChild<ui::Label>(entry.detail);
        m_detail->setElide(ui::Label::Elide::Right);
        m_detail->setVerticallyCentered(true);
        const ui::Theme &theme = ui::Theme::current();
        m_title->setFontFamily(theme.fontFamily);
        m_title->setFontSize(14);
        m_title->setWeight(600);
        m_detail->setFontFamily(theme.fontFamily);
        m_detail->setFontSize(12);
        m_detail->setColor(ui::ColorRecipe(ui::ColorId::DisabledText));
    }

    int index() const { return m_index; }

    void setSelected(bool selected)
    {
        if (m_selected == selected)
            return;
        m_selected = selected;
        requestPaint();
    }

    std::function<void(int)> onActivate;

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::RectF rect = localRect();
        const double icon = 26;
        ui::View *mark = m_site ? static_cast<ui::View *>(m_site) : static_cast<ui::View *>(m_icon);
        mark->setGeometry({10, (rect.height - icon) / 2, icon, icon});
        const double textX = 48;
        const double textW = std::max(0.0, rect.width - textX - 12);
        if (m_detail->text().empty()) {
            m_detail->setVisible(false);
            m_title->setGeometry({textX, 0, textW, rect.height});
            return;
        }
        m_detail->setVisible(true);
        const double titleH = 18;
        const double detailH = 16;
        const double top = std::max(0.0, (rect.height - (titleH + 1 + detailH)) / 2);
        m_title->setGeometry({textX, top, textW, titleH});
        m_detail->setGeometry({textX, top + titleH + 1, textW, detailH});
    }

    void paint(ui::Painter &painter) override
    {
        if (!m_selected && !isHovered())
            return;
        const ui::Theme &theme = ui::Theme::current();
        const ui::Color fill = m_selected ? (theme.darkMode ? ui::Color{255, 255, 255, 36} : ui::Color{0, 0, 0, 28})
                                          : (theme.darkMode ? ui::Color{255, 255, 255, 16} : ui::Color{0, 0, 0, 14});
        painter.fillRoundedRect(localRect(), 10, fill, ui::Corners::Continuous);
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left && onActivate)
            onActivate(m_index);
    }

    void hoverChanged() override { requestPaint(); }

private:
    ui::ThemeIcon *m_icon = nullptr;
    SiteIcon *m_site = nullptr;
    ui::Label *m_title = nullptr;
    ui::Label *m_detail = nullptr;
    int m_index = 0;
    bool m_selected = false;
};

class MenuButton : public ui::View
{
public:
    explicit MenuButton(ui::StatusItem *item)
        : m_item(item)
        , m_icon(addChild<ui::Icon>("search", 16))
    {
        setToolTip(i18n::tr("Spotlight"));
        tint();
    }

    std::function<void()> onPressed;

    void tint() { m_icon->setColor(ui::ColorRecipe(m_item->foregroundColor())); }

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const ui::RectF rect = localRect();
        const double size = 16;
        m_icon->setGeometry({(rect.width - size) / 2, (rect.height - size) / 2, size, size});
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left && onPressed)
            onPressed();
    }

private:
    ui::StatusItem *m_item = nullptr;
    ui::Icon *m_icon = nullptr;
};

class PanelView : public ui::View
{
public:
    explicit PanelView(Controller::State *state)
        : m_state(state)
    {
        m_search = addChild<ui::Icon>("search", kSearchIconSize);
        m_search->setColor(ui::ColorRecipe(ui::ColorId::DisabledText));
        m_field = addChild<QueryField>();
        m_field->setPlaceholder(i18n::tr("Search applications, settings and files"));
        m_field->setFrameVisible(false);
        m_field->setFontSize(22);
        m_field->setSelectByMouse(true);
        m_field->setTextMargins(2, 0);
        const ui::Theme &theme = ui::Theme::current();
        m_field->setFontFamily(theme.fontFamily);
        m_field->onCommandKey = [state](const ui::KeyEvent &event) { return state->handleKey(event); };
        m_field->onTextChanged = [state] { state->applyQuery(); };
        m_empty = addChild<ui::Label>(i18n::tr("No results"));
        m_empty->setVisible(false);
        m_empty->setElide(ui::Label::Elide::Right);
        m_empty->setVerticallyCentered(true);
        m_empty->setFontFamily(theme.fontFamily);
        m_empty->setFontSize(13);
        m_empty->setColor(ui::ColorRecipe(ui::ColorId::DisabledText));
    }

    QueryField *field() const { return m_field; }

    void setEmptyText(const std::string &text) { m_empty->setText(text); }

    void setEmptyVisible(bool visible) { m_empty->setVisible(visible); }

    void setResults(const std::vector<SpotlightResult> &results, int selected)
    {
        for (ResultRow *row : m_rows)
            takeChild(row);
        m_rows.clear();
        int index = 0;
        for (const SpotlightResult &result : results) {
            SpotlightEntry shown = result.entry;
            if (shown.detail.empty())
                shown.detail = kindLabel(shown);
            ResultRow *row = addChild<ResultRow>(shown, index);
            row->setSelected(index == selected);
            row->onActivate = [this](int chosen) { m_state->activateIndex(chosen); };
            m_rows.push_back(row);
            ++index;
        }
        requestLayout();
    }

    void setSelected(int selected)
    {
        for (ResultRow *row : m_rows)
            row->setSelected(row->index() == selected);
    }

protected:
    void layout() override
    {
        const double width = localRect().width;
        const double iconY = kHeaderTop + (kFieldHeight - kSearchIconSize) / 2;
        m_search->setGeometry({kSideInset, iconY, kSearchIconSize, kSearchIconSize});
        const double fieldX = kSideInset + kSearchIconSize + kSearchGap;
        m_field->setGeometry({fieldX, kHeaderTop, std::max(0.0, width - fieldX - kSideInset), kFieldHeight});
        const double y0 = rowsOrigin();
        m_empty->setGeometry({20, y0 + 4, std::max(0.0, width - 40), std::max(0.0, kEmptyBand - 20)});
        double y = y0;
        for (ResultRow *row : m_rows) {
            row->setGeometry({kListInset, y, std::max(0.0, width - 2 * kListInset), kRowHeight});
            y += kRowHeight;
        }
    }

    void paint(ui::Painter &painter) override
    {
        const ui::Theme &theme = ui::Theme::current();
        const ui::RectF rect = localRect();
        painter.fillRoundedRect(rect, kPanelRadius, panelFill(theme.darkMode), ui::Corners::Continuous);
        const ui::Color line = theme.darkMode ? ui::Color{255, 255, 255, 32} : ui::Color{0, 0, 0, 28};
        const double lineY = kHeaderTop + kFieldHeight + kHeaderBottom + kLineLead;
        painter.drawHorizontalLine(kSideInset, lineY, std::max(0.0, rect.width - 2 * kSideInset), line, 1);
    }

private:
    Controller::State *m_state = nullptr;
    ui::Icon *m_search = nullptr;
    QueryField *m_field = nullptr;
    ui::Label *m_empty = nullptr;
    std::vector<ResultRow *> m_rows;
};

// Chromium on Cutefish is an X11 client. The session does not put DISPLAY in
// the environment, so xdg-open exits before a window appears.
std::string jsonString(std::string_view text, std::string_view key)
{
    const std::string token = std::string("\"") + std::string(key) + "\"";
    const size_t keyAt = text.find(token);
    if (keyAt == std::string_view::npos)
        return {};
    const size_t colon = text.find(':', keyAt + token.size());
    if (colon == std::string_view::npos)
        return {};
    const size_t open = text.find('"', colon + 1);
    if (open == std::string_view::npos)
        return {};
    const size_t close = text.find('"', open + 1);
    if (close == std::string_view::npos)
        return {};
    return std::string(text.substr(open + 1, close - open - 1));
}

std::vector<std::string> guiEnvironment()
{
    if (std::getenv("DISPLAY"))
        return {};
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    if (!runtime || runtime[0] == '\0')
        return {};
    std::error_code error;
    const std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator it(runtime, error); !error && it != end; it.increment(error)) {
        const std::string name = it->path().filename().string();
        if (!name.starts_with("cutefish-session-x11-"))
            continue;
        std::ifstream input(it->path() / "ready.json");
        if (!input)
            continue;
        const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        const std::string display = jsonString(text, "DISPLAY");
        const std::string authority = jsonString(text, "XAUTHORITY");
        std::vector<std::string> environment;
        if (!display.empty())
            environment.push_back("DISPLAY=" + display);
        if (!authority.empty())
            environment.push_back("XAUTHORITY=" + authority);
        if (!environment.empty())
            return environment;
    }
    return {};
}

} // namespace

void Controller::State::start()
{
    if (started)
        return;
    started = true;
    rebuildCatalog();
    refreshFiles(true);
    appsChanged = base::ApplicationRegistry::instance().changed.connect([this] {
        rebuildCatalog();
        if (window)
            applyQuery();
    });
    languageChanged = ui::Application::instance()->languageChanged.connect([this] {
        rebuildCatalog();
        if (field)
            field->setPlaceholder(i18n::tr("Search applications, settings and files"));
        if (panel)
            panel->setEmptyText(i18n::tr("No results"));
        if (window)
            applyQuery();
    });
    if (!ui::StatusItem::isSupported())
        return;
    status = std::make_unique<ui::StatusItem>();
    status->setIdentifier("cutefish-spotlight");
    status->setWidth(28);
    auto button = std::make_unique<MenuButton>(status.get());
    MenuButton *menuButton = button.get();
    menuButton->onPressed = [this] {
        const auto now = std::chrono::steady_clock::now();
        if (!window && now - closedAt < std::chrono::milliseconds(200))
            return;
        blockClose = true;
        toggle();
        ui::Application::instance()->loop().post([this] { blockClose = false; });
    };
    status->setContentView(std::move(button));
    status->onAppearanceChanged = [menuButton] { menuButton->tint(); };
    status->show();
}

void Controller::State::toggle()
{
    if (window)
        closeSoon();
    else
        show();
}

void Controller::State::show()
{
    if (window) {
        window->activate();
        if (field)
            field->setFocus();
        return;
    }
    refreshFiles(false);
    if (catalog.empty())
        rebuildCatalog();
    results = spotlightQuery(catalog, files, {});
    selected = results.empty() ? -1 : 0;

    auto created = std::make_unique<ui::Window>();
    created->setTitle(i18n::tr("Spotlight"));
    created->setLevel(ui::WindowLevel::AboveDock);
    created->setSkipTaskbar(true);
    created->setUserResizable(false);
    created->setBackgroundColor(ui::ColorRecipe(ui::Color{0, 0, 0, 0}));
    ui::PopupGlass::prepare(*created);
    created->setCastsShadow(true);
    created->setBackgroundGlass(spotlightMaterial(ui::Theme::current().darkMode));

    auto view = std::make_unique<PanelView>(this);
    panel = view.get();
    field = panel->field();
    panel->setResults(results, selected);
    panel->setEmptyVisible(false);
    created->setContentView(std::move(view));

    const ui::SizeF size = panelSize();
    created->setMinimumSize(size);
    created->setMaximumSize(size);
    created->resize(size);
    created->setBackgroundBlur({0, 0, size.width, size.height}, kPanelRadius);
    created->setPlacementAnchor(placement(size));
    created->setResizeAroundCenter(true);
    created->onCloseRequested = [this] { closeSoon(); };
    created->onActiveChanged = [this] { handleActive(); };
    window = std::move(created);
    window->show();
    seenActive = false;
    if (field)
        field->setFocus();
    if (status)
        status->setHighlighted(true);
}

void Controller::State::hide()
{
    if (!window)
        return;
    window->onCloseRequested = nullptr;
    window->onActiveChanged = nullptr;
    window.reset();
    panel = nullptr;
    field = nullptr;
    seenActive = false;
    closedAt = std::chrono::steady_clock::now();
    if (status)
        status->setHighlighted(false);
}

void Controller::State::closeSoon()
{
    if (!window)
        return;
    ui::Window *current = window.get();
    ui::Application::instance()->loop().post([this, current] {
        if (window.get() == current)
            hide();
    });
}

void Controller::State::handleActive()
{
    if (!window)
        return;
    if (window->isActive()) {
        seenActive = true;
        return;
    }
    if (!seenActive || blockClose)
        return;
    ui::Window *current = window.get();
    ui::Application::instance()->loop().post([this, current] {
        if (blockClose || window.get() != current)
            return;
        if (!window->isActive())
            hide();
    });
}

void Controller::State::rebuildCatalog()
{
    catalog.clear();
    const base::ApplicationRegistry &registry = base::ApplicationRegistry::instance();
    for (const std::shared_ptr<const base::DesktopEntry> &app : registry.applications()) {
        if (!app || app->id == "cutefish-spotlight" || !app->shouldShow())
            continue;
        SpotlightEntry entry;
        entry.title = app->name;
        entry.keywords = joined(app->keywords);
        if (!app->genericName.empty()) {
            if (!entry.keywords.empty())
                entry.keywords.push_back(' ');
            entry.keywords += app->genericName;
        }
        if (!app->comment.empty()) {
            if (!entry.keywords.empty())
                entry.keywords.push_back(' ');
            entry.keywords += app->comment;
        }
        entry.icon = app->icon.empty() ? "application-x-executable" : app->icon;
        entry.detail = app->genericName == app->name ? std::string() : app->genericName;
        if (entry.detail.empty())
            entry.detail = app->comment == app->name ? std::string() : app->comment;
        if (app->bundle) {
            entry.kind = SpotlightKind::BundleApp;
            entry.action = SpotlightAction::OpenBundle;
            entry.target = app->path;
        } else {
            entry.kind = SpotlightKind::Application;
            entry.action = SpotlightAction::LaunchDesktop;
            entry.target = app->id;
        }
        catalog.push_back(std::move(entry));
    }

    const std::filesystem::path home = base::paths::home();
    const std::vector<std::string> bundles = discoverBundles({home / "Applications", "/Applications"});
    for (const std::string &path : bundles) {
        const bool listed = std::any_of(catalog.begin(), catalog.end(), [&](const SpotlightEntry &entry) {
            return entry.target == path;
        });
        if (listed)
            continue;
        SpotlightEntry entry;
        std::filesystem::path file(path);
        std::string title = file.stem().string();
        if (title.empty())
            title = file.filename().string();
        entry.title = std::move(title);
        entry.icon = "application-x-executable";
        entry.kind = SpotlightKind::BundleApp;
        entry.action = SpotlightAction::OpenBundle;
        entry.target = path;
        catalog.push_back(std::move(entry));
    }

    for (const SettingModule &module : kSettings) {
        SpotlightEntry entry;
        entry.title = i18n::tr(module.title);
        entry.keywords = std::string(module.title) + " " + module.id;
        entry.icon = "preferences-system";
        entry.kind = SpotlightKind::Settings;
        entry.action = SpotlightAction::OpenSettings;
        entry.target = module.id;
        catalog.push_back(std::move(entry));
    }
}

void Controller::State::refreshFiles(bool force)
{
    if (walkJob.isPending())
        return;
    const auto now = std::chrono::steady_clock::now();
    if (!force && haveFiles && now - walkedAt < std::chrono::seconds(60))
        return;
    const std::filesystem::path home = base::paths::home();
    std::shared_ptr<bool> stillAlive = alive;
    walkJob = base::runInThread([home] { return walkHome(home); },
                               [this, stillAlive](std::vector<SpotlightFile> found) {
                                   if (!*stillAlive)
                                       return;
                                   files = std::move(found);
                                   haveFiles = true;
                                   walkedAt = std::chrono::steady_clock::now();
                                   if (window)
                                       applyQuery();
                               });
}

void Controller::State::applyQuery()
{
    const std::string query = field ? field->text() : std::string();
    results = spotlightQuery(catalog, files, query);
    selected = results.empty() ? -1 : 0;
    if (!panel)
        return;
    panel->setResults(results, selected);
    panel->setEmptyVisible(results.empty() && !query.empty());
    resizePanel();
}

bool Controller::State::handleKey(const ui::KeyEvent &event)
{
    if (event.key == ui::key::Escape) {
        closeSoon();
        return true;
    }
    if (event.key == ui::key::Up) {
        moveSelection(-1);
        return true;
    }
    if (event.key == ui::key::Down) {
        moveSelection(1);
        return true;
    }
    if (event.key == ui::key::Return || event.key == ui::key::KeypadEnter) {
        activateIndex(selected);
        return true;
    }
    return false;
}

void Controller::State::moveSelection(int delta)
{
    if (results.empty())
        return;
    const int last = int(results.size()) - 1;
    if (selected < 0)
        selected = 0;
    selected = std::clamp(selected + delta, 0, last);
    if (panel)
        panel->setSelected(selected);
}

void Controller::State::activateIndex(int index)
{
    if (index < 0 || index >= int(results.size()))
        return;
    selected = index;
    launch(results[size_t(index)].entry);
    closeSoon();
}

void Controller::State::launch(const SpotlightEntry &entry)
{
    switch (entry.action) {
    case SpotlightAction::CopyText:
        ui::Clipboard::setText(entry.target);
        return;
    case SpotlightAction::OpenSettings:
        if (base::Process::startDetached("cutefish-settings", {"-m", entry.target}) < 0)
            std::fprintf(stderr, "cutefish-spotlight: could not open settings\n");
        return;
    case SpotlightAction::OpenPath:
    case SpotlightAction::OpenBundle:
    case SpotlightAction::OpenUrl:
        if (base::Process::startDetached("xdg-open", {entry.target}, {}, guiEnvironment()) < 0)
            std::fprintf(stderr, "cutefish-spotlight: could not open %s\n", entry.target.c_str());
        return;
    case SpotlightAction::LaunchDesktop:
        break;
    }
    const std::shared_ptr<const base::DesktopEntry> desktop = base::ApplicationRegistry::instance().byId(entry.target);
    if (!desktop) {
        std::fprintf(stderr, "cutefish-spotlight: unknown application %s\n", entry.target.c_str());
        return;
    }
    const std::vector<std::string> argv = desktop->command();
    if (argv.empty()) {
        std::fprintf(stderr, "cutefish-spotlight: %s has no command\n", entry.target.c_str());
        return;
    }
    const std::vector<std::string> args(argv.begin() + 1, argv.end());
    if (base::Process::startDetached(argv.front(), args, desktop->workingDirectory, guiEnvironment()) < 0)
        std::fprintf(stderr, "cutefish-spotlight: could not start %s\n", argv.front().c_str());
}

ui::RectF Controller::State::workArea() const
{
    ui::RectF area{0, 80, 1280, 800};
    const std::vector<ui::Application::Screen> screens = ui::Application::instance()->screens();
    const ui::Application::Screen *screen = nullptr;
    for (const ui::Application::Screen &item : screens) {
        if (item.primary)
            screen = &item;
    }
    if (!screen && !screens.empty())
        screen = &screens.front();
    if (screen && (screen->workArea.width > 0 || screen->geometry.width > 0))
        area = screen->workArea.width > 0 ? screen->workArea : screen->geometry;
    return area;
}

double Controller::State::panelWidth() const
{
    const double areaWidth = workArea().width;
    const double margin = areaWidth > 560 ? 120.0 : 48.0;
    return std::min(kPanelMaxWidth, std::max(320.0, areaWidth - margin));
}

ui::SizeF Controller::State::panelSize() const
{
    const bool typed = field && !field->text().empty();
    double height = rowsOrigin();
    if (results.empty() && typed)
        height += kEmptyBand;
    else
        height += kListBottom + double(results.size()) * kRowHeight;
    return {panelWidth(), height};
}

ui::PlacementAnchor Controller::State::placement(ui::SizeF) const
{
    // Centre on the work area. TopLeft gravity hangs the window off the
    // anchor and, once the rect is already as wide as the panel, the
    // horizontal flip has no room and the compositor clamps x to the edge.
    const ui::RectF area = workArea();
    ui::PlacementAnchor anchor;
    anchor.rect = {area.x + area.width / 2, area.y + area.height / 2, 0, 0};
    anchor.anchor = ui::PopupAnchor::Center;
    anchor.gravity = ui::PopupAnchor::Center;
    return anchor;
}

void Controller::State::resizePanel()
{
    if (!window)
        return;
    const ui::SizeF size = panelSize();
    window->setMinimumSize({1, 1});
    window->setMaximumSize({10000, 10000});
    window->resize(size);
    window->setMinimumSize(size);
    window->setMaximumSize(size);
    window->setBackgroundBlur({0, 0, size.width, size.height}, kPanelRadius);
    window->setPlacementAnchor(placement(size));
}

Controller::Controller()
    : m_state(std::make_unique<State>())
{
}

Controller::~Controller() = default;

void Controller::start()
{
    m_state->start();
}

void Controller::toggle()
{
    m_state->toggle();
}

void Controller::show()
{
    m_state->show();
}

} // namespace cutefish::spotlight
