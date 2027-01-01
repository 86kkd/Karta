#include "core/session_snapshot.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace KartaSession {
namespace {

std::string json_escape(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 2);
    out.push_back('"');
    for (const unsigned char ch : input) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    char buf[7];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

std::string format_double(double value) {
    if (!std::isfinite(value))
        return "0";
    std::ostringstream oss;
    oss << std::setprecision(15) << value;
    return oss.str();
}

void write_box_json(std::ostringstream& out, const KartaCore::Box& box) {
    out << "{\"x\":" << format_double(box.x)
        << ",\"y\":" << format_double(box.y)
        << ",\"w\":" << format_double(box.w)
        << ",\"h\":" << format_double(box.h) << '}';
}

void write_string_array_json(std::ostringstream& out, const std::vector<std::string>& items) {
    out << '[';
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0)
            out << ',';
        out << json_escape(items[i]);
    }
    out << ']';
}

// Percent-encode tokens in the line-oriented plan format so spaces, tabs,
// newlines, and empty strings round-trip losslessly. Empty strings encode as "-".
std::string escape_field(std::string_view input) {
    if (input.empty())
        return "-";
    std::string out;
    out.reserve(input.size());
    for (const unsigned char ch : input) {
        if (ch <= 0x20 || ch == '%' || ch == 0x7f || (input == "-" && ch == '-')) {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned>(ch));
            out += buf;
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    return out;
}

int hex_digit(char ch) {
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F')
        return 10 + (ch - 'A');
    return -1;
}

std::optional<std::string> unescape_field(std::string_view token) {
    if (token == "-")
        return std::string{};
    std::string out;
    out.reserve(token.size());
    for (size_t i = 0; i < token.size(); ++i) {
        if (token[i] == '%') {
            if (i + 2 >= token.size())
                return std::nullopt;
            const int hi = hex_digit(token[i + 1]);
            const int lo = hex_digit(token[i + 2]);
            if (hi < 0 || lo < 0)
                return std::nullopt;
            out.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else {
            out.push_back(token[i]);
        }
    }
    return out;
}

template <typename T>
bool parse_int_token(std::string_view token, T& out) {
    const auto* begin = token.data();
    const auto* end = token.data() + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, out);
    return ec == std::errc{} && ptr == end;
}

bool parse_double_token(std::string_view token, double& out) {
    std::string owned(token);
    char* end = nullptr;
    out = std::strtod(owned.c_str(), &end);
    return end == owned.c_str() + owned.size() && std::isfinite(out);
}

bool parse_bool_token(std::string_view token, bool& out) {
    int value = 0;
    if (!parse_int_token(token, value) || (value != 0 && value != 1))
        return false;
    out = value != 0;
    return true;
}

std::vector<std::string_view> split_tokens(std::string_view line) {
    std::vector<std::string_view> tokens;
    size_t start = 0;
    while (start < line.size()) {
        const auto first = line.find_first_not_of(" \t\r", start);
        if (first == std::string_view::npos)
            break;
        const auto last = line.find_first_of(" \t\r", first);
        if (last == std::string_view::npos) {
            tokens.push_back(line.substr(first));
            break;
        }
        tokens.push_back(line.substr(first, last - first));
        start = last + 1;
    }
    return tokens;
}

std::string to_lower_ascii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const unsigned char ch : input)
        out.push_back(static_cast<char>(std::tolower(ch)));
    return out;
}

std::string trim_copy(std::string_view input) {
    const auto first = input.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    const auto last = input.find_last_not_of(" \t\r\n");
    return std::string(input.substr(first, last - first + 1));
}

bool is_kicad_app_id(const std::string& lowered) {
    return lowered == "org.kicad.kicad" || lowered == "kicad" ||
           lowered == "org.kicad.eeschema" || lowered == "eeschema" ||
           lowered == "org.kicad.pcbnew" || lowered == "pcbnew";
}

bool app_ids_exact_match(const std::string& slotAppId,
                         const std::string& slotInitialAppId,
                         const std::string& candAppId,
                         const std::string& candInitialAppId) {
    const auto s1 = to_lower_ascii(slotAppId);
    const auto s2 = to_lower_ascii(slotInitialAppId);
    const auto c1 = to_lower_ascii(candAppId);
    const auto c2 = to_lower_ascii(candInitialAppId);
    auto nonEmptyEq = [](const std::string& a, const std::string& b) {
        return !a.empty() && !b.empty() && a == b;
    };
    return nonEmptyEq(s1, c1) || nonEmptyEq(s1, c2) || nonEmptyEq(s2, c1) || nonEmptyEq(s2, c2);
}

bool app_ids_match(const std::string& slotAppId,
                   const std::string& slotInitialAppId,
                   const std::string& candAppId,
                   const std::string& candInitialAppId) {
    if (app_ids_exact_match(slotAppId, slotInitialAppId, candAppId, candInitialAppId))
        return true;
    const auto s1 = to_lower_ascii(slotAppId);
    const auto s2 = to_lower_ascii(slotInitialAppId);
    const auto c1 = to_lower_ascii(candAppId);
    const auto c2 = to_lower_ascii(candInitialAppId);
    const bool slotIsKicad = is_kicad_app_id(s1) || is_kicad_app_id(s2);
    const bool candIsKicad = is_kicad_app_id(c1) || is_kicad_app_id(c2);
    return slotIsKicad && candIsKicad;
}

// Strip common trailing browser/app suffixes so title hints compare the actual
// document or page title rather than matching every window on "Mozilla Firefox".
std::string strip_common_app_suffix(std::string_view title) {
    static constexpr std::string_view kSuffixes[] = {
        " — Mozilla Firefox",
        " - Mozilla Firefox",
        " - Google Chrome",
        " - Chromium",
        " - Brave",
        " - Visual Studio Code",
        " — Visual Studio Code",
        " - Antigravity",
        " — Antigravity",
        " - Cursor",
        " — Cursor",
        " - Obsidian",
        " - WPS Office",
    };
    std::string trimmed = trim_copy(title);
    for (const auto suffix : kSuffixes) {
        if (trimmed.size() > suffix.size() &&
            std::string_view(trimmed).ends_with(suffix)) {
            trimmed.resize(trimmed.size() - suffix.size());
            return trim_copy(trimmed);
        }
    }
    return trimmed;
}

bool is_generic_placeholder_title(std::string_view title,
                                  std::string_view appId = {},
                                  std::string_view initialAppId = {}) {
    const auto lowered = to_lower_ascii(trim_copy(title));
    if (lowered.empty())
        return true;
    const auto core = to_lower_ascii(strip_common_app_suffix(title));
    if (core.empty())
        return true;

    const auto lowerApp = to_lower_ascii(trim_copy(appId));
    const auto lowerInitApp = to_lower_ascii(trim_copy(initialAppId));
    if ((!lowerApp.empty() && (lowered == lowerApp || core == lowerApp)) ||
        (!lowerInitApp.empty() && (lowered == lowerInitApp || core == lowerInitApp)))
        return true;

    if (core.starts_with("untitled [unsaved]"))
        return true;

    static constexpr std::string_view kPlaceholders[] = {
        "mozilla firefox",
        "firefox",
        "firefox nightly",
        "zen",
        "zen browser",
        "new tab",
        "untitled",
        "untitled [unsaved]",
        "chromium",
        "google chrome",
        "brave",
        "brave browser",
        "vivaldi",
        "microsoft edge",
        "about:blank",
        "loading...",
        "problem loading page",
        "server not found",
        "antigravity",
        "visual studio code",
        "code",
        "cursor",
        "obsidian",
        "wechat",
        "weixin",
        "wps office",
        "telegram",
        "discord",
        "spotify",
        "slack",
        "kicad",
        "kitty",
        "alacritty",
        "foot",
        "ghostty",
        "wezterm",
        "konsole",
    };
    for (const auto candidate : kPlaceholders) {
        if (lowered == candidate || core == candidate)
            return true;
    }
    return false;
}

MatchTier evaluate_title_match(const std::string& slotTitle,
                               const std::string& slotInitialTitle,
                               const std::string& slotAppId,
                               const std::string& slotInitialAppId,
                               const std::string& candTitle,
                               const std::string& candInitialTitle,
                               const std::string& candAppId,
                               const std::string& candInitialAppId) {
    const auto st = trim_copy(slotTitle);
    const auto sit = trim_copy(slotInitialTitle);
    const auto ct = trim_copy(candTitle);
    const auto cit = trim_copy(candInitialTitle);

    const bool slotTitleMeaningful = !is_generic_placeholder_title(st, slotAppId, slotInitialAppId);
    const bool candTitleMeaningful = !is_generic_placeholder_title(ct, candAppId, candInitialAppId);
    const bool candInitMeaningful = !is_generic_placeholder_title(cit, candAppId, candInitialAppId);

    if (candTitleMeaningful && slotTitleMeaningful && ct == st)
        return MatchTier::ExactTitle;

    // Only match on initialTitle when the saved window's initialTitle was itself
    // a distinguishing non-generic title (not a shared splash/app title superseded
    // by a real document/project title like "Antigravity" -> "Project X - Antigravity").
    const bool slotInitDistinguishing =
        !is_generic_placeholder_title(sit, slotAppId, slotInitialAppId) &&
        (!slotTitleMeaningful || st == sit);
    if (candInitMeaningful && slotInitDistinguishing && cit == sit)
        return MatchTier::ExactTitle;
    if (candTitleMeaningful && slotInitDistinguishing && ct == sit)
        return MatchTier::ExactTitle;

    const auto stCore = to_lower_ascii(strip_common_app_suffix(st));
    const auto ctCore = to_lower_ascii(strip_common_app_suffix(ct));
    if (candTitleMeaningful && slotTitleMeaningful &&
        !is_generic_placeholder_title(stCore, slotAppId, slotInitialAppId) &&
        !is_generic_placeholder_title(ctCore, candAppId, candInitialAppId)) {
        if (stCore == ctCore)
            return MatchTier::ExactTitle;
        if (stCore.size() >= 4 && ctCore.size() >= 4 &&
            (stCore.find(ctCore) != std::string::npos || ctCore.find(stCore) != std::string::npos))
            return MatchTier::TitleHint;
    }

    return MatchTier::None;
}

} // namespace

std::string serialize_session_json(const SessionDocument& doc) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"version\": " << doc.version << ",\n";
    out << "  \"activeKartaId\": " << doc.activeKartaId << ",\n";
    out << "  \"focusedMonitorName\": " << json_escape(doc.focusedMonitorName) << ",\n";
    out << "  \"focusedWorkspaceId\": " << doc.focusedWorkspaceId << ",\n";

    out << "  \"monitors\": [\n";
    for (size_t i = 0; i < doc.monitors.size(); ++i) {
        const auto& m = doc.monitors[i];
        out << "    {\"monitorId\": " << m.monitorId
            << ", \"name\": " << json_escape(m.name)
            << ", \"description\": " << json_escape(m.description)
            << ", \"x\": " << m.x
            << ", \"y\": " << m.y
            << ", \"w\": " << m.w
            << ", \"h\": " << m.h
            << ", \"scale\": " << format_double(m.scale) << '}'
            << (i + 1 < doc.monitors.size() ? ",\n" : "\n");
    }
    out << "  ],\n";

    out << "  \"kartas\": [\n";
    for (size_t i = 0; i < doc.kartas.size(); ++i) {
        const auto& k = doc.kartas[i];
        out << "    {\"kartaId\": " << k.kartaId
            << ", \"tileX\": " << k.tileX
            << ", \"tileY\": " << k.tileY
            << ", \"ephemeral\": " << (k.ephemeral ? "true" : "false")
            << ", \"members\": [";
        for (size_t j = 0; j < k.members.size(); ++j) {
            const auto& mem = k.members[j];
            if (j > 0)
                out << ", ";
            out << "{\"monitorId\": " << mem.monitorId
                << ", \"monitorName\": " << json_escape(mem.monitorName)
                << ", \"workspaceId\": " << mem.workspaceId
                << ", \"special\": " << (mem.special ? "true" : "false") << '}';
        }
        out << "]}" << (i + 1 < doc.kartas.size() ? ",\n" : "\n");
    }
    out << "  ],\n";

    out << "  \"workspaces\": [\n";
    for (size_t wi = 0; wi < doc.workspaces.size(); ++wi) {
        const auto& ws = doc.workspaces[wi];
        out << "    {\n";
        out << "      \"workspaceId\": " << ws.workspaceId << ",\n";
        out << "      \"activeLaneIndex\": " << ws.activeLaneIndex << ",\n";
        out << "      \"lanes\": [\n";
        for (size_t li = 0; li < ws.lanes.size(); ++li) {
            const auto& lane = ws.lanes[li];
            out << "        {\n";
            out << "          \"mode\": " << lane.mode << ",\n";
            out << "          \"ephemeral\": " << (lane.ephemeral ? "true" : "false") << ",\n";
            out << "          \"activeStackIndex\": " << lane.activeStackIndex << ",\n";
            out << "          \"stacks\": [\n";
            for (size_t si = 0; si < lane.stacks.size(); ++si) {
                const auto& st = lane.stacks[si];
                out << "            {\n";
                out << "              \"width\": " << st.width << ",\n";
                out << "              \"fullscreened\": " << (st.fullscreened ? "true" : "false") << ",\n";
                out << "              \"maximized\": " << (st.maximized ? "true" : "false") << ",\n";
                out << "              \"geom\": ";
                write_box_json(out, st.geom);
                out << ",\n";
                out << "              \"memGeom\": ";
                write_box_json(out, st.memGeom);
                out << ",\n";
                out << "              \"activeWindowIndex\": " << st.activeWindowIndex << ",\n";
                out << "              \"windows\": [\n";
                for (size_t wni = 0; wni < st.windows.size(); ++wni) {
                    const auto& w = st.windows[wni];
                    out << "                {\"slotId\": " << json_escape(w.slotId)
                        << ", \"stableKey\": " << static_cast<unsigned long long>(w.stableKey)
                        << ", \"pid\": " << w.pid
                        << ", \"appId\": " << json_escape(w.appId)
                        << ", \"initialAppId\": " << json_escape(w.initialAppId)
                        << ", \"title\": " << json_escape(w.title)
                        << ", \"initialTitle\": " << json_escape(w.initialTitle)
                        << ", \"heightMode\": " << w.heightMode
                        << ", \"geomY\": " << format_double(w.geomY)
                        << ", \"geomH\": " << format_double(w.geomH)
                        << ", \"memY\": " << format_double(w.memY)
                        << ", \"memH\": " << format_double(w.memH)
                        << ", \"marks\": ";
                    write_string_array_json(out, w.marks);
                    out << '}' << (wni + 1 < st.windows.size() ? ",\n" : "\n");
                }
                out << "              ]\n";
                out << "            }" << (si + 1 < lane.stacks.size() ? ",\n" : "\n");
            }
            out << "          ]\n";
            out << "        }" << (li + 1 < ws.lanes.size() ? ",\n" : "\n");
        }
        out << "      ]\n";
        out << "    }" << (wi + 1 < doc.workspaces.size() ? ",\n" : "\n");
    }
    out << "  ],\n";

    out << "  \"floatingWindows\": [\n";
    for (size_t fi = 0; fi < doc.floatingWindows.size(); ++fi) {
        const auto& fw = doc.floatingWindows[fi];
        out << "    {\"slotId\": " << json_escape(fw.slotId)
            << ", \"stableKey\": " << static_cast<unsigned long long>(fw.stableKey)
            << ", \"pid\": " << fw.pid
            << ", \"workspaceId\": " << fw.workspaceId
            << ", \"special\": " << (fw.special ? "true" : "false")
            << ", \"specialName\": " << json_escape(fw.specialName)
            << ", \"appId\": " << json_escape(fw.appId)
            << ", \"initialAppId\": " << json_escape(fw.initialAppId)
            << ", \"title\": " << json_escape(fw.title)
            << ", \"initialTitle\": " << json_escape(fw.initialTitle)
            << ", \"box\": ";
        write_box_json(out, fw.box);
        out << ", \"marks\": ";
        write_string_array_json(out, fw.marks);
        out << '}' << (fi + 1 < doc.floatingWindows.size() ? ",\n" : "\n");
    }
    out << "  ]\n";
    out << "}\n";
    return out.str();
}

std::string serialize_restore_plan(const SessionDocument& doc) {
    std::ostringstream out;
    out << "KARTA_SESSION_PLAN " << doc.version << '\n';
    out << "ACTIVE_KARTA " << doc.activeKartaId << '\n';
    out << "FOCUSED " << escape_field(doc.focusedMonitorName) << ' ' << doc.focusedWorkspaceId << '\n';

    for (const auto& k : doc.kartas) {
        out << "KARTA " << k.kartaId << ' ' << k.tileX << ' ' << k.tileY << ' '
            << (k.ephemeral ? 1 : 0) << '\n';
        for (const auto& m : k.members) {
            out << "MEMBER " << m.monitorId << ' ' << escape_field(m.monitorName) << ' '
                << m.workspaceId << ' ' << (m.special ? 1 : 0) << '\n';
        }
    }

    for (const auto& ws : doc.workspaces) {
        out << "WORKSPACE " << ws.workspaceId << ' ' << ws.activeLaneIndex << '\n';
        for (const auto& lane : ws.lanes) {
            out << "LANE " << lane.mode << ' ' << (lane.ephemeral ? 1 : 0) << ' '
                << lane.activeStackIndex << '\n';
            for (const auto& st : lane.stacks) {
                out << "STACK " << st.width << ' '
                    << (st.fullscreened ? 1 : 0) << ' '
                    << (st.maximized ? 1 : 0) << ' '
                    << format_double(st.geom.x) << ' ' << format_double(st.geom.y) << ' '
                    << format_double(st.geom.w) << ' ' << format_double(st.geom.h) << ' '
                    << format_double(st.memGeom.x) << ' ' << format_double(st.memGeom.y) << ' '
                    << format_double(st.memGeom.w) << ' ' << format_double(st.memGeom.h) << ' '
                    << st.activeWindowIndex << '\n';
                for (const auto& w : st.windows) {
                    out << "SLOT " << escape_field(w.slotId) << ' '
                        << escape_field(w.appId) << ' '
                        << escape_field(w.initialAppId) << ' '
                        << escape_field(w.title) << ' '
                        << escape_field(w.initialTitle) << ' '
                        << w.heightMode << ' '
                        << format_double(w.geomY) << ' ' << format_double(w.geomH) << ' '
                        << format_double(w.memY) << ' ' << format_double(w.memH) << '\n';
                    for (const auto& mark : w.marks)
                        out << "MARK " << escape_field(mark) << '\n';
                }
            }
        }
    }

    for (const auto& fw : doc.floatingWindows) {
        out << "FLOAT " << escape_field(fw.slotId) << ' '
            << fw.workspaceId << ' '
            << (fw.special ? 1 : 0) << ' '
            << escape_field(fw.specialName) << ' '
            << escape_field(fw.appId) << ' '
            << escape_field(fw.initialAppId) << ' '
            << escape_field(fw.title) << ' '
            << escape_field(fw.initialTitle) << ' '
            << format_double(fw.box.x) << ' ' << format_double(fw.box.y) << ' '
            << format_double(fw.box.w) << ' ' << format_double(fw.box.h) << '\n';
        for (const auto& mark : fw.marks)
            out << "MARK " << escape_field(mark) << '\n';
    }

    return out.str();
}

std::optional<SessionDocument> deserialize_restore_plan(std::string_view text) {
    SessionDocument doc;
    std::istringstream input{std::string(text)};
    std::string line;

    bool sawHeader = false;
    KartaEntry* currentKarta = nullptr;
    WorkspaceLayoutPlan* currentWs = nullptr;
    LaneSlot* currentLane = nullptr;
    StackSlot* currentStack = nullptr;
    std::vector<std::string>* currentMarks = nullptr;

    while (std::getline(input, line)) {
        const auto tokens = split_tokens(line);
        if (tokens.empty() || tokens[0].starts_with('#'))
            continue;

        if (tokens[0] == "KARTA_SESSION_PLAN") {
            if (tokens.size() != 2 || !parse_int_token(tokens[1], doc.version) ||
                doc.version != kFormatVersion)
                return std::nullopt;
            sawHeader = true;
            continue;
        }

        if (!sawHeader)
            return std::nullopt;

        if (tokens[0] == "ACTIVE_KARTA") {
            if (tokens.size() != 2 || !parse_int_token(tokens[1], doc.activeKartaId))
                return std::nullopt;
            continue;
        }

        if (tokens[0] == "FOCUSED") {
            if (tokens.size() != 3)
                return std::nullopt;
            const auto monName = unescape_field(tokens[1]);
            if (!monName || !parse_int_token(tokens[2], doc.focusedWorkspaceId))
                return std::nullopt;
            doc.focusedMonitorName = *monName;
            continue;
        }

        if (tokens[0] == "KARTA") {
            KartaEntry entry;
            if (tokens.size() != 5 ||
                !parse_int_token(tokens[1], entry.kartaId) ||
                !parse_int_token(tokens[2], entry.tileX) ||
                !parse_int_token(tokens[3], entry.tileY) ||
                !parse_bool_token(tokens[4], entry.ephemeral))
                return std::nullopt;
            doc.kartas.push_back(std::move(entry));
            currentKarta = &doc.kartas.back();
            currentMarks = nullptr;
            continue;
        }

        if (tokens[0] == "MEMBER") {
            if (!currentKarta || tokens.size() != 5)
                return std::nullopt;
            KartaMemberEntry member;
            const auto monName = unescape_field(tokens[2]);
            if (!monName ||
                !parse_int_token(tokens[1], member.monitorId) ||
                !parse_int_token(tokens[3], member.workspaceId) ||
                !parse_bool_token(tokens[4], member.special))
                return std::nullopt;
            member.monitorName = *monName;
            currentKarta->members.push_back(std::move(member));
            continue;
        }

        if (tokens[0] == "WORKSPACE") {
            WorkspaceLayoutPlan ws;
            unsigned long long activeLane = 0;
            if (tokens.size() != 3 ||
                !parse_int_token(tokens[1], ws.workspaceId) ||
                !parse_int_token(tokens[2], activeLane))
                return std::nullopt;
            ws.activeLaneIndex = static_cast<size_t>(activeLane);
            doc.workspaces.push_back(std::move(ws));
            currentWs = &doc.workspaces.back();
            currentLane = nullptr;
            currentStack = nullptr;
            currentMarks = nullptr;
            continue;
        }

        if (tokens[0] == "LANE") {
            if (!currentWs || tokens.size() != 4)
                return std::nullopt;
            LaneSlot lane;
            unsigned long long activeStack = 0;
            if (!parse_int_token(tokens[1], lane.mode) ||
                !parse_bool_token(tokens[2], lane.ephemeral) ||
                !parse_int_token(tokens[3], activeStack))
                return std::nullopt;
            lane.activeStackIndex = static_cast<size_t>(activeStack);
            currentWs->lanes.push_back(std::move(lane));
            currentLane = &currentWs->lanes.back();
            currentStack = nullptr;
            currentMarks = nullptr;
            continue;
        }

        if (tokens[0] == "STACK") {
            if (!currentLane || tokens.size() != 13)
                return std::nullopt;
            StackSlot st;
            unsigned long long activeWin = 0;
            if (!parse_int_token(tokens[1], st.width) ||
                !parse_bool_token(tokens[2], st.fullscreened) ||
                !parse_bool_token(tokens[3], st.maximized) ||
                !parse_double_token(tokens[4], st.geom.x) ||
                !parse_double_token(tokens[5], st.geom.y) ||
                !parse_double_token(tokens[6], st.geom.w) ||
                !parse_double_token(tokens[7], st.geom.h) ||
                !parse_double_token(tokens[8], st.memGeom.x) ||
                !parse_double_token(tokens[9], st.memGeom.y) ||
                !parse_double_token(tokens[10], st.memGeom.w) ||
                !parse_double_token(tokens[11], st.memGeom.h) ||
                !parse_int_token(tokens[12], activeWin))
                return std::nullopt;
            st.activeWindowIndex = static_cast<size_t>(activeWin);
            currentLane->stacks.push_back(std::move(st));
            currentStack = &currentLane->stacks.back();
            currentMarks = nullptr;
            continue;
        }

        if (tokens[0] == "SLOT") {
            if (!currentStack || tokens.size() != 11)
                return std::nullopt;
            WindowSlot slot;
            const auto slotId = unescape_field(tokens[1]);
            const auto appId = unescape_field(tokens[2]);
            const auto initialAppId = unescape_field(tokens[3]);
            const auto title = unescape_field(tokens[4]);
            const auto initialTitle = unescape_field(tokens[5]);
            if (!slotId || slotId->empty() || !appId || !initialAppId || !title || !initialTitle ||
                !parse_int_token(tokens[6], slot.heightMode) ||
                !parse_double_token(tokens[7], slot.geomY) ||
                !parse_double_token(tokens[8], slot.geomH) ||
                !parse_double_token(tokens[9], slot.memY) ||
                !parse_double_token(tokens[10], slot.memH))
                return std::nullopt;
            slot.slotId = *slotId;
            slot.appId = *appId;
            slot.initialAppId = *initialAppId;
            slot.title = *title;
            slot.initialTitle = *initialTitle;
            currentStack->windows.push_back(std::move(slot));
            currentMarks = &currentStack->windows.back().marks;
            continue;
        }

        if (tokens[0] == "FLOAT") {
            if (tokens.size() != 13)
                return std::nullopt;
            FloatingWindowSlot fw;
            const auto slotId = unescape_field(tokens[1]);
            const auto specialName = unescape_field(tokens[4]);
            const auto appId = unescape_field(tokens[5]);
            const auto initialAppId = unescape_field(tokens[6]);
            const auto title = unescape_field(tokens[7]);
            const auto initialTitle = unescape_field(tokens[8]);
            if (!slotId || slotId->empty() || !specialName || !appId || !initialAppId || !title || !initialTitle ||
                !parse_int_token(tokens[2], fw.workspaceId) ||
                !parse_bool_token(tokens[3], fw.special) ||
                !parse_double_token(tokens[9], fw.box.x) ||
                !parse_double_token(tokens[10], fw.box.y) ||
                !parse_double_token(tokens[11], fw.box.w) ||
                !parse_double_token(tokens[12], fw.box.h))
                return std::nullopt;
            fw.slotId = *slotId;
            fw.specialName = *specialName;
            fw.appId = *appId;
            fw.initialAppId = *initialAppId;
            fw.title = *title;
            fw.initialTitle = *initialTitle;
            doc.floatingWindows.push_back(std::move(fw));
            currentMarks = &doc.floatingWindows.back().marks;
            continue;
        }

        if (tokens[0] == "MARK") {
            if (!currentMarks || tokens.size() != 2)
                return std::nullopt;
            const auto mark = unescape_field(tokens[1]);
            if (!mark || mark->empty())
                return std::nullopt;
            currentMarks->push_back(*mark);
            continue;
        }

        return std::nullopt;
    }

    if (!sawHeader)
        return std::nullopt;
    return doc;
}

MonitorRemapResult remap_kartas_to_monitors(const SessionDocument&          plan,
                                            const std::vector<MonitorInfo>& liveMonitors) {
    MonitorRemapResult result;
    result.repository.version = KartaRepoSnapshot::kFormatVersion;
    result.repository.activeKartaId = plan.activeKartaId;

    std::vector<int> liveMonitorIds;
    liveMonitorIds.reserve(liveMonitors.size());
    std::unordered_map<std::string, int> liveByName;
    std::unordered_set<int> liveIdSet;
    for (const auto& mon : liveMonitors) {
        liveMonitorIds.push_back(mon.monitorId);
        liveIdSet.insert(mon.monitorId);
        if (!mon.name.empty())
            liveByName[mon.name] = mon.monitorId;
    }
    std::sort(liveMonitorIds.begin(), liveMonitorIds.end());
    const int primaryMonitorId = liveMonitorIds.empty() ? -1 : liveMonitorIds.front();

    if (!plan.focusedMonitorName.empty()) {
        if (const auto it = liveByName.find(plan.focusedMonitorName); it != liveByName.end())
            result.focusedMonitorId = it->second;
    }
    if (result.focusedMonitorId < 0)
        result.focusedMonitorId = primaryMonitorId;

    int maxWsId = 0;
    for (const auto& k : plan.kartas) {
        for (const auto& m : k.members)
            maxWsId = std::max(maxWsId, m.workspaceId);
    }
    for (const auto& ws : plan.workspaces)
        maxWsId = std::max(maxWsId, ws.workspaceId);

    for (const auto& k : plan.kartas) {
        KartaRepoSnapshot::KartaWorkspaceSnapshot mapped;
        mapped.kartaId = k.kartaId;
        mapped.tileX = k.tileX;
        mapped.tileY = k.tileY;
        mapped.ephemeral = k.ephemeral;

        std::unordered_set<int> usedLiveMonitors;
        // Pass 1: resolve by exact monitor name.
        std::vector<std::optional<int>> resolvedMonitor(k.members.size(), std::nullopt);
        for (size_t i = 0; i < k.members.size(); ++i) {
            const auto& m = k.members[i];
            if (m.special || m.monitorName.empty())
                continue;
            const auto it = liveByName.find(m.monitorName);
            if (it != liveByName.end() && usedLiveMonitors.insert(it->second).second)
                resolvedMonitor[i] = it->second;
        }
        // Pass 2: resolve remaining by exact monitorId if connected & unclaimed.
        for (size_t i = 0; i < k.members.size(); ++i) {
            if (resolvedMonitor[i] || k.members[i].special)
                continue;
            const int oldId = k.members[i].monitorId;
            if (liveIdSet.contains(oldId) && usedLiveMonitors.insert(oldId).second)
                resolvedMonitor[i] = oldId;
        }
        // Pass 3: resolve remaining onto any unclaimed connected monitor.
        for (size_t i = 0; i < k.members.size(); ++i) {
            if (resolvedMonitor[i] || k.members[i].special)
                continue;
            for (const int liveId : liveMonitorIds) {
                if (usedLiveMonitors.insert(liveId).second) {
                    resolvedMonitor[i] = liveId;
                    break;
                }
            }
        }

        for (size_t i = 0; i < k.members.size(); ++i) {
            const auto& m = k.members[i];
            if (m.special)
                continue;
            const int mappedMonitorId = resolvedMonitor[i].value_or(m.monitorId);
            mapped.members.push_back({
                .monitorId = mappedMonitorId,
                .workspaceId = m.workspaceId,
                .special = false,
            });
            // Even if a saved monitor is disconnected, map its workspace onto a
            // connected monitor so launched windows never disappear.
            const int effectiveLiveMonitor = resolvedMonitor[i].value_or(primaryMonitorId);
            if (effectiveLiveMonitor >= 0 && m.workspaceId > 0)
                result.workspaceToMonitorId[m.workspaceId] = effectiveLiveMonitor;
        }

        if (!liveMonitorIds.empty()) {
            KartaRepoSnapshot::fill_monitor_members(mapped, liveMonitorIds, ++maxWsId);
            for (const auto& mem : mapped.members) {
                maxWsId = std::max(maxWsId, mem.workspaceId);
                if (!mem.special && mem.workspaceId > 0 && liveIdSet.contains(mem.monitorId))
                    result.workspaceToMonitorId.try_emplace(mem.workspaceId, mem.monitorId);
            }
        }
        result.repository.kartas.push_back(std::move(mapped));
    }

    if (!result.repository.kartas.empty()) {
        const bool hasActive = std::any_of(result.repository.kartas.begin(), result.repository.kartas.end(), [&](const auto& k) {
            return k.kartaId == result.repository.activeKartaId;
        });
        if (!hasActive)
            result.repository.activeKartaId = result.repository.kartas.front().kartaId;

        KartaRepoSnapshot::make_members_exclusive(result.repository, result.repository.activeKartaId, maxWsId + 1);
        for (const auto& k : result.repository.kartas) {
            for (const auto& mem : k.members) {
                if (!mem.special && mem.workspaceId > 0 && liveIdSet.contains(mem.monitorId))
                    result.workspaceToMonitorId[mem.workspaceId] = mem.monitorId;
            }
        }
    }

    for (const auto& ws : plan.workspaces) {
        if (ws.workspaceId > 0 && primaryMonitorId >= 0)
            result.workspaceToMonitorId.try_emplace(ws.workspaceId, primaryMonitorId);
    }
    for (const auto& fw : plan.floatingWindows) {
        if (!fw.special && fw.workspaceId > 0 && primaryMonitorId >= 0)
            result.workspaceToMonitorId.try_emplace(fw.workspaceId, primaryMonitorId);
    }

    return result;
}

void PendingRestoreState::start(SessionDocument plan, std::unordered_map<int, int> workspaceToMonitorId) {
    clear();
    active_ = true;
    plan_ = std::move(plan);
    workspaceToMonitorId_ = std::move(workspaceToMonitorId);

    for (const auto& ws : plan_.workspaces) {
        for (const auto& lane : ws.lanes) {
            for (const auto& stack : lane.stacks) {
                for (const auto& win : stack.windows) {
                    if (win.slotId.empty() || slotIndexById_.contains(win.slotId))
                        continue;
                    slotIndexById_.emplace(win.slotId, flatSlots_.size());
                    flatSlots_.push_back({
                        .slotId = win.slotId,
                        .workspaceId = ws.workspaceId,
                        .floating = false,
                        .special = false,
                        .specialName = {},
                        .appId = win.appId,
                        .initialAppId = win.initialAppId,
                        .title = win.title,
                        .initialTitle = win.initialTitle,
                        .floatingBox = {},
                        .marks = win.marks,
                    });
                }
            }
        }
    }

    for (const auto& fw : plan_.floatingWindows) {
        if (fw.slotId.empty() || slotIndexById_.contains(fw.slotId))
            continue;
        slotIndexById_.emplace(fw.slotId, flatSlots_.size());
        flatSlots_.push_back({
            .slotId = fw.slotId,
            .workspaceId = fw.workspaceId,
            .floating = true,
            .special = fw.special,
            .specialName = fw.specialName,
            .appId = fw.appId,
            .initialAppId = fw.initialAppId,
            .title = fw.title,
            .initialTitle = fw.initialTitle,
            .floatingBox = fw.box,
            .marks = fw.marks,
        });
    }
}

void PendingRestoreState::clear() {
    active_ = false;
    plan_ = {};
    workspaceToMonitorId_.clear();
    flatSlots_.clear();
    slotIndexById_.clear();
    claimBySlotId_.clear();
    slotIdByWindowKey_.clear();
    touchedWorkspaces_.clear();
}

RestoreProgress PendingRestoreState::progress() const {
    return {
        .active = active_,
        .matchedSlots = claimBySlotId_.size(),
        .totalSlots = flatSlots_.size(),
    };
}

std::vector<std::string> PendingRestoreState::unmatched_slot_ids() const {
    std::vector<std::string> missing;
    if (!active_)
        return missing;
    missing.reserve(flatSlots_.size() > claimBySlotId_.size() ? flatSlots_.size() - claimBySlotId_.size() : 0);
    for (const auto& slot : flatSlots_) {
        if (!claimBySlotId_.contains(slot.slotId))
            missing.push_back(slot.slotId);
    }
    return missing;
}

int PendingRestoreState::target_monitor_for_workspace(int workspaceId) const {
    if (const auto it = workspaceToMonitorId_.find(workspaceId); it != workspaceToMonitorId_.end())
        return it->second;
    return -1;
}

const PendingRestoreState::FlatSlot* PendingRestoreState::find_slot(const std::string& slotId) const {
    const auto it = slotIndexById_.find(slotId);
    if (it == slotIndexById_.end())
        return nullptr;
    return &flatSlots_[it->second];
}

SlotAssignment PendingRestoreState::make_assignment(const FlatSlot& slot, MatchTier tier) const {
    return {
        .slotId = slot.slotId,
        .workspaceId = slot.workspaceId,
        .targetMonitorId = target_monitor_for_workspace(slot.workspaceId),
        .floating = slot.floating,
        .special = slot.special,
        .specialName = slot.specialName,
        .floatingBox = slot.floatingBox,
        .marks = slot.marks,
        .tier = tier,
    };
}

std::optional<SlotAssignment> PendingRestoreState::match_window(const WindowCandidate& candidate) {
    if (!active_ || candidate.windowKey == 0)
        return std::nullopt;

    if (const auto existing = slotIdByWindowKey_.find(candidate.windowKey); existing != slotIdByWindowKey_.end()) {
        if (const auto* slot = find_slot(existing->second)) {
            const auto claimIt = claimBySlotId_.find(existing->second);
            const auto tier = claimIt != claimBySlotId_.end() ? claimIt->second.tier : MatchTier::AppIdFallback;
            return make_assignment(*slot, tier);
        }
    }

    // Tier 1: exact KARTA_RESTORE_TOKEN environment tag.
    // Never let a modal/transient/floating dialog steal a tiled main-window slot;
    // the runtime controller will co-locate the dialog on the slot's workspace instead.
    if (!candidate.restoreToken.empty()) {
        if (const auto* slot = find_slot(candidate.restoreToken)) {
            if (!slot->floating && candidate.dialogLike)
                return std::nullopt;
            const auto existingClaim = claimBySlotId_.find(slot->slotId);
            if (existingClaim == claimBySlotId_.end()) {
                claimBySlotId_[slot->slotId] = {.windowKey = candidate.windowKey, .tier = MatchTier::Token};
                slotIdByWindowKey_[candidate.windowKey] = slot->slotId;
                if (!slot->floating && !slot->special)
                    touchedWorkspaces_.insert(slot->workspaceId);
                return make_assignment(*slot, MatchTier::Token);
            }
        }
    }

    // Tiers 2..4: match unclaimed slot by appId + title specificity, floating
    // compatibility, and workspace affinity.
    const FlatSlot* bestSlot = nullptr;
    MatchTier bestTier = MatchTier::None;
    int bestScore = -1;

    for (const auto& slot : flatSlots_) {
        if (claimBySlotId_.contains(slot.slotId))
            continue;
        if (!slot.floating && candidate.dialogLike)
            continue;
        if (!app_ids_match(slot.appId, slot.initialAppId, candidate.appId, candidate.initialAppId))
            continue;

        const auto titleTier = evaluate_title_match(
            slot.title, slot.initialTitle, slot.appId, slot.initialAppId,
            candidate.title, candidate.initialTitle, candidate.appId, candidate.initialAppId);
        const MatchTier tier = titleTier != MatchTier::None ? titleTier : MatchTier::AppIdFallback;

        int score = static_cast<int>(tier) * 100;
        if (slot.floating == candidate.floating)
            score += 20;
        if (app_ids_exact_match(slot.appId, slot.initialAppId, candidate.appId, candidate.initialAppId))
            score += 15;
        if (candidate.currentWorkspaceId > 0 && slot.workspaceId == candidate.currentWorkspaceId)
            score += 5;

        if (score > bestScore) {
            bestScore = score;
            bestTier = tier;
            bestSlot = &slot;
        }
    }

    if (!bestSlot)
        return std::nullopt;

    claimBySlotId_[bestSlot->slotId] = {.windowKey = candidate.windowKey, .tier = bestTier};
    slotIdByWindowKey_[candidate.windowKey] = bestSlot->slotId;
    if (!bestSlot->floating && !bestSlot->special)
        touchedWorkspaces_.insert(bestSlot->workspaceId);
    return make_assignment(*bestSlot, bestTier);
}

std::vector<TitleRematchEntry> PendingRestoreState::match_window_with_rehome(const WindowCandidate& candidate) {
    if (!active_ || candidate.windowKey == 0)
        return {};

    if (const auto existing = slotIdByWindowKey_.find(candidate.windowKey); existing != slotIdByWindowKey_.end()) {
        if (const auto* slot = find_slot(existing->second)) {
            const auto claimIt = claimBySlotId_.find(existing->second);
            const auto tier = claimIt != claimBySlotId_.end() ? claimIt->second.tier : MatchTier::AppIdFallback;
            return {{
                .windowKey = candidate.windowKey,
                .previousWorkspaceId = candidate.currentWorkspaceId,
                .assignment = make_assignment(*slot, tier),
            }};
        }
    }

    // Tier 1: exact KARTA_RESTORE_TOKEN can reclaim its slot if a weaker
    // tentative (non-token) occupant previously claimed it.
    if (!candidate.restoreToken.empty()) {
        if (const auto* slot = find_slot(candidate.restoreToken)) {
            if (!slot->floating && candidate.dialogLike)
                return {};
            const auto existingClaim = claimBySlotId_.find(slot->slotId);
            if (existingClaim == claimBySlotId_.end()) {
                claimBySlotId_[slot->slotId] = {.windowKey = candidate.windowKey, .tier = MatchTier::Token};
                slotIdByWindowKey_[candidate.windowKey] = slot->slotId;
                if (!slot->floating && !slot->special)
                    touchedWorkspaces_.insert(slot->workspaceId);
                return {{
                    .windowKey = candidate.windowKey,
                    .previousWorkspaceId = candidate.currentWorkspaceId,
                    .assignment = make_assignment(*slot, MatchTier::Token),
                }};
            }
            if (existingClaim->second.tier < MatchTier::Token) {
                const uintptr_t displacedKey = existingClaim->second.windowKey;
                const int displacedOldWs = slot->workspaceId;

                claimBySlotId_[slot->slotId] = {.windowKey = candidate.windowKey, .tier = MatchTier::Token};
                slotIdByWindowKey_.erase(displacedKey);
                slotIdByWindowKey_[candidate.windowKey] = slot->slotId;
                if (!slot->floating && !slot->special)
                    touchedWorkspaces_.insert(slot->workspaceId);

                std::vector<TitleRematchEntry> changes;
                changes.push_back({
                    .windowKey = candidate.windowKey,
                    .previousWorkspaceId = candidate.currentWorkspaceId,
                    .assignment = make_assignment(*slot, MatchTier::Token),
                });

                // Relocate the displaced tentative window into an unclaimed compatible slot if one exists.
                for (const auto& altSlot : flatSlots_) {
                    if (claimBySlotId_.contains(altSlot.slotId))
                        continue;
                    if (altSlot.floating != slot->floating)
                        continue;
                    if (!app_ids_match(altSlot.appId, altSlot.initialAppId, slot->appId, slot->initialAppId))
                        continue;
                    claimBySlotId_[altSlot.slotId] = {.windowKey = displacedKey, .tier = MatchTier::AppIdFallback};
                    slotIdByWindowKey_[displacedKey] = altSlot.slotId;
                    if (!altSlot.floating && !altSlot.special)
                        touchedWorkspaces_.insert(altSlot.workspaceId);
                    changes.push_back({
                        .windowKey = displacedKey,
                        .previousWorkspaceId = displacedOldWs,
                        .assignment = make_assignment(altSlot, MatchTier::AppIdFallback),
                    });
                    break;
                }
                return changes;
            }
        }
    }

    const auto assigned = match_window(candidate);
    if (!assigned)
        return {};

    // If a window arrives already carrying its final non-generic title (e.g.
    // Electron/IDE or fast-loading browser window) and landed in a fallback slot
    // because an earlier placeholder window tentatively took its real slot,
    // immediately swap before moving so it goes straight to its true workspace
    // even if it never emits another title-change event.
    if (assigned->tier < MatchTier::ExactTitle &&
        !is_generic_placeholder_title(candidate.title, candidate.appId, candidate.initialAppId)) {
        auto rematched = rematch_on_title_change(candidate);
        if (!rematched.empty()) {
            for (auto& entry : rematched) {
                if (entry.windowKey == candidate.windowKey)
                    entry.previousWorkspaceId = candidate.currentWorkspaceId;
            }
            return rematched;
        }
    }

    return {{
        .windowKey = candidate.windowKey,
        .previousWorkspaceId = candidate.currentWorkspaceId,
        .assignment = *assigned,
    }};
}

std::optional<SlotAssignment> PendingRestoreState::dialog_target_for_token(const std::string& restoreToken) const {
    if (!active_ || restoreToken.empty())
        return std::nullopt;
    const auto* slot = find_slot(restoreToken);
    if (!slot)
        return std::nullopt;
    auto target = make_assignment(*slot, MatchTier::Token);
    target.floating = true;
    target.floatingBox = {};
    target.marks.clear();
    return target;
}

std::vector<TitleRematchEntry> PendingRestoreState::rematch_on_title_change(const WindowCandidate& candidate) {
    if (!active_ || candidate.windowKey == 0 ||
        is_generic_placeholder_title(candidate.title, candidate.appId, candidate.initialAppId))
        return {};

    const auto existingIt = slotIdByWindowKey_.find(candidate.windowKey);
    if (existingIt == slotIdByWindowKey_.end()) {
        // Window wasn't matched at open time (e.g., delayed appID/title); try matching now.
        return match_window_with_rehome(candidate);
    }

    const std::string currentSlotId = existingIt->second;
    const auto* currentSlot = find_slot(currentSlotId);
    const auto currentClaimIt = claimBySlotId_.find(currentSlotId);
    if (!currentSlot || currentClaimIt == claimBySlotId_.end())
        return {};

    // Never override token-locked or exact-title-locked assignments.
    if (currentClaimIt->second.tier >= MatchTier::ExactTitle)
        return {};

    // Check if the window already matches its current slot by title — upgrade its tier in place!
    const auto currentTitleMatch = evaluate_title_match(
        currentSlot->title, currentSlot->initialTitle, currentSlot->appId, currentSlot->initialAppId,
        candidate.title, candidate.initialTitle, candidate.appId, candidate.initialAppId);
    if (currentTitleMatch == MatchTier::ExactTitle) {
        currentClaimIt->second.tier = MatchTier::ExactTitle;
        return {};
    }

    // Look for a strictly better slot of the same appId that is either unclaimed
    // or occupied at a strictly weaker (< ExactTitle) tier.
    const FlatSlot* targetSlot = nullptr;
    MatchTier targetTier = currentTitleMatch;
    int bestScore = static_cast<int>(currentTitleMatch) * 100 + 1;

    for (const auto& slot : flatSlots_) {
        if (slot.slotId == currentSlotId)
            continue;
        if (!slot.floating && candidate.dialogLike)
            continue;
        if (!app_ids_match(slot.appId, slot.initialAppId, candidate.appId, candidate.initialAppId))
            continue;

        const auto titleTier = evaluate_title_match(
            slot.title, slot.initialTitle, slot.appId, slot.initialAppId,
            candidate.title, candidate.initialTitle, candidate.appId, candidate.initialAppId);
        if (titleTier <= currentTitleMatch)
            continue;

        const auto claimIt = claimBySlotId_.find(slot.slotId);
        const bool isClaimed = claimIt != claimBySlotId_.end();
        if (isClaimed && (claimIt->second.tier >= MatchTier::ExactTitle || titleTier <= claimIt->second.tier))
            continue;

        int score = static_cast<int>(titleTier) * 100;
        if (!isClaimed)
            score += 30; // Prefer unclaimed slots over swapping.
        if (slot.floating == candidate.floating)
            score += 10;
        if (app_ids_exact_match(slot.appId, slot.initialAppId, candidate.appId, candidate.initialAppId))
            score += 5;

        if (score > bestScore) {
            bestScore = score;
            targetTier = titleTier;
            targetSlot = &slot;
        }
    }

    if (!targetSlot) {
        if (currentTitleMatch > currentClaimIt->second.tier)
            currentClaimIt->second.tier = currentTitleMatch;
        return {};
    }

    std::vector<TitleRematchEntry> changes;
    const int oldWs = currentSlot->workspaceId;
    const int newWs = targetSlot->workspaceId;
    const auto targetClaimIt = claimBySlotId_.find(targetSlot->slotId);

    if (targetClaimIt == claimBySlotId_.end()) {
        // Move claim cleanly to unclaimed target slot.
        claimBySlotId_.erase(currentSlotId);
        claimBySlotId_[targetSlot->slotId] = {.windowKey = candidate.windowKey, .tier = targetTier};
        slotIdByWindowKey_[candidate.windowKey] = targetSlot->slotId;
        if (!targetSlot->floating && !targetSlot->special)
            touchedWorkspaces_.insert(newWs);
        if (!currentSlot->floating && !currentSlot->special)
            touchedWorkspaces_.insert(oldWs);
        changes.push_back({
            .windowKey = candidate.windowKey,
            .previousWorkspaceId = oldWs,
            .assignment = make_assignment(*targetSlot, targetTier),
        });
    } else {
        // Swap tentatively placed window in targetSlot back into currentSlot.
        // Demote displaced occupant to AppIdFallback on its new fallback slot so
        // it never carries a stale TitleHint from targetSlot.
        const uintptr_t displacedKey = targetClaimIt->second.windowKey;
        const MatchTier displacedTier = MatchTier::AppIdFallback;

        claimBySlotId_[targetSlot->slotId] = {.windowKey = candidate.windowKey, .tier = targetTier};
        claimBySlotId_[currentSlotId] = {.windowKey = displacedKey, .tier = displacedTier};
        slotIdByWindowKey_[candidate.windowKey] = targetSlot->slotId;
        slotIdByWindowKey_[displacedKey] = currentSlotId;

        if (!targetSlot->floating && !targetSlot->special)
            touchedWorkspaces_.insert(newWs);
        if (!currentSlot->floating && !currentSlot->special)
            touchedWorkspaces_.insert(oldWs);

        changes.push_back({
            .windowKey = candidate.windowKey,
            .previousWorkspaceId = oldWs,
            .assignment = make_assignment(*targetSlot, targetTier),
        });
        changes.push_back({
            .windowKey = displacedKey,
            .previousWorkspaceId = newWs,
            .assignment = make_assignment(*currentSlot, displacedTier),
        });
    }

    return changes;
}

void PendingRestoreState::forget_window(uintptr_t windowKey) {
    const auto it = slotIdByWindowKey_.find(windowKey);
    if (it == slotIdByWindowKey_.end())
        return;
    claimBySlotId_.erase(it->second);
    slotIdByWindowKey_.erase(it);
}

std::optional<KartaLayoutSnapshot::KartaSnapshot>
PendingRestoreState::project_workspace_snapshot(int                                  workspaceId,
                                                const std::unordered_set<uintptr_t>& liveWindowKeys) const {
    if (!active_)
        return std::nullopt;

    const auto wsIt = std::find_if(plan_.workspaces.begin(), plan_.workspaces.end(), [&](const auto& ws) {
        return ws.workspaceId == workspaceId;
    });
    if (wsIt == plan_.workspaces.end())
        return std::nullopt;

    KartaLayoutSnapshot::KartaSnapshot snapshot;
    snapshot.stableWindowKeys = true;
    snapshot.workspaceId = workspaceId;

    bool foundActiveLane = false;
    for (size_t li = 0; li < wsIt->lanes.size(); ++li) {
        const auto& lanePlan = wsIt->lanes[li];
        KartaLayoutSnapshot::LaneSnapshot laneSnap;
        laneSnap.mode = lanePlan.mode;
        laneSnap.ephemeral = lanePlan.ephemeral;

        bool foundActiveStack = false;
        for (size_t si = 0; si < lanePlan.stacks.size(); ++si) {
            const auto& stackPlan = lanePlan.stacks[si];
            KartaLayoutSnapshot::StackSnapshot stackSnap;
            stackSnap.width = stackPlan.width;
            stackSnap.fullscreened = stackPlan.fullscreened;
            stackSnap.geom = stackPlan.geom;
            stackSnap.memGeom = stackPlan.memGeom;

            uintptr_t preferredActiveKey = 0;
            for (size_t wi = 0; wi < stackPlan.windows.size(); ++wi) {
                const auto& winPlan = stackPlan.windows[wi];
                const auto claimIt = claimBySlotId_.find(winPlan.slotId);
                if (claimIt == claimBySlotId_.end())
                    continue;
                const uintptr_t liveKey = claimIt->second.windowKey;
                if (!liveWindowKeys.contains(liveKey))
                    continue;

                stackSnap.windows.push_back({
                    .key = liveKey,
                    .geomY = winPlan.geomY,
                    .geomH = winPlan.geomH,
                    .memY = winPlan.memY,
                    .memH = winPlan.memH,
                });
                if (wi == stackPlan.activeWindowIndex)
                    preferredActiveKey = liveKey;
            }

            if (stackSnap.windows.empty())
                continue;

            stackSnap.activeWindowKey = preferredActiveKey != 0
                ? preferredActiveKey
                : stackSnap.windows.front().key;

            if (si == lanePlan.activeStackIndex) {
                laneSnap.activeStackIndex = laneSnap.stacks.size();
                foundActiveStack = true;
            }
            laneSnap.stacks.push_back(std::move(stackSnap));
        }

        if (laneSnap.stacks.empty())
            continue;

        if (!foundActiveStack)
            laneSnap.activeStackIndex = 0;

        if (li == wsIt->activeLaneIndex) {
            snapshot.activeLaneIndex = snapshot.lanes.size();
            foundActiveLane = true;
        }
        snapshot.lanes.push_back(std::move(laneSnap));
    }

    if (snapshot.lanes.empty())
        return std::nullopt;

    if (!foundActiveLane)
        snapshot.activeLaneIndex = 0;
    return snapshot;
}

} // namespace KartaSession
