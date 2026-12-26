// Corporal Jackie's activity: Qt's own, plus gamepads (docs/CONTROLLERS.md).
//
// Qt turns a TV remote's D-pad and OK button into arrow and Enter keys,
// which the pages already follow. It does nothing useful with a gamepad:
// A, B, X, Y, the shoulders and Start come in as unknown keys, and the
// sticks, triggers and many D-pads come in as motion events Qt drops. So
// events from a gamepad (or joystick) go to InputRouter (src/app) instead,
// as buttons and axes; everything else goes to Qt as before.
package com.tomervered.corporaljackie;

import android.Manifest;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.hardware.input.InputManager;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.Settings;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;

import java.io.File;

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
    // The TV's text box (editText below): what it holds as it changes, and
    // when it closes.
    private static native void nativeTextEdited(String text, int cursor);
    private static native void nativeTextDone(String text, boolean accepted);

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

    // --- The video's layer on a TV (AndroidVideo.cpp) ------------------------
    //
    // A SurfaceView under Qt's own: the box's decoder draws in it and the
    // display hardware puts it on screen, at the panel's own size.

    private static native void nativeVideoSurface(Surface surface, int width, int height);
    private SurfaceView m_video;

    public static void openVideoLayer()
    {
        final JackieActivity activity = s_activity;
        if (activity != null)
            activity.runOnUiThread(activity::addVideoLayer);
    }

    private void addVideoLayer()
    {
        if (m_video != null)
            return;
        m_video = new SurfaceView(this);
        m_video.setFocusable(false);
        m_video.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override public void surfaceCreated(SurfaceHolder holder) {}
            @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height)
            {
                nativeVideoSurface(holder.getSurface(), width, height);
            }
            @Override public void surfaceDestroyed(SurfaceHolder holder) { nativeVideoSurface(null, 0, 0); }
        });
        final ViewGroup content = findViewById(android.R.id.content);
        content.addView(m_video, 0, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                                                                 ViewGroup.LayoutParams.MATCH_PARENT));
    }

    // In the window's pixels; may reach past its edges (a picture that is
    // cropped to the screen).
    public static void placeVideo(final int x, final int y, final int width, final int height)
    {
        final JackieActivity activity = s_activity;
        if (activity == null)
            return;
        activity.runOnUiThread(() -> {
            if (activity.m_video == null)
                return;
            final FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(width, height);
            params.gravity = Gravity.TOP | Gravity.START;
            params.leftMargin = x;
            params.topMargin = y;
            // Past the far edges too: a FrameLayout would shrink it to fit.
            params.rightMargin = Math.min(0, activity.m_video.getRootView().getWidth() - x - width);
            params.bottomMargin = Math.min(0, activity.m_video.getRootView().getHeight() - y - height);
            activity.m_video.setLayoutParams(params);
        });
    }

    // A chip decodes this type. Android's own software decoders do not
    // count: FFmpeg passes them over.
    public static boolean chipDecodes(String type)
    {
        for (MediaCodecInfo codec : new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos()) {
            final String name = codec.getName();
            final boolean software = Build.VERSION.SDK_INT >= 29 ? codec.isSoftwareOnly()
                : name.startsWith("OMX.google") || name.startsWith("c2.android");
            if (codec.isEncoder() || software)
                continue;
            for (String supported : codec.getSupportedTypes())
                if (supported.equalsIgnoreCase(type))
                    return true;
        }
        return false;
    }

    // --- Files on a TV (FileList) ------------------------------------------
    //
    // A TV has no file window, so the app lists the files itself. Android 11
    // and later shows an app only pictures, sound and videos of other apps:
    // a subtitle file needs "All files access", which the person turns on in
    // Android's settings. Before that the usual storage question does.

    public static String drives()
    {
        final StringBuilder out = new StringBuilder();
        final JackieActivity activity = s_activity;
        if (activity == null)
            return "";
        final StorageManager manager = (StorageManager) activity.getSystemService(Context.STORAGE_SERVICE);
        // The app has a folder of its own on every drive; the drive is above it.
        for (File own : activity.getExternalFilesDirs(null)) {
            if (own == null)
                continue;
            final int end = own.getPath().indexOf("/Android/");
            if (end <= 0)
                continue;
            final StorageVolume volume = manager != null ? manager.getStorageVolume(own) : null;
            final String name = volume != null ? volume.getDescription(activity) : own.getPath().substring(0, end);
            out.append(name.replace('\n', ' ')).append('\n').append(own.getPath(), 0, end).append('\n');
        }
        return out.toString();
    }

    public static boolean storageAllowed()
    {
        final JackieActivity activity = s_activity;
        if (activity == null)
            return false;
        if (Build.VERSION.SDK_INT >= 30)
            return Environment.isExternalStorageManager();
        return activity.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    public static void askStorage()
    {
        final JackieActivity activity = s_activity;
        if (activity == null)
            return;
        activity.runOnUiThread(() -> {
            if (Build.VERSION.SDK_INT < 30) {
                activity.requestPermissions(new String[] {Manifest.permission.READ_EXTERNAL_STORAGE,
                                                          Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
                return;
            }
            // Some TVs have the list of apps but not the app's own page.
            final Intent[] pages = {
                new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + activity.getPackageName())),
                new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION),
                new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:" + activity.getPackageName())),
            };
            for (Intent page : pages) {
                try {
                    activity.startActivity(page);
                    return;
                } catch (ActivityNotFoundException e) {
                    Log.w("CorporalJackie", "No settings page for " + page.getAction());
                }
            }
        });
    }

    // --- Typing on a TV ----------------------------------------------------
    //
    // Android TV's keyboard (Gboard) walks its keys with the remote only for
    // a real Android text box: for Qt's own text editor it came up with no
    // key lit, and the first Down left the keyboard for the page (Tomer,
    // 2026-12-25, Mi Box S and the TV emulator; Flutter on TV has the same
    // trouble, flutter/flutter#177360). So OK on a field (AppField) puts an
    // Android EditText over it, near see-through, and gives it Android's
    // focus: the system keyboard opens with its keys under the remote, the
    // field shows what is typed (nativeTextEdited), and the box goes when the
    // keyboard closes, by its Search or Done key, by Back, or by a pick.

    private EditText m_edit;
    private View m_editBefore;   // Qt's view that had Android's focus
    private boolean m_editImeSeen;
    private boolean m_editSwallowOk;   // the OK that opened the box: its release stays here

    // x, y, width and height in the window's pixels, textPx the field's text
    // size in pixels. Called from C++ on any thread.
    public static void editText(final String text, final String hint, final int x, final int y, final int width,
                                final int height, final float textPx, final boolean search)
    {
        final JackieActivity activity = s_activity;
        if (activity != null)
            activity.runOnUiThread(() -> activity.openEdit(text, hint, x, y, width, height, textPx, search));
    }

    private void openEdit(String text, String hint, int x, int y, int width, int height, float textPx, boolean search)
    {
        if (m_edit != null)
            closeEdit(false);
        final EditText edit = new EditText(this) {
            // Back with the keyboard already closed: done, as typed.
            @Override
            public boolean onKeyPreIme(int keyCode, KeyEvent event)
            {
                // The release of the OK that opened the box: not for the
                // keyboard, which would take it as a press of its first key.
                if (m_editSwallowOk && m_edit == this) {
                    final boolean ok = keyCode == KeyEvent.KEYCODE_DPAD_CENTER || keyCode == KeyEvent.KEYCODE_ENTER
                        || keyCode == KeyEvent.KEYCODE_NUMPAD_ENTER;
                    if (ok && event.getAction() == KeyEvent.ACTION_UP) {
                        m_editSwallowOk = false;
                        return true;
                    }
                    if (event.getAction() == KeyEvent.ACTION_DOWN)
                        m_editSwallowOk = false;
                }
                if (keyCode == KeyEvent.KEYCODE_BACK && event.getAction() == KeyEvent.ACTION_UP && m_edit == this) {
                    closeEdit(false);
                    return true;
                }
                return super.onKeyPreIme(keyCode, event);
            }
        };
        m_edit = edit;
        m_editBefore = getCurrentFocus();
        m_editImeSeen = false;
        m_editSwallowOk = true;
        edit.setSingleLine(true);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        edit.setImeOptions((search ? EditorInfo.IME_ACTION_SEARCH : EditorInfo.IME_ACTION_DONE)
                           | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        edit.setHint(hint);
        edit.setText(text);
        edit.setSelection(edit.getText().length());
        edit.setTextSize(TypedValue.COMPLEX_UNIT_PX, Math.max(1f, textPx));
        edit.setTextColor(Color.TRANSPARENT);
        edit.setHintTextColor(Color.TRANSPARENT);
        edit.setBackgroundColor(Color.TRANSPARENT);
        edit.setCursorVisible(false);
        edit.setPadding(0, 0, 0, 0);
        edit.setGravity(Gravity.CENTER_VERTICAL);
        edit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s)
            {
                if (m_edit == edit && s_ready)
                    nativeTextEdited(s.toString(), Math.max(0, edit.getSelectionEnd()));
            }
        });
        edit.setOnEditorActionListener((view, action, event) -> {
            if (m_edit != edit)
                return false;
            Log.i("corporaljackie", "Text box: keyboard action " + action);
            closeEdit(action != EditorInfo.IME_NULL || event == null || event.getAction() == KeyEvent.ACTION_DOWN);
            return true;
        });
        edit.setOnFocusChangeListener((view, focused) -> {
            if (!focused && m_edit == edit) {
                Log.i("corporaljackie", "Text box: lost focus to " + getCurrentFocus());
                closeEdit(false);
            }
        });
        // The keyboard closed (Back on it): done, as typed (Android 11 and
        // later say so in the insets; earlier ones need a second Back).
        if (Build.VERSION.SDK_INT >= 30)
            edit.setOnApplyWindowInsetsListener((view, insets) -> {
                final boolean shown = insets.isVisible(WindowInsets.Type.ime());
                if (shown)
                    m_editImeSeen = true;
                else if (m_editImeSeen && m_edit == edit)
                    view.post(() -> {
                        if (m_edit != edit)
                            return;
                        Log.i("corporaljackie", "Text box: keyboard closed");
                        closeEdit(false);
                    });
                return insets;
            });
        final FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(Math.max(1, width), Math.max(1, height));
        params.leftMargin = x;
        params.topMargin = y;
        params.gravity = Gravity.TOP | Gravity.START;
        addContentView(edit, params);
        edit.setFocusable(true);
        edit.setFocusableInTouchMode(true);
        edit.requestFocus();
        edit.post(() -> {
            if (m_edit != edit)
                return;
            final InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null)
                Log.i("corporaljackie", "Text box: keyboard asked, shown " + imm.showSoftInput(edit, InputMethodManager.SHOW_IMPLICIT));
        });
    }

    private void closeEdit(boolean accepted)
    {
        final EditText edit = m_edit;
        if (edit == null)
            return;
        m_edit = null;
        Log.i("corporaljackie", "Text box: closed, accepted " + accepted);
        final String text = edit.getText().toString();
        final InputMethodManager imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null)
            imm.hideSoftInputFromWindow(edit.getWindowToken(), 0);
        edit.setOnFocusChangeListener(null);
        if (edit.getParent() instanceof android.view.ViewGroup)
            ((android.view.ViewGroup) edit.getParent()).removeView(edit);
        // Android's focus back to Qt's window, so the remote moves the
        // pages again.
        final View before = m_editBefore;
        m_editBefore = null;
        if (before != null && before.isAttachedToWindow())
            before.requestFocus();
        if (s_ready)
            nativeTextDone(text, accepted);
    }
}
