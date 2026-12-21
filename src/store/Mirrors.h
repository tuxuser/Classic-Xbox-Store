#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// archive.org keeps each item on several servers and its /download redirect
// picks one. Spreading the connections over all of them adds their limits.
namespace Mirrors
{
struct Item
{
    std::string id;   // "microsoft_xbox_p"
};

struct Server
{
    std::string host;   // "ia800602.us.archive.org"
};

struct ItemDir
{
    std::string path;   // "/17/items/microsoft_xbox_p", the same on each of the item's servers
};

// Replies of archive.org/metadata/<item>/workable_servers and .../dir.
std::optional<std::vector<Server>> parseServers(std::string_view reply);
std::optional<ItemDir> parseDir(std::string_view reply);

// The file at `redirect` on every server: `redirect` first, then each other
// server over plain HTTP.
std::vector<std::string> urls(const std::string& redirect, const Item& item, const std::vector<Server>& servers,
                              const ItemDir& dir);

bool secure(const std::string& url);   // an "https://" URL

// `location` when it is `url` with "http" changed to "https": a server that
// does not serve plain HTTP.
std::optional<std::string> secureFallback(const std::string& url, const std::string& location);
}
