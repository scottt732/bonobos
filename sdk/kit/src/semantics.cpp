#include "../semantics.hpp"

namespace kit {

const char *error_key(Result result)
{
    switch (result) {
    case Result::Done: return nullptr;
    case Result::Unsupported: return "op.unsupported";
    case Result::Unknown: return "op.unknown_affordance";
    case Result::BadArguments: return "op.bad_args";
    case Result::UnknownOption: return "op.unknown_option";
    case Result::NoEffect: return "op.no_effect";
    }
    return "op.failed";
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

uint32_t Registry::top() const
{
    for (size_t i = _contexts.size(); i-- > 0;) {
        if (_contexts[i].owner.empty()) {
            return _contexts[i].key;
        }
    }
    return 0;
}

void Registry::add(Source *source, uint32_t context)
{
    _entries.push_back({source, context});
    changed();
}

void Registry::remove(Source *source)
{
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
    const uint32_t now = top();
    for (const Entry &entry : _entries) {
        if (entry.context == now && entry.source->offered()) {
            entry.source->describe(found);
        }
    }
    if (_contexts.size() > 1) {
        Affordance back;
        back.id = "back";
        back.label = "Back";
        found.push_back(back);
    }
    return found;
}

std::vector<Context> Registry::contexts() const
{
    return _contexts;
}

Result Registry::operate(const std::string &id, const Operation &operation)
{
    if (id == "back" && _contexts.size() > 1) {
        return operation.op != Op::Invoke ? Result::Unsupported : _back && _back() ? Result::Done : Result::NoEffect;
    }
    const uint32_t now = top();
    for (const Entry &entry : _entries) {
        if (entry.context != now || !entry.source->offered()) {
            continue;
        }
        std::vector<Affordance> own;
        entry.source->describe(own);
        for (const Affordance &one : own) {
            if (one.id != id) {
                continue;
            }
            if (!one.choose_from.empty() && (operation.op == Op::Focus || operation.op == Op::Blur)) {
                _entered = operation.op == Op::Focus ? id : std::string();
                changed();
                tell();
                return Result::Done;
            }
            if (operation.op == Op::Blur) {
                return Result::Done;
            }
            if (!one.enabled) {
                return Result::NoEffect;
            }
            if (_entered == id) {
                _entered.clear();
            }
            return entry.source->operate(one.id, operation);    // May change or delete anything, even this registry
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

void Registry::open(Context context)
{
    _contexts.push_back(std::move(context));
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

} // namespace kit
