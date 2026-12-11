// Self-updater: GitHub Releases of the project repo, tags "<prefix><version>".
// Flow (same idea as the GT5 recomp launcher's "Update now"): check -> show what's new ->
// download the platform's package -> check its SHA-256 -> unpack -> swap files -> restart.
// Kept: settings.ini, memcards/, logs/, disc images. The old game program stays as ps2run.previous.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace gt4l {

struct Release {
    std::string tag, version, name, notes, published, page_url;
    bool prerelease = false;
    std::string asset_name, asset_url, sums_url;
    std::int64_t asset_size = 0;
};

// -1 / 0 / 1. "v0.1.10" > "v0.1.9"; "0.2.0-beta" < "0.2.0".
int compare_versions(const std::string &a, const std::string &b);

class Updater {
public:
    enum class State { Idle, Checking, UpToDate, Available, Downloading, Verifying, Installing, Done, Failed };

    struct Snapshot {
        State state = State::Idle;
        std::string message;
        Release latest;
        std::vector<Release> history;  // newest first, this channel
        float progress = 0.0f;         // download 0..1
        std::string checked_at;
    };

    Updater(std::string repo, std::string tag_prefix, std::string current_version, std::string base_dir);
    ~Updater();

    void check(bool include_test);
    void install();  // the Available release
    Snapshot snapshot() const;
    const std::string &repo() const { return repo_; }
    const std::string &current() const { return current_; }

    // Removes leftovers of the last update (old launcher copy, unpack folder).
    static void cleanup(const std::string &base_dir);

    // For tests: parse a GitHub /releases answer.
    static std::vector<Release> parse_releases(const std::string &json, const std::string &prefix, bool include_test,
                                               std::string &error);

private:
    void run(void (Updater::*job)());
    void do_check();
    void do_install();
    void set(State s, const std::string &msg);
    bool fetch(const std::string &url, const std::string &out_path, std::string &error);
    bool apply(const std::string &new_dir, std::string &error);

    std::string repo_, prefix_, current_, base_;
    bool include_test_ = false;
    mutable std::mutex mu_;
    Snapshot snap_;
    std::string download_path_;
    std::thread worker_;
    std::atomic<bool> busy_{false};
};

}  // namespace gt4l
