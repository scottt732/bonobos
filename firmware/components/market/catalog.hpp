#pragma once

#include <functional>
#include <string>
#include <vector>

/**
 * The stores' apps, and installing them over the internet. Work happens on a task of its own; everything here returns
 * at once and can be called from any task. The signature decides what gets installed, not the store's list.
 */
namespace catalog {

struct Item {
    std::string id, name, description;
    std::string version;            // In the store, or empty if no store has it
    std::string installed;          // Version on the device, or empty
    int api = 0, size = 0;
    std::string store;              // Its key
    bool other_store = false;       // The installed one is signed by someone else

    bool newer() const;             // The store has an update
};

struct Store {
    std::string key, name, repository;
    std::string problem;            // Why its list is missing or old
    bool sign_in = false;           // Only people who were given access can see it
    bool official = false;
};

struct State {
    std::vector<Item> items;
    std::vector<Store> stores;
    bool checking = false;
    bool checked = false;           // At least once since starting
    std::string busy_with;          // Id of the app being installed or removed
    int percent = 0;
    std::string failed, error;      // The last app that failed, and why
};

struct SignIn {
    enum class Step { None, Starting, Waiting, Done, Failed } step = Step::None;
    std::string code, address, error;
};

/** Checks once a day from now on, and installs updates by itself if that is on */
void start();
/** Rises with every change of state() or sign_in() */
int revision();
State state();

void check();
void install(const std::string &id, const std::string &store);
void update_all();
void remove(const std::string &id, std::function<void(const char *error)> done = nullptr);
void forget_store(const std::string &key);

/** These two only from the screen's task */
bool automatic();
void set_automatic(bool on);

/** For private stores: GitHub shows a code to type on a phone, so no password is typed here */
bool can_sign_in();
void start_sign_in();
void stop_sign_in();
SignIn sign_in();
bool signed_in();
void sign_out();

} // namespace catalog
