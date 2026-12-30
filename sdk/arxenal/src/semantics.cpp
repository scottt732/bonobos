#include "../semantics.hpp"
#include "../words.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace arx {

const char *error_key(Result result)
{
    switch (result) {
    case Result::Done: return nullptr;
    case Result::Unsupported: return "op.unsupported";
    case Result::Unknown: return "op.unknown_affordance";
    case Result::BadArguments: return "op.bad_args";
    case Result::UnknownOption: return "op.unknown_option";
    case Result::NoEffect: return "op.no_effect";
    case Result::StaleContext: return "op.stale_context";
    }
    return "op.failed";
}

bool is_choice(const Affordance &one)
{
    return one.kind == Kind::List && one.sets && one.total > 0 && one.total <= MOST_CHOICES && static_cast<int>(one.items.size()) == one.total;
}

const char *name_of(Confirm confirm)
{
    static const char *const all[] = {nullptr, "hold", "slide", "read"};
    return all[static_cast<int>(confirm)];
}

std::string make_id(const std::string &label)
{
    std::string id;
    for (const char letter : label) {
        const char lower = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
        const bool fine = (lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9') || lower == '_' || lower == '-';
        if (fine) {
            id += lower;
        } else if (!id.empty() && id.back() != '-') {
            id += '-';
        }
        if (id.size() == 48) {      // Leaves room for a number and what components add
            break;
        }
    }
    while (!id.empty() && id.back() == '-') {
        id.pop_back();
    }
    return id;
}

static uint64_t hash_of(const std::string &text, uint64_t basis, uint64_t prime)
{
    for (const char letter : text) {
        basis = (basis ^ static_cast<uint8_t>(letter)) * prime;
    }
    return basis;
}

std::string fitted_id(std::string id)
{
    if (id.size() > 64) {
        const auto all = static_cast<uint32_t>(hash_of(id, 2166136261u, 16777619u));    // Its lower half is what 32 bits give
        id.resize(55);
        id += '-';
        for (int shift = 28; shift >= 0; shift -= 4) {
            id += "0123456789abcdef"[all >> shift & 15];
        }
    }
    return id;
}

// Which ids are there already, by their hash, as there may be thousands, and for each where counting goes on. The numbers of a table that is never more than half full. No std::unordered_map: a small
// C++ library lacks what that needs
class Taken {
public:
    explicit Taken(size_t most)
    {
        size_t room = 8;
        while (room < 2 * most + 2) {
            room *= 2;
        }
        _all.resize(room);
    }
    // Under this id, or with a number after it if that is there already. Returns how often it was there, from 1 on
    unsigned take(const std::string &id)
    {
        const size_t base = place(id);
        const unsigned from = _all[base].is ? _all[base].next : 1;
        for (unsigned times = std::max(1u, from);; times++) {
            One &one = _all[place(times < 2 ? id : id + "-" + std::to_string(times))];
            if (!one.is || times >= std::numeric_limits<uint16_t>::max()) {
                one.is = one.is ? one.is : _hash;
                _all[place(id)].next = static_cast<uint16_t>(std::min(times + 1, 65535u));
                return times;
            }
        }
    }

private:
    struct One {
        uint64_t is = 0;
        uint16_t next = 1;
    };
    size_t place(const std::string &id)
    {
        _hash = hash_of(id, 14695981039346656037u, 1099511628211u);
        _hash += _hash == 0;
        size_t at = static_cast<size_t>(_hash) & (_all.size() - 1);
        while (_all[at].is && _all[at].is != _hash) {
            at = (at + 1) & (_all.size() - 1);
        }
        return at;
    }
    std::vector<One> _all;
    uint64_t _hash = 0;
};

// Counts up from 2 until it is free, for what is taken
static std::string counted(const std::string &base, unsigned times)
{
    return times < 2 ? base : base + "-" + std::to_string(times);
}

static std::string or_number(std::string id, size_t index)
{
    return id.empty() ? "item-" + std::to_string(index + 1) : std::move(id);
}

void give_ids(std::vector<std::string> &ids, const std::vector<std::string> &labels)
{
    Taken taken(ids.size());
    for (size_t i = 0; i < ids.size(); i++) {
        const std::string base = or_number(ids[i].empty() ? make_id(labels[i]) : ids[i], i);
        ids[i] = counted(base, taken.take(base));
    }
}

void Names::read(int count, const std::function<std::string(int)> &base)
{
    Taken taken(static_cast<size_t>(std::max(0, count)));
    _times.clear();
    for (int i = 0; i < count; i++) {
        const unsigned times = taken.take(or_number(base(i), static_cast<size_t>(i)));
        if (times > 1) {
            _times.resize(static_cast<size_t>(count));
            _times[static_cast<size_t>(i)] = static_cast<uint16_t>(times);
        }
    }
    _read = true;
}

std::string Names::name(int index, const std::string &base) const
{
    const auto at = static_cast<size_t>(index);
    return counted(or_number(base, at), at < _times.size() ? _times[at] : 1);
}

Whole::Whole(double number) : _is(std::isfinite(number) && number == std::floor(number) && std::fabs(number) <= std::numeric_limits<int>::max())
{
    _number = _is ? static_cast<int>(number) : 0;
}

bool makes_sense(const Operation &operation)
{
    switch (operation.op) {
    case Op::Set: return std::isfinite(static_cast<float>(operation.value)) && (!operation.at || (operation.at->is_one() && !operation.value.is_there()));
    case Op::Nudge:
    case Op::Move: return operation.delta.is_one();
    case Op::Focus: return operation.index.is_one();
    case Op::Confirm: return !operation.key.empty();
    case Op::Choose: return !operation.option.empty();
    default: return true;
    }
}

const Context &Registry::top() const
{
    for (size_t i = _contexts.size(); i-- > 1;) {
        if (_contexts[i].owner.empty()) {
            return _contexts[i];
        }
    }
    return _contexts[0];
}

std::string Registry::key_of(const Context &context) const
{
    return context.id + "#" + (_boot.empty() ? "" : _boot + ".") + std::to_string(context.key);
}

std::string Registry::key() const
{
    return key_of(top());
}

std::string Registry::entered() const
{
    if (!_entered.empty()) {
        for (const Entry &entry : _entries) {
            if (entry.source == _entered_in && entry.context == top().key && entry.source->offered()) {
                return _entered;
            }
        }
    }
    return {};
}

bool Registry::can_go_back() const
{
    return _contexts.size() > 1 && _contexts.back().can_leave;
}

void Registry::add(Source *source, uint32_t context)
{
    _entries.push_back({source, context});
    changed();
}

void Registry::sort(const std::vector<Source *> &order)
{
    const auto place = [&](const Entry &one) { return std::find(order.begin(), order.end(), one.source); };
    std::stable_sort(_entries.begin(), _entries.end(), [&](const Entry &a, const Entry &b) { return place(a) < place(b); });
    changed();
}

void Registry::remove(Source *source)
{
    if (source == _entered_in) {
        _entered.clear();
        _entered_in = nullptr;
    }
    for (size_t i = 0; i < _entries.size(); i++) {
        if (_entries[i].source == source) {
            _entries.erase(_entries.begin() + static_cast<std::ptrdiff_t>(i));
            changed();
            return;
        }
    }
}

std::vector<Affordance> Registry::list() const
{
    std::vector<Affordance> found;
    const uint32_t now = top().key;
    for (const Entry &entry : _entries) {
        if (entry.context == now && entry.source->offered()) {
            entry.source->describe(found);
        }
    }
    static const char *const NAMES[] = {"button", "switch", "value", "choices", "value"};
    for (Affordance &one : found) {
        one.label = one.label.empty() ? word(NAMES[static_cast<int>(one.kind)]) : std::move(one.label);         // Somebody who hears it has nothing else to go by
        one.id = fitted_id(std::move(one.id)), one.choose_from = fitted_id(std::move(one.choose_from)), one.together = fitted_id(std::move(one.together));
    }
    if (can_go_back()) {
        Affordance back;
        back.id = "back";
        back.label = word("back");
        found.push_back(back);
    }
    return found;
}

std::vector<Context> Registry::contexts() const
{
    return _contexts;
}

Answer Registry::operate(const std::string &id, const Operation &operation)
{
    if (!operation.key.empty() && operation.key != key()) {
        return Result::StaleContext;        // Before anything else: even what has the same id isn't what was meant
    }
    if (id == "back" && can_go_back()) {
        if (operation.op != Op::Invoke || !operation.option.empty()) {      // As every other action: what it can't do without comes first
            return operation.op == Op::Invoke || !makes_sense(operation) || operation.at ? Result::BadArguments : Result::Unsupported;
        }
        const auto back = _back;        // It may delete this
        return back && back() ? Result::Done : Result::NoEffect;
    }
    const uint32_t now = top().key;
    for (const Entry &entry : _entries) {
        if (entry.context != now || !entry.source->offered()) {
            continue;
        }
        std::vector<Affordance> own;
        entry.source->describe(own);
        for (const Affordance &one : own) {
            if (one.id != id && fitted_id(one.id) != id) {
                continue;
            }
            if (operation.op == Op::Blur) {         // Also when it was disabled meanwhile
                if (_entered == id) {
                    _entered.clear();
                    changed();
                    tell();
                }
                return Result::Done;
            }
            if (!one.enabled) {
                return Result::NoEffect;
            }
            const bool empty = operation.op == Op::Set && (one.kind == Kind::Range || one.kind == Kind::Toggle) && !operation.value.is_there() && !operation.at && operation.option.empty() && !operation.none;
            if (!makes_sense(operation) || empty || (operation.at && !one.steps)) {
                return Result::BadArguments;
            }
            if (!one.choose_from.empty() && operation.op == Op::Focus) {
                _entered = id;
                _entered_in = entry.source;
                changed();
                tell();
                return Result::Done;
            }
            if (operation.op == Op::Choose && !is_choice(one)) {
                return Result::Unsupported;
            }
            Operation sent = operation;
            sent.op = operation.op == Op::Choose ? Op::Select : operation.op;
            if (_entered == id) {
                _entered.clear();
            }
            const std::weak_ptr<bool> here = _here;
            Answer answer = entry.source->operate(one.id, sent);       // May change or delete anything, even this registry
            if (answer == Result::Done && one.kind == Kind::Range && (operation.op == Op::Nudge || operation.op == Op::Set) && !here.expired()) {
                for (const Affordance &now : list()) {
                    if (now.id == fitted_id(id) && now.kind == Kind::Range) {
                        const Travel way(now.min, now.max, now.step, now.scale, now.steps, now.marks);
                        const Mark *mark = way.mark_at(now.value);
                        answer.at = now.steps ? std::optional<int>(now.at) : std::nullopt;
                        answer.mark = mark ? std::optional<Mark>(*mark) : std::nullopt;
                    }
                }
            }
            return answer;
        }
    }
    return Result::Unknown;
}

void Registry::tell() const
{
    if (_told) {
        const auto told = _told;        // It may replace itself
        told();
    }
}

void Registry::clear()
{
    _entries.clear();
    _contexts.resize(1);
    _entered.clear();
    _entered_in = nullptr;
    _told = nullptr;
    changed();
}

void Registry::open(Context context)
{
    context.id = fitted_id(std::move(context.id)), context.owner = fitted_id(std::move(context.owner));
    _contexts.push_back(std::move(context));
    changed();
}

void Registry::renew(uint32_t before, uint32_t key)
{
    for (Entry &entry : _entries) {
        if (entry.context == before) {
            entry.context = key;
            if (entry.source == _entered_in) {
                _entered.clear();
            }
        }
    }
    for (Context &context : _contexts) {
        context.key = context.key == before ? key : context.key;
    }
    changed();
}

void Registry::close(uint32_t key)
{
    for (size_t i = 1; i < _contexts.size(); i++) {
        if (_contexts[i].key == key) {
            _contexts.erase(_contexts.begin() + static_cast<std::ptrdiff_t>(i));
            changed();
            return;
        }
    }
}

} // namespace arx
