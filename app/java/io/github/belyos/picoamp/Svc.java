package io.github.belyos.picoamp;

import android.app.*;
import android.content.*;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.IBinder;
import android.os.PowerManager;

/** Foreground service: keeps music alive in the background, lock screen and headset controls. */
public final class Svc extends Service {
    private static Svc me; private MediaSession ms; private PowerManager.WakeLock wl;
    private final BroadcastReceiver noisy = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) { P.pause(); } };

    static void start(Context c) { if (me == null) { try { c.startForegroundService(new Intent(c, Svc.class)); } catch (RuntimeException e) { } } else me.show(); }
    static void refresh() { if (me != null) me.show(); }
    static void end() { if (me != null) { me.stopForeground(STOP_FOREGROUND_REMOVE); me.stopSelf(); } }

    @Override public IBinder onBind(Intent i) { return null; }
    @Override public void onCreate() {
        P.init(this); me = this;
        getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel("play", getString(R.string.channel), NotificationManager.IMPORTANCE_LOW));
        ms = new MediaSession(this, "Picoamp");
        ms.setCallback(new MediaSession.Callback() {
            @Override public void onPlay() { P.resume(); }
            @Override public void onPause() { P.pause(); }
            @Override public void onStop() { P.stop(); }
            @Override public void onSkipToNext() { P.step(1); }
            @Override public void onSkipToPrevious() { P.step(-1); }
            @Override public void onSeekTo(long p) { N.seek(p); show(); }
        });
        ms.setActive(true);
        wl = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "picoamp:play"); wl.setReferenceCounted(false);
        registerReceiver(noisy, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY));
        show();
    }
    @Override public int onStartCommand(Intent i, int f, int id) {
        String a = i == null ? null : i.getAction(); show();
        if ("pp".equals(a)) P.playPause(); else if ("next".equals(a)) P.step(1); else if ("prev".equals(a)) P.step(-1);
        if (P.state == 0) end(); return START_NOT_STICKY;
    }
    @Override public void onTaskRemoved(Intent i) { if (P.state != 1) P.stop(); }
    @Override public void onDestroy() { me = null; unregisterReceiver(noisy); ms.release(); if (wl.isHeld()) wl.release(); }
    private Notification.Action act(int ic, String t, String a) { return new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, ic), t, PendingIntent.getService(this, a.hashCode(), new Intent(this, Svc.class).setAction(a), PendingIntent.FLAG_IMMUTABLE)).build(); }
    /** The skin as album cover: Android takes the colours of its media card from it. */
    private android.graphics.Bitmap cover() {
        if (!Main.skinned) return null; android.graphics.Bitmap b = android.graphics.Bitmap.createBitmap(Main.W, 420, android.graphics.Bitmap.Config.ARGB_8888), c = android.graphics.Bitmap.createBitmap(Main.W * 2, 232, android.graphics.Bitmap.Config.ARGB_8888);
        N.draw(b, 420, 0, 2); /* 2: a still picture, so the time does not blink */ android.graphics.Rect r = new android.graphics.Rect(0, 0, Main.W, 116), d = new android.graphics.Rect(0, 0, Main.W * 2, 232); new android.graphics.Canvas(c).drawBitmap(b, r, d, null); return c;
    }
    private void show() {
        P.Item it = P.item(); boolean on = P.state == 1; String t = it == null ? "Picoamp" : it.label(), sub = P.inf == null ? "" : P.inf[1]; int k = t.indexOf(" - "); String ar = k > 0 ? t.substring(0, k) : sub, ti = k > 0 ? t.substring(k + 3) : t;
        ms.setMetadata(new MediaMetadata.Builder().putString(MediaMetadata.METADATA_KEY_TITLE, ti).putString(MediaMetadata.METADATA_KEY_ARTIST, ar).putLong(MediaMetadata.METADATA_KEY_DURATION, it == null ? -1 : it.ms).putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, cover()).build());
        ms.setPlaybackState(new PlaybackState.Builder().setActions(PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP | PlaybackState.ACTION_SKIP_TO_NEXT | PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_SEEK_TO).setState(on ? PlaybackState.STATE_PLAYING : P.state == 2 ? PlaybackState.STATE_PAUSED : PlaybackState.STATE_STOPPED, N.pos(), on ? 1 : 0).build());
        if (on) wl.acquire(12 * 3600_000L); else if (wl.isHeld()) wl.release();
        Notification n = new Notification.Builder(this, "play").setSmallIcon(R.drawable.note).setContentTitle(ti).setContentText(ar).setOngoing(on).setShowWhen(false).setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, Main.class), PendingIntent.FLAG_IMMUTABLE)).setVisibility(Notification.VISIBILITY_PUBLIC)
            .addAction(act(android.R.drawable.ic_media_previous, getString(R.string.prev), "prev")).addAction(act(on ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play, getString(on ? R.string.pause : R.string.play), "pp")).addAction(act(android.R.drawable.ic_media_next, getString(R.string.next), "next"))
            .setStyle(new Notification.MediaStyle().setMediaSession(ms.getSessionToken()).setShowActionsInCompactView(0, 1, 2)).build();
        try { startForeground(1, n); } catch (RuntimeException e) { }
    }
}
