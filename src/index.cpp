// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include "index.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <system_error>

#include "base/strings.h"

namespace cutefish::spotlight {

namespace {

constexpr int kExact = 1000;
constexpr int kPrefix = 820;
constexpr int kWordPrefix = 700;
constexpr int kContains = 520;
constexpr int kKeyword = 400;
constexpr int kSubsequence = 250;
constexpr int kWebScore = 2100;
constexpr int kCalculatorScore = 2000;
constexpr int kConverterScore = 1950;
constexpr int kEmptyScore = 500;

std::string_view trim(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return text;
}

// Unicode upper case, so a search does not follow the session locale.
std::string fold(std::string_view text)
{
    return base::strings::toUpper(text);
}

int kindBoost(SpotlightKind kind)
{
    switch (kind) {
    case SpotlightKind::Application:
    case SpotlightKind::BundleApp:
        return 180;
    case SpotlightKind::Settings:
        return 100;
    case SpotlightKind::File:
    case SpotlightKind::Web:
        return 0;
    case SpotlightKind::Calculator:
    case SpotlightKind::Converter:
        return 300;
    }
    return 0;
}

bool isSubsequence(std::u32string_view needle, std::u32string_view haystack)
{
    if (needle.empty())
        return true;
    size_t index = 0;
    for (char32_t character : haystack) {
        if (character == needle[index] && ++index == needle.size())
            return true;
    }
    return false;
}

std::optional<int> scoreFolded(std::string_view query, std::string_view title, std::string_view keywords,
                               SpotlightKind kind)
{
    if (query.empty())
        return std::nullopt;
    const int boost = kindBoost(kind);
    if (title == query)
        return kExact + boost;
    if (title.starts_with(query))
        return kPrefix + boost;
    size_t word = 0;
    while (word < title.size()) {
        const size_t next = title.find(' ', word);
        const std::string_view piece = title.substr(word, next == std::string_view::npos ? std::string_view::npos : next - word);
        if (piece.starts_with(query))
            return kWordPrefix + boost;
        if (next == std::string_view::npos)
            break;
        word = next + 1;
    }
    if (title.find(query) != std::string_view::npos)
        return kContains + boost;
    if (!keywords.empty() && keywords.find(query) != std::string_view::npos)
        return kKeyword + boost;
    if (query.size() >= 2) {
        const std::u32string needle = base::strings::utf8ToUtf32(query);
        const std::u32string haystack = base::strings::utf8ToUtf32(title);
        if (needle.size() >= 2 && isSubsequence(needle, haystack))
            return kSubsequence + boost;
    }
    return std::nullopt;
}

std::string formatNumber(double value)
{
    if (!std::isfinite(value))
        return {};
    char buffer[64];
    if (std::abs(value - std::round(value)) < 1e-6 && std::abs(value) < 1e14) {
        const auto written = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<long long>(std::llround(value)));
        if (written.ec != std::errc())
            return {};
        return std::string(buffer, written.ptr);
    }
    const auto written = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 4);
    if (written.ec != std::errc())
        return {};
    std::string text(buffer, written.ptr);
    while (!text.empty() && text.back() == '0')
        text.pop_back();
    if (!text.empty() && text.back() == '.')
        text.pop_back();
    return text;
}

class ExprParser
{
public:
    explicit ExprParser(std::string_view source)
        : m_source(source)
    {
    }

    std::optional<double> parse()
    {
        const std::optional<double> value = parseExpr();
        if (!value || m_pos != m_source.size() || !std::isfinite(*value))
            return std::nullopt;
        return value;
    }

private:
    std::optional<char> peek() const
    {
        if (m_pos >= m_source.size())
            return std::nullopt;
        return m_source[m_pos];
    }

    std::optional<double> parseExpr()
    {
        std::optional<double> lhs = parseTerm();
        if (!lhs)
            return std::nullopt;
        while (const std::optional<char> op = peek()) {
            if (*op != '+' && *op != '-')
                break;
            ++m_pos;
            const std::optional<double> rhs = parseTerm();
            if (!rhs)
                return std::nullopt;
            lhs = *op == '+' ? *lhs + *rhs : *lhs - *rhs;
        }
        return lhs;
    }

    std::optional<double> parseTerm()
    {
        std::optional<double> lhs = parsePower();
        if (!lhs)
            return std::nullopt;
        while (const std::optional<char> op = peek()) {
            if (*op != '*' && *op != '/' && *op != '%')
                break;
            ++m_pos;
            const std::optional<double> rhs = parsePower();
            if (!rhs)
                return std::nullopt;
            if (*op == '*') {
                lhs = *lhs * *rhs;
            } else if (std::abs(*rhs) < 1e-12) {
                return std::nullopt;
            } else if (*op == '/') {
                lhs = *lhs / *rhs;
            } else {
                lhs = std::fmod(*lhs, *rhs);
            }
        }
        return lhs;
    }

    std::optional<double> parsePower()
    {
        const std::optional<double> base = parseFactor();
        if (!base)
            return std::nullopt;
        if (peek() != '^')
            return base;
        ++m_pos;
        const std::optional<double> exponent = parsePower();
        if (!exponent)
            return std::nullopt;
        return std::pow(*base, *exponent);
    }

    std::optional<double> parseFactor()
    {
        if (m_depth >= 32)
            return std::nullopt;
        const std::optional<char> op = peek();
        if (!op)
            return std::nullopt;
        if (*op == '+') {
            ++m_pos;
            return parseFactor();
        }
        if (*op == '-') {
            ++m_pos;
            const std::optional<double> value = parseFactor();
            if (!value)
                return std::nullopt;
            return -*value;
        }
        if (*op == '(') {
            ++m_pos;
            ++m_depth;
            const std::optional<double> inner = parseExpr();
            --m_depth;
            if (!inner || peek() != ')')
                return std::nullopt;
            ++m_pos;
            return inner;
        }
        return parseNumber();
    }

    std::optional<double> parseNumber()
    {
        const size_t start = m_pos;
        bool sawDigit = false;
        bool sawDot = false;
        while (const std::optional<char> character = peek()) {
            if (*character >= '0' && *character <= '9') {
                sawDigit = true;
                ++m_pos;
            } else if (*character == '.' && !sawDot) {
                sawDot = true;
                ++m_pos;
            } else {
                break;
            }
        }
        if (!sawDigit)
            return std::nullopt;
        const char *first = m_source.data() + start;
        const char *last = m_source.data() + m_pos;
        if (last > first && *(last - 1) == '.' && sawDigit)
            --last;
        double value = 0;
        const auto parsed = std::from_chars(first, last, value);
        if (parsed.ec != std::errc() || parsed.ptr != last)
            return std::nullopt;
        return value;
    }

    std::string_view m_source;
    size_t m_pos = 0;
    int m_depth = 0;
};

std::optional<double> parseDouble(std::string_view text)
{
    if (text.empty())
        return std::nullopt;
    double value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc() || parsed.ptr != text.data() + text.size())
        return std::nullopt;
    return value;
}

std::string_view normUnit(std::string_view unit)
{
    auto is = [&](const char *name) { return unit == fold(name); };
    if (is("c") || is("celsius") || is("°c"))
        return "c";
    if (is("f") || is("fahrenheit") || is("°f"))
        return "f";
    if (is("k") || is("kelvin"))
        return "k";
    if (is("mm"))
        return "mm";
    if (is("cm"))
        return "cm";
    if (is("m") || is("metros") || is("metro"))
        return "m";
    if (is("km") || is("quilometros") || is("quilometro") || is("quilômetro") || is("quilômetros"))
        return "km";
    if (is("in") || is("polegadas") || is("polegada") || is("inch"))
        return "in";
    if (is("ft") || is("pes") || is("pés") || is("pe"))
        return "ft";
    if (is("yd"))
        return "yd";
    if (is("mi") || is("milhas") || is("milha"))
        return "mi";
    if (is("g") || is("gramas") || is("grama"))
        return "g";
    if (is("kg") || is("quilos") || is("quilogramas") || is("quilograma"))
        return "kg";
    if (is("oz"))
        return "oz";
    if (is("lb") || is("libras") || is("libra"))
        return "lb";
    if (is("kb") || is("mb") || is("gb") || is("tb"))
        return unit == fold("kb") ? "kb" : unit == fold("mb") ? "mb" : unit == fold("gb") ? "gb" : "tb";
    return unit;
}

std::optional<double> lengthMeters(std::string_view unit)
{
    if (unit == "mm")
        return 0.001;
    if (unit == "cm")
        return 0.01;
    if (unit == "m")
        return 1.0;
    if (unit == "km")
        return 1000.0;
    if (unit == "in")
        return 0.0254;
    if (unit == "ft")
        return 0.3048;
    if (unit == "yd")
        return 0.9144;
    if (unit == "mi")
        return 1609.344;
    return std::nullopt;
}

std::optional<double> massGrams(std::string_view unit)
{
    if (unit == "g")
        return 1.0;
    if (unit == "kg")
        return 1000.0;
    if (unit == "oz")
        return 28.349523;
    if (unit == "lb")
        return 453.59237;
    return std::nullopt;
}

std::optional<double> dataMegabytes(std::string_view unit)
{
    if (unit == "kb")
        return 1.0 / 1024.0;
    if (unit == "mb")
        return 1.0;
    if (unit == "gb")
        return 1024.0;
    if (unit == "tb")
        return 1024.0 * 1024.0;
    return std::nullopt;
}

std::optional<double> convertUnits(double value, std::string_view from, std::string_view to)
{
    const std::string_view source = normUnit(from);
    const std::string_view target = normUnit(to);
    if (source == target)
        return value;
    const bool sourceTemp = source == "c" || source == "f" || source == "k";
    const bool targetTemp = target == "c" || target == "f" || target == "k";
    if (sourceTemp && targetTemp) {
        const double celsius = source == "c" ? value : source == "f" ? (value - 32.0) * 5.0 / 9.0 : value - 273.15;
        if (target == "c")
            return celsius;
        if (target == "f")
            return celsius * 9.0 / 5.0 + 32.0;
        return celsius + 273.15;
    }
    if (const std::optional<double> fromMeters = lengthMeters(source)) {
        if (const std::optional<double> toMeters = lengthMeters(target))
            return value * *fromMeters / *toMeters;
    }
    if (const std::optional<double> fromGrams = massGrams(source)) {
        if (const std::optional<double> toGrams = massGrams(target))
            return value * *fromGrams / *toGrams;
    }
    if (const std::optional<double> fromData = dataMegabytes(source)) {
        if (const std::optional<double> toData = dataMegabytes(target))
            return value * *fromData / *toData;
    }
    return std::nullopt;
}

bool isConnector(std::string_view token)
{
    return token == fold("em") || token == fold("to") || token == fold("para") || token == fold("in");
}

bool skippedFileName(std::string_view name)
{
    return name.empty() || name.front() == '.' || name == "node_modules" || name == "target" || name == "__pycache__";
}

void walkDirectory(const std::filesystem::path &directory, int depth, int maxDepth, size_t cap,
                   std::vector<SpotlightFile> *files)
{
    if (files->size() >= cap)
        return;
    std::error_code error;
    std::filesystem::directory_iterator it(directory, std::filesystem::directory_options::skip_permission_denied, error);
    if (error)
        return;
    const std::filesystem::directory_iterator end;
    for (; !error && it != end && files->size() < cap; it.increment(error)) {
        std::error_code statusError;
        const std::filesystem::file_status status = it->symlink_status(statusError);
        if (statusError || std::filesystem::is_symlink(status))
            continue;
        const std::string name = it->path().filename().string();
        if (skippedFileName(name))
            continue;
        const bool directoryEntry = std::filesystem::is_directory(status);
        SpotlightFile file;
        file.title = name;
        file.titleFolded = fold(name);
        file.path = it->path().string();
        file.directory = directoryEntry;
        files->push_back(std::move(file));
        if (directoryEntry && depth < maxDepth)
            walkDirectory(it->path(), depth + 1, maxDepth, cap, files);
    }
}

// A file named notes.txt is not a site. These are the public suffixes people
// type without a scheme. https:// still opens any other host.
bool isListedTld(std::string_view tld)
{
    static constexpr std::string_view kTlds[] = {
        "ai", "app", "ar", "at", "au", "be", "biz", "blog", "br", "ca", "cc", "ch", "cl",
        "cloud", "cn", "co", "com", "cz", "de", "design", "dev", "dk", "ec", "edu", "email",
        "es", "eu", "fi", "fr", "gov", "hk", "hu", "id", "ie", "il", "in", "info", "int",
        "io", "it", "jp", "kr", "live", "me", "media", "mil", "mx", "net", "news", "nl",
        "no", "nz", "online", "org", "page", "pe", "ph", "pl", "pro", "pt", "ru", "se",
        "sg", "site", "software", "store", "tech", "tv", "uk", "us", "wiki", "xyz",
    };
    for (const std::string_view listed : kTlds) {
        if (listed == tld)
            return true;
    }
    return false;
}

bool isDnsLabel(std::string_view label)
{
    if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-')
        return false;
    for (const unsigned char character : label) {
        if (character >= 0x80)
            continue;
        if (!std::isalnum(character) && character != '-')
            return false;
    }
    return true;
}

bool isPort(std::string_view text)
{
    if (text.empty() || text.size() > 5)
        return false;
    int value = 0;
    for (const unsigned char character : text) {
        if (!std::isdigit(character))
            return false;
        value = value * 10 + (character - '0');
    }
    return value > 0 && value <= 65535;
}

bool isIpv4(std::string_view host)
{
    int parts = 0;
    size_t index = 0;
    while (parts < 4) {
        if (index >= host.size() || !std::isdigit(static_cast<unsigned char>(host[index])))
            return false;
        int value = 0;
        int digits = 0;
        while (index < host.size() && std::isdigit(static_cast<unsigned char>(host[index]))) {
            value = value * 10 + (host[index] - '0');
            if (value > 255 || ++digits > 3)
                return false;
            ++index;
        }
        ++parts;
        if (parts == 4)
            break;
        if (index >= host.size() || host[index] != '.')
            return false;
        ++index;
    }
    return index == host.size();
}

// knownTld is set only for a host of two or more labels.
bool isNamedHost(std::string_view host, bool *knownTld)
{
    *knownTld = false;
    if (!host.empty() && host.back() == '.')
        host.remove_suffix(1);
    if (host.empty() || host.front() == '.' || host.back() == '.')
        return false;
    std::string_view last;
    int labels = 0;
    size_t start = 0;
    for (size_t index = 0; index <= host.size(); ++index) {
        if (index != host.size() && host[index] != '.')
            continue;
        const std::string_view label = host.substr(start, index - start);
        if (!isDnsLabel(label))
            return false;
        last = label;
        ++labels;
        start = index + 1;
    }
    if (labels < 2)
        return false;
    std::string tld;
    tld.reserve(last.size());
    for (const unsigned char character : last)
        tld.push_back(static_cast<char>(std::tolower(character)));
    if (tld.size() < 2)
        return false;
    for (const unsigned char character : tld) {
        if (!std::isalpha(character))
            return false;
    }
    *knownTld = isListedTld(tld);
    return true;
}

std::string percentEncode(std::string_view text)
{
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(text.size());
    for (const unsigned char character : text) {
        const bool plain = std::isalnum(character) || character == '-' || character == '_' || character == '.'
                || character == '~';
        if (plain) {
            encoded.push_back(static_cast<char>(character));
            continue;
        }
        encoded.push_back('%');
        encoded.push_back(kHex[character >> 4]);
        encoded.push_back(kHex[character & 0x0f]);
    }
    return encoded;
}

struct WebShortcut {
    std::string_view key;
    std::string_view title;
    std::string_view site;
    std::string_view queryBase;
    // PNG from https://dashboardicons.com, without the extension.
    std::string_view icon;
};

// q is the prompt these chat sites read. Grok submits it. The others fill the
// composer when that is all the page will do with the link.
constexpr WebShortcut kShortcuts[] = {
    {"GOOGLE", "Google", "https://www.google.com/", "https://www.google.com/search?q=", "google"},
    {"GROK", "Grok", "https://grok.com/", "https://grok.com/?q=", "grok"},
    {"CHATGPT", "ChatGPT", "https://chatgpt.com/", "https://chatgpt.com/?q=", "chatgpt"},
    {"CLAUDE", "Claude", "https://claude.ai/new", "https://claude.ai/new?q=", "claude-ai"},
    {"DEEPSEEK", "DeepSeek", "https://chat.deepseek.com/", "https://chat.deepseek.com/?q=", "deepseek"},
    {"QWEN", "Qwen", "https://chat.qwen.ai/", "https://chat.qwen.ai/?q=", "qwen"},
    {"GEMINI", "Gemini", "https://gemini.google.com/app", "https://gemini.google.com/app?q=", "google-gemini"},
};

struct WebHit {
    std::string title;
    std::string detail;
    std::string url;
    std::string icon;
};

std::optional<WebHit> shortcutHit(std::string_view text)
{
    const size_t colon = text.find(':');
    if (colon == std::string_view::npos || colon == 0)
        return std::nullopt;
    // http:// is a site, not the "http" shortcut.
    if (colon + 1 < text.size() && text[colon + 1] == '/')
        return std::nullopt;
    const std::string key = fold(trim(text.substr(0, colon)));
    const WebShortcut *shortcut = nullptr;
    for (const WebShortcut &candidate : kShortcuts) {
        if (candidate.key == key) {
            shortcut = &candidate;
            break;
        }
    }
    if (!shortcut)
        return std::nullopt;
    const std::string_view query = trim(text.substr(colon + 1));
    WebHit hit;
    hit.title = std::string(shortcut->title);
    hit.detail = std::string(query);
    if (query.empty())
        hit.url = std::string(shortcut->site);
    else
        hit.url = std::string(shortcut->queryBase) + percentEncode(query);
    hit.icon = std::string("site:") + std::string(shortcut->icon);
    return hit;
}

std::optional<std::string> browserUrl(std::string_view text)
{
    for (const unsigned char character : text) {
        if (character <= 0x20 || character == 0x7f)
            return std::nullopt;
    }
    std::string_view body = text;
    bool scheme = false;
    if (text.size() >= 8 && fold(text.substr(0, 8)) == "HTTPS://") {
        body.remove_prefix(8);
        scheme = true;
    } else if (text.size() >= 7 && fold(text.substr(0, 7)) == "HTTP://") {
        body.remove_prefix(7);
        scheme = true;
    }
    if (body.empty() || body.front() == '/' || body.front() == '?' || body.front() == '#')
        return std::nullopt;
    // name@host is an address. A scheme is what makes user:pass@host a URL.
    if (!scheme && body.find('@') != std::string_view::npos)
        return std::nullopt;
    const size_t at = body.rfind('@');
    if (at != std::string_view::npos)
        body.remove_prefix(at + 1);
    if (body.empty())
        return std::nullopt;

    const size_t route = body.find_first_of("/?#");
    const bool hasRoute = route != std::string_view::npos;
    const std::string_view hostport = hasRoute ? body.substr(0, route) : body;
    if (hostport.empty())
        return std::nullopt;
    bool hasPort = false;
    std::string_view host = hostport;
    const size_t colon = hostport.rfind(':');
    if (colon != std::string_view::npos) {
        host = hostport.substr(0, colon);
        if (!isPort(hostport.substr(colon + 1)))
            return std::nullopt;
        hasPort = true;
    }
    if (host.empty())
        return std::nullopt;

    const bool local = fold(host) == "LOCALHOST" || isIpv4(host);
    bool knownTld = false;
    const bool named = !local && isNamedHost(host, &knownTld);
    const bool singleLabel = !local && !named && scheme && isDnsLabel(host);
    if (!local && !named && !singleLabel)
        return std::nullopt;
    const bool www = host.size() >= 4 && fold(host.substr(0, 4)) == "WWW.";
    if (!scheme && !local && !knownTld && !hasPort && !hasRoute && !www)
        return std::nullopt;
    if (scheme)
        return std::string(text);
    const char *prefix = local ? "http://" : "https://";
    return std::string(prefix) + std::string(text);
}

std::optional<WebHit> evaluateWeb(std::string_view raw)
{
    const std::string_view text = trim(raw);
    if (text.empty())
        return std::nullopt;
    if (const std::optional<WebHit> shortcut = shortcutHit(text))
        return shortcut;
    if (const std::optional<std::string> url = browserUrl(text)) {
        WebHit hit;
        hit.title = *url;
        hit.url = *url;
        return hit;
    }
    return std::nullopt;
}

SpotlightEntry synthetic(std::string title, SpotlightKind kind)
{
    SpotlightEntry entry;
    entry.title = title;
    entry.icon = "accessories-calculator";
    entry.kind = kind;
    entry.action = SpotlightAction::CopyText;
    entry.target = std::move(title);
    return entry;
}

} // namespace

std::optional<std::pair<std::string, std::string>> evaluateArithmetic(std::string_view raw)
{
    const std::string source(trim(raw));
    std::string expanded;
    expanded.reserve(source.size());
    bool sawOperator = false;
    for (size_t i = 0; i < source.size();) {
        const unsigned char character = static_cast<unsigned char>(source[i]);
        if (std::isspace(character)) {
            ++i;
            continue;
        }
        char mapped = 0;
        if (character == 0xc3 && i + 1 < source.size() && static_cast<unsigned char>(source[i + 1]) == 0x97) {
            mapped = '*'; // ×
            i += 2;
        } else if (character == 0xc3 && i + 1 < source.size() && static_cast<unsigned char>(source[i + 1]) == 0xb7) {
            mapped = '/'; // ÷
            i += 2;
        } else if (character == ',') {
            mapped = '.';
            ++i;
        } else if (character < 0x80) {
            mapped = static_cast<char>(character);
            ++i;
        } else {
            return std::nullopt;
        }
        if (mapped == '+' || mapped == '-' || mapped == '*' || mapped == '/' || mapped == '%' || mapped == '^')
            sawOperator = true;
        const bool digit = mapped >= '0' && mapped <= '9';
        const bool allowed = digit || mapped == '.' || mapped == '+' || mapped == '-' || mapped == '*' || mapped == '/'
                || mapped == '%' || mapped == '^' || mapped == '(' || mapped == ')';
        if (!allowed)
            return std::nullopt;
        expanded.push_back(mapped);
    }
    if (expanded.empty() || !sawOperator)
        return std::nullopt;
    ExprParser parser(expanded);
    const std::optional<double> value = parser.parse();
    if (!value)
        return std::nullopt;
    const std::string formatted = formatNumber(*value);
    if (formatted.empty())
        return std::nullopt;
    return std::make_pair(formatted, std::string(trim(raw)) + " = " + formatted);
}

std::optional<std::pair<std::string, std::string>> evaluateUnitConversion(std::string_view raw)
{
    const std::string folded = fold(trim(raw));
    std::vector<std::string> tokens;
    size_t word = 0;
    while (word < folded.size()) {
        while (word < folded.size() && std::isspace(static_cast<unsigned char>(folded[word])))
            ++word;
        if (word >= folded.size())
            break;
        size_t end = word;
        while (end < folded.size() && !std::isspace(static_cast<unsigned char>(folded[end])))
            ++end;
        tokens.emplace_back(folded.substr(word, end - word));
        word = end;
    }
    if (tokens.size() < 3 || tokens.size() > 4)
        return std::nullopt;

    std::string valueText;
    std::string sourceUnit;
    std::string targetUnit;
    if (tokens.size() == 4 && isConnector(tokens[2])) {
        valueText = tokens[0];
        sourceUnit = tokens[1];
        targetUnit = tokens[3];
    } else if (tokens.size() == 3 && isConnector(tokens[1])) {
        const std::string &fused = tokens[0];
        size_t split = 0;
        while (split < fused.size()) {
            const unsigned char character = static_cast<unsigned char>(fused[split]);
            const bool numeric = (character >= '0' && character <= '9') || character == '.' || character == ',' || character == '-'
                    || character == '+';
            if (!numeric)
                break;
            ++split;
        }
        if (split == 0 || split == fused.size())
            return std::nullopt;
        valueText = fused.substr(0, split);
        sourceUnit = fused.substr(split);
        targetUnit = tokens[2];
    } else {
        return std::nullopt;
    }
    std::replace(valueText.begin(), valueText.end(), ',', '.');
    const std::optional<double> value = parseDouble(valueText);
    if (!value)
        return std::nullopt;
    const std::string sourceName(normUnit(sourceUnit));
    const std::string targetName(normUnit(targetUnit));
    const std::optional<double> converted = convertUnits(*value, sourceName, targetName);
    if (!converted || !std::isfinite(*converted))
        return std::nullopt;
    const std::string number = formatNumber(*converted);
    if (number.empty())
        return std::nullopt;
    const std::string label = number + " " + targetName;
    return std::make_pair(label, std::string(trim(raw)) + " = " + label);
}

std::vector<SpotlightResult> spotlightQuery(const std::vector<SpotlightEntry> &catalog,
                                            const std::vector<SpotlightFile> &files, std::string_view query)
{
    const std::string_view trimmed = trim(query);
    if (trimmed.empty()) {
        std::vector<SpotlightResult> results;
        for (const SpotlightEntry &entry : catalog) {
            if (entry.kind != SpotlightKind::Application)
                continue;
            results.push_back({entry, kEmptyScore});
            if (static_cast<int>(results.size()) == kEmptyApplications)
                break;
        }
        return results;
    }

    std::vector<SpotlightResult> results;
    if (const std::optional<WebHit> web = evaluateWeb(trimmed)) {
        SpotlightEntry entry;
        entry.title = web->title;
        entry.detail = web->detail;
        entry.icon = web->icon.empty() ? "web-browser" : web->icon;
        entry.kind = SpotlightKind::Web;
        entry.action = SpotlightAction::OpenUrl;
        entry.target = web->url;
        results.push_back({std::move(entry), kWebScore});
    } else if (const std::optional<std::pair<std::string, std::string>> arithmetic = evaluateArithmetic(trimmed)) {
        SpotlightEntry entry = synthetic(arithmetic->first, SpotlightKind::Calculator);
        entry.detail = arithmetic->second;
        results.push_back({std::move(entry), kCalculatorScore});
    } else if (const std::optional<std::pair<std::string, std::string>> conversion = evaluateUnitConversion(trimmed)) {
        SpotlightEntry entry = synthetic(conversion->first, SpotlightKind::Converter);
        entry.detail = conversion->second;
        results.push_back({std::move(entry), kConverterScore});
    }

    const std::string foldedQuery = fold(trimmed);
    for (const SpotlightEntry &entry : catalog) {
        if (const std::optional<int> score = scoreFolded(foldedQuery, fold(entry.title), fold(entry.keywords), entry.kind))
            results.push_back({entry, *score});
    }
    for (const SpotlightFile &file : files) {
        const std::string folded = file.titleFolded.empty() ? fold(file.title) : file.titleFolded;
        const std::optional<int> score = scoreFolded(foldedQuery, folded, {}, SpotlightKind::File);
        if (!score)
            continue;
        SpotlightEntry entry;
        entry.title = file.title;
        entry.icon = file.directory ? "folder" : "text-x-generic";
        entry.kind = SpotlightKind::File;
        entry.action = SpotlightAction::OpenPath;
        entry.target = file.path;
        entry.directory = file.directory;
        entry.detail = file.path;
        results.push_back({std::move(entry), *score});
    }

    std::sort(results.begin(), results.end(), [](const SpotlightResult &a, const SpotlightResult &b) {
        if (a.score != b.score)
            return a.score > b.score;
        if (a.entry.title.size() != b.entry.title.size())
            return a.entry.title.size() < b.entry.title.size();
        return a.entry.title < b.entry.title;
    });
    if (static_cast<int>(results.size()) > kResultLimit)
        results.resize(kResultLimit);
    return results;
}

std::vector<SpotlightFile> walkHome(const std::filesystem::path &root, int depth, size_t cap)
{
    std::vector<SpotlightFile> files;
    if (root.empty() || depth < 1 || cap == 0)
        return files;
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::symlink_status(root, error);
    if (error || !std::filesystem::is_directory(status))
        return files;
    files.reserve(std::min<size_t>(cap, 256));
    walkDirectory(root, 1, depth, cap, &files);
    return files;
}

std::vector<std::string> discoverBundles(const std::vector<std::filesystem::path> &directories)
{
    std::vector<std::string> bundles;
    for (const std::filesystem::path &directory : directories) {
        std::error_code error;
        const std::filesystem::file_status root = std::filesystem::symlink_status(directory, error);
        if (error || !std::filesystem::is_directory(root))
            continue;
        std::filesystem::directory_iterator it(directory, std::filesystem::directory_options::skip_permission_denied, error);
        if (error)
            continue;
        const std::filesystem::directory_iterator end;
        for (; !error && it != end; it.increment(error)) {
            const std::string name = it->path().filename().string();
            if (name.size() < 5 || !name.ends_with(".app"))
                continue;
            std::error_code statusError;
            const std::filesystem::file_status status = it->symlink_status(statusError);
            if (statusError || std::filesystem::is_symlink(status) || !std::filesystem::is_directory(status))
                continue;
            bundles.push_back(it->path().string());
        }
    }
    return bundles;
}

} // namespace cutefish::spotlight
