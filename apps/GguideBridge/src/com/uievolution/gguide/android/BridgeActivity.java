package com.uievolution.gguide.android;
import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;
import android.widget.Toast;
public class BridgeActivity extends Activity {
    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Intent launch = getPackageManager().getLaunchIntentForPackage("jp.co.ipg.gguide");
        if (launch != null) {
            launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            Log.i("GguideBridge", "launching jp.co.ipg.gguide");
            startActivity(launch);
        } else {
            Log.w("GguideBridge", "jp.co.ipg.gguide not installed");
            Toast.makeText(this, "新Gガイドがインストールされていません", Toast.LENGTH_LONG).show();
        }
        finish();
    }
}
