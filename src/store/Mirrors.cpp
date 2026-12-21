#include "store/Mirrors.h"

#include <algorithm>
#include <cctype>

namespace
{
struct Reader
{
    std::string_view text;
    size_t at = 0;

    void skipSpace()
    {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' || text[at] == '\n'))
            ++at;
    }

    bool take(char c)
    {
        skipSpace();
        if (at >= text.size() || text[at] != c) return false;
        ++at;
        return true;
    }

    // Host names and paths need no escapes: a backslash is refused.
    std::optional<std::string_view> string()
    {
        if (!take('"')) return std::nullopt;
        const size_t end = text.find('"', at);
        if (end == std::string_view::npos) return std::nullopt;
        const std::string_view value = text.substr(at, end - at);
        if (value.find('\\') != std::string_view::npos) return std::nullopt;
        at = end + 1;
        return value;
    }

    // Positions the reader at the value of {"result": ...}.
    bool result()
    {
        return take('{') && string() == std::optional<std::string_view>("result") && take(':');
    }

    bool finish() { return take('}') && (skipSpace(), at == text.size()); }
};

// The session cookie goes to every server, so only archive.org hosts qualify.
bool isHost(std::string_view s)
{
    const std::string_view domain = ".archive.org";
    if (s.size() <= domain.size() || s.substr(s.size() - domain.size()) != domain) return false;
    for (const char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return false;
    return true;
}

bool isPath(std::string_view s)
{
    if (s.size() < 2 || s[0] != '/') return false;
    for (const char c : s)
        if (c <= ' ' || c == '"' || c == '?' || c == '#') return false;
    return true;
}
}

namespace Mirrors
{
std::optional<std::vector<Server>> parseServers(std::string_view reply)
{
    Reader r{reply};
    if (!r.result() || !r.take('[')) return std::nullopt;
    std::vector<Server> servers;
    if (!r.take(']')) {
        do {
            const auto host = r.string();
            if (!host || !isHost(*host)) return std::nullopt;
            servers.push_back({std::string(*host)});
        } while (r.take(','));
        if (!r.take(']')) return std::nullopt;
    }
    if (!r.finish()) return std::nullopt;
    return servers;
}

std::optional<ItemDir> parseDir(std::string_view reply)
{
    Reader r{reply};
    if (!r.result()) return std::nullopt;
    const auto path = r.string();
    if (!path || !isPath(*path) || !r.finish()) return std::nullopt;
    return ItemDir{std::string(*path)};
}

std::vector<std::string> urls(const std::string& redirect, const Item& item, const std::vector<Server>& servers,
                              const ItemDir& dir)
{
    std::vector<std::string> out{redirect};
    // The redirect is "http(s)://<host>/<n>/items/<item>/<file>"; <n> differs between servers.
    const size_t scheme = redirect.find("://");
    if (scheme == std::string::npos) return out;
    const size_t pathStart = redirect.find('/', scheme + 3);
    if (pathStart == std::string::npos) return out;
    const std::string marker = "/items/" + item.id + "/";
    const size_t itemAt = redirect.find(marker, pathStart);
    if (itemAt == std::string::npos) return out;
    const std::string redirectHost = redirect.substr(scheme + 3, pathStart - scheme - 3);
    const std::string file = redirect.substr(itemAt + marker.size() - 1);   // "/<file>"
    for (const Server& server : servers)
        if (server.host != redirectHost) out.push_back("http://" + server.host + dir.path + file);
    return out;
}

std::optional<std::string> secureFallback(const std::string& url, const std::string& location)
{
    const std::string plain = "http://";
    if (url.compare(0, plain.size(), plain) != 0) return std::nullopt;
    if (location != "https://" + url.substr(plain.size())) return std::nullopt;
    return location;
}

bool secure(const std::string& url)
{
    const std::string_view scheme = "https://";
    return url.size() >= scheme.size() &&
           std::equal(scheme.begin(), scheme.end(), url.begin(),
                      [](char a, char b) { return a == std::tolower(static_cast<unsigned char>(b)); });
}
}
