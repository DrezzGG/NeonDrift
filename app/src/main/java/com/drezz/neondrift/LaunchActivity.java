package com.drezz.neondrift;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

public final class LaunchActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        if (CrashDiagnostics.hasUncleanStartup(this)) {
            CrashDiagnostics.prepareUncaughtNativeReport(this);
            startActivity(new Intent(this, CrashReportActivity.class));
        } else {
            CrashDiagnostics.clearPreviousReport(this);
            CrashDiagnostics.writeStage(this, "java: LaunchActivity starting GameActivity");
            startActivity(new Intent(this, MainActivity.class));
        }
        finish();
    }
}
