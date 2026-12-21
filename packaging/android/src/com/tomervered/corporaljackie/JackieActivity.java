// Corporal Jackie's activity: Qt's own, plus gamepads (docs/CONTROLLERS.md).
//
// Qt turns a TV remote's D-pad and OK button into arrow and Enter keys,
// which the pages already follow. It does nothing useful with a gamepad:
// A, B, X, Y, the shoulders and Start come in as unknown keys, and the
// sticks, triggers and many D-pads come in as motion events Qt drops. So
// events from a gamepad (or joystick) go to InputRouter (src/app) instead,
// as buttons and axes; everything else goes to Qt as before.
package com.tomervered.corporaljackie;

import android.content.Context;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.qtproject.qt.android.bindings.QtActivity;

public class JackieActivity extends QtActivity implements InputManager.InputDeviceListener
{
    // InputRouter::Button and InputRouter::Axis, in the same order.
    private static final int A = 0, B = 1, X = 2, Y = 3, LB = 4, RB = 5, LT = 6, RT = 7,
        UP = 8, DOWN = 9, LEFT = 10, RIGHT = 11, VIEW = 12, MENU = 13, L3 = 14, R3 = 15;
    private static final int LEFT_X = 0, LEFT_Y = 1, RIGHT_X = 2, RIGHT_Y = 3, TRIGGER_L = 4, TRIGGER_R = 5;

    private static native void nativeButton(int button, boolean down);
    private static native void nativeAxis(int axis, float value);
    private static native void nativeGamepads(int count, String name);

    private static JackieActivity s_activity;
    private static volatile boolean s_ready;
    private InputManager m_inputManager;
    // The hat (D-pad as an axis) last seen, so a release is sent once.
    private float m_hatX, m_hatY;

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);
        s_activity = this;
        m_inputManager = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (m_inputManager != null)
            m_inputManager.registerInputDeviceListener(this, new Handler(Looper.getMainLooper()));
    }

    @Override
    public void onDestroy()
    {
        if (m_inputManager != null)
            m_inputManager.unregisterInputDeviceListener(this);
        if (s_activity == this)
            s_activity = null;
        super.onDestroy();
    }

    // Called from C++ once the native methods are in place.
    public static void nativesReady()
    {
        s_ready = true;
        final JackieActivity activity = s_activity;
        if (activity != null)
            activity.runOnUiThread(activity::countGamepads);
    }

    private static boolean isGamepad(InputDevice device)
    {
        if (device == null || device.isVirtual())
            return false;
        final int sources = device.getSources();
        return (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    // A key from a gamepad: its device is one, or the event says it came
    // from one, or it is a gamepad-only button (A, B, X, Y, the shoulders...).
    // The last two also catch a virtual pad (adb's "input gamepad").
    private static boolean fromGamepad(KeyEvent event)
    {
        if (isGamepad(event.getDevice()))
            return true;
        if ((event.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD)
            return true;
        return KeyEvent.isGamepadButton(event.getKeyCode());
    }

    private void countGamepads()
    {
        if (!s_ready)
            return;
        int count = 0;
        String name = "";
        for (int id : InputDevice.getDeviceIds()) {
            final InputDevice device = InputDevice.getDevice(id);
            if (isGamepad(device)) {
                if (count == 0)
                    name = device.getName();
                ++count;
            }
        }
        nativeGamepads(count, name);
    }

    @Override public void onInputDeviceAdded(int deviceId) { countGamepads(); }
    @Override public void onInputDeviceRemoved(int deviceId) { countGamepads(); }
    @Override public void onInputDeviceChanged(int deviceId) { countGamepads(); }

    private static int buttonOf(int keyCode)
    {
        switch (keyCode) {
        case KeyEvent.KEYCODE_BUTTON_A: return A;
        case KeyEvent.KEYCODE_BUTTON_B: return B;
        case KeyEvent.KEYCODE_BUTTON_X: return X;
        case KeyEvent.KEYCODE_BUTTON_Y: return Y;
        case KeyEvent.KEYCODE_BUTTON_L1: return LB;
        case KeyEvent.KEYCODE_BUTTON_R1: return RB;
        case KeyEvent.KEYCODE_BUTTON_L2: return LT;
        case KeyEvent.KEYCODE_BUTTON_R2: return RT;
        case KeyEvent.KEYCODE_DPAD_UP: return UP;
        case KeyEvent.KEYCODE_DPAD_DOWN: return DOWN;
        case KeyEvent.KEYCODE_DPAD_LEFT: return LEFT;
        case KeyEvent.KEYCODE_DPAD_RIGHT: return RIGHT;
        case KeyEvent.KEYCODE_BUTTON_SELECT: return VIEW;
        case KeyEvent.KEYCODE_BUTTON_START: return MENU;
        case KeyEvent.KEYCODE_BUTTON_THUMBL: return L3;
        case KeyEvent.KEYCODE_BUTTON_THUMBR: return R3;
        default: return -1;
        }
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event)
    {
        if (s_ready && fromGamepad(event)) {
            final int button = buttonOf(event.getKeyCode());
            if (button >= 0) {
                final int action = event.getAction();
                if (action == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0)
                    nativeButton(button, true);
                else if (action == KeyEvent.ACTION_UP)
                    nativeButton(button, false);
                return true;   // InputRouter repeats held buttons itself
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event)
    {
        if (s_ready && isGamepad(event.getDevice())
            && (event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
            && event.getAction() == MotionEvent.ACTION_MOVE) {
            nativeAxis(LEFT_X, event.getAxisValue(MotionEvent.AXIS_X));
            nativeAxis(LEFT_Y, event.getAxisValue(MotionEvent.AXIS_Y));
            nativeAxis(RIGHT_X, event.getAxisValue(MotionEvent.AXIS_Z));
            nativeAxis(RIGHT_Y, event.getAxisValue(MotionEvent.AXIS_RZ));
            // Triggers: LTRIGGER/RTRIGGER on most pads, BRAKE/GAS on some.
            nativeAxis(TRIGGER_L, Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                                           event.getAxisValue(MotionEvent.AXIS_BRAKE)));
            nativeAxis(TRIGGER_R, Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                                           event.getAxisValue(MotionEvent.AXIS_GAS)));
            // A D-pad that is a hat: buttons, pressed and let go.
            final float hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X);
            final float hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
            if (hatX != m_hatX) {
                if (m_hatX < -0.5f) nativeButton(LEFT, false);
                if (m_hatX > 0.5f) nativeButton(RIGHT, false);
                if (hatX < -0.5f) nativeButton(LEFT, true);
                if (hatX > 0.5f) nativeButton(RIGHT, true);
                m_hatX = hatX;
            }
            if (hatY != m_hatY) {
                if (m_hatY < -0.5f) nativeButton(UP, false);
                if (m_hatY > 0.5f) nativeButton(DOWN, false);
                if (hatY < -0.5f) nativeButton(UP, true);
                if (hatY > 0.5f) nativeButton(DOWN, true);
                m_hatY = hatY;
            }
            return true;
        }
        return super.dispatchGenericMotionEvent(event);
    }
}
