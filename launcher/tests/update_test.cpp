// End-to-end test of the updater without GitHub: a fake release served through file:// URLs.
// Run: update_test <scratch dir>. Exit 0 = every check passed.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "../platform.hpp"
#include "../sha256.hpp"
#include "../updater.hpp"

namespace pf = gt4l::platform;
using gt4l::Updater;

static int failures = 0;
#define CHECK(cond, what)                                                       \
    do {                                                                        \
        if (cond) std::printf("  ok    %s\n", what);                            \
        else {                                                                  \
            std::printf("  FAIL  %s\n", what);                                  \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static Updater::Snapshot wait_for(Updater &u) {
    for (int i = 0; i < 600; ++i) {
        const auto s = u.snapshot();
        if (s.state != Updater::State::Checking && s.state != Updater::State::Downloading &&
            s.state != Updater::State::Verifying && s.state != Updater::State::Installing && s.state != Updater::State::Idle)
            return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return u.snapshot();
}

static std::string release_json(const std::string &dir, const std::string &pkg_name, long size, bool with_sums) {
    const std::string url = "file://" + pf::join(dir, pkg_name);
    std::string assets = "{\"name\":\"" + pkg_name + "\",\"size\":" + std::to_string(size) + ",\"browser_download_url\":\"" + url + "\"}";
    if (with_sums) assets += ",{\"name\":\"SHA256SUMS.txt\",\"size\":100,\"browser_download_url\":\"file://" + pf::join(dir, "SHA256SUMS.txt") + "\"}";
    return "["
           // a Quest APK release of the same repo: other prefix, must be ignored
           "{\"tag_name\":\"v0.3.2-beta-specii\",\"name\":\"APK\",\"draft\":false,\"prerelease\":false,\"assets\":[]},"
           // a newer test build: skipped on the stable channel
           "{\"tag_name\":\"pc-specii-v0.3.0-beta\",\"name\":\"test\",\"draft\":false,\"prerelease\":true,\"assets\":[]},"
           "{\"tag_name\":\"pc-specii-v0.2.0\",\"name\":\"GT4 Spec II PC 0.2.0\",\"draft\":false,\"prerelease\":false,"
           "\"published_at\":\"2026-12-20T10:00:00Z\",\"body\":\"New: \\u00fcbersetzt \\\"quoted\\\"\\nline 2\",\"assets\":[" + assets + "]},"
           "{\"tag_name\":\"pc-specii-v0.1.5\",\"name\":\"old\",\"draft\":false,\"prerelease\":false,\"assets\":[]}"
           "]";
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: update_test <scratch dir>\n");
        return 2;
    }
    const std::string root = argv[1];
    pf::remove_path(root);
    const std::string base = pf::join(root, "install"), srv = pf::join(root, "server"), pkg = pf::join(root, "pkg");
    pf::make_dirs(pf::join(base, "memcards"));
    pf::make_dirs(srv);
    pf::make_dirs(pf::join(pkg, "GT4-SpecII-PC/memcards"));
    pf::write_text(pf::join(base, "ps2run"), "OLD GAME");
    pf::write_text(pf::join(base, "settings.ini"), "player settings");
    pf::write_text(pf::join(base, "memcards/card1.ps2"), "player save");
    pf::write_text(pf::join(pkg, "GT4-SpecII-PC/ps2run"), "NEW GAME");
    pf::write_text(pf::join(pkg, "GT4-SpecII-PC/README.txt"), "readme 0.2.0");
    pf::write_text(pf::join(pkg, "GT4-SpecII-PC/settings.ini"), "MUST NOT OVERWRITE");
    pf::write_text(pf::join(pkg, "GT4-SpecII-PC/memcards/card1.ps2"), "MUST NOT OVERWRITE");

    std::printf("version compare\n");
    CHECK(gt4l::compare_versions("0.1.10", "0.1.9") > 0, "0.1.10 > 0.1.9");
    CHECK(gt4l::compare_versions("0.2.0", "0.2.0-beta") > 0, "0.2.0 > 0.2.0-beta");
    CHECK(gt4l::compare_versions("v1.0", "1.0.0") == 0, "v1.0 == 1.0.0");

    const std::string name = "GT4-SpecII-PC-linux-x64-0.2.0.tar.gz";
    const std::string archive = pf::join(srv, name);
    if (pf::run_wait({"tar", "-czf", archive, "-C", pkg, "GT4-SpecII-PC"}) != 0) {
        std::printf("FAIL: could not make the test package\n");
        return 1;
    }
    const long size = static_cast<long>(pf::file_size(archive));
    pf::write_text(pf::join(srv, "SHA256SUMS.txt"), gt4l::Sha256::file(archive) + "  " + name + "\n");
    pf::write_text(pf::join(srv, "releases.json"), release_json(srv, name, size, true));
#ifdef _WIN32
    _putenv_s("GT4L_RELEASES_URL", ("file://" + pf::join(srv, "releases.json")).c_str());
#else
    setenv("GT4L_RELEASES_URL", ("file://" + pf::join(srv, "releases.json")).c_str(), 1);
#endif

    std::printf("sha256\n");
    gt4l::Sha256 h;
    h.update("abc", 3);
    CHECK(h.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256(\"abc\") matches FIPS 180-4");

    std::printf("check (stable channel)\n");
    Updater u("test/repo", "pc-specii-v", "0.1.0", base);
    u.check(false);
    auto s = wait_for(u);
    CHECK(s.state == Updater::State::Available, "update found");
    CHECK(s.latest.version == "0.2.0", "newest stable = 0.2.0 (0.3.0-beta and the APK release skipped)");
    CHECK(s.history.size() == 2, "history lists 0.2.0 and 0.1.5");
    CHECK(s.latest.notes.find("\xC3\xBC" "bersetzt \"quoted\"\nline 2") != std::string::npos, "release notes decoded (unicode, quotes, newline)");
    CHECK(s.latest.asset_name == name && !s.latest.sums_url.empty(), "package + SHA256SUMS found");

    std::printf("check (test channel)\n");
    Updater t("test/repo", "pc-specii-v", "0.1.0", base);
    t.check(true);
    auto ts = wait_for(t);
    CHECK(ts.latest.version == "0.3.0-beta", "test channel sees 0.3.0-beta");
    CHECK(ts.state == Updater::State::Failed, "0.3.0-beta without a package is reported, not installed");

    std::printf("install\n");
    u.install();
    s = wait_for(u);
    CHECK(s.state == Updater::State::Done, ("install finished: " + s.message).c_str());
    CHECK(pf::read_text(pf::join(base, "ps2run")) == "NEW GAME", "ps2run replaced");
    CHECK(pf::read_text(pf::join(base, "ps2run.previous")) == "OLD GAME", "old ps2run kept as ps2run.previous");
    CHECK(pf::read_text(pf::join(base, "README.txt")) == "readme 0.2.0", "new file added");
    CHECK(pf::read_text(pf::join(base, "settings.ini")) == "player settings", "settings.ini kept");
    CHECK(pf::read_text(pf::join(base, "memcards/card1.ps2")) == "player save", "memory card kept");

    std::printf("cleanup at next start\n");
    Updater::cleanup(base);
    CHECK(!pf::exists(pf::join(base, "ps2run.old")), "ps2run.old removed");
    CHECK(!pf::exists(pf::join(base, "update")), "update folder removed");

    std::printf("damaged download\n");
    pf::write_text(pf::join(base, "ps2run"), "OLD GAME");
    pf::write_text(pf::join(srv, "SHA256SUMS.txt"), std::string(64, '0') + "  " + name + "\n");
    Updater d("test/repo", "pc-specii-v", "0.1.0", base);
    d.check(false);
    wait_for(d);
    d.install();
    s = wait_for(d);
    CHECK(s.state == Updater::State::Failed && s.message.find("checksum") != std::string::npos, "checksum mismatch refused");
    CHECK(pf::read_text(pf::join(base, "ps2run")) == "OLD GAME", "nothing replaced after a bad download");

    std::printf(failures ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
