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
 * Logitech G920 on the Quest's USB-C port (OTG adapter), read by the app itself: Android has no
 * driver for it.
 *
 * The wheel starts in Xbox mode (046d:c261, vendor class); the switch command 0f 00 01 01 42 on
 * EP 1 OUT (as usb_modeswitch / Linux xpad) makes it re-enumerate as a HID wheel (046d:c262).
 * In HID mode the app claims the interface, reads its report descriptor (axes / buttons / hat found
 * by usage, not by fixed offsets) and sets it up over HID++ 2.0 feature 0x8123 like Linux
 * hid-logitech-hidpp: reset forces, steering range (aperture), gain, centring spring.
 *
 * The state goes to the native pad (nativeState: steering -1..1, pedals 0..1, DualShock 2 button
 * bits); config.txt: wheel_range (degrees, 180..900, default 270), wheel_spring (centring spring
 * strength in %, 0..100, default 30), wheel_debug=1 (log raw reports).
 */
final class Wheel implements Runnable {
    static native void nativeState(boolean connected, float steer, float throttle, float brake, float clutch, int buttons);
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
    // left paddle L2 (shift down), Menu Start, View Select, RSB R1, LSB L1, Xbox -.
    private static final int[] BUTTON_MAP = {0, CROSS, TRIANGLE, CIRCLE, SELECT, R2, L2, START, SELECT, R1, L1, 0};
    private static final int[] HAT_MAP = {UP, UP | RIGHT, RIGHT, RIGHT | DOWN, DOWN, DOWN | LEFT, LEFT, LEFT | UP};

    private final Context context;
    private final UsbManager usb;
    private volatile boolean running;
    private Thread thread;
    private String askedFor = "";
    private boolean reported;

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

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException ignored) {
        }
    }

    private UsbDevice find() {
        for (UsbDevice d : usb.getDeviceList().values())
            if (d.getVendorId() == VID && (d.getProductId() == PID_XBOX || d.getProductId() == PID_HID)) return d;
        return null;
    }

    private boolean present(UsbDevice dev) {
        return usb.getDeviceList().containsKey(dev.getDeviceName());
    }

    @Override
    public void run() {
        sleep(1500);  // config.txt is read by the native main thread
        while (running) {
            UsbDevice d = find();
            if (d == null) {
                if (reported) {
                    nativeState(false, 0, 0, 0, 0, 0);
                    log("disconnected");
                    reported = false;
                }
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
                    runHid(d);
                }
            } catch (Throwable t) {
                log("error: " + t);
                sleep(1000);
            }
            if (reported) {
                nativeState(false, 0, 0, 0, 0, 0);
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

    /** Send a HID++ 2.0 request (long 0x11 / very long 0x12) and wait for its answer (params from index 4). */
    private byte[] hidpp(int feature, int function, byte[] params, long timeoutMs) {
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

    private int setupForceFeedback(int range, int springPct) {
        byte[] r = hidpp(0x00, 0, new byte[]{(byte) 0x81, 0x23}, 500);  // root.getFeature(0x8123)
        if (r == null || r[0] == 0) {
            log("HID++: no force feedback feature (0x8123)");
            return -1;
        }
        int ff = r[0] & 0xff;
        byte[] info = hidpp(ff, 0, new byte[0], 500);
        hidpp(ff, 1, new byte[0], 500);  // reset all forces
        byte[] ap = hidpp(ff, 6, new byte[]{(byte) (range >> 8), (byte) range}, 500);  // set aperture (range)
        hidpp(ff, 8, new byte[]{(byte) 0xff, (byte) 0xff, 0, 0}, 500);  // global gain 100 %, no boost
        // Centring spring (Linux hidpp_ff_set_autocenter): slot, spring | autostart, no delay / duration,
        // saturation + coefficient left and right, no deadband, centre 0.
        int m = springPct * 0xffff / 100;
        byte[] p = new byte[18];
        p[1] = (byte) (0x06 | 0x80);
        p[6] = p[16] = (byte) (m >> 9);
        p[7] = p[17] = (byte) ((m >> 1) & 255);
        p[8] = p[14] = (byte) (m >> 11);
        p[9] = p[15] = (byte) ((m >> 3) & 255);
        byte[] sp = springPct > 0 ? hidpp(ff, 2, p, 500) : null;
        log(String.format("HID++ force feedback: feature index %d, %d slots, range %d deg %s, spring %d %% %s", ff,
                info != null ? info[0] & 0xff : -1, range, ap != null ? "set" : "NOT set", springPct,
                springPct == 0 ? "(off)" : sp != null ? "slot " + (sp[0] & 0xff) : "FAILED"));
        return ap != null ? range : -1;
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
            int range = Math.max(180, Math.min(900, nativeConfig("wheel_range", 270)));
            int spring = Math.max(0, Math.min(100, nativeConfig("wheel_spring", 30)));
            boolean debug = nativeConfig("wheel_debug", 0) != 0;
            int hwRange = epOut != null ? setupForceFeedback(range, spring) : -1;
            // Without the aperture command the axis spans the wheel's 900 degrees: scale in software.
            float steerScale = hwRange > 0 ? 1.0f : 900.0f / range;
            log("ready: range " + range + " deg (" + (hwRange > 0 ? "wheel" : "software") + "), debug " + debug);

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
                int bits = 0;
                for (Field f : buttons)
                    if (f.reportId == id && value(f, in, base) != 0 && f.usage < BUTTON_MAP.length) bits |= BUTTON_MAP[f.usage];
                if (hat != null && hat.reportId == id) {
                    int h = value(hat, in, base) - hat.min;
                    if (h >= 0 && h < 8 && h <= hat.max - hat.min) bits |= HAT_MAP[h];
                }
                nativeState(true, s, p[0], p[1], p[2], bits);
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
        } finally {
            conn.close();
            conn = null;
        }
    }

    private static String info(Field f) {
        return f == null ? "-" : String.format("id%d@%d/%d [%d..%d]", f.reportId, f.bitOffset, f.bits, f.min, f.max);
    }
}
