#include "store/Mirrors.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            failures++;                                                            \
        }                                                                          \
    } while (0)

static const Mirrors::Item kItem{"microsoft_xbox_p"};
static const char kFile[] = "Project%20Gotham%20Racing%202%20%28Europe%29.zip";

// Replies recorded from archive.org/metadata/microsoft_xbox_p/<field>.
static void parses_the_recorded_replies()
{
    const auto servers = Mirrors::parseServers(R"({"result":["ia800602.us.archive.org","ia600602.us.archive.org"]})");
    CHECK(servers && servers->size() == 2);
    CHECK(servers && (*servers)[0].host == "ia800602.us.archive.org");
    CHECK(servers && (*servers)[1].host == "ia600602.us.archive.org");

    const auto dir = Mirrors::parseDir(R"({"result":"/17/items/microsoft_xbox_p"})");
    CHECK(dir && dir->path == "/17/items/microsoft_xbox_p");

    const auto spaced = Mirrors::parseServers(" {\r\n \"result\" : [ \"ia1.us.archive.org\" ,\n\"ia2.us.archive.org\" ] }\n");
    CHECK(spaced && spaced->size() == 2 && (*spaced)[1].host == "ia2.us.archive.org");
    const auto none = Mirrors::parseServers(R"({"result":[]})");
    CHECK(none && none->empty());
}

static void rejects_errors_and_malformed_replies()
{
    CHECK(!Mirrors::parseServers(R"({"error":"Couldn't get 'workable_servers' for item x"})"));
    CHECK(!Mirrors::parseServers(R"({"result":["ia800602.us.archive.org")"));
    CHECK(!Mirrors::parseServers(R"({"result":"ia800602.us.archive.org"})"));
    CHECK(!Mirrors::parseServers(R"({"result":["a/b"]})"));
    CHECK(!Mirrors::parseServers(R"({"result":["ia1.us.archive.org"]} x)"));
    CHECK(!Mirrors::parseDir(R"({"result":"/17/items/x"}})"));
    CHECK(!Mirrors::parseDir(R"({"error":"Couldn't get 'dir' for item x"})"));
    CHECK(!Mirrors::parseDir(R"({"result":["/17/items/x"]})"));
    CHECK(!Mirrors::parseDir(R"({"result":"17/items/x"})"));
}

// The redirect can land on a mirror outside the item's own servers, with another dir.
static void lists_the_redirect_first_then_each_other_server()
{
    const std::string redirect = std::string("https://dn720702.ca.archive.org/0/items/microsoft_xbox_p/") + kFile;
    const auto urls = Mirrors::urls(redirect, kItem, {{"ia800602.us.archive.org"}, {"ia600602.us.archive.org"}},
                                    {"/17/items/microsoft_xbox_p"});
    CHECK(urls.size() == 3);
    CHECK(urls[0] == redirect);
    CHECK(urls[1] == std::string("http://ia800602.us.archive.org/17/items/microsoft_xbox_p/") + kFile);
    CHECK(urls[2] == std::string("http://ia600602.us.archive.org/17/items/microsoft_xbox_p/") + kFile);
}

// The session cookie goes to every server: only archive.org hosts are accepted.
static void accepts_only_archive_org_servers()
{
    CHECK(!Mirrors::parseServers(R"({"result":["evil.example"]})"));
    CHECK(!Mirrors::parseServers(R"({"result":["archive.org.evil.example"]})"));
    CHECK(!Mirrors::parseServers(R"({"result":[".archive.org"]})"));
    CHECK(!Mirrors::parseServers(R"({"result":["ia1.us.archive.org","evil.example"]})"));
    CHECK(Mirrors::parseServers(R"({"result":["ia1.us.archive.org"]})"));
}

static void finds_the_item_after_items_in_the_path()
{
    const Mirrors::Item item{"17"};
    const auto urls = Mirrors::urls("https://dn1.ca.archive.org/17/items/17/sub/f.zip", item,
                                    {{"ia2.us.archive.org"}}, {"/3/items/17"});
    CHECK(urls.size() == 2);
    CHECK(urls[1] == "http://ia2.us.archive.org/3/items/17/sub/f.zip");
}

static void skips_the_server_the_redirect_chose()
{
    const std::string redirect = std::string("https://ia800602.us.archive.org/17/items/microsoft_xbox_p/") + kFile;
    const auto urls = Mirrors::urls(redirect, kItem, {{"ia800602.us.archive.org"}, {"ia600602.us.archive.org"}},
                                    {"/17/items/microsoft_xbox_p"});
    CHECK(urls.size() == 2);
    CHECK(urls[0] == redirect);
    CHECK(urls[1] == std::string("http://ia600602.us.archive.org/17/items/microsoft_xbox_p/") + kFile);
}

static void keeps_only_the_redirect_when_the_item_is_not_in_its_path()
{
    const std::string redirect = "http://10.0.2.2:8000/game.zip";
    const auto urls = Mirrors::urls(redirect, kItem, {{"ia800602.us.archive.org"}}, {"/17/items/microsoft_xbox_p"});
    CHECK(urls.size() == 1);
    CHECK(urls[0] == redirect);
}

// Some servers answer plain HTTP with a redirect to the same URL over HTTPS.
static void falls_back_to_https_only_for_the_same_url()
{
    const std::string url = std::string("http://dn720702.ca.archive.org/0/items/microsoft_xbox_p/") + kFile;
    const std::string secure = std::string("https://dn720702.ca.archive.org/0/items/microsoft_xbox_p/") + kFile;
    CHECK(Mirrors::secureFallback(url, secure) == secure);
    CHECK(!Mirrors::secureFallback(url, std::string("https://evil.example/0/items/microsoft_xbox_p/") + kFile));
    CHECK(!Mirrors::secureFallback(url, url));
    CHECK(!Mirrors::secureFallback(secure, secure));
    CHECK(!Mirrors::secureFallback(url, ""));
}

// Proxies carry only HTTPS.
static void tells_https_from_http()
{
    CHECK(Mirrors::secure("https://ia2.us.archive.org/3/items/17/f.zip"));
    CHECK(Mirrors::secure("HTTPS://ia2.us.archive.org/f.zip"));
    CHECK(!Mirrors::secure("http://ia2.us.archive.org/3/items/17/f.zip"));
    CHECK(!Mirrors::secure("https:"));
}

int main()
{
    parses_the_recorded_replies();
    rejects_errors_and_malformed_replies();
    lists_the_redirect_first_then_each_other_server();
    skips_the_server_the_redirect_chose();
    accepts_only_archive_org_servers();
    finds_the_item_after_items_in_the_path();
    keeps_only_the_redirect_when_the_item_is_not_in_its_path();
    falls_back_to_https_only_for_the_same_url();
    tells_https_from_http();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("test_mirrors: ok\n");
    return failures ? 1 : 0;
}
