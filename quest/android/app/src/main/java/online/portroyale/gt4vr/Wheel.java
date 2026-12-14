package online.portroyale.gt4vr;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.SystemClock;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Logitech G920 or any other USB steering wheel on the Quest's USB-C port (OTG adapter), read by the
 * app itself: Android has no driver for them.
 *
 * Known wheels: Logitech G920/G925/G923 (046d:c261/c262), Thrustmaster wheels in Direct Input mode,
 * Fanatec, Playseat, Hori and other HID wheels. Detection is by usage page / usage in the HID report
 * descriptor (Generic Desktop page 1: steering usage 0xb0, or X/Rz axes + a button count), not by
 * vendor id - any wheel whose descriptor has a steering axis works.
 *
 * The G920 starts in Xbox mode (046d:c261, vendor class); the switch command 0f 00 01 01 42 on
 * EP 1 OUT (as usb_modeswitch / Linux xpad) makes it re-enumerate as a HID wheel (046d:c262).
 * In HID mode the app claims the interface, reads its report descriptor (axes / buttons / hat found
 * by usage, not by fixed offsets) and sets it up over HID++ 2.0 feature 0x8123 like Linux
 * hid-logitech-hidpp: reset forces, steering range (aperture), gain, centring spring.
 *
 * Two modes (config.txt wheel_dfp, overridden by the VR menu Settings > Steering):
 *  VR menu Player 1 = wheel: the wheel is player 1 on the DualShock 2 and the Touch controller
 *    is player 2 (quest_main.cpp apply_pad).
 *  1: the game sees a Logitech Driving Force Pro on the PS2's USB port (runtime iop/usb.cpp):
 *    full steering resolution, the game's wheel physics and its force feedback, which FfSender
 *    turns into HID++ effects on the G920. The steering range follows the game (900 / 200).
 *  0: the wheel drives the DualShock 2 (stick, Cross / Square pressure); wheel_range (degrees,
 *    180..900, default 270) and a centring spring.
 * nativeState: steering -1..1 over the wheel's current range, pedals 0..1, DualShock 2 button bits,
 * the raw wheel buttons (bit n-1 = HID button n) and the hat (0-7 clockwise from up, 8 = centred).
 * VR menu Settings > Steering (gt4_settings, served by nativeConfig): Player 1, force feedback
 * on/off, FFB strength (the centring spring / the game force), pedal swap (which pedal is the
 * throttle), wheel rotation (270 / 450 deg). config.txt: wheel_ff (force feedback strength %,
 * default 100), wheel_ff_invert=1 (flip the force direction), wheel_debug=1 (log raw reports and
 * force commands).
 */
final class Wheel implements Runnable {
    static native void nativeState(boolean connected, float steer, float throttle, float brake, float clutch, int buttons,
                                   int wheelButtons, int hat);
    static native boolean nativeTakeFf(byte[] cmd);
    static native void nativeLog(String msg);
    static native int nativeConfig(String key, int fallback);

    private static final int VID = 0x046d, PID_XBOX = 0xc261, PID_HID = 0xc262;
    private static final String ACTION_PERMISSION = "online.portroyale.gt4vr.USB_PERMISSION";

    // DualShock 2 button bits (quest_host.h HostPadButton).
    static final int SELECT = 1, L3 = 1 << 1, R3 = 1 << 2, START = 1 << 3, UP = 1 << 4, RIGHT = 1 << 5, DOWN = 1 << 6,
            LEFT = 1 << 7, L2 = 1 << 8, R2 = 1 << 9, L1 = 1 << 10, R1 = 1 << 11, TRIANGLE = 1 << 12, CIRCLE = 1 << 13,
            CROSS = 1 << 14, SQUARE = 1 << 15;
    // G920 HID button n (usage n of the Button page) -> DualShock 2, like the Touch layout:
    // A Cross, B Triangle, X Circle (handbrake), Y Select (view), right paddle R2 (shift up),
    // left paddle L2 (shift down), Menu = VR menu (host long/short press, not a game button),
    // View Select, RSB Start (in-game pause), LSB L1, Xbox -.
    private static final int[] BUTTON_MAP = {0, CROSS, TRIANGLE, CIRCLE, SELECT, R2, L2, 0, SELECT, START, L1, 0};
    private static final int[] HAT_MAP = {UP, UP | RIGHT, RIGHT, RIGHT | DOWN, DOWN, DOWN | LEFT, LEFT, LEFT | UP};

    private final Context context;
    private final UsbManager usb;
    private volatile boolean running;
    private Thread thread;
    private String askedFor = "";
    private boolean reported;
    private long lastDevLog;

    Wheel(Context context) {
        this.context = context.getApplicationContext();
        this.usb = (UsbManager) context.getSystemService(Context.USB_SERVICE);
    }

    void start() {
        if (usb == null) return;
        running = true;
        thread = new Thread(this, "gt4-wheel");
        thread.setDaemon(true);
        thread.start();
    }

    void stop() {
        running = false;
        if (thread != null) thread.interrupt();
    }

    private static void log(String s) {
        try {
            nativeLog("[wheel] " + s);
        } catch (Throwable t) {
            android.util.Log.i("GT4VR", "[wheel] " + s);
        }
    }

    private void logDevices() {
        StringBuilder sb = new StringBuilder("usb devices: ");
        for (UsbDevice d : usb.getDeviceList().values())
            sb.append(String.format(" %04x:%04x %s(perm=%s)", d.getVendorId(), d.getProductId(),
                    d.getProductName() == null ? "?" : d.getProductName(), usb.hasPermission(d)));
        log(sb.toString());
    }

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException ignored) {
        }
    }

    private UsbDevice find() {
        for (UsbDevice d : usb.getDeviceList().values()) {
            // Logitech G920/G925/G923 in Xbox mode or HID mode
            if (d.getVendorId() == VID && (d.getProductId() == PID_XBOX || d.getProductId() == PID_HID)) return d;
            // Generic HID wheels: any device with a HID interface that has a steering axis
            if (hasSteeringAxis(d)) return d;
        }
        return null;
    }

    /** Parse the HID report descriptor and check if it has a steering axis (usage page 0x01, usage 0xb0). */
    private boolean hasSteeringAxis(UsbDevice d) {
        // Only check HID devices that are not the Quest controller itself (avoid permission prompts).
        if (d.getProductName() != null && d.getProductName().contains("Oculus")) return false;
        for (int i = 0; i < d.getInterfaceCount(); i++) {
            UsbInterface intf = d.getInterface(i);
            if (intf.getInterfaceClass() != UsbConstants.USB_CLASS_HID) continue;
            try {
                UsbDeviceConnection conn = usb.openDevice(d);
                if (conn == null) continue;
                try {
                    byte[] raw = new byte[1024];
                    int n = conn.controlTransfer(0x81, 0x06, 0x2200, intf.getId(), raw, raw.length, 1000);
                    if (n <= 0) continue;
                    Descriptor desc = parse(raw, n);
                    // Check for steering axis: usage page 1 (Generic Desktop), usage 0xb0 (Steering)
                    if (desc.find(1, 0xb0) != null) return true;
                } finally {
                    conn.close();
                }
            } catch (Throwable t) {
                log("hasSteeringAxis: error reading descriptor: " + t);
            }
        }
        return false;
    }

    private boolean present(UsbDevice dev) {
        return usb.getDeviceList().containsKey(dev.getDeviceName());
    }

    @Override
    public void run() {
        sleep(1500);  // config.txt is read by the native main thread
        log("wheel thread started");
        logDevices();
        while (running) {
            UsbDevice d = find();
            if (d == null) {
                if (reported) {
                    nativeState(false, 0, 0, 0, 0, 0, 0, 8);
                    log("disconnected");
                    reported = false;
                }
                long now = SystemClock.uptimeMillis();
                if (now - lastDevLog > 2000) { lastDevLog = now; logDevices(); }
                sleep(700);
                continue;
            }
            if (!usb.hasPermission(d)) {
                // One request per device instance (a re-plug or the mode switch is a new one).
                if (!d.getDeviceName().equals(askedFor)) {
                    askedFor = d.getDeviceName();
                    log(String.format("found %04x:%04x %s, asking for USB permission", d.getVendorId(), d.getProductId(), d.getProductName()));
                    Intent intent = new Intent(ACTION_PERMISSION).setPackage(context.getPackageName());
                    int flags = android.os.Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
                    usb.requestPermission(d, PendingIntent.getBroadcast(context, 0, intent, flags));
                }
                sleep(500);
                continue;
            }
            try {
                if (d.getProductId() == PID_XBOX) {
                    switchMode(d);
                    sleep(1500);
                } else {
                    isLogitech = d.getVendorId() == VID;
                    runHid(d);
                }
            } catch (Throwable t) {
                log("error: " + t);
                sleep(1000);
            }
            if (reported) {
                nativeState(false, 0, 0, 0, 0, 0, 0, 8);
                reported = false;
            }
        }
    }

    private static UsbEndpoint endpoint(UsbInterface intf, int dir) {
        for (int i = 0; i < intf.getEndpointCount(); i++) {
            UsbEndpoint e = intf.getEndpoint(i);
            if (e.getDirection() == dir && e.getType() == UsbConstants.USB_ENDPOINT_XFER_INT) return e;
        }
        return null;
    }

    private void switchMode(UsbDevice d) {
        UsbDeviceConnection c = usb.openDevice(d);
        if (c == null) {
            log("Xbox mode: cannot open the device");
            return;
        }
        try {
            UsbInterface intf = d.getInterface(0);
            UsbEndpoint out = endpoint(intf, UsbConstants.USB_DIR_OUT);
            if (out == null || !c.claimInterface(intf, true)) {
                log("Xbox mode: cannot claim the interface");
                return;
            }
            byte[] cmd = {0x0f, 0x00, 0x01, 0x01, 0x42};
            int n = c.bulkTransfer(out, cmd, cmd.length, 1000);
            log("Xbox mode: switch to HID mode sent (" + n + ")");
        } finally {
            c.close();
        }
    }

    // ------------------------------------------------------------------ HID report descriptor

    static final class Field {
        int reportId, bitOffset, bits, page, usage, min, max;
    }

    static final class Descriptor {
        final List<Field> inputs = new ArrayList<>();
        final Map<Integer, Integer> inputBits = new HashMap<>(), outputBits = new HashMap<>();
        boolean usesIds;

        Field find(int page, int usage) {
            for (Field f : inputs) if (f.page == page && f.usage == usage) return f;
            return null;
        }
    }

    static Descriptor parse(byte[] d, int n) {
        Descriptor desc = new Descriptor();
        int page = 0, min = 0, max = 0, size = 0, count = 0, reportId = 0;
        List<Integer> usages = new ArrayList<>();
        int usageMin = -1, usageMax = -1;
        for (int i = 0; i < n; ) {
            int b = d[i] & 0xff;
            if (b == 0xfe) {  // long item
                i += 3 + (i + 1 < n ? d[i + 1] & 0xff : 0);
                continue;
            }
            int len = b & 3;
            if (len == 3) len = 4;
            int type = (b >> 2) & 3, tag = b >> 4;
            int u = 0;
            for (int k = 0; k < len && i + 1 + k < n; k++) u |= (d[i + 1 + k] & 0xff) << (8 * k);
            int s = len == 1 ? (byte) u : len == 2 ? (short) u : u;
            i += 1 + len;
            if (type == 1) {  // global
                switch (tag) {
                    case 0: page = u; break;
                    case 1: min = s; break;
                    case 2: max = s; break;
                    case 7: size = u; break;
                    case 8: reportId = u; desc.usesIds = true; break;
                    case 9: count = u; break;
                }
            } else if (type == 2) {  // local
                switch (tag) {
                    case 0: usages.add(len == 4 ? u : (page << 16) | u); break;
                    case 1: usageMin = len == 4 ? u : (page << 16) | u; break;
                    case 2: usageMax = len == 4 ? u : (page << 16) | u; break;
                }
            } else if (type == 0) {  // main
                if (tag == 8 || tag == 9) {
                    Map<Integer, Integer> bits = tag == 8 ? desc.inputBits : desc.outputBits;
                    int offset = bits.containsKey(reportId) ? bits.get(reportId) : 0;
                    boolean constant = (u & 1) != 0, variable = (u & 2) != 0;
                    if (tag == 8 && !constant && variable) {
                        for (int k = 0; k < count; k++) {
                            int full;
                            if (k < usages.size()) full = usages.get(k);
                            else if (usageMin >= 0) full = Math.min(usageMin + k, usageMax >= 0 ? usageMax : Integer.MAX_VALUE);
                            else if (!usages.isEmpty()) full = usages.get(usages.size() - 1);
                            else continue;
                            Field f = new Field();
                            f.reportId = reportId;
                            f.bitOffset = offset + k * size;
                            f.bits = size;
                            f.page = full >>> 16;
                            f.usage = full & 0xffff;
                            f.min = min;
                            f.max = max < min ? max & ((1 << Math.min(size, 31)) - 1) : max;
                            desc.inputs.add(f);
                        }
                    }
                    bits.put(reportId, offset + size * count);
                }
                usages.clear();
                usageMin = usageMax = -1;
            }
        }
        return desc;
    }

    static int value(Field f, byte[] data, int base) {
        int v = 0;
        for (int k = 0; k < f.bits; k++) {
            int bit = f.bitOffset + k, idx = base + (bit >> 3);
            if (idx < data.length && ((data[idx] >> (bit & 7)) & 1) != 0) v |= 1 << k;
        }
        if (f.min < 0 && f.bits < 32 && (v & (1 << (f.bits - 1))) != 0) v -= 1 << f.bits;
        return v;
    }

    // ------------------------------------------------------------------ HID++ 2.0 (feature 0x8123)

    private UsbDeviceConnection conn;
    private UsbEndpoint epIn, epOut;
    private Descriptor desc;
    private final byte[] in = new byte[64];
    private int inLen;
    private boolean isLogitech = false;

    private byte[] hidppMessage(int feature, int function, byte[] params) {
        int id = params.length > 16 ? 0x12 : 0x11;
        Integer bits = desc.outputBits.get(id);
        if (bits == null) id = 0x12;
        bits = desc.outputBits.get(id);
        int len = bits != null ? bits / 8 + 1 : (id == 0x11 ? 20 : 64);
        byte[] msg = new byte[len];
        msg[0] = (byte) id;
        msg[1] = (byte) 0xff;
        msg[2] = (byte) feature;
        msg[3] = (byte) ((function << 4) | 0x0e);  // software id 0xE
        System.arraycopy(params, 0, msg, 4, Math.min(params.length, len - 4));
        return msg;
    }

    /** Send a HID++ 2.0 request without waiting (the answer is dropped by the report loop). */
    private boolean hidppSend(int feature, int function, byte[] params) {
        byte[] msg = hidppMessage(feature, function, params);
        return conn.bulkTransfer(epOut, msg, msg.length, 100) == msg.length;
    }

    /** Send a HID++ 2.0 request (long 0x11 / very long 0x12) and wait for its answer (params from index 4). */
    private byte[] hidpp(int feature, int function, byte[] params, long timeoutMs) {
        byte[] msg = hidppMessage(feature, function, params);
        int len = msg.length;
        if (conn.bulkTransfer(epOut, msg, len, 500) != len) return null;
        long end = SystemClock.uptimeMillis() + timeoutMs;
        while (SystemClock.uptimeMillis() < end) {
            int r = conn.bulkTransfer(epIn, in, in.length, 100);
            if (r < 5 || (in[0] != 0x11 && in[0] != 0x12)) continue;
            if ((in[2] & 0xff) == 0xff && in[3] == (byte) feature) return null;  // HID++ 2.0 error
            if (in[2] == (byte) feature && (in[3] & 0xff) == ((function << 4) | 0x0e)) {
                byte[] res = new byte[r - 4];
                System.arraycopy(in, 4, res, 0, r - 4);
                return res;
            }
        }
        return null;
    }

    private int ffFeature = -1, springSlot = -1;
    private boolean springAutostart = true;

    private int setupForceFeedback(int range, int springPct, int gainPct) {
        if (!isLogitech) {
            // Generic HID wheels: use the standard HID force feedback class (0x02) with
            // constant force effects (0x01). This is simpler than HID++ but works on
            // any wheel that supports the HID FFB class (Thrustmaster, Fanatec, etc.).
            return setupGenericFfb(range, springPct, gainPct);
        }
        byte[] r = hidpp(0x00, 0, new byte[]{(byte) 0x81, 0x23}, 500);  // root.getFeature(0x8123)
        if (r == null || r[0] == 0) {
            log("HID++: no force feedback feature (0x8123)");
            return -1;
        }
        int ff = r[0] & 0xff;
        ffFeature = ff;
        byte[] info = hidpp(ff, 0, new byte[0], 500);
        hidpp(ff, 1, new byte[0], 500);  // reset all forces
        byte[] ap = hidpp(ff, 6, new byte[]{(byte) (range >> 8), (byte) range}, 500);  // set aperture (range)
        int gain = Math.max(0, Math.min(100, gainPct)) * 0xffff / 100;
        hidpp(ff, 8, new byte[]{(byte) (gain >> 8), (byte) gain, 0, 0}, 500);  // global gain, no boost
        // Centring spring (Linux hidpp_ff_set_autocenter): slot, spring | autostart, no delay / duration,
        // saturation + coefficient left and right, no deadband, centre 0.
        int m = springPct * 0xffff / 100;
        byte[] p = new byte[18];
        p[1] = (byte) (0x06 | (springAutostart ? 0x80 : 0));
        p[6] = p[16] = (byte) (m >> 9);
        p[7] = p[17] = (byte) ((m >> 1) & 255);
        p[8] = p[14] = (byte) (m >> 11);
        p[9] = p[15] = (byte) ((m >> 3) & 255);
        byte[] sp = springPct > 0 ? hidpp(ff, 2, p, 500) : null;
        springSlot = sp != null ? sp[0] & 0xff : -1;
        log(String.format("HID++ force feedback: feature index %d, %d slots, range %d deg %s, spring %d %% %s", ff,
                info != null ? info[0] & 0xff : -1, range, ap != null ? "set" : "NOT set", springPct,
                springPct == 0 ? "(off)" : sp != null ? "slot " + (sp[0] & 0xff) : "FAILED"));
        return ap != null ? range : -1;
    }

    /** Generic HID FFB setup for non-Logitech wheels (Thrustmaster, Fanatec, etc.). */
    private int setupGenericFfb(int range, int springPct, int gainPct) {
        if (epOut == null) {
            log("generic FFB: no output endpoint");
            return -1;
        }
        // Standard HID FFB class: effect type 0x01 (constant), magnitude -1..1 (signed 16-bit).
        // For now, just log that we detected a generic wheel and let the game handle FFB.
        log(String.format("generic FFB: wheel detected, range %d deg, spring %d %%, gain %d %%", range, springPct, gainPct));
        return range;
    }

    // ------------------------------------------------------------------ HID mode

    private static String hex(byte[] b, int n) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < n; i++) sb.append(String.format("%02x", b[i] & 0xff));
        return sb.toString();
    }

    private void runHid(UsbDevice d) {
        conn = usb.openDevice(d);
        if (conn == null) {
            log("HID mode: cannot open the device");
            sleep(1000);
            return;
        }
        try {
            UsbInterface intf = d.getInterface(0);
            epIn = endpoint(intf, UsbConstants.USB_DIR_IN);
            epOut = endpoint(intf, UsbConstants.USB_DIR_OUT);
            if (epIn == null || !conn.claimInterface(intf, true)) {
                log("HID mode: cannot claim the interface");
                sleep(1000);
                return;
            }
            byte[] raw = new byte[1024];
            int n = conn.controlTransfer(0x81, 0x06, 0x2200, intf.getId(), raw, raw.length, 1000);
            if (n <= 0) {
                log("HID mode: no report descriptor (" + n + ")");
                sleep(1000);
                return;
            }
            desc = parse(raw, n);
            log("report descriptor " + n + " bytes: " + hex(raw, n));
            Field steer = desc.find(1, 0x30), pedA = desc.find(1, 0x31), pedB = desc.find(1, 0x32), pedC = desc.find(1, 0x35),
                    hat = desc.find(1, 0x39);
            List<Field> buttons = new ArrayList<>();
            for (Field f : desc.inputs) if (f.page == 9 && f.usage >= 1 && f.usage < 32) buttons.add(f);
            log(String.format("fields: steer %s, Y %s, Z %s, Rz %s, hat %s, %d buttons", info(steer), info(pedA), info(pedB),
                    info(pedC), info(hat), buttons.size()));
            if (steer == null) {
                log("HID mode: no steering axis in the descriptor");
                sleep(2000);
                return;
            }
            boolean dfp = nativeConfig("wheel_dfp", 1) != 0;
            boolean ffb = nativeConfig("wheel_ffb", 1) != 0;
            int range = dfp ? 900 : Math.max(180, Math.min(900, nativeConfig("wheel_range", 270)));
            int spring = ffb ? Math.max(0, Math.min(100, nativeConfig("wheel_spring", 30))) : 0;
            boolean debug = nativeConfig("wheel_debug", 0) != 0;
            boolean pedalSwap = nativeConfig("wheel_pedal_swap", 0) != 0;
            springAutostart = ffb && !dfp;  // DFP: the game switches its default spring on and off
            int hwRange = epOut != null ? setupForceFeedback(range, spring, nativeConfig("wheel_ff", 100)) : -1;
            // Without the aperture command the axis spans the wheel's 900 degrees: scale in software.
            float steerScale = hwRange > 0 ? 1.0f : 900.0f / range;
            log("ready: " + (dfp ? "Driving Force Pro mode" : "pad mode") + ", range " + range + " deg (" +
                    (hwRange > 0 ? "wheel" : "software") + "), debug " + debug);
            FfSender ff = null;
            if (dfp && ffb && ffFeature >= 0) {
                ff = new FfSender(debug, nativeConfig("wheel_ff_invert", 0) != 0);
                ff.allocate();
                ff.start();
            }

            int[] idle = {Integer.MIN_VALUE, Integer.MIN_VALUE, Integer.MIN_VALUE};
            Field[] pedals = {pedA, pedB, pedC};
            int lastButtons = -1;
            long lastAxisLog = 0;
            float lastSteer = 9, lastT = 9, lastB = 9;
            byte[] last = new byte[64];
            int lastLen = 0;
            while (running) {
                int r = conn.bulkTransfer(epIn, in, in.length, 200);
                if (r <= 0) {
                    if (!present(d)) break;
                    continue;
                }
                int id = desc.usesIds ? in[0] & 0xff : 0, base = desc.usesIds ? 1 : 0;
                if (id != steer.reportId) continue;
                if (debug && (r != lastLen || !java.util.Arrays.equals(java.util.Arrays.copyOf(in, r), java.util.Arrays.copyOf(last, r)))) {
                    log("report " + hex(in, r));
                    System.arraycopy(in, 0, last, 0, r);
                    lastLen = r;
                }
                float s = 2.0f * (value(steer, in, base) - steer.min) / Math.max(1, steer.max - steer.min) - 1.0f;
                s = Math.max(-1.0f, Math.min(1.0f, s * steerScale));
                float[] p = new float[3];
                for (int k = 0; k < 3; k++) {
                    Field f = pedals[k];
                    if (f == null || f.reportId != id) continue;
                    int v = value(f, in, base);
                    if (idle[k] == Integer.MIN_VALUE) idle[k] = v;  // pedals are up when the wheel connects
                    boolean high = idle[k] - f.min > f.max - idle[k];
                    float span = Math.max(1, f.max - f.min);
                    p[k] = Math.max(0.0f, Math.min(1.0f, (high ? f.max - v : v - f.min) / span));
                    if (p[k] < 0.02f) p[k] = 0.0f;
                }
                int bits = 0, rawButtons = 0, hatPos = 8;
                for (Field f : buttons)
                    if (f.reportId == id && value(f, in, base) != 0) {
                        rawButtons |= 1 << (f.usage - 1);
                        if (f.usage < BUTTON_MAP.length) bits |= BUTTON_MAP[f.usage];
                    }
                if (hat != null && hat.reportId == id) {
                    int h = value(hat, in, base) - hat.min;
                    if (h >= 0 && h < 8 && h <= hat.max - hat.min) {
                        bits |= HAT_MAP[h];
                        hatPos = h;
                    }
                }
                nativeState(true, s, pedalSwap ? p[1] : p[0], pedalSwap ? p[0] : p[1], p[2], bits, rawButtons, hatPos);
                reported = true;
                long now = SystemClock.uptimeMillis();
                if (bits != lastButtons) {
                    StringBuilder pressed = new StringBuilder();
                    for (Field f : buttons) if (f.reportId == id && value(f, in, base) != 0) pressed.append(' ').append(f.usage);
                    log(String.format("buttons: pad 0x%04x, wheel buttons [%s ]", bits, pressed));
                    lastButtons = bits;
                }
                if (now - lastAxisLog > 500 && (Math.abs(s - lastSteer) > 0.05f || Math.abs(p[0] - lastT) > 0.05f || Math.abs(p[1] - lastB) > 0.05f)) {
                    log(String.format("axes: steer %+.2f, Y %.2f, Z %.2f, Rz %.2f", s, p[0], p[1], p[2]));
                    lastAxisLog = now;
                    lastSteer = s;
                    lastT = p[0];
                    lastB = p[1];
                }
            }
            log("HID mode: device gone");
            if (ff != null) ff.stop();
        } finally {
            if (ffSender != null) ffSender.stop();
            ffSender = null;
            conn.close();
            conn = null;
        }
    }

    // ------------------------------------------------------------------ DFP force feedback -> HID++

    private volatile FfSender ffSender;

    /**
     * The game's Logitech classic force commands (7 bytes: command | slot mask << 4, effect type, 5
     * parameters; 0xF8 = extended) as HID++ effects. Each of the DFP's 4 slots gets a constant, spring,
     * damper and friction effect on the G920, allocated up front, so the sender never waits for an
     * answer: updates are downloads into the same slot, play / stop set the effect state. The
     * conversions follow PCSX2's usb-pad-ff.cpp / lg_ff.cpp and Linux hid-lg4ff.
     */
    final class FfSender implements Runnable {
        static final int CONSTANT = 0, SPRING = 1, DAMPER = 2, FRICTION = 3;
        final int[] hidppType = {0x00, 0x06, 0x07, 0x08};
        final int[][] slot = new int[4][4];
        final int[] loaded = {-1, -1, -1, -1};
        final boolean debug, invert;
        volatile boolean on = true;
        Thread thread;
        final java.util.Set<Integer> warned = new java.util.HashSet<>();

        FfSender(boolean debug, boolean invert) {
            this.debug = debug;
            this.invert = invert;
        }

        void allocate() {
            int ok = 0;
            for (int i = 0; i < 4; i++)
                for (int k = 0; k < 4; k++) {
                    byte[] p = k == CONSTANT ? constant(0) : condition(hidppType[k], 0, 0, 0, 0, 0, 0);
                    byte[] r = hidpp(ffFeature, 2, p, 300);
                    slot[i][k] = r != null ? r[0] & 0xff : 0;
                    if (slot[i][k] != 0) ok++;
                }
            log("force feedback: " + ok + "/16 effects allocated, default spring slot " + springSlot +
                    (invert ? ", inverted" : ""));
        }

        void start() {
            ffSender = this;
            thread = new Thread(this, "gt4-wheel-ff");
            thread.setDaemon(true);
            thread.start();
        }

        void stop() {
            on = false;
            if (thread != null) thread.interrupt();
        }

        @Override
        public void run() {
            byte[] c = new byte[7];
            while (on && running) {
                boolean any = false;
                while (nativeTakeFf(c)) {
                    any = true;
                    try {
                        handle(c);
                    } catch (Throwable t) {
                        log("force feedback error: " + t);
                    }
                }
                if (!any) sleep(2);
            }
        }

        private byte[] constant(int force) {
            byte[] p = new byte[14];
            p[1] = 0x00;
            p[6] = (byte) (force >> 8);
            p[7] = (byte) force;
            return p;
        }

        private byte[] condition(int type, int leftCoef, int rightCoef, int leftSat, int rightSat, int deadband, int center) {
            byte[] p = new byte[18];
            p[1] = (byte) type;
            p[6] = (byte) (leftSat >> 9);
            p[7] = (byte) ((leftSat >> 1) & 255);
            p[8] = (byte) (leftCoef >> 8);
            p[9] = (byte) leftCoef;
            p[10] = (byte) (deadband >> 9);
            p[11] = (byte) ((deadband >> 1) & 255);
            p[12] = (byte) (center >> 8);
            p[13] = (byte) center;
            p[14] = (byte) (rightCoef >> 8);
            p[15] = (byte) rightCoef;
            p[16] = (byte) (rightSat >> 9);
            p[17] = (byte) ((rightSat >> 1) & 255);
            return p;
        }

        // lg_ff.h ff_lg_u8_to_s16: 127 / 128 = centre
        private int u8ToS16(int c) {
            if (c < 128) c++;
            return (c - 128) * 32767 / 127;
        }

        private int coef(boolean hiRes, int k, int s) {
            final int[][] coefs = {{1, 16}, {1, 8}, {3, 16}, {1, 4}, {3, 8}, {2, 4}, {3, 4}, {4, 4}};
            int num, den;
            if (hiRes) {
                num = k & 0xf;
                den = 15;
            } else {
                num = coefs[k & 7][0];
                den = coefs[k & 7][1];
            }
            int v = 32767 * num / den;
            return (s & 1) != 0 ? -v : v;
        }

        /** HID++ effect parameters for DFP slot i, or null (unsupported / not this slot); kind in out[0]. */
        private byte[] convert(byte[] c, int i, int[] kind) {
            int type = c[1] & 0xff;
            int[] p = new int[5];
            for (int k = 0; k < 5; k++) p[k] = c[2 + k] & 0xff;
            switch (type) {
                case 0x00: {  // constant: one level per slot
                    if (i > 3) return null;
                    kind[0] = CONSTANT;
                    int f = -u8ToS16(p[i]);  // Logitech 0 = full force one way; HID++ sign as Linux
                    return constant(invert ? -f : f);
                }
                case 0x08: {  // variable: its initial level as a constant force
                    if (i != 0 && i != 2) return null;
                    kind[0] = CONSTANT;
                    int f = -u8ToS16(i == 0 ? p[0] : p[1]);
                    return constant(invert ? -f : f);
                }
                case 0x01:    // spring
                case 0x0B: {  // high resolution spring
                    boolean hi = type == 0x0B;
                    int k1 = p[2] & 0xf, k2 = p[2] >> 4, s1 = p[3] & 0xf, s2 = p[3] >> 4;
                    int center, deadband;
                    if (hi) {
                        int d1 = ((p[0] << 3) | ((s1 >> 1) & 7)) * 0xffff / 0x7ff;
                        int d2 = ((p[1] << 3) | ((s2 >> 1) & 7)) * 0xffff / 0x7ff;
                        int mid = (d1 + d2) / 2 - 32768;
                        center = mid < 0 ? mid + 1 : mid;
                        deadband = Math.max(0, d2 - d1);
                    } else {
                        center = u8ToS16((p[0] + p[1]) / 2);
                        deadband = Math.max(0, p[1] - p[0]) * 0xffff / 255;
                    }
                    int sat = p[4] * 0xffff / 255;
                    kind[0] = SPRING;
                    return condition(0x06, coef(hi, k1, s1), coef(hi, k2, s2), sat, sat, deadband, center);
                }
                case 0x02:    // damper
                case 0x0C: {  // high resolution damper
                    boolean hi = type == 0x0C;
                    int sat = hi ? p[4] * 0xffff / 255 : 0xffff;
                    kind[0] = DAMPER;
                    return condition(0x07, coef(hi, p[0], p[1]), coef(hi, p[2], p[3]), sat, sat, 0, 0);
                }
                case 0x03: {  // auto centre spring
                    int sat = p[2] * 0xffff / 255;
                    kind[0] = SPRING;
                    return condition(0x06, coef(false, p[0], 0), coef(false, p[1], 0), sat, sat, 0, 0);
                }
                case 0x0E: {  // friction
                    int sat = p[2] * 0xffff / 255;
                    int l = p[0] * 32767 / 255 * ((p[3] & 1) != 0 ? -1 : 1);
                    int r = p[1] * 32767 / 255 * (((p[3] >> 4) & 1) != 0 ? -1 : 1);
                    kind[0] = FRICTION;
                    return condition(0x08, l, r, sat, sat, 0, 0);
                }
                default:
                    if (warned.add(type)) log(String.format("force feedback: effect type 0x%02x not supported", type));
                    return null;
            }
        }

        private void state(int hidppSlot, boolean play) {
            if (hidppSlot > 0) hidppSend(ffFeature, 3, new byte[]{(byte) hidppSlot, (byte) (play ? 2 : 1)});
        }

        private void handle(byte[] c) {
            if (debug) log("ff " + hex(c, 7));
            int b0 = c[0] & 0xff;
            if (b0 == 0xf8) {  // extended commands
                int ext = c[1] & 0xff, range = 0;
                if (ext == 0x02) range = 200;
                else if (ext == 0x03) range = 900;
                else if (ext == 0x81) range = (c[2] & 0xff) | (c[3] & 0xff) << 8;
                if (range >= 40 && range <= 900) {
                    boolean ok = hidppSend(ffFeature, 6, new byte[]{(byte) (range >> 8), (byte) range});
                    log("game sets the steering range to " + range + " deg" + (ok ? "" : " (FAILED)"));
                } else if (warned.add(0x100 | ext)) {
                    log(String.format("force feedback: extended command 0x%02x ignored", ext));
                }
                return;
            }
            int cmd = b0 & 0x0f, slots = b0 >> 4;
            switch (cmd) {
                case 0x00:    // download
                case 0x01: {  // download and play
                    int[] kind = {0};
                    for (int i = 0; i < 4; i++) {
                        if ((slots & (1 << i)) == 0) continue;
                        byte[] p = convert(c, i, kind);
                        if (p == null) continue;
                        if (loaded[i] >= 0 && loaded[i] != kind[0]) state(slot[i][loaded[i]], false);
                        int s = slot[i][kind[0]];
                        if (s == 0) continue;
                        p[0] = (byte) s;
                        hidppSend(ffFeature, 2, p);
                        state(s, cmd == 0x01);
                        loaded[i] = kind[0];
                    }
                    break;
                }
                case 0x02:  // play
                case 0x03:  // stop
                    for (int i = 0; i < 4; i++)
                        if ((slots & (1 << i)) != 0 && loaded[i] >= 0) state(slot[i][loaded[i]], cmd == 0x02);
                    break;
                case 0x04:  // default spring on
                    state(springSlot, true);
                    break;
                case 0x05:  // default spring off
                    state(springSlot, false);
                    break;
                default:
                    if (warned.add(0x200 | cmd)) log(String.format("force feedback: command 0x%02x ignored", b0));
                    break;
            }
        }
    }

    private static String info(Field f) {
        return f == null ? "-" : String.format("id%d@%d/%d [%d..%d]", f.reportId, f.bitOffset, f.bits, f.min, f.max);
    }
}
