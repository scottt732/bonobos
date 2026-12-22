#pragma once

#include <functional>
#include <string>

/**
 * Files from repositories on GitHub, also from private ones that the person has signed in for. What downloads runs as a
 * job on one task here, so that downloads don't happen at the same time.
 */
namespace github {

/** Reads what was kept of an earlier sign-in. Call once, after Wi-Fi is set up. */
void start();

/** Runs a job on the task, after the ones before it. Its stack is in internal RAM, so it may write flash. */
void later(std::function<void()> job);

struct Reply {
    int status = 0;                 // 0 when there was no answer
    std::string body;
};

/** Gets how much has arrived, and says whether to go on */
using Progress = std::function<bool(size_t size)>;

/** A file on a branch of owner/name. Tries again when the network fails. Only in a job, as is url(). */
Reply file(const std::string &repository, const std::string &branch, const std::string &path, size_t max_size,
           const Progress &progress = nullptr);
/** The same from a folder anywhere else */
Reply url(const std::string &folder, const std::string &path, size_t max_size, const Progress &progress = nullptr);

struct SignIn {
    enum class Step { None, Starting, Waiting, Done, Failed } step = Step::None;
    std::string code{}, address{}, error{};
};

/** For private repositories: GitHub shows a code to type on a phone, so no password is typed here */
bool can_sign_in();
void start_sign_in();
void stop_sign_in();
SignIn sign_in();
bool signed_in();
void sign_out();
/** Rises with every change of sign_in() */
int revision();
/** Called after signing in or out, on the task */
void on_access_changed(std::function<void()> then);

} // namespace github
