#include "../network.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

// --- What addresses share -----------------------------------------------------------------------------------------

static uint16_t group_by(uint16_t group, int steps, int place)
{
    if (place < 0) {
        return static_cast<uint16_t>(turned_by(group, steps, 0x10000));
    }
    const int shift = 4 * (3 - place), digit = group >> shift & 15;
    return static_cast<uint16_t>((group & ~(15 << shift)) | turned_by(digit, steps, 16) << shift);
}

void AddressField::add_v4(std::vector<Piece> &to, uint32_t address, bool empty)
{
    for (int i = 0; i < 4; i++) {
        if (i) {
            to.push_back({".", i, 0});
        }
        to.push_back({empty ? "-" : std::to_string(address >> (24 - 8 * i) & 255), i, 1, 3});
    }
}

void AddressField::add_v6(std::vector<Piece> &to, const net::V6 &address, bool open)
{
    if (!open) {
        for (net::V6Piece &piece : net::v6_pieces(address)) {
            to.push_back({std::move(piece.text), piece.first, piece.count});
        }
        return;
    }
    for (int i = 0; i < 8; i++) {
        if (i) {
            to.push_back({":", i, 0});
        }
        to.push_back({net::hex_text(address.groups[static_cast<size_t>(i)], 4), i, 1, 4, true});
    }
}

bool AddressField::byte_of(uint32_t address, int part, Affordance &to)
{
    to.value = static_cast<float>(address >> (24 - 8 * part) & 255);
    to.min = 0;
    to.max = 255;
    to.unit = "-part-" + std::to_string(part + 1);
    return true;
}

static uint32_t v4_with(uint32_t address, int part, int byte)
{
    const int shift = 24 - 8 * part;
    return (address & ~(0xFFu << shift)) | static_cast<uint32_t>(byte) << shift;
}

static uint32_t v4_by(uint32_t address, int part, int steps)
{
    return v4_with(address, part, turned_by(static_cast<int>(address >> (24 - 8 * part) & 255), steps, 256));
}

// --- Ipv4Field ----------------------------------------------------------------------------------------------------

Ipv4Field::Ipv4Field(lv_obj_t *parent, Ipv4Options options)
    : AddressField(parent, options.id, options.label, "address", options.width), _options(std::move(options))
{
    begins(_options.value.has_value(), !net::parse_v4(_options.value.value_or(""), _address));     // Also one of the wrong kind: then it says so
}

void Ipv4Field::hold_value(const std::string &text)
{
    if (text.empty() && can_have_none()) {
        has_none();
    } else if (net::parse_v4(text, _address) || text.empty()) {
        _address = text.empty() ? 0 : _address;
        has_one();
        invalidate();
        changed();
    }
}

const char *Ipv4Field::problem(uint32_t address) const
{
    if (_options.kind == Ipv4Kind::Private) {
        return net::is_private(address) ? nullptr : "not_private";
    }
    if (_options.kind == Ipv4Kind::Any || net::is_host(address, _options.prefix)) {
        return nullptr;
    }
    return !net::is_host(address) ? "not_for_a_device" : (address & ~net::mask_of(_options.prefix)) ? "broadcast" : "network_itself";
}

std::string Ipv4Field::value() const
{
    return has_value() ? net::v4_text(_address) : std::string();
}

static Reason reason_of(const char *id)
{
    return id ? because(id) : Reason{};
}

Reason Ipv4Field::why_it_wont() const
{
    return reason_of(problem(_address));
}

Reason Ipv4Field::why_not(const std::string &text) const
{
    uint32_t address = 0;
    if (text.empty()) {
        return no_value();
    }
    return reason_of(net::parse_v4(text, address) ? problem(address) : "not_ipv4");
}

bool Ipv4Field::set_value(const std::string &text)
{
    uint32_t address = 0;
    if (says_none(text)) {
        return true;
    }
    if (why_not(text) || !net::parse_v4(text, address)) {
        return false;
    }
    _address = address;
    has_one();
    invalidate();
    changed();
    return true;
}

bool Ipv4Field::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value(), true);
    }
    return true;
}

void Ipv4Field::change(int part, int steps, int)
{
    put(v4_by(_address, part, steps));
}

Field::Typed Ipv4Field::enter_part(int part, const std::string &run)
{
    int byte = 0;
    const Typed came = typed_number(run, 255, byte);
    if (came != Typed::Refused) {
        put(v4_with(_address, part, byte));
    }
    return came;
}

void Ipv4Field::put(uint32_t to)
{
    if (to != _address || !has_value()) {
        _address = to;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value(), is_valid());
    }
}

std::vector<Field::Piece> Ipv4Field::pieces(bool) const
{
    std::vector<Piece> all;
    add_v4(all, _address, !has_value());
    return all;
}

Ref<Ipv4Field> ipv4_field(lv_obj_t *parent, Ipv4Options options)
{
    return make_field<Ipv4Field>(parent, std::move(options));
}

// --- Ipv6Field ----------------------------------------------------------------------------------------------------

Ipv6Field::Ipv6Field(lv_obj_t *parent, Ipv6Options options) : AddressField(parent, options.id, options.label, "address", options.width), _options(std::move(options))
{
    begins(_options.value.has_value(), _options.value == "");
    net::parse_v6(_options.value.value_or(""), _address);
}

Reason Ipv6Field::why_not(const std::string &text) const
{
    net::V6 address;
    return text.empty() ? no_value() : net::parse_v6(text, address) ? Reason{} : because("not_ipv6");
}

bool Ipv6Field::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    if (!net::parse_v6(text, _address)) {
        return false;
    }
    has_one();
    invalidate();
    changed();
    return true;
}

bool Ipv6Field::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value());
    }
    return true;
}

void Ipv6Field::change(int part, int steps, int place)
{
    uint16_t &group = _address.groups[static_cast<size_t>(part)];
    const uint16_t to = group_by(group, steps, place);
    if (to != group || !has_value()) {
        group = to;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value());
    }
}

Field::Typed Ipv6Field::enter_part(int part, const std::string &run)
{
    int group = 0;
    const Typed came = typed_hex(run, 4, group);
    if (came != Typed::Refused) {
        net::V6 to = _address;
        to.groups[static_cast<size_t>(part)] = static_cast<uint16_t>(group);
        take(net::v6_text(to));
    }
    return came;
}

std::vector<Field::Piece> Ipv6Field::pieces(bool open) const
{
    std::vector<Piece> all;
    if (!has_value() && !open) {
        return {{"-", 0, 8}};
    }
    add_v6(all, _address, open);
    for (Piece &piece : all) {
        piece.text = piece.count && !has_value() ? "-" : piece.text;
    }
    return all;
}

// The dial may be on a group that "::" stands for
std::string Ipv6Field::note() const
{
    return focused_stop() >= 0 ? word("group_of", {{"n", std::to_string(dialed() + 1)}, {"all", "8"}}) : "";
}

Ref<Ipv6Field> ipv6_field(lv_obj_t *parent, Ipv6Options options)
{
    return make_field<Ipv6Field>(parent, std::move(options));
}

// --- PrefixField --------------------------------------------------------------------------------------------------

PrefixField::PrefixField(lv_obj_t *parent, PrefixOptions options)
    : Field(parent, options.id, options.label, "prefix", options.width), _options(std::move(options)), _prefix(most() == 32 ? 24 : 64)
{
    if (_options.value.is_number()) {
        set_value(_options.value);
    }
    begins(_options.value.known(), _options.value.is_empty());
}

Reason PrefixField::why_not(const std::string &text) const
{
    int prefix = 0;
    return text.empty() ? no_value() : net::parse_prefix(text, _options.family, prefix) ? Reason{} : because("not_a_prefix");
}

bool PrefixField::set_value(FieldNumber prefix)
{
    if (!prefix.is_number()) {
        return prefix.known() ? says_none({}) : (set_unknown(), true);
    }
    if (prefix < 0 || prefix > most()) {
        return false;
    }
    _prefix = prefix;
    has_one();
    invalidate();
    changed();
    return true;
}

bool PrefixField::set_text(const std::string &text)
{
    int prefix = 0;
    return says_none(text) || (net::parse_prefix(text, _options.family, prefix) && set_value(prefix));
}

bool PrefixField::take(const std::string &text)
{
    const FieldNumber before = value();
    if (!set_text(text)) {
        return false;
    }
    if (!value().is(before)) {
        call(_options.on_change, value());
    }
    return true;
}

void PrefixField::change(int, int steps, int)
{
    take(std::to_string(turned_by(_prefix, steps, most() + 1)));
}

Field::Typed PrefixField::enter_part(int, const std::string &run)
{
    int prefix = 0;
    const Typed came = typed_number(run, most(), prefix);
    if (came != Typed::Refused) {
        take(std::to_string(prefix));
    }
    return came;
}

std::vector<Field::Piece> PrefixField::pieces(bool) const
{
    return {{has_value() ? "/" + std::to_string(_prefix) : "/-", 0, 1, most() == 32 ? 3 : 4}};
}

std::string PrefixField::note() const
{
    return _options.family == net::Family::V4 && has_value() ? net::v4_text(net::mask_of(_prefix)) : "";
}

Ref<PrefixField> prefix_field(lv_obj_t *parent, PrefixOptions options)
{
    return make_field<PrefixField>(parent, std::move(options));
}

// --- MaskField ----------------------------------------------------------------------------------------------------

MaskField::MaskField(lv_obj_t *parent, MaskOptions options) : Field(parent, options.id, options.label, "mask", options.width), _options(std::move(options))
{
    set_value(_options.value.value_or(""));
    begins(_options.value.has_value(), _options.value == "");
}

Reason MaskField::why_not(const std::string &text) const
{
    uint32_t mask = 0;
    return text.empty() ? no_value() : net::parse_v4(text, mask) && net::prefix_of(mask) >= 0 ? Reason{} : because("not_a_mask");
}

bool MaskField::set_value(const std::string &text)
{
    uint32_t mask = 0;
    if (says_none(text)) {
        return true;
    }
    if (!net::parse_v4(text, mask) || net::prefix_of(mask) < 0) {
        return false;
    }
    _prefix = net::prefix_of(mask);
    has_one();
    invalidate();
    changed();
    return true;
}

bool MaskField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value());
    }
    return true;
}

void MaskField::change(int, int steps, int)
{
    take(net::v4_text(net::mask_of(turned_by(_prefix, steps, 33))));
}

// Others get it as the length of its prefix, which is the only number that it has
Result MaskField::perform(const std::string &, const Operation &operation)
{
    const ByHand hand(*this);
    if (operation.op == Op::Nudge && !has_value()) {
        return Result::NoEffect;
    }
    if (operation.op == Op::Nudge) {
        const int to = static_cast<int>(LV_CLAMP(static_cast<int64_t>(0), static_cast<int64_t>(_prefix) + operation.delta, static_cast<int64_t>(32)));
        return to != _prefix && take(net::v4_text(net::mask_of(to))) ? Result::Done : Result::NoEffect;
    }
    if (operation.op != Op::Set) {
        return Result::Unsupported;
    }
    if (!operation.option.empty() || operation.none) {
        return take(operation.option) ? Result::Done : Result::BadArguments;
    }
    return operation.value >= 0 && operation.value <= 32 && take(net::v4_text(net::mask_of(to_whole(operation.value)))) ? Result::Done : Result::BadArguments;
}

Field::Typed MaskField::enter_part(int, const std::string &run)
{
    if (run.size() > 15 || run.find_first_not_of("0123456789.") != std::string::npos) {
        return Typed::Refused;
    }
    take(run);
    return Typed::More;
}

std::vector<Field::Piece> MaskField::pieces(bool open) const
{
    return {{open && !run().empty() ? run() : has_value() ? value() : "-.-.-.-", 0, 1, open ? 12 : 0}};
}

Ref<MaskField> mask_field(lv_obj_t *parent, MaskOptions options)
{
    return make_field<MaskField>(parent, std::move(options));
}

// --- CidrField ----------------------------------------------------------------------------------------------------

CidrField::CidrField(lv_obj_t *parent, CidrOptions options) : AddressField(parent, options.id, options.label, "network", options.width), _options(std::move(options))
{
    if (!net::parse_cidr(_options.value.value_or(""), _cidr)) {
        begin_again();
    }
    begins(_options.value.has_value(), _options.value == "");
}

Reason CidrField::why_not(const std::string &text) const
{
    net::Cidr cidr;
    return text.empty() ? no_value() : net::parse_cidr(text, cidr) ? Reason{} : because("not_a_network");
}

bool CidrField::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    if (!net::parse_cidr(text, _cidr)) {
        return false;
    }
    has_one();
    resize();                   // The other family may need another number of rows
    changed();
    return true;
}

bool CidrField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value());
    }
    return true;
}

void CidrField::change(int part, int steps, int place)
{
    const std::string before = value();
    if (part == addresses()) {
        _cidr.prefix = turned_by(_cidr.prefix, steps, v6() ? 129 : 33);
    } else if (v6()) {
        uint16_t &group = _cidr.v6.groups[static_cast<size_t>(part)];
        group = group_by(group, steps, place);
    } else {
        _cidr.v4 = v4_by(_cidr.v4, part, steps);
    }
    has_one();
    if (value() != before) {
        invalidate();
        changed();
        call(_options.on_change, value());
    }
}

Field::Typed CidrField::enter_part(int part, const std::string &run)
{
    int number = 0;
    const bool last = part == addresses();
    const Typed came = last ? typed_number(run, v6() ? 128 : 32, number) : v6() ? typed_hex(run, 4, number) : typed_number(run, 255, number);
    if (came != Typed::Refused) {
        net::Cidr to = _cidr;
        if (last) {
            to.prefix = number;
        } else if (v6()) {
            to.v6.groups[static_cast<size_t>(part)] = static_cast<uint16_t>(number);
        } else {
            to.v4 = v4_with(to.v4, part, number);
        }
        take(net::cidr_text(to));
    }
    return came;
}

int CidrField::goes_to(char letter, int part) const
{
    return letter == '/' ? addresses() : letter == ' ' || (v6() ? letter == ':' : letter == '.' || letter == ',') ? part + 1 : -1;
}

int CidrField::row_of(int part, int rows) const
{
    if (!v6()) {
        return part * rows / 5;
    }
    return rows == 3 ? part / 4 : LV_MIN(part, 7) * rows / 8;       // Of three, the last one is for the prefix
}

std::vector<Field::Piece> CidrField::pieces(bool open) const
{
    std::vector<Piece> all;
    if (v6()) {
        add_v6(all, _cidr.v6, open);
    } else {
        add_v4(all, _cidr.v4, !has_value());
    }
    all.push_back({has_value() ? "/" + std::to_string(_cidr.prefix) : "/-", addresses(), 1, v6() ? 4 : 3});
    return all;
}

std::string CidrField::note() const
{
    return !has_value() ? std::string() : word(v6() ? "addresses" : "hosts", {{"n", v6() && _cidr.prefix == 128 ? "1" : hosts()}});
}

bool CidrField::number_of(int part, Affordance &to) const
{
    if (part == addresses()) {
        to.value = static_cast<float>(_cidr.prefix);
        to.min = 0;
        to.max = v6() ? 128 : 32;
        to.unit = "-prefix";
        return true;
    }
    return !v6() && byte_of(_cidr.v4, part, to);
}

Ref<CidrField> cidr_field(lv_obj_t *parent, CidrOptions options)
{
    return make_field<CidrField>(parent, std::move(options));
}

// --- PortField ----------------------------------------------------------------------------------------------------

PortField::PortField(lv_obj_t *parent, PortOptions options)
    : Field(parent, options.id, options.label, "port", options.width), _options(std::move(options)), _port(80)
{
    if (_options.value.is_number()) {
        set_value(_options.value);
    }
    begins(_options.value.known(), _options.value.is_empty());
}

Reason PortField::why_not(const std::string &text) const
{
    int port = 0;
    return text.empty() ? no_value() : net::parse_port(text, _options.allow_zero, port) ? Reason{} : because("not_a_port");
}

bool PortField::set_value(FieldNumber port)
{
    if (!port.is_number()) {
        return port.known() ? says_none({}) : (set_unknown(), true);
    }
    if (port < lowest() || port > 65535) {
        return false;
    }
    _port = port;
    has_one();
    invalidate();
    changed();
    return true;
}

bool PortField::set_text(const std::string &text)
{
    int port = 0;
    return says_none(text) || (net::parse_port(text, _options.allow_zero, port) && set_value(port));
}

bool PortField::take(const std::string &text)
{
    const FieldNumber before = value();
    if (!set_text(text)) {
        return false;
    }
    if (!value().is(before)) {
        call(_options.on_change, value());
    }
    return true;
}

// Through the digits that give a port. The others stay as they are.
void PortField::change(int part, int steps, int)
{
    static const int units[] = {10000, 1000, 100, 10, 1};
    const int unit = units[part], digit = _port / unit % 10, rest = _port - digit * unit;
    std::vector<int> fine;
    int now = 0;
    for (int i = 0; i < 10; i++) {
        if (rest + i * unit >= lowest() && rest + i * unit <= 65535) {
            now = i == digit ? static_cast<int>(fine.size()) : now;
            fine.push_back(rest + i * unit);
        }
    }
    take(std::to_string(fine[static_cast<size_t>(turned_by(now, steps, static_cast<int>(fine.size())))]));
}

void PortField::enter_letter(const std::string &letter)
{
    if (!known() && !why_not(letter)) {
        has_one();                  // It begins with this letter
    }
    if (known() && dialed() != parts() - 1 && !why_not(letter)) {
        go_to(parts() - 1);
    }
    Field::enter_letter(letter);
}

std::vector<Field::Piece> PortField::pieces(bool open) const
{
    std::string digits = std::to_string(_port);
    const size_t zeros = 5 - digits.size();
    digits.insert(0, zeros, '0');
    std::vector<Piece> all;
    for (int i = 0; i < 5 && !has_value(); i++) {
        all.push_back({"-", i, 1, 1, false, false, 9});
    }
    for (size_t i = 0; i < 5 && has_value(); i++) {         // Zeros in front only show where the dial could go to them
        const bool zero = i < zeros;
        all.push_back({zero && !open && focused_stop() < 0 ? "" : digits.substr(i, 1), static_cast<int>(i), 1, 1, false, zero, 9});
    }
    return all;
}

std::string PortField::note() const
{
    const char *known = _options.names && has_value() ? net::port_name(_port) : nullptr;
    return known ? known : "";
}

Ref<PortField> port_field(lv_obj_t *parent, PortOptions options)
{
    return make_field<PortField>(parent, std::move(options));
}

// --- MacField -----------------------------------------------------------------------------------------------------

MacField::MacField(lv_obj_t *parent, MacOptions options) : Field(parent, options.id, options.label, "mac_address", options.width), _options(std::move(options))
{
    net::parse_mac(_options.value.value_or(""), _mac);
    begins(_options.value.has_value(), _options.value == "");
}

Reason MacField::why_not(const std::string &text) const
{
    net::Mac mac;
    return text.empty() ? no_value() : net::parse_mac(text, mac) ? Reason{} : because("not_a_mac");
}

bool MacField::set_value(const std::string &text)
{
    if (says_none(text)) {
        return true;
    }
    if (!net::parse_mac(text, _mac)) {
        return false;
    }
    has_one();
    invalidate();
    changed();
    return true;
}

bool MacField::take(const std::string &text)
{
    const std::string before = value();
    const bool knew = known();
    if (!set_value(text)) {
        return false;
    }
    if (value() != before || !knew) {
        call(_options.on_change, value());
    }
    return true;
}

void MacField::change(int part, int steps, int)
{
    uint8_t &byte = _mac[static_cast<size_t>(part)];
    const auto to = static_cast<uint8_t>(turned_by(byte, steps, 256));
    if (to != byte || !has_value()) {
        byte = to;
        has_one();
        invalidate();
        changed();
        call(_options.on_change, value());
    }
}

Field::Typed MacField::enter_part(int part, const std::string &run)
{
    int byte = 0;
    const Typed came = typed_hex(run, 2, byte);
    if (came != Typed::Refused) {
        net::Mac to = _mac;
        to[static_cast<size_t>(part)] = static_cast<uint8_t>(byte);
        take(net::mac_text(to));
    }
    return came;
}

std::vector<Field::Piece> MacField::pieces(bool) const
{
    std::vector<Piece> all;
    for (int i = 0; i < 6; i++) {
        if (i && _options.separator) {
            all.push_back({std::string(1, _options.separator), i, 0});
        }
        all.push_back({has_value() ? net::hex_text(_mac[static_cast<size_t>(i)], 2) : "--", i, 1, 2, true, false, _options.separator ? -1 : 9});
    }
    return all;
}

std::string MacField::note() const
{
    return !has_value() ? std::string() : is_multicast() ? word(is_local() ? "local_multicast" : "multicast") : is_local() ? word("local") : "";
}

Ref<MacField> mac_field(lv_obj_t *parent, MacOptions options)
{
    return make_field<MacField>(parent, std::move(options));
}

// --- HostField ----------------------------------------------------------------------------------------------------

static constexpr int LONGEST = 253;

HostField::HostField(lv_obj_t *parent, HostOptions options) : LetterField(parent, options.id, options.label, "host", options.width, KeyLayout::Url, LONGEST), _options(std::move(options))
{
    begins(_options.value.has_value(), false);
    begin_with(normal(_options.value.value_or("")));        // Also one that isn't valid: then it says so
}

Reason HostField::why_not(const std::string &text) const
{
    return text.empty() ? no_value() : net::host_kind(text) != net::HostKind::None ? Reason{} : because("not_a_host");
}

std::string HostField::normal(const std::string &text) const
{
    std::string to = text;
    for (char &letter : to) {
        letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    }
    return to;
}

KeyPage HostField::first_page() const
{
    return !_text.empty() && _text.find_first_not_of("0123456789.") == std::string::npos ? KeyPage::Numbers : KeyPage::Letters;
}

std::string HostField::note() const
{
    static const char *const names[] = {"", "host_name", "host_v4", "host_v6"};
    return _text.empty() || kind() == net::HostKind::None ? "" : word(names[static_cast<int>(kind())]);
}

Ref<HostField> host_field(lv_obj_t *parent, HostOptions options)
{
    return make_field<HostField>(parent, std::move(options));
}

// --- Signal and NetworkRow ----------------------------------------------------------------------------------------

static Extent signal_extent(const Theme &theme, int high)
{
    return {theme.metrics.tiny ? 11 : high * 5 / 4, high};
}

// What isn't reached is only a line at the bottom, so that it takes no colour to tell
static void paint_signal(Painter &p, Box box, int bars, uint32_t color, uint32_t rest)
{
    const bool tiny = p.theme.metrics.tiny;
    const int gap = tiny ? 1 : LV_MAX(2, box.w / 12), wide = (box.w - 3 * gap) / 4, low = tiny ? 1 : LV_MAX(2, p.theme.px(3));
    for (int i = 0; i < 4; i++) {
        const int high = i < bars ? box.h * (2 + i) / 5 : low;
        p.rect({box.x + i * (wide + gap), box.bottom() - high, wide, high}, tiny ? 0 : LV_MIN(p.theme.control_radius(wide), wide / 3), i < bars ? color : rest);
    }
}

static float share_of(int dbm, float share)
{
    return dbm ? net::signal_share(dbm) : within(0, share, 1, 0);
}

// By another scale than that of Wi-Fi, if it is told so
static float signal_part(const SignalOptions &options)
{
    if (options.dbm == 0 || (options.none_at == -90 && options.best_at == -30)) {
        return share_of(options.dbm, options.share);
    }
    return LV_CLAMP(0.0f, static_cast<float>(options.dbm - options.none_at) / static_cast<float>(LV_MAX(1, options.best_at - options.none_at)), 1.0f);
}

Signal::Signal(lv_obj_t *parent, SignalOptions options) : Component(parent, "signal", options.label), _options(std::move(options)), _share(signal_part(_options))
{
    _options.known = _options.known && (_options.dbm || std::isfinite(_options.share));        // What isn't a number isn't known
}

void Signal::set_dbm(int dbm)
{
    _options.dbm = dbm;
    _options.share = 0;
    _share = dbm ? signal_part(_options) : net::signal_share(0);        // Here 0 is a strength
    resize();
}

void Signal::set_share(float share)
{
    _options.dbm = 0;
    _options.known = std::isfinite(share);
    _share = share_of(0, share);
    resize();
}

void Signal::set_known(bool known)
{
    _options.known = known;
    resize();
}

std::string Signal::number() const
{
    return !_options.known ? "--" : _options.dbm ? std::to_string(_options.dbm) + " dBm" : std::string();
}

std::string Signal::reads() const
{
    const std::string value = !_options.known ? word("not_known") : joined({word("bars_of", {{"n", std::to_string(bars())}, {"all", "4"}}), _options.shows_dbm ? number() : std::string()});
    return word("label_and_value", {{"label", label().empty() ? word("signal") : label()}, {"value", value}});
}

static int signal_gap(const Theme &theme)
{
    return theme.metrics.tiny ? 3 : theme.px(12);
}

Extent Signal::measure(int)
{
    const Theme &t = theme();
    Extent all = signal_extent(t, t.metrics.tiny ? 8 : t.icon(_options.size));
    if (_options.shows_dbm && !number().empty()) {
        all.w += signal_gap(t) + text_width(t.body(), number()) + 1;
        all.h = LV_MAX(all.h, t.body().cap);
    }
    return all;
}

void Signal::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const Extent all = signal_extent(t, t.metrics.tiny ? 8 : t.icon(_options.size));
    paint_signal(p, {0, bounds().h - all.h, all.w, all.h}, _options.known ? bars() : 0, readable(colors.primary.color, behind(), 3), readable(colors.outline, behind(), 3));
    if (_options.shows_dbm) {
        const int left = all.w + signal_gap(t);
        p.text(t.body(), number(), {left, 0, bounds().w - left, bounds().h}, Align::Left, _options.known ? readable(colors.background.on, behind()) : readable(colors.muted, behind()));
    }
}

Ref<Signal> signal(lv_obj_t *parent, SignalOptions options)
{
    return make<Signal>(parent, std::move(options));
}

NetworkRow::NetworkRow(lv_obj_t *parent, NetworkRowOptions options)
    : Component(parent, options.id, options.name), _options(std::move(options)), _share(share_of(_options.dbm, _options.share))
{
    set_width(FILL);
    set_touchable(true);
}

void NetworkRow::set_share(float share)
{
    _share = share_of(0, share);
    invalidate();
}

void NetworkRow::set_in_use(bool in_use)
{
    if (in_use != _options.in_use) {
        _options.in_use = in_use;
        invalidate();
        changed();
    }
}

void NetworkRow::activate(int)
{
    call(_options.on_press);
}

Extent NetworkRow::measure(int width)
{
    const Theme &t = theme();
    return {width, t.control(Size::Medium) + (t.metrics.tiny ? 0 : t.px(4))};
}

int NetworkRow::stop_radius(int) const
{
    return LV_MIN(theme().card_radius(), theme().control_radius(bounds().h));
}

void NetworkRow::paint(Painter &p)
{
    const Theme &t = theme();
    const Colors &colors = t.colors();
    const uint32_t under = behind();
    const bool tiny = t.metrics.tiny;
    const int pad = tiny ? 2 : t.px(18), gap = tiny ? 3 : t.px(10), icon = tiny ? 8 : t.icon(Size::Small);
    if (stops() && (state() & PRESSED)) {
        p.rect(bounds(), stop_radius(0), row_pressed(t, under));
    }
    if (_options.in_use) {
        p.icon(icons::check, pad + icon / 2, bounds().cy(), icon, readable(colors.primary.color, under, 3), tiny ? 1 : 1.4f);
    }
    const int left = pad + icon + gap;          // Also without the mark, so that names are below each other
    const Extent bars = signal_extent(t, icon);
    int right = bounds().w - pad - bars.w;
    paint_signal(p, {right, (bounds().h - bars.h) / 2, bars.w, bars.h}, this->bars(), colors.background.on, readable(colors.outline, under, 3));
    right -= gap;
    if (_options.secured) {
        p.icon(icons::lock, right - icon / 2, bounds().cy(), icon, readable(colors.muted, under, 3));
    }
    right -= icon + gap;
    p.text(t.body(), label(), {left, 0, right - left, bounds().h}, Align::Left, colors.background.on);
}

void NetworkRow::describe(std::vector<Affordance> &to) const
{
    if (stops()) {
        Affordance one = about(Kind::Action);
        one.label = _options.in_use ? word("label_and_part", {{"label", one.label}, {"part", word("in_use")}}) : one.label;
        to.push_back(std::move(one));
    }
}

Result NetworkRow::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

Ref<NetworkRow> network_row(lv_obj_t *parent, NetworkRowOptions options)
{
    return make_with<NetworkRow>(parent, std::move(options));
}

} // namespace arx
