#include "updater.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

#include "json.hpp"
#include "platform.hpp"
#include "sha256.hpp"

namespace gt4l {

namespace pf = platform;

namespace {

#ifdef _WIN32
constexpr const char *kAssetKey = "windows-x64";
constexpr const char *kAssetExt = ".zip";
constexpr const char *kCurl = "curl.exe";
constexpr const char *kTar = "tar.exe";
#else
constexpr const char *kAssetKey = "linux-x64";
constexpr const char *kAssetExt = ".tar.gz";
constexpr const char *kCurl = "curl";
constexpr const char *kTar = "tar";
#endif

std::vector<long> version_parts(const std::string &v, std::string &suffix) {
    std::vector<long> parts;
    std::size_t i = 0;
    while (i < v.size() && !std::isdigit(static_cast<unsigned char>(v[i]))) ++i;
    while (i < v.size()) {
        long n = 0;
        bool any = false;
        while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) n = n * 10 + (v[i++] - '0'), any = true;
        if (any) parts.push_back(n);
        if (i < v.size() && v[i] == '.') {
            ++i;
            continue;
        }
        break;
    }
    suffix = i < v.size() ? v.substr(i) : std::string();
    return parts;
}

bool ends_with(const std::string &s, const std::string &tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

std::string lower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Files the update never overwrites (player data).
bool protected_file(const std::string &rel) {
    const std::string r = lower(rel);
    return r == "settings.ini" || r.rfind("memcards", 0) == 0 || r.rfind("logs", 0) == 0 || ends_with(r, ".iso");
}

}  // namespace

int compare_versions(const std::string &a, const std::string &b) {
    std::string sa, sb;
    const auto pa = version_parts(a, sa), pb = version_parts(b, sb);
    for (std::size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        const long x = i < pa.size() ? pa[i] : 0, y = i < pb.size() ? pb[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    if (sa.empty() != sb.empty()) return sa.empty() ? 1 : -1;  // 1.0 > 1.0-beta
    return sa == sb ? 0 : (sa < sb ? -1 : 1);
}

Updater::Updater(std::string repo, std::string tag_prefix, std::string current_version, std::string base_dir)
    : repo_(std::move(repo)), prefix_(std::move(tag_prefix)), current_(std::move(current_version)), base_(std::move(base_dir)) {}

Updater::~Updater() {
    if (worker_.joinable()) worker_.join();
}

void Updater::cleanup(const std::string &base_dir) {
    for (const auto &rel : pf::list_files(base_dir))
        if (ends_with(lower(rel), ".old") || ends_with(lower(rel), ".old.exe")) pf::remove_path(pf::join(base_dir, rel));
    pf::remove_path(pf::join(base_dir, "update"));
}

Updater::Snapshot Updater::snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    Snapshot s = snap_;
    if (s.state == State::Downloading && s.latest.asset_size > 0 && !download_path_.empty()) {
        const auto n = pf::file_size(download_path_);
        s.progress = n > 0 ? std::min(1.0f, static_cast<float>(n) / static_cast<float>(s.latest.asset_size)) : 0.0f;
    }
    return s;
}

void Updater::set(State st, const std::string &msg) {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.state = st;
    snap_.message = msg;
}

void Updater::run(void (Updater::*job)()) {
    if (busy_.exchange(true)) return;
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, job] {
        (this->*job)();
        busy_ = false;
    });
}

void Updater::check(bool include_test) {
    if (busy_) return;
    include_test_ = include_test;
    set(State::Checking, "Looking for a new version...");
    run(&Updater::do_check);
}

void Updater::install() {
    if (busy_) return;
    set(State::Downloading, "Starting the download...");
    run(&Updater::do_install);
}

bool Updater::fetch(const std::string &url, const std::string &out_path, std::string &error) {
    const std::string log = pf::join(pf::join(base_, "update"), "curl.log");
    pf::make_dirs(pf::join(base_, "update"));
    const int rc = pf::run_wait({kCurl, "-fsSL", "--retry", "2", "--connect-timeout", "15", "-H",
                                 "Accept: application/vnd.github+json", "-H", "User-Agent: GT4Launcher", "-o", out_path, url},
                                log);
    if (rc == 0) return true;
    if (rc == -1) error = std::string("could not run ") + kCurl + " (Windows 10 1803 or newer has it built in)";
    else {
        error = "download failed (curl exit " + std::to_string(rc) + ")";
        const std::string detail = pf::read_text(log);
        if (!detail.empty()) error += ": " + detail.substr(0, 200);
    }
    return false;
}

std::vector<Release> Updater::parse_releases(const std::string &text, const std::string &prefix, bool include_test,
                                             std::string &error) {
    std::vector<Release> out;
    json::Value root;
    if (!json::parse(text, root) || root.kind != json::Value::Array) {
        error = "GitHub's answer could not be read";
        return out;
    }
    for (const auto &r : root.a) {
        Release rel;
        rel.tag = r["tag_name"].str();
        if (rel.tag.rfind(prefix, 0) != 0 || r["draft"].boolean()) continue;
        rel.prerelease = r["prerelease"].boolean();
        if (rel.prerelease && !include_test) continue;
        rel.version = rel.tag.substr(prefix.size());
        rel.name = r["name"].str(rel.tag);
        rel.notes = r["body"].str();
        rel.published = r["published_at"].str().substr(0, 10);
        rel.page_url = r["html_url"].str();
        for (const auto &a : r["assets"].a) {
            const std::string name = a["name"].str();
            const std::string ln = lower(name);
            if (ln == "sha256sums.txt") rel.sums_url = a["browser_download_url"].str();
            else if (ln.find(kAssetKey) != std::string::npos && ends_with(ln, kAssetExt)) {
                rel.asset_name = name;
                rel.asset_url = a["browser_download_url"].str();
                rel.asset_size = static_cast<std::int64_t>(a["size"].num());
            }
        }
        out.push_back(std::move(rel));
    }
    std::sort(out.begin(), out.end(), [](const Release &a, const Release &b) { return compare_versions(a.version, b.version) > 0; });
    return out;
}

void Updater::do_check() {
    set(State::Checking, "Looking for a new version...");
    const std::string path = pf::join(pf::join(base_, "update"), "releases.json");
    std::string error;
    // GT4L_RELEASES_URL: test-only override (e.g. a file:// copy of the API answer).
    const char *override_url = std::getenv("GT4L_RELEASES_URL");
    const std::string url = override_url && *override_url ? override_url : "https://api.github.com/repos/" + repo_ + "/releases?per_page=50";
    if (!fetch(url, path, error)) {
        set(State::Failed, "Could not check for updates: " + error);
        return;
    }
    auto list = parse_releases(pf::read_text(path), prefix_, include_test_, error);
    pf::remove_path(path);
    std::lock_guard<std::mutex> lock(mu_);
    snap_.checked_at = pf::timestamp();
    snap_.history = list;
    if (!error.empty()) {
        snap_.state = State::Failed;
        snap_.message = "Could not check for updates: " + error;
        return;
    }
    if (list.empty()) {
        snap_.state = State::UpToDate;
        snap_.message = "No PC release published yet. You have v" + current_ + ".";
        return;
    }
    snap_.latest = list.front();
    if (compare_versions(snap_.latest.version, current_) > 0) {
        snap_.state = State::Available;
        snap_.message = "Version v" + snap_.latest.version + " is ready to install.";
        if (snap_.latest.asset_url.empty()) {
            snap_.state = State::Failed;
            snap_.message = "v" + snap_.latest.version + " exists, but has no package for this system yet.";
        }
    } else {
        snap_.state = State::UpToDate;
        snap_.message = "You have the newest version (v" + current_ + ").";
    }
}

void Updater::do_install() {
    Release rel;
    {
        std::lock_guard<std::mutex> lock(mu_);
        rel = snap_.latest;
    }
    if (rel.asset_url.empty()) {
        set(State::Failed, "Nothing to install.");
        return;
    }
    const std::string dir = pf::join(base_, "update");
    pf::remove_path(dir);
    pf::make_dirs(dir);
    const std::string pkg = pf::join(dir, rel.asset_name);
    {
        std::lock_guard<std::mutex> lock(mu_);
        download_path_ = pkg;
    }
    set(State::Downloading, "Downloading v" + rel.version + "...");
    std::string error;
    if (!fetch(rel.asset_url, pkg, error)) {
        set(State::Failed, "Update failed: " + error);
        return;
    }

    set(State::Verifying, "Checking the download...");
    if (!rel.sums_url.empty()) {
        const std::string sums = pf::join(dir, "SHA256SUMS.txt");
        if (!fetch(rel.sums_url, sums, error)) {
            set(State::Failed, "Update failed: no checksum list (" + error + ")");
            return;
        }
        std::string expected;
        std::istringstream in(pf::read_text(sums));
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string hash, name;
            ls >> hash >> name;
            if (!name.empty() && name[0] == '*') name.erase(0, 1);
            if (name == rel.asset_name) expected = lower(hash);
        }
        if (expected.empty()) {
            set(State::Failed, "Update failed: " + rel.asset_name + " is not in SHA256SUMS.txt");
            return;
        }
        if (Sha256::file(pkg) != expected) {
            set(State::Failed, "Update failed: the download is damaged (checksum mismatch). Try again.");
            return;
        }
    }

    set(State::Installing, "Installing v" + rel.version + "...");
    const std::string unpack = pf::join(dir, "new");
    pf::make_dirs(unpack);
#ifdef _WIN32
    const int rc = pf::run_wait({kTar, "-xf", pkg, "-C", unpack}, pf::join(dir, "tar.log"));
#else
    const int rc = pf::run_wait({kTar, "-xzf", pkg, "-C", unpack}, pf::join(dir, "tar.log"));
#endif
    if (rc != 0) {
        set(State::Failed, "Update failed: could not unpack " + rel.asset_name);
        return;
    }
    // A package may hold one top folder ("GT4-SpecII-PC/..."): install its content.
    std::string root = unpack;
    const auto files = pf::list_files(unpack);
    if (!files.empty()) {
        const auto slash = files.front().find_first_of("/\\");
        if (slash != std::string::npos) {
            const std::string top = files.front().substr(0, slash);
            const bool all_inside = std::all_of(files.begin(), files.end(), [&](const std::string &f) {
                return f.rfind(top, 0) == 0 && f.size() > top.size() && (f[top.size()] == '/' || f[top.size()] == '\\');
            });
            if (all_inside) root = pf::join(unpack, top);
        }
    }
    if (!apply(root, error)) {
        set(State::Failed, "Update failed: " + error);
        return;
    }
    current_ = rel.version;
    set(State::Done, "Installed v" + rel.version + ". Restarting the launcher...");
}

bool Updater::apply(const std::string &new_dir, std::string &error) {
    const std::string self = pf::exe_path();
    const std::string game = std::string("ps2run") + pf::kExe;
    for (const auto &rel : pf::list_files(new_dir)) {
        if (protected_file(rel)) continue;
        const std::string src = pf::join(new_dir, rel);
        const std::string dst = pf::join(base_, rel);
        pf::make_dirs(pf::parent_dir(dst));
        if (pf::exists(dst)) {
            if (lower(pf::file_name(dst)) == lower(game)) {
                pf::copy_file(dst, pf::join(base_, std::string("ps2run.previous") + pf::kExe));
            }
            // A running program can be renamed (not overwritten) on Windows: move it aside first.
            const std::string aside = dst + ".old";
            pf::remove_path(aside);
            if (!pf::rename_path(dst, aside)) {
                error = "cannot replace " + rel + " (is the game still running?)";
                return false;
            }
        }
        if (!pf::rename_path(src, dst) && !pf::copy_file(src, dst)) {
            error = "cannot write " + rel;
            return false;
        }
#ifndef _WIN32
        if (dst == self || pf::file_name(dst) == game) pf::run_wait({"chmod", "+x", dst});
#endif
    }
    (void)self;
    return true;
}

}  // namespace gt4l
