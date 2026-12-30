#pragma once

#include "entry.hpp"
#include "field.hpp"
#include "net.hpp"

// Fields to set addresses and networks with. net.hpp has the arithmetic
namespace arx {

// What fields with an address share
class AddressField : public Field {
protected:
    using Field::Field;
    static void add_v4(std::vector<Piece> &to, uint32_t address, bool empty);
    static void add_v6(std::vector<Piece> &to, const net::V6 &address, bool open);
    static bool byte_of(uint32_t address, int part, Affordance &to);
};

enum class Ipv4Kind : uint8_t {
    Any,
    Host,           // What one device can have: net::is_host()
    Private,        // 10.x.x.x, 172.16.x.x to 172.31.x.x or 192.168.x.x
};

struct Ipv4Options {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // Empty: none if that is allowed, or else 0.0.0.0. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once. Required, it can start empty too, and isn't valid then
    Ipv4Kind kind = Ipv4Kind::Any;
    int prefix = -1;                            // For Host: of the network that it is in
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class Ipv4Field final : public AddressField {
public:
    Ipv4Field(lv_obj_t *parent, Ipv4Options options);
    std::string value() const;
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override;       // Also one of the wrong kind
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 4; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == '.' || letter == ',' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    bool has_note() const override { return _options.kind != Ipv4Kind::Any || required(); }
    bool number_of(int part, Affordance &to) const override { return byte_of(_address, part, to); }
    const char *id_endings() const override { return "-part-1 -part-2 -part-3 -part-4"; }

private:
    Reason why_it_wont() const override;
    void begin_again() override { _address = 0; }
    void put(uint32_t address);
    const char *problem(uint32_t address) const;        // The id of a reason, or nullptr
    Ipv4Options _options;
    uint32_t _address = 0;
};
Ref<Ipv4Field> ipv4_field(lv_obj_t *parent, Ipv4Options options);

struct Ipv6Options {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "::";    // Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    bool by_digit = true;                       // A press while a group is held goes on to its next digit, and after the fourth lets go.
                                                // Without it turning goes through all 65536 values
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Shortened as long as nothing is held. Then all groups show.
class Ipv6Field final : public AddressField {
public:
    Ipv6Field(lv_obj_t *parent, Ipv6Options options);
    std::string value() const { return has_value() ? net::v6_text(_address) : std::string(); }
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 8; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == ' ' ? part + 1 : -1; }
    bool take_whole(const std::string &text) override { return text.find("::") != std::string::npos && take(text); }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;
    bool has_note() const override { return true; }
    bool breaks() const override { return true; }
    int places(int) const override { return _options.by_digit ? 4 : 0; }

private:
    void begin_again() override { _address = {}; }
    Ipv6Options _options;
    net::V6 _address;
};
Ref<Ipv6Field> ipv6_field(lv_obj_t *parent, Ipv6Options options);

struct PrefixOptions {
    std::string label{};
    std::string id{};
    net::Family family = net::Family::V4;
    FieldNumber value = -1;                     // -1: 24 for IPv4, 64 for IPv6. It can be none, or nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    int width = FILL;
    std::function<void(FieldNumber prefix)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// "/24", and for IPv4 the mask that it stands for
class PrefixField final : public Field {
public:
    PrefixField(lv_obj_t *parent, PrefixOptions options);
    FieldNumber value() const { return !known() ? FieldNumber() : is_empty() ? FieldNumber::none() : FieldNumber(_prefix); }
    bool set_value(FieldNumber prefix);         // Neither calls back. False, and nothing changed, if it isn't valid
    bool set_text(const std::string &text);     // "/24" or "24"
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_text(text); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 1; }
    void describe(std::vector<Affordance> &to) const override { describe_number(to, _prefix, 0, most(), {}); }

protected:
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int) const override { return letter == '/' ? 0 : -1; }
    bool take(const std::string &text) override;
    std::string note() const override;
    bool has_note() const override { return _options.family == net::Family::V4; }
    Result perform(const std::string &, const Operation &operation) override { return perform_number(operation, _prefix, 0, most()); }

private:
    void begin_again() override { _prefix = most() == 32 ? 24 : 64; }
    int most() const { return _options.family == net::Family::V6 ? 128 : 32; }
    PrefixOptions _options;
    int _prefix;
};
Ref<PrefixField> prefix_field(lv_obj_t *parent, PrefixOptions options);

struct MaskOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "255.255.255.0";         // Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One of the 33 masks that there are
class MaskField final : public Field {
public:
    MaskField(lv_obj_t *parent, MaskOptions options);
    std::string value() const { return has_value() ? net::v4_text(net::mask_of(_prefix)) : std::string(); }
    int prefix() const { return _prefix; }
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, for anything else
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 1; }
    void describe(std::vector<Affordance> &to) const override { describe_number(to, _prefix, 0, 32, value()); }

protected:
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;         // While someone types a mask it isn't one yet
    void empty_part(int) override {}
    bool take(const std::string &text) override;
    std::string note() const override { return has_value() ? "/" + std::to_string(_prefix) : std::string(); }
    bool has_note() const override { return true; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    void begin_again() override { _prefix = 24; }
    MaskOptions _options;
    int _prefix = 24;
};
Ref<MaskField> mask_field(lv_obj_t *parent, MaskOptions options);

struct CidrOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "192.168.1.0/24";        // Of either family. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    bool by_digit = true;                       // As for ipv6_field
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// An address and its prefix. The address may be any in the network, and stays as it was set.
class CidrField final : public AddressField {
public:
    CidrField(lv_obj_t *parent, CidrOptions options);
    std::string value() const { return has_value() ? net::cidr_text(_cidr) : std::string(); }
    bool set_value(const std::string &text);    // Also of the other family. Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    int prefix() const { return _cidr.prefix; }
    std::string network() const { return net::network_text(_cidr); }
    std::string first_host() const { return net::first_host_text(_cidr); }
    std::string last_host() const { return net::last_host_text(_cidr); }
    std::string broadcast() const { return net::broadcast_text(_cidr); }        // Empty where there is none
    std::string hosts() const { return net::host_count_text(_cidr); }           // "254", or "2^64" for IPv6
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return addresses() + 1; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override;
    bool take_whole(const std::string &text) override { return text.find('/') != std::string::npos && take(text); }      // Also one of the other family
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;
    bool has_note() const override { return true; }
    bool breaks() const override { return true; }
    int row_of(int part, int rows) const override;
    int places(int part) const override { return _options.by_digit && v6() && part < 8 ? 4 : 0; }
    bool number_of(int part, Affordance &to) const override;
    const char *id_endings() const override { return "-part-1 -part-2 -part-3 -part-4 -prefix"; }

private:
    void begin_again() override { net::parse_cidr("192.168.1.0/24", _cidr); }
    bool v6() const { return _cidr.family == net::Family::V6; }
    int addresses() const { return v6() ? 8 : 4; }
    CidrOptions _options;
    net::Cidr _cidr;
};
Ref<CidrField> cidr_field(lv_obj_t *parent, CidrOptions options);

struct PortOptions {
    std::string label{};
    std::string id{};
    FieldNumber value = 80;                     // It can be none, or nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    bool allow_zero = false;                    // 0: any, or none
    bool names = false;                         // Says which service a well-known one is for
    int width = FILL;
    std::function<void(FieldNumber port)> on_change{};
    std::function<void(FieldNumber port)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Its parts are the five digits, and turning one goes through those that give a port
class PortField final : public Field {
public:
    PortField(lv_obj_t *parent, PortOptions options);
    FieldNumber value() const { return !known() ? FieldNumber() : is_empty() ? FieldNumber::none() : FieldNumber(_port); }
    bool set_value(FieldNumber port);           // Neither calls back. False, and nothing changed, if it isn't valid
    bool set_text(const std::string &text);
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_text(text); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 5; }
    void describe(std::vector<Affordance> &to) const override { describe_number(to, _port, lowest(), 65535, {}); }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value().text(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    // A number is typed from its first digit on, wherever the dial is, and gets longer from there
    Typed enter_part(int, const std::string &run) override { return take(run) ? Typed::More : Typed::Refused; }
    void enter_letter(const std::string &letter) override;
    void empty_part(int) override { take(std::to_string(lowest())); }
    bool take(const std::string &text) override;
    std::string note() const override;
    bool has_note() const override { return _options.names; }
    Result perform(const std::string &, const Operation &operation) override { return perform_number(operation, _port, lowest(), 65535); }

private:
    void begin_again() override { _port = 80; }
    int lowest() const { return _options.allow_zero ? 0 : 1; }
    PortOptions _options;
    int _port;
};
Ref<PortField> port_field(lv_obj_t *parent, PortOptions options);

struct MacOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "00:00:00:00:00:00";     // With ':' or '-', or without. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    char separator = ':';                       // ':', '-', or 0 for none
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

class MacField final : public Field {
public:
    MacField(lv_obj_t *parent, MacOptions options);
    std::string value() const { return has_value() ? net::mac_text(_mac, _options.separator) : std::string(); }
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    bool is_local() const { return net::is_local(_mac); }
    bool is_multicast() const { return net::is_multicast(_mac); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return 6; }

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return value(); }
    void tell_done() override { call(_options.on_done, value()); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == '-' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;
    bool has_note() const override { return true; }
    bool breaks() const override { return theme().metrics.tiny; }
    int row_of(int part, int rows) const override { return part * rows / 6; }

private:
    void begin_again() override { _mac = {}; }
    MacOptions _options;
    net::Mac _mac{};
};
Ref<MacField> mac_field(lv_obj_t *parent, MacOptions options);

struct HostOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};
    std::function<void(const std::string &text)> on_done{};             // A person is done with it, and it will do: Enter, leaving it, or all of it given at once
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A name or an address of either family. It is typed as in a text field, and its wheel has only what one can have in it
class HostField final : public LetterField {
public:
    HostField(lv_obj_t *parent, HostOptions options);
    const std::string &value() const { return _text; }
    bool set_value(const std::string &text) { return set_text(text); }  // Doesn't call back. False, and nothing changed, if it isn't valid
    net::HostKind kind() const { return net::host_kind(_text); }
    using LetterField::why_not;
    Reason why_not(const std::string &text) const override;

protected:
    bool ends() const override { return true; }
    std::string in_it() const override { return _text; }
    void tell_done() override { call(_options.on_done, _text); }
    void edited() override { call(_options.on_change, _text, is_valid()); }
    void finished() override { say_done(); }
    void say_done() override { Field::say_done(); }
    std::string wheel() const override { return "abcdefghijklmnopqrstuvwxyz0123456789-.:"; }
    std::string normal(const std::string &text) const override;         // Names and addresses mean the same in capitals
    KeyPage first_page() const override;        // Numbers for an IPv4 address
    std::string said() const override { return _text; }
    std::string note() const override;
    bool has_note() const override { return true; }

private:
    HostOptions _options;
};
Ref<HostField> host_field(lv_obj_t *parent, HostOptions options);

struct SignalOptions {
    int dbm = 0;                                // -30 is the best, -90 is none. 0: see share
    float share = 0;                            // 0 to 1
    Size size = Size::Medium;
    std::string label{};                        // For who doesn't see it. Not drawn
    bool known = true;                          // False: the radio hasn't said it. The bars are empty then, and it says so
    bool shows_dbm = false;                     // The number beside the bars, for who looks for a better place
    int none_at = -90, best_at = -30;           // dBm where there is no bar any more, and where there couldn't be more. As for Wi-Fi: others hear less, such as LoRa
};

// Four bars
class Signal final : public Component {
public:
    Signal(lv_obj_t *parent, SignalOptions options);
    void set_dbm(int dbm);
    void set_share(float share);
    void set_known(bool known);
    float share() const { return _share; }
    int bars() const { return net::signal_bars(_share); }
    std::string reads() const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return 0; }

private:
    std::string number() const;                 // "-67 dBm"
    SignalOptions _options;
    float _share;
};
Ref<Signal> signal(lv_obj_t *parent, SignalOptions options);

struct NetworkRowOptions {
    std::string name{};
    std::string id{};
    int dbm = 0;                                // As for signal
    float share = 0;
    bool secured = false;
    bool in_use = false;
    std::function<void()> on_press{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A Wi-Fi network in a list
class NetworkRow final : public Component {
public:
    NetworkRow(lv_obj_t *parent, NetworkRowOptions options);
    void set_dbm(int dbm) { set_share(net::signal_share(dbm)); }
    void set_share(float share);
    int bars() const { return net::signal_bars(_share); }
    bool in_use() const { return _options.in_use; }
    void set_in_use(bool in_use);
    int stops() const override { return _options.on_press ? 1 : 0; }
    void activate(int) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    NetworkRowOptions _options;
    float _share;
};
Ref<NetworkRow> network_row(lv_obj_t *parent, NetworkRowOptions options);

} // namespace arx
