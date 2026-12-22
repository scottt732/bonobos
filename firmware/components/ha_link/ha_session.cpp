#include "ha_session.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ha_link {

namespace {

// Message numbers from api.proto
enum Message : uint32_t {
    HELLO_REQUEST = 1,
    HELLO_RESPONSE = 2,
    AUTH_REQUEST = 3,
    AUTH_RESPONSE = 4,
    DISCONNECT_REQUEST = 5,
    DISCONNECT_RESPONSE = 6,
    PING_REQUEST = 7,
    PING_RESPONSE = 8,
    DEVICE_INFO_REQUEST = 9,
    DEVICE_INFO_RESPONSE = 10,
    LIST_ENTITIES_REQUEST = 11,
    LIST_SENSOR = 16,
    LIST_TEXT_SENSOR = 18,
    LIST_ENTITIES_DONE = 19,
    SUBSCRIBE_STATES_REQUEST = 20,
    SENSOR_STATE = 25,
    TEXT_SENSOR_STATE = 27,
    SUBSCRIBE_ACTIONS_REQUEST = 34,
    ACTION_REQUEST = 35,
    SUBSCRIBE_HA_STATES_REQUEST = 38,
    SUBSCRIBE_HA_STATE_RESPONSE = 39,
    HA_STATE_RESPONSE = 40,
    SUBSCRIBE_VOICE_REQUEST = 89,
    VOICE_REQUEST = 90,
    VOICE_RESPONSE = 91,
    VOICE_EVENT = 92,
    VOICE_AUDIO = 106,
    ACTION_RESPONSE = 130,
};

// What this device can do for Assist: listen, speak, and carry audio on this connection
constexpr uint32_t VOICE_FEATURES = 1 << 0 | 1 << 1 | 1 << 2;
constexpr uint32_t DIAGNOSTIC = 2;      // Category of an entity
constexpr uint32_t VOICE_USE_VAD = 1;   // Home Assistant notices when the person stops talking

enum class Read { Ok, NeedMore, Bad };

Read read_varint(const char *data, size_t size, size_t &pos, uint32_t &value)
{
    uint64_t result = 0;
    for (int i = 0; i < 5; i++) {
        if (pos + i >= size) {
            return Read::NeedMore;
        }
        const uint8_t b = static_cast<uint8_t>(data[pos + i]);
        result |= static_cast<uint64_t>(b & 0x7F) << (7 * i);
        if (!(b & 0x80)) {
            if (result > UINT32_MAX) {
                return Read::Bad;
            }
            pos += i + 1;
            value = static_cast<uint32_t>(result);
            return Read::Ok;
        }
    }
    return Read::Bad;
}

void put_varint(std::string &out, uint32_t value)
{
    while (value >= 0x80) {
        out += static_cast<char>(value | 0x80);
        value >>= 7;
    }
    out += static_cast<char>(value);
}

void put_number(std::string &out, uint32_t field, uint32_t value)
{
    put_varint(out, field << 3);
    put_varint(out, value);
}

void put_string(std::string &out, uint32_t field, const std::string &value)
{
    put_varint(out, field << 3 | 2);
    put_varint(out, static_cast<uint32_t>(value.size()));
    out += value;
}

void put_fixed(std::string &out, uint32_t field, uint32_t value)
{
    put_varint(out, field << 3 | 5);
    for (int i = 0; i < 4; i++) {
        out += static_cast<char>(value >> (8 * i));
    }
}

void put_text(std::string &out, uint32_t field, const std::string &value)
{
    if (!value.empty()) {
        put_string(out, field, value);
    }
}

uint32_t key_of(size_t index)
{
    return static_cast<uint32_t>(index) + 1;
}

void put_message(std::string &out, uint32_t type, const std::string &body = {})
{
    out += '\0';
    put_varint(out, static_cast<uint32_t>(body.size()));
    put_varint(out, type);
    out += body;
}

void list_sensor(std::string &out, size_t index, const Sensor &sensor)
{
    std::string body;
    put_string(body, 1, sensor.id);
    put_fixed(body, 2, key_of(index));
    put_string(body, 3, sensor.name);
    put_text(body, 5, sensor.icon);
    if (sensor.number) {
        put_text(body, 6, sensor.unit);
        put_text(body, 9, sensor.device_class);
    }
    put_number(body, sensor.number ? 13 : 7, DIAGNOSTIC);
    put_message(out, sensor.number ? LIST_SENSOR : LIST_TEXT_SENSOR, body);
}

bool read_number(const char *data, size_t size, size_t &pos, uint64_t &value)
{
    value = 0;
    for (int i = 0; i < 10 && pos < size; i++) {
        const uint8_t b = static_cast<uint8_t>(data[pos++]);
        value |= static_cast<uint64_t>(b & 0x7F) << (7 * i);
        if (!(b & 0x80)) {
            return true;
        }
    }
    return false;
}

// Calls on_number(field, value) and on_bytes(field, data, size) for each field. False if malformed.
template <typename Number, typename Bytes>
bool for_each_field(const char *data, size_t size, Number on_number, Bytes on_bytes)
{
    size_t pos = 0;
    while (pos < size) {
        uint32_t key = 0;
        if (read_varint(data, size, pos, key) != Read::Ok) {
            return false;
        }
        const uint32_t field = key >> 3;
        switch (key & 7) {
        case 0: {
            uint64_t value = 0;
            if (!read_number(data, size, pos, value)) {
                return false;
            }
            on_number(field, value);
            break;
        }
        case 1:
        case 5: {
            const size_t width = (key & 7) == 1 ? 8 : 4;
            if (size - pos < width) {
                return false;
            }
            pos += width;
            break;
        }
        case 2: {
            uint32_t length = 0;
            if (read_varint(data, size, pos, length) != Read::Ok || length > size - pos) {
                return false;
            }
            on_bytes(field, data + pos, static_cast<size_t>(length));
            pos += length;
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

// For messages with only small numbers and text in fields 1 to 4
struct Fields {
    uint64_t number[5] = {};
    std::string text[5];
};

bool parse(const char *data, size_t size, Fields &fields)
{
    return for_each_field(data, size, [&](uint32_t field, uint64_t value) {
        if (field < 5) {
            fields.number[field] = value;
        }
    }, [&](uint32_t field, const char *bytes, size_t length) {
        if (field < 5) {
            fields.text[field].assign(bytes, length);
        }
    });
}

} // namespace

bool worth_sending(const Sensor &sensor, const std::string &value)
{
    if (!sensor.number || value.empty() || sensor.value.empty()) {
        return value != sensor.value;
    }
    const float change = std::fabs(strtof(value.c_str(), nullptr) - strtof(sensor.value.c_str(), nullptr));
    return change > 0 && change >= sensor.step;
}

void Session::sensor(std::string &out, size_t index, const Sensor &sensor)
{
    std::string body;
    put_fixed(body, 1, key_of(index));
    if (sensor.value.empty()) {
        put_number(body, 3, 1);
    } else if (sensor.number) {
        const float value = strtof(sensor.value.c_str(), nullptr);
        uint32_t bits;
        memcpy(&bits, &value, sizeof(bits));
        put_fixed(body, 2, bits);
    } else {
        put_string(body, 2, sensor.value);
    }
    put_message(out, sensor.number ? SENSOR_STATE : TEXT_SENSOR_STATE, body);
}

void Session::ping(std::string &out)
{
    put_message(out, PING_REQUEST);
}

void Session::watch(std::string &out, const std::string &entity)
{
    std::string body;
    const size_t hash = entity.find('#');
    put_string(body, 1, entity.substr(0, hash));
    if (hash != std::string::npos) {
        put_string(body, 2, entity.substr(hash + 1));
    }
    put_message(out, SUBSCRIBE_HA_STATE_RESPONSE, body);
}

void Session::voice_start(std::string &out, const std::string &conversation_id)
{
    std::string body;
    put_number(body, 1, 1);
    put_string(body, 2, conversation_id);
    put_number(body, 3, VOICE_USE_VAD);
    put_message(out, VOICE_REQUEST, body);
}

void Session::voice_abort(std::string &out)
{
    put_message(out, VOICE_REQUEST);    // "start" left out means stop
}

void Session::voice_audio(std::string &out, const void *pcm, size_t size, bool last)
{
    std::string body;
    put_string(body, 1, std::string(static_cast<const char *>(pcm), size));
    if (last) {
        put_number(body, 2, 1);
    }
    put_message(out, VOICE_AUDIO, body);
}

void Session::request(std::string &out, uint32_t id, const Action &action)
{
    std::string body;
    put_string(body, 1, action.name);
    auto put_fields = [&body](uint32_t field, const Action::Fields &fields) {
        for (const auto &[key, value] : fields) {
            std::string entry;
            put_string(entry, 1, key);
            put_string(entry, 2, value);
            put_string(body, field, entry);
        }
    };
    put_fields(2, action.data);
    put_fields(3, action.templates);
    put_number(body, 6, id);
    if (!action.answer.empty()) {
        put_number(body, 7, 1);
        put_string(body, 8, action.answer);
    }
    put_message(out, ACTION_REQUEST, body);
}

bool Session::receive(const uint8_t *data, size_t size, std::string &out)
{
    _in.append(reinterpret_cast<const char *>(data), size);
    size_t start = 0;
    bool open = true;
    while (open && start < _in.size()) {
        if (_in[start] != '\0') {
            return false;       // Encrypted, or not this protocol at all
        }
        size_t pos = start + 1;
        uint32_t length = 0, type = 0;
        Read read = read_varint(_in.data(), _in.size(), pos, length);
        if (read == Read::Ok && length > MAX_MESSAGE) {
            return false;
        }
        if (read == Read::Ok) {
            read = read_varint(_in.data(), _in.size(), pos, type);
        }
        if (read == Read::Bad) {
            return false;
        }
        if (read == Read::NeedMore || _in.size() - pos < length) {
            break;
        }
        open = handle(type, _in.data() + pos, length, out);
        start = pos + length;
    }
    _in.erase(0, start);
    return open;
}

bool Session::handle(uint32_t type, const char *body, size_t size, std::string &out)
{
    std::string reply;
    switch (type) {
    case HELLO_REQUEST:
        put_number(reply, 1, 1);
        put_number(reply, 2, 14);
        put_string(reply, 3, API_VERSION_TEXT);
        put_string(reply, 4, _identity.name);
        put_message(out, HELLO_RESPONSE, reply);
        break;
    case AUTH_REQUEST:
        put_message(out, AUTH_RESPONSE);
        break;
    case DISCONNECT_REQUEST:
        put_message(out, DISCONNECT_RESPONSE);
        return false;
    case DISCONNECT_RESPONSE:
        return false;
    case PING_REQUEST:
        put_message(out, PING_RESPONSE);
        break;
    case DEVICE_INFO_REQUEST:
        put_string(reply, 2, _identity.name);
        put_string(reply, 3, _identity.mac);
        put_string(reply, 4, API_VERSION_TEXT);
        put_string(reply, 6, _identity.model);
        put_string(reply, 12, _identity.manufacturer);
        put_string(reply, 13, _identity.friendly_name);
        if (_identity.voice) {
            put_number(reply, 17, VOICE_FEATURES);
        }
        put_message(out, DEVICE_INFO_RESPONSE, reply);
        break;
    case LIST_ENTITIES_REQUEST:
        for (size_t i = 0; _sensors && i < _sensors->size(); i++) {
            list_sensor(out, i, (*_sensors)[i]);
        }
        put_message(out, LIST_ENTITIES_DONE);
        break;
    case SUBSCRIBE_STATES_REQUEST:
        for (size_t i = 0; _sensors && i < _sensors->size(); i++) {
            sensor(out, i, (*_sensors)[i]);
        }
        _takes_sensors = true;
        break;
    case SUBSCRIBE_HA_STATES_REQUEST:
        for (const std::string &entity : _entities) {
            watch(out, entity);
        }
        _subscribed = true;
        break;
    case HA_STATE_RESPONSE: {
        Fields msg;     // 1 entity, 2 state, 3 attribute
        if (!parse(body, size, msg)) {
            break;
        }
        const std::string name = msg.text[3].empty() ? msg.text[1] : msg.text[1] + '#' + msg.text[3];
        for (size_t i = 0; i < _entities.size(); i++) {
            if (_entities[i] == name) {
                _on_state(i, msg.text[2]);
            }
        }
        break;
    }
    case SUBSCRIBE_ACTIONS_REQUEST:
        _takes_actions = true;
        break;
    case ACTION_RESPONSE: {
        Fields msg;     // 1 id, 2 success, 3 error, 4 data
        if (parse(body, size, msg)) {
            _on_reply({static_cast<uint32_t>(msg.number[1]), msg.number[2] != 0, msg.text[3], msg.text[4]});
        }
        break;
    }
    case SUBSCRIBE_VOICE_REQUEST: {
        Fields msg;
        if (parse(body, size, msg)) {
            _takes_voice = msg.number[1] != 0;
        }
        break;
    }
    case VOICE_RESPONSE: {
        Fields msg;     // 1 port, unused here; 2 error
        if (_voice && parse(body, size, msg)) {
            _voice->ready(msg.number[2] == 0);
        }
        break;
    }
    case VOICE_EVENT: {
        uint64_t event = 0;
        VoiceHandler::Data data;
        const bool ok = for_each_field(body, size, [&](uint32_t field, uint64_t value) {
            event = field == 1 ? value : event;
        }, [&](uint32_t field, const char *bytes, size_t length) {
            Fields pair;
            if (field == 2 && parse(bytes, length, pair)) {
                data.emplace_back(pair.text[1], pair.text[2]);
            }
        });
        if (_voice && ok) {
            _voice->event(static_cast<VoiceEvent>(event), data);
        }
        break;
    }
    case VOICE_AUDIO:
        if (_voice) {
            for_each_field(body, size, [](uint32_t, uint64_t) {}, [&](uint32_t field, const char *bytes, size_t length) {
                if (field == 1) {
                    _voice->audio(reinterpret_cast<const uint8_t *>(bytes), length);
                }
            });
        }
        break;
    default:
        break;      // Newer or unused messages
    }
    return true;
}

} // namespace ha_link
