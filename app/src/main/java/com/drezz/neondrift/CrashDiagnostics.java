package com.drezz.neondrift;

import android.content.Context;
import android.content.Intent;
import android.os.Process;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;

public final class CrashDiagnostics {
    private static final String STAGE_FILE = "startup_stage.txt";
    private static final String REPORT_FILE = "crash_report.txt";
    private static boolean handlerInstalled;

    private CrashDiagnostics() {}

    private static File stageFile(Context context) {
        return new File(context.getFilesDir(), STAGE_FILE);
    }

    private static File reportFile(Context context) {
        return new File(context.getFilesDir(), REPORT_FILE);
    }

    public static synchronized void writeStage(Context context, String stage) {
        if (context == null || stage == null) return;
        writeFile(stageFile(context), stage + "\n");
    }

    public static synchronized String readStage(Context context) {
        try {
            File file = stageFile(context);
            if (!file.isFile()) return "(no startup stage recorded)";
            return new String(java.nio.file.Files.readAllBytes(file.toPath()),
                    StandardCharsets.UTF_8).trim();
        } catch (Exception ignored) {
            return "(unable to read startup stage)";
        }
    }

    public static synchronized boolean hasUncleanStartup(Context context) {
        File file = stageFile(context);
        if (!file.isFile()) return false;
        String stage = readStage(context);
        if (stage.isEmpty() || stage.startsWith("native: clean shutdown")
                || stage.startsWith("java: Activity paused")
                || stage.startsWith("java: Activity finishing")
                || stage.startsWith("diagnostics: crash report displayed")) {
            return false;
        }
        return true;
    }

    public static synchronized void prepareUncaughtNativeReport(Context context) {
        File report = reportFile(context);
        if (report.isFile() && report.length() > 0) return;
        String stage = readStage(context);
        String content =
                "NEONDRIFT CRASH REPORT\n\n" +
                "The previous game process did not shut down cleanly.\n" +
                "No Java stack trace is available; this may be a native crash or a process termination.\n\n" +
                "Last recorded startup stage:\n" + stage + "\n";
        writeFile(report, content);
    }

    public static synchronized String readReport(Context context) {
        try {
            File file = reportFile(context);
            if (!file.isFile()) {
                prepareUncaughtNativeReport(context);
            }
            return new String(java.nio.file.Files.readAllBytes(
                    reportFile(context).toPath()), StandardCharsets.UTF_8);
        } catch (Exception error) {
            return "NEONDRIFT CRASH REPORT\n\nUnable to read the saved crash report: "
                    + error + "\n\nLast stage: " + readStage(context);
        }
    }

    public static synchronized void clearPreviousReport(Context context) {
        File report = reportFile(context);
        if (report.exists() && !report.delete()) {
            writeFile(report, "");
        }
    }

    public static synchronized void markReportDisplayed(Context context) {
        writeStage(context, "diagnostics: crash report displayed");
    }

    public static synchronized void recordJavaCrash(
            Context context, Thread thread, Throwable throwable) {
        StringWriter stack = new StringWriter();
        PrintWriter writer = new PrintWriter(stack);
        throwable.printStackTrace(writer);
        writer.flush();

        String report =
                "NEONDRIFT JAVA CRASH REPORT\n\n" +
                "Thread: " + (thread != null ? thread.getName() : "(unknown)") + "\n" +
                "Last recorded startup stage:\n" + readStage(context) + "\n\n" +
                "Stack trace:\n" + stack;
        writeFile(reportFile(context), report);
    }

    public static synchronized void installExceptionHandler(Context context) {
        if (handlerInstalled) return;
        final Context appContext = context.getApplicationContext();
        final Thread.UncaughtExceptionHandler previous =
                Thread.getDefaultUncaughtExceptionHandler();

        Thread.setDefaultUncaughtExceptionHandler((thread, throwable) -> {
            try {
                recordJavaCrash(appContext, thread, throwable);
                Intent reportIntent = new Intent(appContext, CrashReportActivity.class);
                reportIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK
                        | Intent.FLAG_ACTIVITY_CLEAR_TASK
                        | Intent.FLAG_ACTIVITY_CLEAR_TOP);
                appContext.startActivity(reportIntent);
            } catch (Throwable ignored) {
                // Keep the original uncaught handler as the final crash reporter.
            }

            if (previous != null) {
                previous.uncaughtException(thread, throwable);
            } else {
                Process.killProcess(Process.myPid());
                System.exit(10);
            }
        });
        handlerInstalled = true;
    }

    private static void writeFile(File file, String content) {
        try (FileOutputStream output = new FileOutputStream(file, false)) {
            output.write(content.getBytes(StandardCharsets.UTF_8));
            output.getFD().sync();
        } catch (IOException ignored) {
            // Diagnostics must never introduce a second crash.
        }
    }
}
