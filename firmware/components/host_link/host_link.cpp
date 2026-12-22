#include "host_link.hpp"

#include "cable_network.hpp"
#include "log_keeper.hpp"

#include <atomic>
#include <cerrno>
#include <cstdarg>

#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keys.hpp"
#include "lwip/sockets.h"
#include "session.hpp"

namespace host_link {

static const char *TAG = "host_link";
static constexpr int PORT = 8032;
static constexpr int POLL_MS = 100;
static constexpr int SEND_S = 10;
static constexpr int RETRY_MS = 5000;
static constexpr size_t STACK = 10 * 1024;      // In internal RAM, as flash writes need
static constexpr uart_port_t UART = static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM);
static constexpr int UART_BUFFER = 48 * 1024;
static constexpr int UART_FULL = 64;            // Of 128 bytes: leaves 0.3 ms to fetch them

static Shared s_shared;
static std::atomic<bool> s_pairing;
static std::atomic<bool> s_network_in_use = false;

namespace {

// The serial port that also carries the log
class Cable: public Connection {
public:
    int read(char *buffer, size_t size) override
    {
        const int first = uart_read_bytes(UART, buffer, 1, pdMS_TO_TICKS(POLL_MS));
        if (first <= 0) {
            return 0;
        }
        size_t waiting = 0;
        uart_get_buffered_data_len(UART, &waiting);
        const int more = uart_read_bytes(UART, buffer + 1, std::min(waiting, size - 1), 0);
        return 1 + std::max(more, 0);
    }
    void write(const std::string &data) override
    {
        uart_write_bytes(UART, data.data(), data.size());
    }
    void in_use(bool on) override
    {
        if (on) {
            log_keeper::set_serial(false);
        } else {
            log_keeper::set_serial(true);
        }
    }
    bool is_cable() const override
    {
        return true;
    }
    size_t window() const override
    {
        return UART_BUFFER * 2 / 3;
    }
    size_t acknowledge_every() const override
    {
        return 1;
    }
    int patience_s() const override
    {
        return 10;
    }
};

class Network: public Connection {
public:
    explicit Network(int fd): _fd(fd)
    {
        const timeval wait = {0, POLL_MS * 1000}, patience = {SEND_S, 0};
        const int yes = 1;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof(patience));
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    }
    ~Network() override
    {
        close(_fd);
    }
    int read(char *buffer, size_t size) override
    {
        const int got = recv(_fd, buffer, size, 0);
        return got > 0 ? got : got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    }
    void write(const std::string &data) override
    {
        for (size_t done = 0; done < data.size();) {
            const int sent = send(_fd, data.data() + done, data.size() - done, 0);
            if (sent <= 0) {
                return;         // The next read tells
            }
            done += sent;
        }
    }
    bool is_cable() const override
    {
        return false;
    }
    size_t window() const override
    {
        return 32 * 1024;       // Fits the Wi-Fi buffers: see sdkconfig.defaults
    }
    size_t acknowledge_every() const override
    {
        return 16 * 1024;
    }
    int patience_s() const override
    {
        return 20;
    }

private:
    int _fd;
};

} // namespace

static void serve_cable(void *)
{
    Cable cable;
    serve(cable, s_shared);
}

static void serve_network(void *)
{
    while (true) {
        const int server = socket(AF_INET, SOCK_STREAM, 0);
        const int yes = 1;
        setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(PORT);
        if (server >= 0 && bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 &&
                listen(server, 1) == 0) {
            int client;
            while ((client = accept(server, nullptr, nullptr)) >= 0) {
                Network network(client);
                s_network_in_use = true;
                serve(network, s_shared);
                s_network_in_use = false;
            }
        }
        ESP_LOGW(TAG, "Cannot listen: errno %d", errno);
        if (server >= 0) {
            close(server);
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
}

bool shares_network()
{
    return cable_network::is_on();
}

bool network_in_use()
{
    return s_network_in_use;
}

void keep_log()
{
    log_keeper::start();
}

void start(std::function<const char *()> busy, std::function<void()> before_change)
{
    s_shared.busy = std::move(busy);
    s_shared.before_change = std::move(before_change);
    s_shared.pairing = [] {
        return s_pairing.load();
    };
    // The log goes through the driver too, so that it can't land inside a message
    if (uart_driver_install(UART, UART_BUFFER, 0, 0, nullptr, 0) == ESP_OK) {
        uart_set_rx_full_threshold(UART, UART_FULL);
        uart_vfs_dev_use_driver(UART);
        // What came while starting has filled the hardware's buffer, which then never reports more
        uart_flush_input(UART);
        xTaskCreatePinnedToCore(serve_cable, "link_cable", STACK, nullptr, 4, nullptr, 0);
    } else {
        ESP_LOGW(TAG, "No link by cable");
    }
    xTaskCreatePinnedToCore(serve_network, "link_wifi", STACK, nullptr, 4, nullptr, 0);
}

void set_pairing(bool on)
{
    s_pairing = on;
}

std::vector<std::string> computers()
{
    return keys::names();
}

void forget_computers()
{
    keys::forget_all();
}

} // namespace host_link
