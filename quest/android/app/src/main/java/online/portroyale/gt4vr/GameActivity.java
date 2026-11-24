package online.portroyale.gt4vr;

import android.app.NativeActivity;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.util.Log;

/**
 * The game versions' NativeActivity: adds the USB steering wheel (Wheel) next to the native game.
 * The native library is the one NativeActivity loaded (android.app.lib_name of the launched
 * component); System.loadLibrary on the same name binds Wheel's native methods to it.
 */
public class GameActivity extends NativeActivity {
    private Wheel wheel;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        try {
            ActivityInfo ai = getPackageManager().getActivityInfo(getIntent().getComponent(), PackageManager.GET_META_DATA);
            String lib = ai.metaData != null ? ai.metaData.getString("android.app.lib_name") : null;
            if (lib == null) return;
            System.loadLibrary(lib);
            wheel = new Wheel(this);
            wheel.start();
        } catch (Throwable t) {
            Log.w("GT4VR", "wheel support off: " + t);
        }
    }

    @Override
    protected void onDestroy() {
        if (wheel != null) wheel.stop();
        super.onDestroy();
    }
}
