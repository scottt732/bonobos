// Made from protocol/troubles.json by scripts/troubles.py. Don't edit.
#include "xlinx/trouble.hpp"

#include <cstring>

namespace xlinx {

static constexpr Trouble TROUBLES[] = {
    {"wifi.not_joined", "Not on a Wi-Fi network",
     "Pick a network in the settings."},
    {"wifi.no_address", "The Wi-Fi gives no address",
     "Restart the router, or try another network."},
    {"address.missing", "There is no broker address yet",
     "Enter the address of the MQTT broker that your xlinx engine uses."},
    {"address.unreadable", "The address can't be read",
     "It looks like mqtt://broker.local:1883, or ws://broker.local:9001 for a WebSocket."},
    {"address.not_encrypted", "This address would send the password unprotected",
     "Use one that starts with wss://. Without encryption, xlinx only connects to a broker on this computer."},
    {"name.unknown", "No computer with this name was found",
     "Check the spelling. Names at home often work only on that network, or with its VPN."},
    {"network.offline", "There is no network",
     "Connect to a network. xlinx tries again by itself."},
    {"network.no_route", "There is no way to the broker from this network",
     "Join the network the broker is on, or switch on its VPN."},
    {"network.refused", "Nothing answers at this port",
     "The computer is there. Check that the broker is running, and that the port is right."},
    {"network.silent", "The broker doesn't answer",
     "Check that its computer is on and on the same network. A firewall can also cause this."},
    {"network.reset", "The connection was cut at once",
     "Check the port, and whether the broker expects an encrypted connection."},
    {"network.not_allowed", "xlinx may not use the local network",
     "Allow it in the system's privacy settings, under Local Network."},
    {"network.unknown", "The broker can't be reached",
     "Check that it is running, that the address and the port are right, and that you are on its network."},
    {"tls.not_spoken", "The broker doesn't encrypt at this port",
     "Use the port for encrypted connections, or an address without encryption."},
    {"tls.expected", "The broker wants an encrypted connection",
     "Use an address that starts with mqtts:// or wss://."},
    {"tls.changed", "This is not the engine from the setup",
     "If xlinx was installed anew there, set this up again. Otherwise something else answers in its place."},
    {"tls.expired", "The broker's certificate has expired",
     "Whoever runs the broker has to renew it."},
    {"tls.not_yet_valid", "The broker's certificate isn't valid yet",
     "Check the date and time, here and at the broker."},
    {"tls.wrong_date", "The broker's certificate isn't valid today",
     "It has expired, or a clock is wrong. Check the date here first."},
    {"tls.wrong_name", "The certificate is for another name",
     "Use the name that the certificate was made for, and not a number."},
    {"tls.unknown_issuer", "This device doesn't trust the broker's certificate",
     "The broker needs one from a public issuer."},
    {"tls.other", "The encrypted connection failed",
     "Check that this port is for encrypted connections, and look at the broker's certificate."},
    {"websocket.not_offered", "This port offers no WebSocket",
     "Check the port and the path. Brokers often have a port of their own for WebSockets, and the path is mostly /mqtt."},
    {"websocket.no_mqtt", "The WebSocket there isn't for MQTT",
     "Check the port and the path. Another program may answer there."},
    {"broker.not_mqtt", "What answers there isn't an MQTT broker",
     "Check the port. It may be the broker's WebSocket port or its web page."},
    {"broker.version", "The broker doesn't speak MQTT 3.1.1",
     "Allow this version at the broker, or update it."},
    {"broker.client_id", "The broker doesn't accept the client's id",
     "Allow ids that start with xlinx- at the broker."},
    {"broker.unavailable", "The broker is there, but takes no connections now",
     "It may be starting, or full. xlinx tries again by itself."},
    {"broker.closed", "The broker ended the connection without an answer",
     "It may refuse the sign-in without saying so. Its log can tell."},
    {"broker.silent", "The sign-in gets no answer",
     "It may not be a broker, or one that wants an encrypted connection. Check the address and the port, and look into the broker's log."},
    {"login.needed", "The broker wants a login",
     "Enter its username and password."},
    {"login.refused", "The broker refused the sign-in",
     "Check the username and the password."},
    {"rights.read", "This login may not read all that xlinx needs",
     "Whoever runs the broker can allow it."},
    {"rights.write", "This login may not write what xlinx needs",
     "Whoever runs the broker can allow it."},
    {"rights.own", "The check's own message didn't come back",
     "This login may not write under its own name, or may not read there. Whoever runs the broker can allow both."},
    {"rights.closed", "The broker ended the connection when asked for what xlinx needs",
     "Some brokers do that when a login isn't allowed something. Whoever runs the broker can look into its log."},
    {"engine.unseen", "No xlinx engine can be seen at this broker",
     "Start the engine, and check that it uses the same broker and prefix. If it is running, this login may not read what the engine says, and whoever runs the broker can allow it."},
    {"engine.silent", "The xlinx engine doesn't answer",
     "Check that it is running, or start it again."},
    {"engine.older", "The xlinx engine is too old for this",
     "Update the engine."},
    {"engine.newer", "The xlinx engine is newer than this",
     "Update xlinx here."},
    {"lost.silent", "The broker stopped answering",
     "xlinx connects again by itself."},
    {"lost.closed", "The connection ended",
     "xlinx connects again by itself. If it keeps ending at once, a second copy may use the same id."},
};

const Trouble *find_trouble(const char *key)
{
    for (const Trouble &t : TROUBLES) {
        if (key && std::strcmp(t.key, key) == 0) {
            return &t;
        }
    }
    return nullptr;
}

} // namespace xlinx
