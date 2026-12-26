package com.winlator.cmod.services;

import android.app.Notification;
import android.app.PendingIntent;
import android.app.KeyguardManager;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;

import android.os.PowerManager;

import androidx.annotation.Nullable;
import androidx.core.app.NotificationCompat;

import androidx.preference.PreferenceManager;

import com.winlator.cmod.R;
import com.winlator.cmod.MainActivity;
import com.winlator.cmod.core.ProcessHelper;

public class NotificationService extends Service {
    private static boolean isRunning = false;
	private static boolean isContainerActive = false;
	private static boolean isInBackground;
	private static boolean isScreenLocked;
	private BroadcastReceiver screenStateReceiver;
    private static PowerManager.WakeLock wakeLock = null;
	private static SharedPreferences prefs;
	private static final String PREF_USE_WAKELOCK = "enable_background_wakelock";
	private static final String PREF_WAKELOCK_SCREEN_OFF_ONLY = "enable_wakelock_screen_off_only";

	private static synchronized void updateWakeLock() {
		if (wakeLock == null) return;

		boolean needsProtection = isScreenLocked
				|| (isInBackground && !prefs.getBoolean(PREF_WAKELOCK_SCREEN_OFF_ONLY, false));
		boolean shouldHold = isContainerActive
				&& prefs.getBoolean(PREF_USE_WAKELOCK, false)
				&& needsProtection;

		if (shouldHold && !wakeLock.isHeld()) wakeLock.acquire();
		else if (!shouldHold && wakeLock.isHeld()) wakeLock.release();
	}

    public static boolean isRunning() {
        return isRunning;
    }
	public static synchronized void setContainerActive(boolean isActive) {
		isContainerActive = isActive;
		updateWakeLock();
	}

	public static synchronized void setInBackground(boolean inBackground) {
		isInBackground = inBackground;
		updateWakeLock();
	}

	private static synchronized void setScreenLocked(boolean isLocked) {
		isScreenLocked = isLocked;
		updateWakeLock();
	}

	private HandlerThread screenReceiverThread;

	@Override
	public void onCreate() {
		super.onCreate();

		PowerManager powerManager = (PowerManager) getSystemService(POWER_SERVICE);
		KeyguardManager keyguardManager = (KeyguardManager) getSystemService(KEYGUARD_SERVICE);

		synchronized (NotificationService.class) {
			prefs = PreferenceManager.getDefaultSharedPreferences(getApplicationContext());
			wakeLock = powerManager.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "NotificationService::KeepAlive");
			wakeLock.setReferenceCounted(false);
		}

		// Also applies any state reported before the service was created
		setScreenLocked(!powerManager.isInteractive() || keyguardManager.isKeyguardLocked());

		// Keep onReceive() off the main thread to avoid ANRs on slow WakeLock Binder calls
		// Also serializes SCREEN_OFF / USER_PRESENT handling in arrival order.
		screenReceiverThread = new HandlerThread("NotificationService-ScreenReceiver");
		screenReceiverThread.start();

		// Screen-lock detection.
		screenStateReceiver = new BroadcastReceiver() {
			@Override
			public void onReceive(Context context, Intent intent) {
				switch (intent.getAction()) {
					case Intent.ACTION_SCREEN_OFF -> setScreenLocked(true);
					// USER_PRESENT is not sent if the keyguard never engaged
					case Intent.ACTION_SCREEN_ON -> setScreenLocked(keyguardManager.isKeyguardLocked());
					case Intent.ACTION_USER_PRESENT -> setScreenLocked(false);
				}
			}
		};

		IntentFilter screenFilter = new IntentFilter();
		screenFilter.addAction(Intent.ACTION_SCREEN_OFF);
		screenFilter.addAction(Intent.ACTION_SCREEN_ON);
		screenFilter.addAction(Intent.ACTION_USER_PRESENT);
		registerReceiver(screenStateReceiver, screenFilter, null,
				new Handler(screenReceiverThread.getLooper()));
	}

	@Override
	public int onStartCommand(Intent intent, int flags, int startId) {
		PendingIntent pendingIntent = PendingIntent.getActivity(this, 0, intent, PendingIntent.FLAG_IMMUTABLE);
		NotificationCompat.Builder builder = new NotificationCompat.Builder(this, MainActivity.NOTIFICATION_CHANNEL_ID)
			.setSmallIcon(R.drawable.ic_stat_ab_gear_0011)
			.setContentTitle("Winlator")
			.setContentText("Winlator is running, do not kill or swipe this notification")
			.setPriority(NotificationCompat.PRIORITY_LOW)
        	.setContentIntent(pendingIntent)
		    .setForegroundServiceBehavior(NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE)
		    .setOngoing(true);

		Notification notification = builder.build();
		startForeground(MainActivity.NOTIFICATION_ID, notification);
        
        isRunning = true;

		return START_NOT_STICKY;
	}

	@Override
	public void onTaskRemoved(Intent rootIntent) {
		setContainerActive(false);
		stopForeground(STOP_FOREGROUND_REMOVE);
		stopSelf();
		ProcessHelper.killAllWineProcesses();
		isRunning = false;
	}
    
    @Override
    public void onDestroy() {
		if (screenStateReceiver != null) {
			unregisterReceiver(screenStateReceiver);
			screenStateReceiver = null;
		}
		if (screenReceiverThread != null) screenReceiverThread.quitSafely();
		synchronized (NotificationService.class) {
			if (wakeLock != null && wakeLock.isHeld()) wakeLock.release();
			wakeLock = null;
		}
		isRunning = false;
		super.onDestroy();
    }

	@Nullable
	@Override
	public IBinder onBind(Intent intent) {
		return null;
	}
}
