#include "game_setup.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "sha256.hpp"
#include "specii_patch.hpp"

namespace gt4l {

namespace {

constexpr std::uint32_t kSector = 2048;

std::filesystem::path P(const std::string &utf8) { return std::filesystem::path(reinterpret_cast<const char8_t *>(utf8.c_str())); }

std::uint32_t le32(const std::uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24); }

bool read_at(std::ifstream &f, std::uint64_t pos, void *dst, std::size_t n) {
    f.seekg(static_cast<std::streamoff>(pos));
    f.read(static_cast<char *>(dst), static_cast<std::streamsize>(n));
    return static_cast<std::size_t>(f.gcount()) == n;
}

std::string upper(std::string s) {
    for (char &c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string sha256(const std::vector<std::uint8_t> &data) {
    Sha256 h;
    h.update(data.data(), data.size());
    return h.hex();
}

}  // namespace

bool read_iso_file(const std::string &iso, const std::string &name, std::vector<std::uint8_t> &out, std::string &error) {
    std::ifstream f(P(iso), std::ios::binary);
    if (!f) {
        error = "can't open the disc image";
        return false;
    }
    std::uint8_t pvd[kSector];
    if (!read_at(f, 16ull * kSector, pvd, kSector) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0) {
        error = "not a DVD/CD image (no ISO 9660 file system); .bin/.cue, .chd or .cso images must be converted to .iso";
        return false;
    }
    const std::uint8_t *root = pvd + 156;
    const std::uint32_t dir_lba = le32(root + 2), dir_size = le32(root + 10);
    if (dir_size == 0 || dir_size > 4u * 1024 * 1024) {
        error = "the disc image's folder table is damaged";
        return false;
    }
    std::vector<std::uint8_t> dir(dir_size);
    if (!read_at(f, std::uint64_t(dir_lba) * kSector, dir.data(), dir.size())) {
        error = "the disc image is cut short";
        return false;
    }
    const std::string want = upper(name);
    for (std::size_t i = 0; i < dir.size();) {
        const std::uint8_t len = dir[i];
        if (len == 0) {  // records never cross a sector: skip to the next one
            i = (i / kSector + 1) * kSector;
            continue;
        }
        if (i + 33 > dir.size() || i + len > dir.size()) break;
        const std::uint8_t name_len = dir[i + 32];
        std::string entry(reinterpret_cast<const char *>(&dir[i + 33]), std::min<std::size_t>(name_len, len - 33));
        if (const auto semi = entry.find(';'); semi != std::string::npos) entry.resize(semi);
        if (upper(entry) == want) {
            const std::uint32_t lba = le32(&dir[i + 2]), size = le32(&dir[i + 10]);
            out.resize(size);
            if (!read_at(f, std::uint64_t(lba) * kSector, out.data(), size)) {
                error = "the disc image is cut short (" + name + ")";
                return false;
            }
            return true;
        }
        i += len;
    }
    error = name + " is not on this disc";
    return false;
}

DiscCheck check_disc(const std::string &iso, std::string &detail) {
    if (iso.empty() || !std::filesystem::exists(P(iso))) {
        detail = "No disc image chosen.";
        return DiscCheck::Missing;
    }
    std::vector<std::uint8_t> elf;
    std::string error;
    if (!read_iso_file(iso, specii::kDiscElfName, elf, error)) {
        if (error.find("not on this disc") != std::string::npos) {
            detail = "This is not the US Gran Turismo 4 (SCUS-97436) the Spec II mod is built on.";
            return DiscCheck::NotGt4;
        }
        detail = "Can't read it: " + error + ".";
        return DiscCheck::Unreadable;
    }
    if (elf.size() != specii::kElfSize || sha256(elf) != specii::kDiscElfSha256) {
        detail = "This is Gran Turismo 4, but not Spec II 1.10 (an older Spec II, another mod, or the unmodded game). "
                 "Apply the official Spec II 1.10 patch to your disc image.";
        return DiscCheck::WrongVersion;
    }
    detail = "Gran Turismo 4 Spec II 1.10 recognised.";
    return DiscCheck::SpecII110;
}

bool make_core_elf(const std::string &iso, const std::string &out_path, std::string &error) {
    std::vector<std::uint8_t> elf;
    if (!read_iso_file(iso, specii::kDiscElfName, elf, error)) {
        error = "Can't read the game program from your disc image: " + error + ".";
        return false;
    }
    if (elf.size() != specii::kElfSize || sha256(elf) != specii::kDiscElfSha256) {
        error = "Your disc image is not Gran Turismo 4 Spec II 1.10, which this PC version is made for.";
        return false;
    }
    for (const auto &p : specii::kPatches) std::memcpy(elf.data() + p.offset, p.bytes, p.size);
    if (sha256(elf) != specii::kCoreElfSha256) {
        error = "Preparing the game program failed (checksum). Please report this.";
        return false;
    }
    const auto tmp = P(out_path + ".tmp");
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        o.write(reinterpret_cast<const char *>(elf.data()), static_cast<std::streamsize>(elf.size()));
        if (!o) {
            error = "Can't write " + out_path + ".";
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmp, P(out_path), ec);
    if (ec) {
        error = "Can't write " + out_path + ".";
        return false;
    }
    return true;
}

}  // namespace gt4l
