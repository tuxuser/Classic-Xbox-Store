#pragma once

#include "ui/Lang.h"

#include <optional>
#include <string>
#include <vector>

// The settings file: "key=value" lines.
namespace SettingsFile
{
// How a game is stored: its files in a folder, or one XISO image.
enum class InstallFormat { Files, Xiso };
// "files" or "xiso", as stored.
const char* formatCode(InstallFormat format);
std::optional<InstallFormat> parseFormat(const std::string& code);

enum class Step { Down, Up };

// Parallel download connections: one of the offered counts. Each holds a 1 MB
// segment, so the installer may use fewer than chosen (see ConnectionPlan.h).
class Connections
{
public:
    static constexpr int kChoices[] = {4, 8, 16, 24, 32};
    static constexpr int kChoiceCount = sizeof(kChoices) / sizeof(kChoices[0]);

    static Connections standard() { return Connections(2); }   // 16
    static Connections choice(int index) { return Connections(index); }   // 0 .. kChoiceCount - 1
    static std::optional<Connections> parse(const std::string& text);

    int count() const { return kChoices[m_index]; }
    // The neighbouring offered count; the ends stay where they are.
    Connections step(Step direction) const;

    bool operator==(const Connections& other) const { return m_index == other.m_index; }
    bool operator!=(const Connections& other) const { return m_index != other.m_index; }

private:
    explicit Connections(int index) : m_index(index < 0 ? 0 : index >= kChoiceCount ? kChoiceCount - 1 : index) {}
    int m_index;
};

struct Values
{
    std::vector<std::string> proxies;   // "ip:port", best first
    bool proxyOn = false;
    std::optional<Lang::Language> language;
    std::optional<unsigned long long> lastSearch;   // FILETIME of the last proxy search
    std::optional<InstallFormat> installFormat;
    std::optional<Connections> connections;
};

// Unknown keys are ignored; unreadable optional values are left unset.
Values parse(const std::string& text);
std::string format(const Values& values);
}
