#pragma once

#include <cstdint>

// The IOP's USB host controller (OHCI at 0x1F801600, interrupt 22) with one device behind it: a
// Logitech Driving Force Pro (046d:c298) fed by the host (ps2::set_usb_wheel). Without a wheel the
// ports stay empty, as on a PS2 with nothing plugged in.
namespace ps2::iop::usb {

void reset();
// The register file (hw.cpp keeps it in its state for old save states); the controller state
// beyond it is not saved: after a load the device is unplugged and plugged in again.
std::uint32_t read(std::uint32_t a);
void write(std::uint32_t a, std::uint32_t v);
void after_load();

}
