#include "store/DownloadQueue.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

namespace DownloadQueue
{
namespace
{
const char kHeader[] = "cxs-queue 1";
const char kPausedLine[] = "paused";

bool running(const Entry& e)
{
    return e.state == State::Active || e.state == State::Pausing;
}

// Tabs and line breaks separate fields and lines in the saved file.
std::string field(const std::string& text)
{
    std::string out = text;
    for (char& c : out)
        if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    return out;
}

const char* stateName(State state)
{
    return state == State::Failed ? "failed" : "waiting";   // a running entry continues after a restart
}

struct SavedState
{
    State state;
    bool pausedAlone;   // per-entry pause of the old format: the whole queue loads paused
};

std::optional<SavedState> parseState(const std::string& text)
{
    if (text == "waiting") return SavedState{State::Waiting, false};
    if (text == "paused") return SavedState{State::Waiting, true};
    if (text == "failed") return SavedState{State::Failed, false};
    return std::nullopt;
}

std::vector<std::string> split(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        const size_t end = text.find(separator, start);
        parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) return parts;
        start = end + 1;
    }
}

// Plain decimal digits only, at most `max`.
std::optional<unsigned long long> number(const std::string& text, unsigned long long max)
{
    if (text.empty() || text.size() > 19) return std::nullopt;
    unsigned long long value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + static_cast<unsigned>(c - '0');
    }
    if (value > max) return std::nullopt;
    return value;
}

std::string formatEntry(const Entry& e)
{
    char head[64];
    snprintf(head, sizeof(head), "%u\t%s\t%c\t%lld\t", e.id.value, stateName(e.state), e.drive, e.game.size);
    return head + field(e.game.collection) + "\t" + field(e.game.file) + "\t" + field(e.game.title) + "\t" +
           field(e.game.region) + "\t" + field(e.failure.value_or("")) + "\r\n";
}
}

std::vector<Entry>::iterator Queue::position(EntryId id)
{
    return std::find_if(m_entries.begin(), m_entries.end(), [id](const Entry& e) { return e.id == id; });
}

Entry* Queue::lookup(EntryId id)
{
    const auto it = position(id);
    return it == m_entries.end() ? nullptr : &*it;
}

std::vector<Action> actions(State state)
{
    switch (state) {
    case State::Waiting: return {Action::DownloadNow, Action::Remove};
    case State::Failed: return {Action::Retry, Action::DownloadNow, Action::Remove};
    case State::Active:
    case State::Pausing: break;
    }
    return {Action::Remove};
}

Pending Queue::pending() const
{
    Pending p{0, 0};
    for (const Entry& e : m_entries) {
        if (e.state == State::Active || e.state == State::Waiting) ++p.games;
        if (e.state == State::Waiting) p.waitingZipBytes += e.game.size;
    }
    return p;
}

const Entry* Queue::find(EntryId id) const
{
    return const_cast<Queue*>(this)->lookup(id);
}

std::optional<EntryId> Queue::add(const Catalog::Game& game, char drive)
{
    for (const Entry& e : m_entries)
        if (e.game.file == game.file) return std::nullopt;
    const EntryId id{m_nextId++};
    m_entries.push_back(Entry{id, game, drive, State::Waiting, std::nullopt});
    return id;
}

Effect Queue::pause()
{
    m_paused = true;
    for (Entry& e : m_entries) {
        if (e.state == State::Active) {
            e.state = State::Pausing;
            return Effect::PauseActive;
        }
    }
    return Effect::None;
}

void Queue::resume()
{
    m_paused = false;
}

bool Queue::leads(const Entry& e) const
{
    return running(e) || (m_stopped && e.id == *m_stopped);
}

bool Queue::retry(EntryId id)
{
    Entry* e = lookup(id);
    if (!e || e->state != State::Failed) return false;
    e->state = State::Waiting;
    e->failure.reset();
    return true;
}

Effect Queue::remove(EntryId id)
{
    const auto it = position(id);
    if (it == m_entries.end()) return Effect::None;
    const bool active = running(*it);
    if (m_stopped && *m_stopped == id) m_stopped.reset();
    m_entries.erase(it);
    if (m_entries.empty()) m_paused = false;   // nothing would show that later additions wait
    return active ? Effect::CancelActive : Effect::DeleteData;
}

bool Queue::downloadNow(EntryId id)
{
    const auto it = position(id);
    if (it == m_entries.end() || running(*it)) return false;
    Entry entry = *it;
    m_entries.erase(it);
    entry.state = State::Waiting;
    entry.failure.reset();
    const auto busy = std::find_if(m_entries.begin(), m_entries.end(), [this](const Entry& e) { return leads(e); });
    m_entries.insert(busy == m_entries.end() ? m_entries.begin() : busy + 1, entry);
    return true;
}

std::optional<EntryId> Queue::startNext()
{
    if (m_paused || std::any_of(m_entries.begin(), m_entries.end(), running)) return std::nullopt;
    for (Entry& e : m_entries) {
        if (e.state == State::Waiting) {
            e.state = State::Active;
            m_stopped.reset();
            return e.id;
        }
    }
    return std::nullopt;
}

Effect Queue::finish(EntryId id, Outcome outcome)
{
    Entry* e = lookup(id);
    if (!e) return outcome == Outcome::Paused ? Effect::DeleteData : Effect::None;
    if (outcome != Outcome::Paused) {
        remove(id);
        return Effect::None;
    }
    Entry entry = *e;
    entry.state = State::Waiting;
    m_entries.erase(position(id));
    m_entries.insert(m_entries.begin(), entry);
    m_stopped = id;
    return Effect::None;
}

Effect Queue::fail(EntryId id, const std::string& reason)
{
    Entry* e = lookup(id);
    if (!e) return Effect::DeleteData;   // removed while stopping: its kept data is not wanted
    e->state = State::Failed;
    e->failure = reason;
    return Effect::None;
}

std::string Queue::format() const
{
    std::string out = std::string(kHeader) + "\r\n";
    if (m_paused) out += std::string(kPausedLine) + "\r\n";
    for (const Entry& e : m_entries)
        if (leads(e)) out += formatEntry(e);
    for (const Entry& e : m_entries)
        if (!leads(e)) out += formatEntry(e);
    return out;
}

std::optional<Parsed> Queue::parse(const std::string& text)
{
    std::vector<std::string> lines = split(text, '\n');
    for (std::string& line : lines)
        if (!line.empty() && line.back() == '\r') line.pop_back();
    if (lines.empty() || lines[0] != kHeader) return std::nullopt;
    Parsed result{Queue(), 0};
    Queue& q = result.queue;
    size_t first = 1;
    if (lines.size() > 1 && lines[1] == kPausedLine) {
        q.m_paused = true;
        first = 2;
    }
    for (size_t i = first; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;   // the final line break
        const std::vector<std::string> f = split(lines[i], '\t');
        const auto id = f.size() == 9 ? number(f[0], 0xFFFFFFFEULL) : std::nullopt;
        const auto state = f.size() == 9 ? parseState(f[1]) : std::nullopt;
        const auto size = f.size() == 9 ? number(f[3], 0x7FFFFFFFFFFFFFFFULL) : std::nullopt;
        const bool drive = f.size() == 9 && f[2].size() == 1 && f[2][0] >= 'A' && f[2][0] <= 'Z';
        const bool duplicate = id && std::any_of(q.m_entries.begin(), q.m_entries.end(), [&](const Entry& e) {
            return e.id.value == *id || e.game.file == f[5];
        });
        if (!id || *id == 0 || !state || !size || !drive || duplicate) {
            ++result.droppedLines;
            continue;
        }
        Entry e{EntryId{static_cast<uint32_t>(*id)}, Catalog::Game{}, f[2][0], state->state, std::nullopt};
        q.m_paused = q.m_paused || state->pausedAlone;
        e.game.collection = f[4];
        e.game.file = f[5];
        e.game.title = f[6];
        e.game.region = f[7];
        e.game.size = static_cast<long long>(*size);
        if (state->state == State::Failed) e.failure = f[8];
        q.m_entries.push_back(e);
        if (e.id.value >= q.m_nextId) q.m_nextId = e.id.value + 1;
    }
    return result;
}
}
