// Disc check + core.elf creation against real disc images.
// usage: setup_test <specii-1.10.iso> <reference core.elf> <out dir> [other.iso ...]
#include <cstdio>
#include <string>

#include "../game_setup.hpp"
#include "../platform.hpp"

namespace pf = gt4l::platform;

int main(int argc, char **argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: setup_test <specii.iso> <reference core.elf> <out dir> [other.iso ...]\n");
        return 2;
    }
    int failures = 0;
    std::string detail;
    const auto state = gt4l::check_disc(argv[1], detail);
    std::printf("%s: %s\n", argv[1], detail.c_str());
    if (state != gt4l::DiscCheck::SpecII110) ++failures;

    pf::make_dirs(argv[3]);
    const std::string out = pf::join(argv[3], "core.elf");
    pf::remove_path(out);
    std::string error;
    if (!gt4l::make_core_elf(argv[1], out, error)) {
        std::printf("FAIL make_core_elf: %s\n", error.c_str());
        ++failures;
    } else if (pf::read_text(out) != pf::read_text(argv[2])) {
        std::printf("FAIL core.elf differs from the reference\n");
        ++failures;
    } else {
        std::printf("ok   core.elf made from the disc is identical to %s\n", argv[2]);
    }

    for (int i = 4; i < argc; ++i) {
        const auto s = gt4l::check_disc(argv[i], detail);
        std::printf("%s: %s\n", argv[i], detail.c_str());
        if (s == gt4l::DiscCheck::SpecII110) {
            std::printf("FAIL accepted a disc that is not Spec II 1.10\n");
            ++failures;
        }
        if (gt4l::make_core_elf(argv[i], pf::join(argv[3], "wrong.elf"), error) || pf::exists(pf::join(argv[3], "wrong.elf"))) {
            std::printf("FAIL wrote a core.elf from a wrong disc\n");
            ++failures;
        } else {
            std::printf("ok   refused: %s\n", error.c_str());
        }
    }
    std::printf(failures ? "%d FAILED\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
