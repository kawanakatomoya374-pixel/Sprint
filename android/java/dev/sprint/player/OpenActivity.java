package dev.sprint.player;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Process;
import android.provider.OpenableColumns;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/* Takes a .love file (picked here, or handed over by "open with" or "share"), leaves it in files/next/ and starts the
 * player again (android/main.c). It runs in a process of its own, so it can end a player that is running. */
public final class OpenActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (state != null) return;          /* made again while the picker is up */
        Intent in = getIntent();
        Uri uri = Intent.ACTION_SEND.equals(in.getAction()) ? (Uri) in.getParcelableExtra(Intent.EXTRA_STREAM) : in.getData();
        if (uri != null) play(uri);
        else {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(pick, 1);
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (result == RESULT_OK && data != null && data.getData() != null) play(data.getData());
        else finish();
    }

    /* the file's own name: a game without t.identity is saved under it */
    private String nameOf(Uri uri) {
        String name = null;
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) name = c.getString(0);
        } catch (RuntimeException e) {
            name = null;
        }
        if (name == null) name = uri.getLastPathSegment();
        if (name == null) name = "game.love";
        name = name.substring(name.lastIndexOf('/') + 1);
        if (name.startsWith(".")) name = "game" + name;
        return name.length() > 100 ? name.substring(name.length() - 100) : name;
    }

    private void play(Uri uri) {
        String name = nameOf(uri);
        if (!name.toLowerCase().endsWith(".love") && !name.toLowerCase().endsWith(".zip")) {
            fail(".love ファイルではありません: " + name);
            return;
        }
        File next = new File(getFilesDir(), "next");
        File part = new File(getFilesDir(), "next.part");
        next.mkdirs();
        File[] old = next.listFiles();
        if (old != null) for (File f : old) f.delete();
        try (InputStream from = getContentResolver().openInputStream(uri); OutputStream to = new FileOutputStream(part)) {
            byte[] buf = new byte[65536];
            for (int n; (n = from.read(buf)) > 0; ) to.write(buf, 0, n);
        } catch (IOException | RuntimeException e) {
            fail("読み込めません: " + e.getMessage());
            return;
        }
        if (!part.renameTo(new File(next, name))) {
            fail("保存できません: " + name);
            return;
        }
        ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
        for (ActivityManager.RunningAppProcessInfo p : am.getRunningAppProcesses())
            if (p.uid == Process.myUid() && p.pid != Process.myPid()) Process.killProcess(p.pid);
        startActivity(new Intent().setClassName(getPackageName(), "android.app.NativeActivity")
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        finish();
    }

    private void fail(String why) {
        Toast.makeText(this, why, Toast.LENGTH_LONG).show();
        finish();
    }
}
