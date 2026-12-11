// The IOP's OHCI USB host controller (registers at 0x1F801600, interrupt 22) with a Logitech
// Driving Force Pro on port 1, so the game's own USBD.IRX + LGDEV.IRX drive a steering wheel.
//
// The controller follows the OpenHCI 1.0a spec, as much as a PS2 USB driver uses: root hub with two
// ports, the control and interrupt (periodic) lists, general TDs, the done queue in the HCCA and the
// interrupt status / enable registers. Isochronous TDs and the bulk list are not handled (nothing
// is plugged in that would use them). A frame is 1 ms of IOP time (36864 cycles).
//
// The device: descriptors and input report as a real DFP (bcdDevice 11.06) in native mode: 14-bit
// steering, 14 buttons, hat, throttle and brake (255 = released). Its interrupt OUT endpoint takes
// the game's 7-byte Logitech force commands, queued for the host (ps2::take_usb_wheel_ff).

#include "usb.hpp"

#include "hw.hpp"
#include "iop.hpp"
#include "kernel.hpp"

#include "ps2/system.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

namespace ps2 {

namespace {
std::mutex g_wheel_mutex;
UsbWheel g_wheel;
std::deque<std::array<std::uint8_t, 7>> g_ff;
}  // namespace

void set_usb_wheel(const UsbWheel &wheel) {
    std::lock_guard<std::mutex> lock(g_wheel_mutex);
    g_wheel = wheel;
}

bool take_usb_wheel_ff(std::uint8_t out[7]) {
    std::lock_guard<std::mutex> lock(g_wheel_mutex);
    if (g_ff.empty()) return false;
    std::memcpy(out, g_ff.front().data(), 7);
    g_ff.pop_front();
    return true;
}

}  // namespace ps2

namespace ps2::iop::usb {

namespace {

constexpr unsigned kLine = 22;
constexpr std::uint64_t kFrameCycles = 36864;  // 1 ms at 36.864 MHz
constexpr unsigned kPorts = 2;

const bool g_trace = [] { const char *v = std::getenv("PS2_USB_TRACE"); return v && *v == '1'; }();
// PS2_USB_FAKE_WHEEL=1: a centred wheel is plugged in without a host (PC tests of the enumeration).
// PS2_USB_WHEEL_LOG=1: prints the DFP report the game polls (8 bytes, 1 Hz): steering (14-bit),
// buttons, hat, throttle, brake -- for testing a host's wheel mapping without a real wheel.
const bool g_fake = [] { const char *v = std::getenv("PS2_USB_FAKE_WHEEL"); return v && *v == '1'; }();

// Registers (word index)
enum : unsigned {
    kRevision, kControl, kCommandStatus, kInterruptStatus, kInterruptEnable, kInterruptDisable, kHcca,
    kPeriodCurrentEd, kControlHeadEd, kControlCurrentEd, kBulkHeadEd, kBulkCurrentEd, kDoneHead, kFmInterval,
    kFmRemaining, kFmNumber, kPeriodicStart, kLsThreshold, kRhDescriptorA, kRhDescriptorB, kRhStatus, kRhPort0,
    kRegCount = kRhPort0 + kPorts
};
static_assert(kRegCount <= 0x18, "register file shared with the old stub (hw.cpp g_ohci)");

// HcControl
constexpr std::uint32_t kCtlPle = 1u << 2, kCtlIe = 1u << 3, kCtlCle = 1u << 4, kCtlBle = 1u << 5;
constexpr std::uint32_t kHcfsMask = 3u << 6, kHcfsReset = 0u << 6, kHcfsOperational = 2u << 6;
// HcCommandStatus
constexpr std::uint32_t kCmdHcr = 1u << 0, kCmdClf = 1u << 1, kCmdBlf = 1u << 2;
// interrupts
constexpr std::uint32_t kIntSo = 1u << 0, kIntWdh = 1u << 1, kIntSf = 1u << 2, kIntRd = 1u << 3, kIntUe = 1u << 4,
                        kIntFno = 1u << 5, kIntRhsc = 1u << 6, kIntOc = 1u << 30, kIntMie = 1u << 31;
// HcRhPortStatus
constexpr std::uint32_t kPortCcs = 1u << 0, kPortPes = 1u << 1, kPortPss = 1u << 2, kPortPrs = 1u << 4,
                        kPortPps = 1u << 8, kPortLsda = 1u << 9, kPortCsc = 1u << 16, kPortPesc = 1u << 17,
                        kPortPssc = 1u << 18, kPortPrsc = 1u << 20, kPortChangeMask = 0x1Fu << 16;
// condition codes
constexpr std::uint32_t kCcNoError = 0, kCcStall = 4, kCcDeviceNotResponding = 5, kCcDataOverrun = 8,
                        kCcDataUnderrun = 9;

std::uint32_t *g_reg;  // hw.cpp's g_ohci (in the save state)
std::uint32_t g_tick_chain = 0;
bool g_ticking = false;

// ---------------------------------------------------------------- the Driving Force Pro

const std::uint8_t kDeviceDescriptor[18] = {
    0x12, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x08, 0x6D, 0x04, 0x98, 0xC2, 0x06, 0x11, 0x03, 0x01, 0x00, 0x01,
};

const std::uint8_t kReportDescriptor[] = {
    0x05, 0x01, 0x09, 0x04, 0xA1, 0x01, 0xA1, 0x02, 0x95, 0x01, 0x75, 0x0E, 0x14, 0x26, 0xFF, 0x3F, 0x34,
    0x46, 0xFF, 0x3F, 0x09, 0x30, 0x81, 0x02, 0x95, 0x0E, 0x75, 0x01, 0x25, 0x01, 0x45, 0x01, 0x05, 0x09,
    0x19, 0x01, 0x29, 0x0E, 0x81, 0x02, 0x05, 0x01, 0x95, 0x01, 0x75, 0x04, 0x25, 0x07, 0x46, 0x3B, 0x01,
    0x65, 0x14, 0x09, 0x39, 0x81, 0x42, 0x65, 0x00, 0x26, 0xFF, 0x00, 0x46, 0xFF, 0x00, 0x75, 0x08, 0x81,
    0x01, 0x09, 0x31, 0x81, 0x02, 0x09, 0x35, 0x81, 0x02, 0x81, 0x01, 0xC0, 0xA1, 0x02, 0x09, 0x02, 0x95,
    0x07, 0x91, 0x02, 0xC0, 0xC0,
};

const std::uint8_t kConfigDescriptor[41] = {
    // configuration: 41 bytes, 1 interface, value 1, self powered, 80 mA
    0x09, 0x02, 41, 0x00, 0x01, 0x01, 0x00, 0xC0, 40,
    // interface 0: 2 endpoints, HID
    0x09, 0x04, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00,
    // HID 1.00, country 0x21, 1 report descriptor
    0x09, 0x21, 0x00, 0x01, 0x21, 0x01, 0x22, sizeof(kReportDescriptor), 0x00,
    // endpoint 1 IN, interrupt, 8 bytes, 10 ms
    0x07, 0x05, 0x81, 0x03, 0x08, 0x00, 0x0A,
    // endpoint 2 OUT, interrupt, 8 bytes, 10 ms
    0x07, 0x05, 0x02, 0x03, 0x08, 0x00, 0x0A,
};

std::vector<std::uint8_t> string_descriptor(unsigned index) {
    if (index == 0) return {0x04, 0x03, 0x09, 0x04};
    const char *s = index == 1 ? "Logitech Driving Force Pro" : index == 3 ? "Logitech" : nullptr;
    if (!s) return {};
    std::vector<std::uint8_t> d{0, 0x03};
    for (; *s; ++s) {
        d.push_back(static_cast<std::uint8_t>(*s));
        d.push_back(0);
    }
    d[0] = static_cast<std::uint8_t>(d.size());
    return d;
}

enum Result { kAck, kNak, kStall };

struct Device {
    bool attached = false;  // plugged into port 0
    std::uint8_t address = 0, pending_address = 0;
    bool address_pending = false;
    std::uint8_t configuration = 0;
    // control transfer in progress
    std::uint8_t setup[8]{};
    std::vector<std::uint8_t> in_data;  // data stage IN
    std::size_t in_pos = 0;
    std::vector<std::uint8_t> out_data;  // data stage OUT
    std::uint8_t last_report[8]{};
    bool report_sent = false;
    unsigned idle_frames = 0;
} g_dev;

void dev_reset() {
    g_dev.address = 0;
    g_dev.address_pending = false;
    g_dev.configuration = 0;
    g_dev.in_data.clear();
    g_dev.out_data.clear();
    g_dev.report_sent = false;
}

static bool wheel_log_once = false;

void input_report(std::uint8_t r[8]) {
    UsbWheel w;
    {
        std::lock_guard<std::mutex> lock(g_wheel_mutex);
        w = g_wheel;
    }
    if (!w.connected) w = UsbWheel{};
    const std::uint32_t lo = (w.steering & 0x3FFFu) | (static_cast<std::uint32_t>(w.buttons & 0x3FFFu) << 14) |
                             (static_cast<std::uint32_t>(w.hat & 0xFu) << 28);
    r[0] = static_cast<std::uint8_t>(lo);
    r[1] = static_cast<std::uint8_t>(lo >> 8);
    r[2] = static_cast<std::uint8_t>(lo >> 16);
    r[3] = static_cast<std::uint8_t>(lo >> 24);
    r[4] = 0x00;
    r[5] = w.throttle;
    r[6] = w.brake;
    r[7] = 0x11;
    static const bool log = std::getenv("PS2_USB_WHEEL_LOG") != nullptr;
    if (log && !wheel_log_once) {
        wheel_log_once = true;
        std::fprintf(stderr, "[usb] wheel report: steering %u, buttons %04X, hat %u, throttle %u, brake %u\n",
                     static_cast<unsigned>(w.steering), static_cast<unsigned>(w.buttons), static_cast<unsigned>(w.hat),
                     static_cast<unsigned>(w.throttle), static_cast<unsigned>(w.brake));
    }
}

void force_command(const std::uint8_t *data, std::size_t len) {
    std::array<std::uint8_t, 7> cmd{};
    std::memcpy(cmd.data(), data, std::min<std::size_t>(len, 7));
    if (g_trace)
        std::fprintf(stderr, "[usb] force %02X %02X %02X %02X %02X %02X %02X\n", cmd[0], cmd[1], cmd[2], cmd[3], cmd[4],
                     cmd[5], cmd[6]);
    std::lock_guard<std::mutex> lock(g_wheel_mutex);
    if (g_ff.size() < 256) g_ff.push_back(cmd);
}

// SETUP stage: prepares the IN data or the request that runs after the OUT data.
Result dev_setup(const std::uint8_t *s) {
    std::memcpy(g_dev.setup, s, 8);
    g_dev.in_data.clear();
    g_dev.in_pos = 0;
    g_dev.out_data.clear();
    const std::uint8_t type = s[0], request = s[1];
    const std::uint16_t value = static_cast<std::uint16_t>(s[2] | s[3] << 8), length = static_cast<std::uint16_t>(s[6] | s[7] << 8);
    auto reply = [&](const std::uint8_t *d, std::size_t n) { g_dev.in_data.assign(d, d + std::min<std::size_t>(n, length)); };
    if (g_trace)
        std::fprintf(stderr, "[usb] setup %02X %02X value %04X index %04X length %u\n", type, request, value,
                     s[4] | s[5] << 8, length);
    if (request == 0x06 && (type == 0x80 || type == 0x81)) {  // GET_DESCRIPTOR
        switch (value >> 8) {
        case 0x01: reply(kDeviceDescriptor, sizeof kDeviceDescriptor); return kAck;
        case 0x02: reply(kConfigDescriptor, sizeof kConfigDescriptor); return kAck;
        case 0x03: {
            const auto d = string_descriptor(value & 0xFF);
            if (d.empty()) return kStall;
            reply(d.data(), d.size());
            return kAck;
        }
        case 0x21: reply(kConfigDescriptor + 18, 9); return kAck;
        case 0x22: reply(kReportDescriptor, sizeof kReportDescriptor); return kAck;
        default: return kStall;
        }
    }
    if (type == 0x00 && request == 0x05) {  // SET_ADDRESS (takes effect after the status stage)
        g_dev.pending_address = static_cast<std::uint8_t>(value & 0x7F);
        g_dev.address_pending = true;
        return kAck;
    }
    if (type == 0x00 && request == 0x09) {  // SET_CONFIGURATION
        g_dev.configuration = static_cast<std::uint8_t>(value);
        return kAck;
    }
    if (type == 0x80 && request == 0x08) {  // GET_CONFIGURATION
        reply(&g_dev.configuration, 1);
        return kAck;
    }
    if (type == 0x80 && request == 0x00) {  // GET_STATUS
        const std::uint8_t st[2] = {1, 0};    // self powered
        reply(st, 2);
        return kAck;
    }
    if ((type == 0x81 || type == 0x82) && request == 0x00) {
        const std::uint8_t st[2] = {0, 0};
        reply(st, 2);
        return kAck;
    }
    if (type == 0x01 && request == 0x0B) return kAck;               // SET_INTERFACE
    if (type == 0x21 && (request == 0x0A || request == 0x0B)) return kAck;  // HID SET_IDLE / SET_PROTOCOL
    if (type == 0x21 && request == 0x09) return kAck;               // HID SET_REPORT: data follows
    if (type == 0xA1 && request == 0x01) {                          // HID GET_REPORT
        std::uint8_t r[8];
        input_report(r);
        reply(r, 8);
        return kAck;
    }
    if ((type & 0x60) == 0 && (request == 0x01 || request == 0x03)) return kAck;  // CLEAR / SET_FEATURE
    std::fprintf(stderr, "[usb] DFP: request %02X %02X value %04X not handled\n", type, request, value);
    return kStall;
}

// endpoint 0 data / status and the interrupt endpoints; `len` in: buffer size, out: bytes moved.
Result dev_in(unsigned ep, std::uint8_t *buf, std::size_t &len) {
    if (ep == 0) {
        const std::size_t n = std::min(len, g_dev.in_data.size() - g_dev.in_pos);
        std::memcpy(buf, g_dev.in_data.data() + g_dev.in_pos, n);
        g_dev.in_pos += n;
        len = n;
        // an IN with no data stage left is the status stage of an OUT request
        if (n == 0 && (g_dev.setup[0] & 0x80) == 0) {
            if (g_dev.setup[0] == 0x21 && g_dev.setup[1] == 0x09 && !g_dev.out_data.empty())
                force_command(g_dev.out_data.data(), g_dev.out_data.size());
            if (g_dev.address_pending) {
                g_dev.address = g_dev.pending_address;
                g_dev.address_pending = false;
                if (g_trace) std::fprintf(stderr, "[usb] DFP address %u\n", g_dev.address);
            }
        }
        return kAck;
    }
    if (ep == 1 && g_dev.configuration) {
        std::uint8_t r[8];
        input_report(r);
        // report on change, and at least every 100 ms (some drivers poll only on data)
        if (g_dev.report_sent && std::memcmp(r, g_dev.last_report, 8) == 0 && ++g_dev.idle_frames < 10) return kNak;
        g_dev.idle_frames = 0;
        std::memcpy(g_dev.last_report, r, 8);
        g_dev.report_sent = true;
        len = std::min<std::size_t>(len, 8);
        std::memcpy(buf, r, len);
        return kAck;
    }
    return kStall;
}

Result dev_out(unsigned ep, const std::uint8_t *buf, std::size_t len) {
    if (ep == 0) {
        g_dev.out_data.insert(g_dev.out_data.end(), buf, buf + len);
        return kAck;
    }
    if (ep == 2) {
        if (len) force_command(buf, len);
        return kAck;
    }
    return kStall;
}

// ---------------------------------------------------------------- controller

std::uint32_t &reg(unsigned i) { return g_reg[i]; }

void update_irq(std::uint32_t before) {
    const std::uint32_t pending = reg(kInterruptStatus) & reg(kInterruptEnable);
    if ((reg(kInterruptEnable) & kIntMie) && (pending & ~kIntMie) && (pending & ~before & ~kIntMie)) hw::raise_interrupt(kLine);
}

void set_status(std::uint32_t bits) {
    const std::uint32_t before = reg(kInterruptStatus) & reg(kInterruptEnable);
    reg(kInterruptStatus) |= bits;
    update_irq(before);
}

void port_changed() { set_status(kIntRhsc); }

void attach(bool on) {
    std::uint32_t &port = reg(kRhPort0);
    if (on == ((port & kPortCcs) != 0)) return;
    g_dev.attached = on;
    if (on) {
        port |= kPortCcs | kPortCsc;
        port &= ~kPortLsda;  // full speed
    } else {
        const std::uint32_t was_enabled = port & kPortPes;
        port &= ~(kPortCcs | kPortPes | kPortPss);
        port |= kPortCsc | (was_enabled ? kPortPesc : 0);
        dev_reset();
    }
    std::fprintf(stderr, "[usb] Driving Force Pro %s\n", on ? "plugged in" : "unplugged");
    port_changed();
}

void schedule_frame();

// Moves `len` bytes between guest memory and buf along a TD's buffer (CBP..BE, may cross one 4 KB page).
void copy_td_buffer(std::uint32_t cbp, std::uint32_t be, std::uint8_t *buf, std::size_t len, bool to_guest) {
    std::uint32_t a = cbp;
    for (std::size_t i = 0; i < len; ++i) {
        if (to_guest) *ram_ptr(a) = buf[i];
        else buf[i] = *ram_ptr(a);
        if ((a & 0xFFFu) == 0xFFFu && (cbp & ~0xFFFu) != (be & ~0xFFFu)) a = be & ~0xFFFu;
        else ++a;
    }
}

std::size_t td_length(std::uint32_t cbp, std::uint32_t be) {
    if (cbp == 0) return 0;
    if ((cbp & ~0xFFFu) == (be & ~0xFFFu)) return be >= cbp ? be - cbp + 1 : 0;
    return (0x1000u - (cbp & 0xFFFu)) + (be & 0xFFFu) + 1;
}

// One general TD of `ed`; true when the TD retired (moved to the done queue).
bool service_td(std::uint32_t ed) {
    const std::uint32_t ed0 = ram32(ed), tail = ram32(ed + 4) & ~0xFu;
    const std::uint32_t headp = ram32(ed + 8);
    const std::uint32_t td = headp & ~0xFu;
    if (td == tail || td == 0) return false;
    const std::uint32_t td0 = ram32(td), cbp = ram32(td + 4), next = ram32(td + 8), be = ram32(td + 12);
    const unsigned fa = ed0 & 0x7F, en = (ed0 >> 7) & 0xF, ed_dir = (ed0 >> 11) & 3;
    const unsigned mps = (ed0 >> 16) & 0x7FF;
    const unsigned pid = (ed_dir == 1 || ed_dir == 2) ? ed_dir : (td0 >> 19) & 3;  // 0 SETUP, 1 OUT, 2 IN
    const std::size_t len = td_length(cbp, be);

    std::uint32_t cc = kCcNoError;
    std::size_t moved = 0;
    const bool present = g_dev.attached && (reg(kRhPort0) & kPortPes) && g_dev.address == fa;
    if (!present) {
        cc = kCcDeviceNotResponding;
    } else {
        std::uint8_t buf[1024];
        const std::size_t n = std::min<std::size_t>(len, sizeof buf);
        Result r;
        if (pid == 0) {
            copy_td_buffer(cbp, be, buf, n, false);
            r = n == 8 ? dev_setup(buf) : kStall;
            moved = n;
        } else if (pid == 1) {
            copy_td_buffer(cbp, be, buf, n, false);
            r = dev_out(en, buf, n);
            moved = n;
        } else {
            std::size_t got = n;
            r = dev_in(en, buf, got);
            if (r == kAck) {
                copy_td_buffer(cbp, be, buf, got, true);
                moved = got;
            }
        }
        if (r == kNak) return false;  // try again next frame
        if (r == kStall) cc = kCcStall;
        else if (pid == 2 && moved < len && !(td0 & (1u << 18))) cc = kCcDataUnderrun;  // short packet, no rounding
        if (r == kAck && g_trace && en != 0)
            std::fprintf(stderr, "[usb] ep %u %s %zu bytes\n", en, pid == 2 ? "IN" : "OUT", moved);
    }

    // data toggle: one flip per packet moved
    std::uint32_t td_out = td0 & ~(0xFu << 28) & ~(3u << 26);
    std::uint32_t new_head = headp;
    if (cc == kCcNoError || cc == kCcDataUnderrun) {
        const bool from_td = (td0 >> 25) & 1;
        unsigned toggle = from_td ? (td0 >> 24) & 1 : (headp >> 1) & 1;
        const std::size_t packets = mps ? std::max<std::size_t>(1, (moved + mps - 1) / mps) : 1;
        toggle ^= packets & 1;
        td_out = (td_out & ~(3u << 24)) | (2u | toggle) << 24;
        new_head = (new_head & ~2u) | (toggle << 1);
    }
    td_out |= cc << 28;
    set_ram32(td, td_out);
    // CBP: 0 when everything moved, else the next byte
    if (cc == kCcNoError && moved >= len) set_ram32(td + 4, 0);
    else if (moved) {
        std::uint32_t a = cbp;
        for (std::size_t i = 0; i < moved; ++i) {
            if ((a & 0xFFFu) == 0xFFFu && (cbp & ~0xFFFu) != (be & ~0xFFFu)) a = be & ~0xFFFu;
            else ++a;
        }
        set_ram32(td + 4, a);
    }
    if (cc != kCcNoError) new_head |= 1u;  // halt the endpoint
    // retire: off the ED, onto the done queue
    set_ram32(ed + 8, (next & ~0xFu) | (new_head & 3u));
    set_ram32(td + 8, reg(kDoneHead));
    reg(kDoneHead) = td;
    if (cc != kCcNoError && g_trace)
        std::fprintf(stderr, "[usb] TD 0x%08X addr %u ep %u pid %u: condition %u\n", td, fa, en, pid, cc);
    return true;
}

// Services the EDs of a list; `all` = every TD of each ED (control), else one TD per ED (interrupt).
void service_list(std::uint32_t ed, bool all) {
    for (int guard = 0; ed && guard < 64; ++guard) {
        const std::uint32_t ed0 = ram32(ed);
        if (g_trace && all)
            std::fprintf(stderr, "[usb] control ED 0x%08X: %08X tail %08X head %08X next %08X\n", ed, ed0, ram32(ed + 4),
                         ram32(ed + 8), ram32(ed + 12));
        const bool skip = (ed0 >> 14) & 1, iso = (ed0 >> 15) & 1;
        if (!skip && !iso && !(ram32(ed + 8) & 1u)) {
            for (int n = 0; n < (all ? 16 : 1); ++n)
                if (!service_td(ed) || (ram32(ed + 8) & 1u)) break;
        }
        ed = ram32(ed + 12) & ~0xFu;
    }
}

void frame() {
    static unsigned count = 0;
    if (g_trace && (++count % 200) == 0)
        std::fprintf(stderr, "[usb] frame %u control 0x%08X cmd 0x%08X status 0x%08X\n", count, reg(kControl),
                     reg(kCommandStatus), reg(kInterruptStatus));
    if ((reg(kControl) & kHcfsMask) != kHcfsOperational) {
        g_ticking = false;
        return;
    }
    {
        UsbWheel w;
        {
            std::lock_guard<std::mutex> lock(g_wheel_mutex);
            w = g_wheel;
        }
        attach(w.connected || g_fake);  // ports are always powered (NPS in HcRhDescriptorA)
    }
    const std::uint32_t hcca = reg(kHcca) & ~0xFFu;
    // frame number
    const std::uint32_t fn = (reg(kFmNumber) + 1) & 0xFFFFu;
    reg(kFmNumber) = fn;
    if (hcca) {
        set_ram32(hcca + 0x80, (ram32(hcca + 0x80) & 0xFFFF0000u) | fn);
        if ((fn & 0x7FFFu) == 0) set_status(kIntFno);
    }
    if (hcca && (reg(kControl) & kCtlPle)) service_list(ram32(hcca + (fn & 31) * 4) & ~0xFu, false);
    if (reg(kControl) & kCtlCle) {
        if (reg(kCommandStatus) & kCmdClf) {
            reg(kCommandStatus) &= ~kCmdClf;
            service_list(reg(kControlHeadEd) & ~0xFu, true);
        }
    }
    if (reg(kControl) & kCtlBle) reg(kCommandStatus) &= ~kCmdBlf;
    // done queue: written back once the driver took the previous one (WDH clear)
    if (hcca && reg(kDoneHead) && !(reg(kInterruptStatus) & kIntWdh)) {
        const std::uint32_t other = reg(kInterruptStatus) & reg(kInterruptEnable) & ~kIntWdh;
        set_ram32(hcca + 0x84, reg(kDoneHead) | (other ? 1u : 0u));
        reg(kDoneHead) = 0;
        set_status(kIntWdh);
    }
    set_status(kIntSf);
    schedule_frame();
}

void schedule_frame() {
    g_ticking = true;
    kernel::schedule(kernel::now() + kFrameCycles, kernel::Job{kernel::kJobUsbFrame, g_tick_chain});
}

void start_frames() {
    if (g_ticking) return;
    ++g_tick_chain;
    schedule_frame();
}

void controller_reset() {
    for (unsigned i = 0; i < kRegCount; ++i) reg(i) = 0;
    reg(kFmInterval) = 0x27782EDFu;
    reg(kLsThreshold) = 0x628;
    reg(kRhDescriptorA) = 0x02000000u | (1u << 9) | kPorts;  // no power switching, 2 ports
    reg(kRhDescriptorB) = 0;
    for (unsigned p = 0; p < kPorts; ++p) reg(kRhPort0 + p) = kPortPps;
    dev_reset();
    g_dev.attached = false;
}

}  // namespace

void reset() {
    kernel::register_job(kernel::kJobUsbFrame, [](const kernel::Job &j) {
        if (j.a == g_tick_chain) frame();
    });
    g_reg = hw::ohci_registers();
    controller_reset();
    g_ticking = false;
}

void after_load() {
    g_reg = hw::ohci_registers();
    if (g_trace)
        std::fprintf(stderr, "[usb] state loaded: control 0x%08X hcca 0x%08X enable 0x%08X port 0x%08X\n", reg(kControl),
                     reg(kHcca), reg(kInterruptEnable), reg(kRhPort0));
    // the device restarts unplugged: the driver sees it come back and sets it up again
    reg(kCommandStatus) &= ~kCmdHcr;  // the old register stub kept the driver's reset bit (it self-clears)
    reg(kRhDescriptorA) = 0x02000000u | (1u << 9) | kPorts;
    for (unsigned p = 0; p < kPorts; ++p) reg(kRhPort0 + p) |= kPortPps;
    if (reg(kRhPort0) & kPortCcs) {
        reg(kRhPort0) &= ~(kPortCcs | kPortPes | kPortPss);
        reg(kRhPort0) |= kPortCsc;
    }
    dev_reset();
    g_dev.attached = false;
    g_ticking = false;
    if ((reg(kControl) & kHcfsMask) == kHcfsOperational) start_frames();
}

std::uint32_t read(std::uint32_t a) {
    const unsigned i = (a - 0x1F801600u) >> 2;
    if (i >= kRegCount) return 0;
    switch (i) {
    case kRevision: return 0x110u;  // OHCI 1.0, legacy support
    case kInterruptDisable: return reg(kInterruptEnable);
    case kFmRemaining: {
        const std::uint64_t into = kernel::now() % kFrameCycles;
        return static_cast<std::uint32_t>((kFrameCycles - into) * 0x2EDFu / kFrameCycles);
    }
    default: return reg(i);
    }
}

void write(std::uint32_t a, std::uint32_t v) {
    const unsigned i = (a - 0x1F801600u) >> 2;
    if (i >= kRegCount) return;
    if (g_trace) std::fprintf(stderr, "[usb] write reg %u = 0x%08X\n", i, v);
    switch (i) {
    case kRevision: return;
    case kControl: {
        reg(kControl) = v;
        const std::uint32_t hcfs = v & kHcfsMask;
        if (hcfs == kHcfsOperational) start_frames();
        if (hcfs == kHcfsReset) {
            for (unsigned p = 0; p < kPorts; ++p) reg(kRhPort0 + p) = kPortPps;
            dev_reset();
            g_dev.attached = false;
        }
        return;
    }
    case kCommandStatus:
        if (v & kCmdHcr) {
            controller_reset();
            v &= ~kCmdHcr;
        }
        reg(kCommandStatus) |= v & (kCmdClf | kCmdBlf | (1u << 3));
        return;
    case kInterruptStatus: reg(kInterruptStatus) &= ~v; return;
    case kInterruptEnable: {
        const std::uint32_t before = reg(kInterruptStatus) & reg(kInterruptEnable);
        reg(kInterruptEnable) |= v;
        // newly enabled interrupts that are already pending
        if ((reg(kInterruptEnable) & kIntMie) && (reg(kInterruptStatus) & reg(kInterruptEnable) & ~kIntMie) &&
            (!(before & ~kIntMie) || (v & kIntMie)))
            hw::raise_interrupt(kLine);
        return;
    }
    case kInterruptDisable: reg(kInterruptEnable) &= ~v; return;
    case kHcca: reg(kHcca) = v & ~0xFFu; return;
    case kFmNumber: return;
    case kRhDescriptorA: reg(kRhDescriptorA) = (reg(kRhDescriptorA) & 0xFFu) | (v & ~0xFFu); return;
    case kRhStatus:
        // LPSC (bit 16) = set global power, LPS (bit 0) = clear it: ports stay powered (NPS)
        if (v & (1u << 31)) reg(kRhStatus) &= ~(1u << 15);
        if (v & (1u << 15)) reg(kRhStatus) |= 1u << 15;
        reg(kRhStatus) &= ~(v & (1u << 17));
        return;
    default:
        break;
    }
    if (i >= kRhPort0 && i < kRhPort0 + kPorts) {
        std::uint32_t &port = reg(i);
        const bool dev = i == kRhPort0 && g_dev.attached;
        port &= ~(v & kPortChangeMask);  // write 1 to clear the change bits
        if (v & kPortCcs) port &= ~kPortPes;  // ClearPortEnable
        if ((v & kPortPes) && (port & kPortCcs)) port |= kPortPes;  // SetPortEnable
        if ((v & kPortPss) && (port & kPortCcs)) port |= kPortPss;
        if ((v & (1u << 3)) && (port & kPortPss)) {  // ClearSuspendStatus = resume
            port &= ~kPortPss;
            port |= kPortPssc;
            port_changed();
        }
        if (v & kPortPps) port |= kPortPps;
        if (v & kPortPrs) {  // SetPortReset: done at once
            if (port & kPortCcs) {
                if (dev) dev_reset();
                port &= ~kPortPrs;
                port |= kPortPes | kPortPrsc;
                if (g_trace) std::fprintf(stderr, "[usb] port %u reset\n", i - kRhPort0 + 1);
                port_changed();
            } else {
                port |= kPortCsc;
                port_changed();
            }
        }
        return;
    }
    reg(i) = v;
}

}  // namespace ps2::iop::usb
