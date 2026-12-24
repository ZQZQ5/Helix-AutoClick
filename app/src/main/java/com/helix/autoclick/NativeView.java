package com.helix.autoclick;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.os.Build;
import android.util.SparseArray;
import android.view.MotionEvent;
import android.view.View;

import java.util.Collections;

/** Surface vide : le C++ dessine chaque image et reçoit chaque toucher. */
@SuppressLint("ViewConstructor")
final class NativeView extends View {
    // Par surface, la vue dont le C++ suit le doigt. Quand OverlayWindows remplace une fenêtre,
    // un toucher sur la nouvelle prend le relais, et la fin de l'ancien ne compte plus.
    private static final SparseArray<NativeView> touched = new SparseArray<>();

    final int surface;
    private Bitmap bitmap;

    private int finger;  // Identifiant du premier doigt posé, le seul suivi.
    private float x;
    private float y;
    private float screenX;
    private float screenY;

    NativeView(Context context, int surface) {
        super(context);
        this.surface = surface;
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        NativeBridge.attach(this);
    }

    @Override
    protected void onDetachedFromWindow() {
        NativeBridge.detach(this);
        // Retirée sous le doigt : Android n'envoie pas la fin du toucher, et le C++ l'attend.
        if (touched.get(surface) == this) end(NativeBridge.TOUCH_CANCEL);
        super.onDetachedFromWindow();
    }

    @Override
    protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
        bitmap = null;
        if (width > 0 && height > 0) {
            bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
            bitmap.setDensity(Bitmap.DENSITY_NONE);
        }
        boolean draggable = surface == NativeBridge.PANEL || surface >= NativeBridge.FIRST_CURSOR;
        if (draggable && Build.VERSION.SDK_INT >= 29) {
            // Sinon, déplacer une fenêtre collée au bord déclencherait le geste « retour ».
            setSystemGestureExclusionRects(
                    Collections.singletonList(new Rect(0, 0, width, height)));
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (bitmap == null) return;
        float density = getResources().getDisplayMetrics().density;
        float fontScale = getResources().getConfiguration().fontScale;
        boolean more = NativeBridge.draw(surface, bitmap, density, fontScale);
        canvas.drawBitmap(bitmap, 0, 0, null);
        if (more) postInvalidateOnAnimation();
    }

    @Override
    @SuppressLint("ClickableViewAccessibility")
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_OUTSIDE) {
            // Nos gestes portent l'identifiant 0 ou -1, et un clic direct 0 ; un écran tactile a
            // toujours plus. Sauf sous Android 11, où tout vaut -1 : voir ClickService.dispatch().
            if (event.getDeviceId() > 0) NativeBridge.userTouched();
            return true;
        }
        if (action == MotionEvent.ACTION_DOWN) {
            finger = event.getPointerId(0);
            touched.put(surface, this);
        }
        // Une fois le doigt suivi levé, les autres sont ignorés jusqu'au prochain ACTION_DOWN.
        int index = touched.get(surface) == this ? event.findPointerIndex(finger) : -1;
        if (index < 0) return true;

        x = event.getX(index);
        y = event.getY(index);
        // getRawX(int) demande Android 10. L'écart entre vue et écran est le même pour tous.
        screenX = x + event.getRawX() - event.getX();
        screenY = y + event.getRawY() - event.getY();
        switch (action) {
            case MotionEvent.ACTION_DOWN: send(NativeBridge.TOUCH_DOWN); break;
            case MotionEvent.ACTION_MOVE: send(NativeBridge.TOUCH_MOVE); break;
            case MotionEvent.ACTION_CANCEL: end(NativeBridge.TOUCH_CANCEL); break;
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_UP:
                if (event.getActionIndex() == index) end(NativeBridge.TOUCH_UP);
                break;
            default: break;
        }
        return true;
    }

    private void end(int action) {
        touched.remove(surface);
        send(action);
    }

    private void send(int action) {
        NativeBridge.touch(surface, action, x, y, screenX, screenY);
    }
}
