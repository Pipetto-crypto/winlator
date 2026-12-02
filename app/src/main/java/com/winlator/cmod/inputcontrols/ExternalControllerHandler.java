package com.winlator.cmod.inputcontrols;
import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.input.InputManager;
import android.net.LocalServerSocket;
import android.net.LocalSocket;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import androidx.preference.PreferenceManager;
import com.winlator.cmod.XServerDisplayActivity;
import com.winlator.cmod.math.Mathf;
import java.io.IOException;
import java.util.HashMap;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.Executors;

public class ExternalControllerHandler {
    public static final byte FLAG_DINPUT_MAPPER_STANDARD = 0x01;
    public static final byte FLAG_DINPUT_MAPPER_XINPUT = 0x02;
    public static final byte FLAG_INPUT_TYPE_XINPUT = 0x04;
    public static final byte FLAG_INPUT_TYPE_DINPUT = 0x08;
    public static final byte DEFAULT_INPUT_TYPE = FLAG_INPUT_TYPE_XINPUT;
    public static final byte INPUT_TYPE_MIXED = 2;
    private byte inputType = DEFAULT_INPUT_TYPE;
    
    private SharedPreferences preferences;
    private XServerDisplayActivity activity;
    
    private static final int MAX_CONTROLLERS = 4;
    private static final int OSC_DEVICE_ID = -1;
    
    private final Map<Integer, ExternalController> controllers = new HashMap<>();
    private FakeInputWriter[] writers = new FakeInputWriter[MAX_CONTROLLERS];
    private Map<Integer, Integer> deviceToSlot = new ConcurrentHashMap<>();
    private Set<Integer> usedSlots = ConcurrentHashMap.newKeySet();
    private String fakeInputBasePath;
    private LocalServerSocket vibrationServer;
    private volatile boolean vibrationRunning = false;
    private boolean[] vibrationEnabledSlots = new boolean[MAX_CONTROLLERS];

    private boolean xinputDisabled;

    private volatile int fallbackSlot = -1;

    private final InputManager inputManager;
    private final InputManager.InputDeviceListener inputDeviceListener;

    private float gyroX = 0;
    private float gyroY = 0;
    private float gyroSensitivityX = 0.35f;
    private float gyroSensitivityY = 0.25f;
    private float smoothingFactor = 0.45f;
    private boolean invertGyroX = true;
    private boolean invertGyroY = false;
    private float gyroDeadzone = 0.01f;

    private float smoothGyroX = 0;
    private float smoothGyroY = 0;

    private float gyroOffsetX = 0f;
    private float gyroOffsetY = 0f;

    private int gyroTriggerButton;
    private boolean isGyroActive = false;
    private boolean isToggleMode;

    private final GamepadState gyroScratchState = new GamepadState();
    private boolean gyroTriggerHeld = false;

    private static final String TAG = "WinHandler";
    private long lastGyroLogMs = 0;
    private int lastOscDecision = Integer.MIN_VALUE; // -1 no profile, 0 profile without virtual pad, 1 virtual pad active
    
    public ExternalControllerHandler(XServerDisplayActivity activity) {
        this.activity = activity;
        this.inputManager = (InputManager) activity.getSystemService(Context.INPUT_SERVICE);
        this.inputDeviceListener = new InputManager.InputDeviceListener() {
            @Override
            public void onInputDeviceAdded(int deviceId) {
            }

            @Override
            public void onInputDeviceRemoved(int deviceId) {
                releaseSlot(deviceId);
            }

            @Override
            public void onInputDeviceChanged(int deviceId) {
            }
        };
        
        preferences = PreferenceManager.getDefaultSharedPreferences(activity.getBaseContext());
        xinputDisabled = preferences.getBoolean("xinput_toggle", false);
        
        inputManager.registerInputDeviceListener(inputDeviceListener, null);
        loadGyroSettings();

        for (int i = 0; i < MAX_CONTROLLERS; i++) {
            vibrationEnabledSlots[i] = preferences.getBoolean("vibration_slot_" + i, true);
        }
    }

    public void setGyroSensitivityX(float sensitivity) {
        this.gyroSensitivityX = sensitivity;
    }

    public void setGyroSensitivityY(float sensitivity) {
        this.gyroSensitivityY = sensitivity;
    }

    public void setSmoothingFactor(float factor) {
        this.smoothingFactor = factor;
    }

    public void setInvertGyroX(boolean invert) {
        this.invertGyroX = invert;
    }

    public void setInvertGyroY(boolean invert) {
        this.invertGyroY = invert;
    }

    public void setGyroDeadzone(float deadzone) {
        this.gyroDeadzone = deadzone;
    }


    public void updateGyroData(float rawGyroX, float rawGyroY) {
        if (!isGyroActive) return;
        final float inX = rawGyroX, inY = rawGyroY;

        // Apply deadzone
        if (Math.abs(rawGyroX) < gyroDeadzone) rawGyroX = 0;
        if (Math.abs(rawGyroY) < gyroDeadzone) rawGyroY = 0;

        // Apply inversion
        if (invertGyroX) rawGyroX = -rawGyroX;
        if (invertGyroY) rawGyroY = -rawGyroY;

        // Further reduce sensitivity by lowering the multiplier
        float sensitivityMultiplier = 0.25f; // Reduce the sensitivity even more
        rawGyroX *= gyroSensitivityX * sensitivityMultiplier;
        rawGyroY *= gyroSensitivityY * sensitivityMultiplier;

        // Apply smoothing
        smoothGyroX = smoothGyroX * smoothingFactor + rawGyroX * (1 - smoothingFactor);
        smoothGyroY = smoothGyroY * smoothingFactor + rawGyroY * (1 - smoothingFactor);

        // Clamp the result to reduce the overall range of movement
        smoothGyroX = Mathf.clamp(smoothGyroX, -0.25f, 0.25f); // Reduce clamping range for less movement
        smoothGyroY = Mathf.clamp(smoothGyroY, -0.25f, 0.25f);

        gyroX = smoothGyroX;
        gyroY = smoothGyroY;

        gyroOffsetX = Mathf.clamp(gyroOffsetX + gyroX, -1.0f, 1.0f);
        gyroOffsetY = Mathf.clamp(gyroOffsetY + gyroY, -1.0f, 1.0f);

        if (InputDebug.VERBOSE) {
            long now = SystemClock.uptimeMillis();
            if (now - lastGyroLogMs >= 1000) { // The sensor runs at about 50 Hz
                lastGyroLogMs = now;
                Log.d("Gyro", "in=" + inX + "," + inY + " out=" + gyroX + "," + gyroY
                        + " off=" + gyroOffsetX + "," + gyroOffsetY + " slot=" + getGyroSlot());
            }
        }

        resendGyroTarget();
    }

    private void loadGyroSettings() {
        gyroTriggerButton = preferences.getInt("gyro_trigger_button", KeyEvent.KEYCODE_BUTTON_L1);
        isToggleMode = preferences.getInt("gyro_mode", 0) == 1; // 1 = toggle, 0 = hold
        setGyroSensitivityX(preferences.getFloat("gyro_x_sensitivity", 1.0f));
        setGyroSensitivityY(preferences.getFloat("gyro_y_sensitivity", 1.0f));
        setSmoothingFactor(preferences.getFloat("gyro_smoothing", 0.9f));
        setInvertGyroX(preferences.getBoolean("invert_gyro_x", false));
        setInvertGyroY(preferences.getBoolean("invert_gyro_y", false));
        setGyroDeadzone(preferences.getFloat("gyro_deadzone", 0.05f));

        Log.d("Gyro", "settings: trigger=" + gyroTriggerButton + " toggle=" + isToggleMode
                + " sens=" + gyroSensitivityX + "," + gyroSensitivityY + " smooth=" + smoothingFactor
                + " deadzone=" + gyroDeadzone + " invert=" + invertGyroX + "," + invertGyroY);
    }

    private void onGyroTriggerChanged(boolean pressed) {
        if (pressed == gyroTriggerHeld) return; // Only react to edges (needed for toggle mode)
        gyroTriggerHeld = pressed;

        if (isToggleMode) {
            if (pressed) setGyroActive(!isGyroActive);
        } else {
            setGyroActive(pressed);
        }
    }

    private void setGyroActive(boolean active) {
        if (isGyroActive == active) return;
        isGyroActive = active;

        if (!active) {
            smoothGyroX = smoothGyroY = 0f;
            gyroX = gyroY = 0f;
            gyroOffsetX = gyroOffsetY = 0f; // The old code recentered the stick on release
            resendGyroTarget(); // Recenter the right stick
        }
    }

    private void updateGyroTriggerFromAxes(MotionEvent event) {
        float value;
        if (gyroTriggerButton == KeyEvent.KEYCODE_BUTTON_L2) {
            value = Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER), event.getAxisValue(MotionEvent.AXIS_BRAKE));
        } else if (gyroTriggerButton == KeyEvent.KEYCODE_BUTTON_R2) {
            value = Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER), event.getAxisValue(MotionEvent.AXIS_GAS));
        } else {
            return; // Other buttons arrive as key events
        }
        onGyroTriggerChanged(value > 0.5f);
    }

    // Gyro drives the pad in the lowest used slot (player 1)
    private int getGyroSlot() {
        int result = -1;
        for (int slot : usedSlots) {
            if (result == -1 || slot < result) result = slot;
        }
        return result;
    }

    private void writeState(int slot, GamepadState state) {
        FakeInputWriter writer = writers[slot];
        if (writer == null) return;

        if ((gyroOffsetX != 0f || gyroOffsetY != 0f) && slot == getGyroSlot()) {
            gyroScratchState.copy(state);
            gyroScratchState.thumbRX = Mathf.clamp(state.thumbRX + gyroOffsetX, -1.0f, 1.0f);
            gyroScratchState.thumbRY = Mathf.clamp(state.thumbRY + gyroOffsetY, -1.0f, 1.0f);
            writer.writeGamepadState(gyroScratchState);
        } else {
            writer.writeGamepadState(state);
        }
    }

    // Re-writes the current state of the gyro target so the new offset is applied
    private void resendGyroTarget() {
        int slot = getGyroSlot();
        if (slot < 0) return;

        for (Map.Entry<Integer, Integer> entry : deviceToSlot.entrySet()) {
            if (entry.getValue() != slot) continue;

            int deviceId = entry.getKey();
            if (deviceId == OSC_DEVICE_ID) sendGamepadState();
            else sendGamepadState(controllers.get(deviceId));
            return; // Stop right away: sendGamepadState() may modify deviceToSlot
        }
    }

    public void startVibrationListener() {
        if (vibrationRunning)
            return;
        vibrationRunning = true;

        Executors.newSingleThreadExecutor().execute(() -> {
            try {
                vibrationServer = new LocalServerSocket("winlator_vibration");
                Log.d(TAG, "Vibration listener started on abstract socket: winlator_vibration");

                while (vibrationRunning) {
                    LocalSocket client = vibrationServer.accept();
                    try {
                        java.io.InputStream is = client.getInputStream();
                        byte[] buf = new byte[8];
                        int read = is.read(buf);
                        if (read == 8) {
                            int strong = (buf[0] & 0xFF) | ((buf[1] & 0xFF) << 8);
                            int weak = (buf[2] & 0xFF) | ((buf[3] & 0xFF) << 8);
                            int durationMs = (buf[4] & 0xFF) | ((buf[5] & 0xFF) << 8);
                            int slot = (buf[6] & 0xFF) | ((buf[7] & 0xFF) << 8);
                            triggerVibration(strong, weak, durationMs, slot);
                        }
                        client.close();
                    } catch (IOException e) {
                        Log.e(TAG, "Vibration client error: " + e.getMessage());
                    }
                }
            } catch (IOException e) {
                if (vibrationRunning) {
                    Log.e(TAG, "Vibration listener error: " + e.getMessage());
                }
            }
        });
    }

    private void triggerVibration(int strong, int weak, int durationMs, int slot) {
        if (!isValidSlot(slot) || !vibrationEnabledSlots[slot])
            return;

        boolean shouldCancel = (durationMs == 0 && strong == 0 && weak == 0);

        Vibrator vibrator = null;
        android.os.VibratorManager vibratorManager = null;
        boolean hasMultiMotor = false;

        Integer deviceId = null;
        for (Map.Entry<Integer, Integer> entry : deviceToSlot.entrySet()) {
            if (entry.getValue() == slot) {
                deviceId = entry.getKey();
                break;
            }
        }

        if (deviceId != null && deviceId.equals(OSC_DEVICE_ID)) {
            vibrator = (Vibrator) activity.getSystemService(Context.VIBRATOR_SERVICE);
        } else if (deviceId != null) {
            android.view.InputDevice device = android.view.InputDevice.getDevice(deviceId);
            if (device != null) {
                if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.S) {
                    vibratorManager = device.getVibratorManager();
                    if (vibratorManager != null && vibratorManager.getVibratorIds().length > 1) {
                        hasMultiMotor = true;
                    }
                }

                if (!hasMultiMotor) {
                    if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.S
                            && vibratorManager != null) {
                        int[] ids = vibratorManager.getVibratorIds();
                        if (ids.length > 0) {
                            vibrator = vibratorManager.getVibrator(ids[0]);
                        }
                    } else {
                        vibrator = device.getVibrator();
                    }

                    if (vibrator == null || !vibrator.hasVibrator()) {
                        if (!deviceToSlot.containsKey(OSC_DEVICE_ID)
                                && (fallbackSlot == -1 || fallbackSlot == slot)) {
                            vibrator = (Vibrator) activity.getSystemService(Context.VIBRATOR_SERVICE);
                            fallbackSlot = slot;
                        } else {
                            vibrator = null;
                        }
                    }
                }
            }
        }

        if (hasMultiMotor && vibratorManager != null
                && android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.S) {
            int[] vibratorIds = vibratorManager.getVibratorIds();

            if (vibratorIds.length >= 1) {
                Vibrator vStrong = vibratorManager.getVibrator(vibratorIds[0]);
                if (!shouldCancel && strong > 0) {
                    int amplitude = clampAmplitude(strong);
                    int duration = Math.max(1, durationMs);
                    vStrong.vibrate(VibrationEffect.createOneShot(duration, amplitude));
                } else {
                    vStrong.cancel();
                }
            }

            if (vibratorIds.length >= 2) {
                Vibrator vWeak = vibratorManager.getVibrator(vibratorIds[1]);
                if (!shouldCancel && weak > 0) {
                    int amplitude = clampAmplitude(weak);
                    int duration = Math.max(1, durationMs);
                    vWeak.vibrate(VibrationEffect.createOneShot(duration, amplitude));
                } else {
                    vWeak.cancel();
                }
            }
            return;
        }

        if (vibrator == null || !vibrator.hasVibrator())
            return;

        if (!shouldCancel && (strong > 0 || weak > 0)) {
            int intensity = Math.max(strong, weak);
            int amplitude = clampAmplitude(intensity);
            int duration = Math.max(1, durationMs);

            if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
                vibrator.vibrate(VibrationEffect.createOneShot(duration, amplitude));
            } else {
                vibrator.vibrate(duration);
            }
        } else {
            vibrator.cancel();
        }
    }

    private int clampAmplitude(int value) {
        return Math.min(255, Math.max(1, (int) ((value / 65535.0f) * 255)));
    }

    private boolean isValidSlot(int slot) {
        return slot >= 0 && slot < MAX_CONTROLLERS;
    }

    public boolean isVibrationEnabledForSlot(int slot) {
        return isValidSlot(slot) && vibrationEnabledSlots[slot];
    }

    public void setVibrationEnabledForSlot(int slot, boolean enabled) {
        if (isValidSlot(slot)) {
            vibrationEnabledSlots[slot] = enabled;
            preferences.edit().putBoolean("vibration_slot_" + slot, enabled).apply();
        }
    }

    public int getMaxControllers() {
        return MAX_CONTROLLERS;
    }
    
    public void sendGamepadState() {
        if (xinputDisabled) return;

        final ControlsProfile profile = activity.getInputControlsView().getProfile();

        if (profile == null) {
            logOscDecision(-1, null, false);
            releaseSlot(OSC_DEVICE_ID);
            return;
        }

        final boolean showOsc = activity.getInputControlsView().isShowTouchscreenControls();
        final boolean useVirtualGamepad = profile.isVirtualGamepad() && showOsc;
        logOscDecision(useVirtualGamepad ? 1 : 0, profile, showOsc);

        if (useVirtualGamepad) {
            int slot = assignSlot(OSC_DEVICE_ID);
            if (slot >= 0) writeState(slot, profile.getGamepadState());
        } else {
            releaseSlot(OSC_DEVICE_ID);
        }
    }

    public void sendGamepadState(ExternalController controller) {
        if (xinputDisabled || controller == null) return;

        ControlsProfile profile = activity.getInputControlsView().getProfile();
        if (profile != null) {
            ExternalController profileController = profile.getController(controller.getDeviceId());
            if (profileController != null && profileController.getControllerBindingCount() > 0) {
                int slot = assignSlot(controller.getDeviceId());
                if (slot >= 0) writeState(slot, profileController.remappedState);
                return;
            }
        }

        int slot = assignSlot(controller.getDeviceId());
        if (slot >= 0) writeState(slot, controller.state);
    }

    private int assignSlot(int deviceId) {
        Integer existing = deviceToSlot.get(deviceId);
        if (existing != null)
            return existing;

        for (int slot = 0; slot < MAX_CONTROLLERS; slot++) {
            if (!usedSlots.contains(slot)) {
                usedSlots.add(slot);
                deviceToSlot.put(deviceId, slot);
                if (fakeInputBasePath != null && writers[slot] == null) {
                    writers[slot] = new FakeInputWriter(fakeInputBasePath, slot);
                    writers[slot].open();
                } else if (fakeInputBasePath == null) {
                    Log.w(TAG, "FakeInput base path not set: input for device " + deviceId + " will be dropped");
                }
                Log.d(TAG, "Assigned device " + deviceId + " to slot " + slot);
                return slot;
            }
        }
        Log.w(TAG, "No slots available for device " + deviceId);
        return -1;
    }

    private void releaseSlot(int deviceId) {
        Integer slot = deviceToSlot.remove(deviceId);
        if (slot != null) {
            if (fallbackSlot == slot) fallbackSlot = -1;
            if (writers[slot] != null) {
                writers[slot].destroy();
                writers[slot] = null;
            }
            usedSlots.remove(slot);
            ExternalController removed = controllers.remove(deviceId);
            if (removed != null) removed.unregisterListener();
            Log.d(TAG, "Device " + deviceId + " disconnected (or OSC disabled). Slot released: " + slot);
        }
    }

    public void setXInputDisabled(boolean disabled) {
        if (xinputDisabled)
            return;
            
        this.xinputDisabled = disabled;
        Log.d(TAG, "XInput Disabled set to: " + xinputDisabled);
    }

    public void setFakeInputPath(String fakeInputPath) {
        if (fakeInputPath != null && !fakeInputPath.isEmpty()) {
            this.fakeInputBasePath = fakeInputPath;
            Log.d(TAG, "FakeInputWriter base path set: " + fakeInputPath);
            startVibrationListener();
        }
    }

    public void closeFakeInputWriter() {
        if (inputManager != null && inputDeviceListener != null) {
            inputManager.unregisterInputDeviceListener(inputDeviceListener);
        }
        for (int i = 0; i < MAX_CONTROLLERS; i++) {
            if (writers[i] != null) {
                writers[i].destroy();
                writers[i] = null;
            }
        }
        deviceToSlot.clear();
        usedSlots.clear();
        for (ExternalController c : controllers.values()) {
            if (c != null) c.unregisterListener();
        }
        controllers.clear();
        fallbackSlot = -1;

        vibrationRunning = false;
        if (vibrationServer != null) {
            try {
                vibrationServer.close();
            } catch (IOException e) {
            }
            vibrationServer = null;
        }
    }
    
    public void handleInputEvent(ExternalController controller, Binding binding, boolean isActionDown, float offset, boolean sendUpdate) {
        ControlsProfile profile = activity.getInputControlsView().getProfile();
        
        if (profile == null && controller == null) return;

        GamepadState state = (controller != null) ? controller.remappedState : profile.getGamepadState();
        boolean stateChanged = false;

        int buttonIdx = binding.ordinal() - Binding.GAMEPAD_BUTTON_A.ordinal();
        if (buttonIdx <= ExternalController.IDX_BUTTON_R2) {
            if (buttonIdx == ExternalController.IDX_BUTTON_L2) {
                float value = isActionDown ? (offset != 0 ? offset : 1.0f) : 0f;
                stateChanged = Float.compare(state.triggerL, value) != 0;
                state.triggerL = value;
            }
            else if (buttonIdx == ExternalController.IDX_BUTTON_R2) {
                float value = isActionDown ? (offset != 0 ? offset : 1.0f) : 0f;
                stateChanged = Float.compare(state.triggerR, value) != 0;
                state.triggerR = value;
            }
            else {
                stateChanged = state.isPressed(buttonIdx) != isActionDown;
                if (stateChanged) state.setPressed(buttonIdx, isActionDown);
            }
        }
        else if (binding == Binding.GAMEPAD_LEFT_THUMB_UP || binding == Binding.GAMEPAD_LEFT_THUMB_DOWN) {
            float val = (isActionDown && offset == 0) ? 1.0f : Math.abs(offset);
            float value = isActionDown ? (binding == Binding.GAMEPAD_LEFT_THUMB_UP ? -val : val) : 0;
            stateChanged = Float.compare(state.thumbLY, value) != 0;
            state.thumbLY = value;
        }
        else if (binding == Binding.GAMEPAD_LEFT_THUMB_LEFT || binding == Binding.GAMEPAD_LEFT_THUMB_RIGHT) {
            float val = (isActionDown && offset == 0) ? 1.0f : Math.abs(offset);
            float value = isActionDown ? (binding == Binding.GAMEPAD_LEFT_THUMB_LEFT ? -val : val) : 0;
            stateChanged = Float.compare(state.thumbLX, value) != 0;
            state.thumbLX = value;
        }
        else if (binding == Binding.GAMEPAD_RIGHT_THUMB_UP || binding == Binding.GAMEPAD_RIGHT_THUMB_DOWN) {
            float val = (isActionDown && offset == 0) ? 1.0f : Math.abs(offset);
            float value = isActionDown ? (binding == Binding.GAMEPAD_RIGHT_THUMB_UP ? -val : val) : 0;
            stateChanged = Float.compare(state.thumbRY, value) != 0;
            state.thumbRY = value;
        }
        else if (binding == Binding.GAMEPAD_RIGHT_THUMB_LEFT || binding == Binding.GAMEPAD_RIGHT_THUMB_RIGHT) {
            float val = (isActionDown && offset == 0) ? 1.0f : Math.abs(offset);
            float value = isActionDown ? (binding == Binding.GAMEPAD_RIGHT_THUMB_LEFT ? -val : val) : 0;
            stateChanged = Float.compare(state.thumbRX, value) != 0;
            state.thumbRX = value;
        }
        else if (binding == Binding.GAMEPAD_DPAD_UP || binding == Binding.GAMEPAD_DPAD_RIGHT ||
            binding == Binding.GAMEPAD_DPAD_DOWN || binding == Binding.GAMEPAD_DPAD_LEFT) {
            int dpadIndex = binding.ordinal() - Binding.GAMEPAD_DPAD_UP.ordinal();
            stateChanged = state.dpad[dpadIndex] != isActionDown;
            state.dpad[dpadIndex] = isActionDown;
        }

        if (sendUpdate && stateChanged) {
            if (controller != null)
                sendGamepadState(controller);
            else
                sendGamepadState();          
        }   
    }

    private ExternalController getController(int deviceId) {
        if (controllers.containsKey(deviceId)) {
            return controllers.get(deviceId);
        }
        ExternalController controller = ExternalController.getController(deviceId);
        if (controller != null) {
            controller.setTriggerType((byte) preferences.getInt("trigger_type", ExternalController.TRIGGER_IS_AXIS));
            controller.setContext(activity); // Loads deadzone, sensitivity and invert prefs
            Log.i(TAG, "Controller registered: deviceId=" + deviceId
                    + " name=" + controller.getName() + " triggerType=" + controller.getTriggerType());
        } else
            Log.d(TAG, "Device " + deviceId + " is not a game controller (cached)");
        controllers.put(deviceId, controller);
        return controller;
    }
    
    private void processJoystickInput(ExternalController controller) {
        final int[] axes = {
                MotionEvent.AXIS_X, MotionEvent.AXIS_Y,
                MotionEvent.AXIS_Z, MotionEvent.AXIS_RZ,
                MotionEvent.AXIS_HAT_X, MotionEvent.AXIS_HAT_Y
        };
        final float[] values = {
                controller.state.thumbLX, controller.state.thumbLY,
                controller.state.thumbRX, controller.state.thumbRY,
                controller.state.getDPadX(), controller.state.getDPadY()
        };

        for (int i = 0; i < axes.length; i++) {
            float value = values[i];
            if (Math.abs(value) > ControlElement.STICK_DEAD_ZONE) {
                byte sign = Mathf.sign(value);
                int keyCode = ExternalControllerBinding.getKeyCodeForAxis(axes[i], sign);
                ExternalControllerBinding controllerBinding = controller.getControllerBinding(keyCode);
                if (controllerBinding != null) {
                    handleInputEvent(controller, controllerBinding.getBinding(), true, value, false);
                }
            } else {
                // Handle releasing the bindings when the axis returns to deadzone
                for (byte sign = -1; sign <= 1; sign += 2) {
                    int keyCode = ExternalControllerBinding.getKeyCodeForAxis(axes[i], sign);
                    ExternalControllerBinding controllerBinding = controller.getControllerBinding(keyCode);
                    if (controllerBinding != null) {
                        handleInputEvent(controller, controllerBinding.getBinding(), false, value, false);
                    }
                }
            }
        }

        processTriggerInput(controller, controller.state.triggerL, KeyEvent.KEYCODE_BUTTON_L2, false);
        processTriggerInput(controller, controller.state.triggerR, KeyEvent.KEYCODE_BUTTON_R2, false);

        sendGamepadState(controller);
    }

    private void processTriggerInput(ExternalController controller, float value, int keyCode, boolean sendUpdate) {
        ExternalControllerBinding binding = controller.getControllerBinding(keyCode);
        if (binding != null) {
            boolean isPressed = value > ControlElement.STICK_DEAD_ZONE; // Use deadzone or simple > 0
            if (isPressed) {
                handleInputEvent(controller, binding.getBinding(), true, value, sendUpdate);
            } else {
                handleInputEvent(controller, binding.getBinding(), false, 0, sendUpdate);
            }
        }
    }
    
    public boolean onGenericMotionEvent(MotionEvent event) {
        boolean editMode = activity.getInputControlsView().isEditMode();
        ControlsProfile profile = activity.getInputControlsView().getProfile();
        boolean handled = false;
        
        if (!editMode && profile != null) {
            ExternalController controller = profile.getController(event.getDeviceId());

            if (controller != null) {
                updateGyroTriggerFromAxes(event);
                processJoystickInput(controller);
                handled = true;
            }
        } 
        
        if (!handled) {
            ExternalController controller = getController(event.getDeviceId());

            if (controller != null) {
                handled = controller.updateStateFromMotionEvent(event);
                if (handled) {
                    updateGyroTriggerFromAxes(event);
                    sendGamepadState(controller);
                }
            }
        }
        
        return handled;
    }
    
    public boolean onKeyEvent(KeyEvent event) {
        boolean handled = false;
        ControlsProfile profile = activity.getInputControlsView().getProfile();
        
        if (event.getKeyCode() == gyroTriggerButton) {
            onGyroTriggerChanged(event.getAction() == KeyEvent.ACTION_DOWN);
        }
        
        if (profile != null && event.getRepeatCount() == 0) {
            ExternalController controller = profile.getController(event.getDeviceId());
            if (controller != null) {
                ExternalControllerBinding controllerBinding = controller.getControllerBinding(event.getKeyCode());
                if (controllerBinding != null) {
                    int action = event.getAction();

                    if (action == KeyEvent.ACTION_DOWN) {
                        handleInputEvent(controller, controllerBinding.getBinding(), true, 0, true);
                    }
                    else if (action == KeyEvent.ACTION_UP) {
                        handleInputEvent(controller, controllerBinding.getBinding(), false, 0, true);
                    }
                    handled = true;
                }
            }
        }
        
        if (!handled) {
            ExternalController controller = getController(event.getDeviceId());

            if (controller != null && event.getRepeatCount() == 0) {
                int action = event.getAction();

                if (action == KeyEvent.ACTION_DOWN) {
                    handled = controller.updateStateFromKeyEvent(event);
                } else if (action == KeyEvent.ACTION_UP) {
                    handled = controller.updateStateFromKeyEvent(event);
                }

            if (handled)
                sendGamepadState(controller);
            }
        }
        
        return handled;
    }

    public byte getInputType() {
        return inputType;
    }

    public void setInputType(byte inputType) {
        this.inputType = inputType;
    }

    // Re-applies controller preferences after the gamepad configurator dialog saves them
    public void refreshControllerMappings() {
        byte trigger = (byte) preferences.getInt("trigger_type", ExternalController.TRIGGER_IS_AXIS);
        for (ExternalController controller : controllers.values()) {
            if (controller == null) continue; // Cached "not a controller" entries
            controller.setTriggerType(trigger);
            controller.setContext(activity); // Reloads deadzone, sensitivity and inversion prefs
        }
        loadGyroSettings();
    }

    private void logOscDecision(int decision, ControlsProfile profile, boolean showOsc) {
        if (decision == lastOscDecision) return;
        lastOscDecision = decision;
        Log.i(TAG, "On-screen gamepad " + (decision == 1 ? "enabled" : "disabled")
                + ": profile=" + (profile != null ? profile.getName() : "none")
                + " virtual=" + (profile != null && profile.isVirtualGamepad()) + " showOsc=" + showOsc);
    }



}
