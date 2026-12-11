package online.portroyale.gt4vr;

import android.app.NativeActivity;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.util.Log;

/**
 * The game versions' NativeActivity: adds the USB steering wheel (Wheel) next to the native game.
 *
 * Ordering matters: super.onCreate runs the native android_main, which loops until the activity is
 * destroyed and never returns during gameplay. So the wheel (and its native library) must be set up
 * BEFORE super.onCreate, or it would only start once the game has already exited.
 */
public class GameActivity extends NativeActivity {
    private Wheel wheel;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            ActivityInfo ai = getPackageManager().getActivityInfo(getIntent().getComponent(), PackageManager.GET_META_DATA);
            String lib = ai.metaData != null ? ai.metaData.getString("android.app.lib_name") : null;
            if (lib != null) {
                System.loadLibrary(lib);  // load before super.onCreate: binds Wheel's native methods
                wheel = new Wheel(this);
                wheel.start();           // start before super.onCreate, which blocks in the game loop
            }
        } catch (Throwable t) {
            Log.w("GT4VR", "wheel support off: " + t);
        }
        super.onCreate(savedInstanceState);  // loads the library (no-op) and runs the game; does not return until exit
    }

    @Override
    protected void onDestroy() {
        if (wheel != null) wheel.stop();
        super.onDestroy();
    }
}
