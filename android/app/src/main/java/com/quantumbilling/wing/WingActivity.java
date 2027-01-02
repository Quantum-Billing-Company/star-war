package com.quantumbilling.wing;

import android.Manifest;
import android.app.NativeActivity;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.ImageFormat;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Build;
import android.os.Bundle;
import android.os.Debug;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.os.SystemClock;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.util.Log;
import android.util.Range;
import android.util.Size;
import android.view.Display;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

import com.google.mediapipe.framework.image.BitmapImageBuilder;
import com.google.mediapipe.framework.image.MPImage;
import com.google.mediapipe.tasks.components.containers.NormalizedLandmark;
import com.google.mediapipe.tasks.core.BaseOptions;
import com.google.mediapipe.tasks.core.Delegate;
import com.google.mediapipe.tasks.vision.core.RunningMode;
import com.google.mediapipe.tasks.vision.facelandmarker.FaceLandmarker;
import com.google.mediapipe.tasks.vision.facelandmarker.FaceLandmarkerResult;
import com.google.mediapipe.tasks.vision.poselandmarker.PoseLandmarker;
import com.google.mediapipe.tasks.vision.poselandmarker.PoseLandmarkerResult;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;

/**
 * Shell around the native game: full screen, haptics, the front camera and
 * the on-device body and face trackers (MediaPipe). Frames are converted to
 * RGBA in C++, tracked here, and the landmarks are handed back to C++.
 * Nothing leaves the phone.
 */
public class WingActivity extends NativeActivity {
    static {
        System.loadLibrary("wing");
    }

    private static final String TAG = "wing";
    private static final int REQ_CAMERA = 7;
    private static final int CAM_W = 640, CAM_H = 480;

    // native side (platform/android/camera_bridge.cpp)
    static native void nativeConvertFrame(ByteBuffer y, ByteBuffer u, ByteBuffer v, int w, int h, int yStride, int uvStride,
                                          int uvPixelStride, int rotation, ByteBuffer out, int outW, int outH);
    static native void nativeOnPoses(float[] data, int count, long timeNanos);
    static native void nativeOnFaces(float[] points, float[] matrices, int count);
    static native void nativeCameraState(boolean permission, boolean denied, boolean running);
    static native void nativeTrackerLoad(float detectMs, float fps, int thermal);

    private HandlerThread camThread;
    private Handler camHandler;
    private CameraDevice camera;
    private CameraCaptureSession session;
    private ImageReader reader;
    private int sensorOrientation = 270;
    private boolean frontFacing = true;
    // Bumped on every start and stop, so a camera that opens late after a stop is closed again.
    private volatile int cameraGen = 0;
    private volatile boolean cameraOpening = false;

    private PoseLandmarker pose;
    // One body tracker per setting (1 or 2 bodies, fast or accurate), kept for the
    // whole session. Menus ask for 1 body and a two-player game for 2; closing and
    // rebuilding the GPU tracker on every switch made phones slower game after game.
    private final HashMap<Integer, PoseLandmarker> poses = new HashMap<>();
    private FaceLandmarker face;
    private int poseBodies = 0;
    private boolean poseAccurate = false;

    private volatile int wantBodies = 0;
    private volatile boolean wantFaces = false;
    private volatile boolean wantAccurate = false;
    private volatile boolean resumed = false;
    private boolean askedPermission = false;

    private ByteBuffer rgba;
    private Bitmap bitmap;
    private long lastPoseTs = 0, lastFaceTs = 0;
    private int frameCount = 0;
    private final float[] poseBuf = new float[2 * 33 * 5];

    // load report (log): body tracker time and memory in use
    private long statStart = 0;
    private int statFrames = 0;
    private double statDetectMs = 0;
    private volatile int thermal = 0;
    private PowerManager.OnThermalStatusChangedListener thermalListener;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        hideSystemBars();
        reportPermission();
        // Ask for steady clocks where the phone offers it, instead of full speed
        // that drops once the phone heats up, and follow the phone's heat.
        PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
        if (pm != null) {
            if (pm.isSustainedPerformanceModeSupported()) getWindow().setSustainedPerformanceMode(true);
            if (Build.VERSION.SDK_INT >= 29) {
                thermal = pm.getCurrentThermalStatus();
                thermalListener = status -> thermal = status;
                pm.addThermalStatusListener(thermalListener);
            }
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        reportPermission();
        updateCamera();
    }

    @Override
    protected void onPause() {
        resumed = false;
        stopCamera();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        stopCamera();
        // close the trackers on the camera thread, after any frame it is still on
        if (camHandler != null) camHandler.post(this::closeTrackers);
        else closeTrackers();
        if (camThread != null) camThread.quitSafely();
        if (Build.VERSION.SDK_INT >= 29 && thermalListener != null) {
            PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
            if (pm != null) pm.removeThermalStatusListener(thermalListener);
        }
        super.onDestroy();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
    }

    // ------------------------------------------------------------ called from native code
    @SuppressWarnings("deprecation")
    public void vibrate(int milliseconds, int amplitude) {
        Vibrator v;
        if (Build.VERSION.SDK_INT >= 31) {
            VibratorManager vm = (VibratorManager) getSystemService(Context.VIBRATOR_MANAGER_SERVICE);
            v = vm != null ? vm.getDefaultVibrator() : null;
        } else {
            v = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
        }
        if (v == null || !v.hasVibrator()) return;
        v.vibrate(VibrationEffect.createOneShot(milliseconds, Math.max(1, Math.min(255, amplitude))));
    }

    public void setTracking(int maxBodies, boolean faces, boolean accurate) {
        wantBodies = maxBodies;
        wantFaces = faces;
        wantAccurate = accurate;
        runOnUiThread(this::updateCamera);
    }

    // Test runs on the emulator: "adb shell am start ... --ez soak true" makes the
    // game switch between the menu and two-player games by itself.
    public boolean soakMode() {
        return getIntent() != null && getIntent().getBooleanExtra("soak", false);
    }

    public boolean hasCameraPermission() {
        return checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED;
    }

    public void requestCameraPermission() {
        runOnUiThread(() -> {
            if (hasCameraPermission()) { reportPermission(); return; }
            askedPermission = true;
            requestPermissions(new String[] {Manifest.permission.CAMERA}, REQ_CAMERA);
        });
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode != REQ_CAMERA) return;
        reportPermission();
        updateCamera();
    }

    private void reportPermission() {
        boolean granted = hasCameraPermission();
        boolean denied = !granted && askedPermission && !shouldShowRequestPermissionRationale(Manifest.permission.CAMERA);
        nativeCameraState(granted, denied, camera != null);
    }

    // ------------------------------------------------------------ camera
    private void updateCamera() {
        boolean want = wantBodies > 0 && resumed && hasCameraPermission();
        if (want && camera == null && !cameraOpening) startCamera();
        else if (!want && (camera != null || cameraOpening)) stopCamera();
    }

    @SuppressWarnings("MissingPermission")
    private void startCamera() {
        if (camThread == null) {
            camThread = new HandlerThread("wing-camera");
            camThread.start();
            camHandler = new Handler(camThread.getLooper());
        }
        CameraManager cm = (CameraManager) getSystemService(Context.CAMERA_SERVICE);
        try {
            String chosen = null;
            for (String id : cm.getCameraIdList()) {
                CameraCharacteristics ch = cm.getCameraCharacteristics(id);
                Integer facing = ch.get(CameraCharacteristics.LENS_FACING);
                if (facing != null && facing == CameraCharacteristics.LENS_FACING_FRONT) { chosen = id; break; }
                if (chosen == null) chosen = id;
            }
            if (chosen == null) return;
            CameraCharacteristics ch = cm.getCameraCharacteristics(chosen);
            Integer so = ch.get(CameraCharacteristics.SENSOR_ORIENTATION);
            sensorOrientation = so != null ? so : 270;
            Integer facing = ch.get(CameraCharacteristics.LENS_FACING);
            frontFacing = facing == null || facing == CameraCharacteristics.LENS_FACING_FRONT;
            Size size = pickSize(ch);
            reader = ImageReader.newInstance(size.getWidth(), size.getHeight(), ImageFormat.YUV_420_888, 3);
            reader.setOnImageAvailableListener(this::onImage, camHandler);
            final String camId = chosen;
            final int gen = ++cameraGen;
            final ImageReader myReader = reader;
            cameraOpening = true;
            cm.openCamera(camId, new CameraDevice.StateCallback() {
                @Override
                public void onOpened(CameraDevice device) {
                    if (gen != cameraGen) { device.close(); return; }
                    cameraOpening = false;
                    camera = device;
                    try {
                        CaptureRequest.Builder rb = device.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
                        rb.addTarget(myReader.getSurface());
                        rb.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, new Range<>(24, 30));
                        device.createCaptureSession(Arrays.asList(myReader.getSurface()), new CameraCaptureSession.StateCallback() {
                            @Override
                            public void onConfigured(CameraCaptureSession s) {
                                if (gen != cameraGen) { s.close(); return; }
                                session = s;
                                try {
                                    s.setRepeatingRequest(rb.build(), null, camHandler);
                                    nativeCameraState(true, false, true);
                                } catch (CameraAccessException | IllegalStateException e) {
                                    Log.e(TAG, "repeating request failed", e);
                                }
                            }

                            @Override
                            public void onConfigureFailed(CameraCaptureSession s) {
                                Log.e(TAG, "camera session failed");
                            }
                        }, camHandler);
                    } catch (CameraAccessException e) {
                        Log.e(TAG, "camera session", e);
                    }
                }

                @Override
                public void onDisconnected(CameraDevice device) {
                    device.close();
                    if (gen != cameraGen) return;
                    cameraOpening = false;
                    camera = null;
                    nativeCameraState(hasCameraPermission(), false, false);
                }

                @Override
                public void onError(CameraDevice device, int error) {
                    Log.e(TAG, "camera error " + error);
                    device.close();
                    if (gen != cameraGen) return;
                    cameraOpening = false;
                    camera = null;
                    nativeCameraState(hasCameraPermission(), false, false);
                }
            }, camHandler);
        } catch (CameraAccessException | SecurityException | IllegalArgumentException e) {
            cameraOpening = false;
            Log.e(TAG, "open camera", e);
        }
    }

    private Size pickSize(CameraCharacteristics ch) {
        StreamConfigurationMap map = ch.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        if (map == null) return new Size(CAM_W, CAM_H);
        Size best = null;
        for (Size s : map.getOutputSizes(ImageFormat.YUV_420_888)) {
            // 4:3, closest to 640x480
            if (Math.abs(s.getWidth() * 3 - s.getHeight() * 4) > s.getWidth() / 20) continue;
            if (best == null || Math.abs(s.getWidth() - CAM_W) < Math.abs(best.getWidth() - CAM_W)) best = s;
        }
        return best != null ? best : new Size(CAM_W, CAM_H);
    }

    private void stopCamera() {
        cameraGen++;
        cameraOpening = false;
        try {
            if (session != null) session.close();
        } catch (Exception ignored) {
        }
        session = null;
        if (camera != null) camera.close();
        camera = null;
        if (reader != null) reader.close();
        reader = null;
        nativeCameraState(hasCameraPermission(), false, false);
    }

    @SuppressWarnings("deprecation")
    private int displayDegrees() {
        Display d = Build.VERSION.SDK_INT >= 30 ? getDisplay() : getWindowManager().getDefaultDisplay();
        int r = d != null ? d.getRotation() : 1;
        return r * 90;
    }

    // ------------------------------------------------------------ trackers
    private void ensureTrackers() {
        int bodies = Math.max(1, wantBodies);
        int key = bodies * 2 + (wantAccurate ? 1 : 0);
        if (pose == null || poseBodies != bodies || poseAccurate != wantAccurate) {
            pose = poses.get(key);
            poseBodies = bodies;
            poseAccurate = wantAccurate;
        }
        if (pose == null) {
            String model = wantAccurate ? "models/pose_landmarker_full.task" : "models/pose_landmarker_lite.task";
            for (Delegate delegate : new Delegate[] {Delegate.GPU, Delegate.CPU}) {
                try {
                    PoseLandmarker.PoseLandmarkerOptions o = PoseLandmarker.PoseLandmarkerOptions.builder()
                            .setBaseOptions(BaseOptions.builder().setModelAssetPath(model).setDelegate(delegate).build())
                            .setRunningMode(RunningMode.VIDEO)
                            .setNumPoses(bodies)
                            .setMinPoseDetectionConfidence(0.5f)
                            .setMinPosePresenceConfidence(0.5f)
                            .setMinTrackingConfidence(0.5f)
                            .build();
                    pose = PoseLandmarker.createFromOptions(this, o);
                    poses.put(key, pose);
                    Log.i(TAG, "body tracker (" + bodies + (wantAccurate ? ", accurate" : "") + ") on " + delegate);
                    break;
                } catch (Exception e) {
                    Log.w(TAG, "body tracker " + delegate + " failed", e);
                }
            }
        }
        if (wantFaces && face == null) {
            for (Delegate delegate : new Delegate[] {Delegate.GPU, Delegate.CPU}) {
                try {
                    FaceLandmarker.FaceLandmarkerOptions o = FaceLandmarker.FaceLandmarkerOptions.builder()
                            .setBaseOptions(BaseOptions.builder().setModelAssetPath("models/face_landmarker.task").setDelegate(delegate).build())
                            .setRunningMode(RunningMode.VIDEO)
                            .setNumFaces(2)
                            .setOutputFacialTransformationMatrixes(true)
                            .build();
                    face = FaceLandmarker.createFromOptions(this, o);
                    break;
                } catch (Exception e) {
                    Log.w(TAG, "face tracker " + delegate + " failed", e);
                }
            }
        }
    }

    private void closeTrackers() {
        for (PoseLandmarker p : poses.values()) p.close();
        poses.clear();
        if (face != null) face.close();
        pose = null;
        face = null;
    }

    // Every 5 seconds: report and log how long the body tracker takes and the memory in use.
    private void reportLoad(long now) {
        if (statStart == 0) { statStart = now; return; }
        long span = now - statStart;
        if (span < 5000 || statFrames == 0) return;
        float ms = (float) (statDetectMs / statFrames);
        float fps = statFrames * 1000f / span;
        onLoad(ms, fps);
        Runtime rt = Runtime.getRuntime();
        Log.i(TAG, String.format(java.util.Locale.US,
                "tracker %.1f fps, %.1f ms per frame, java %d MB, native %d MB, thermal %d",
                fps, ms, (rt.totalMemory() - rt.freeMemory()) >> 20, Debug.getNativeHeapAllocatedSize() >> 20, thermal));
        statStart = now;
        statFrames = 0;
        statDetectMs = 0;
    }

    // tell the game: on a hot phone, or once the tracker has clearly slowed, graphics step down
    private void onLoad(float ms, float fps) {
        nativeTrackerLoad(ms, fps, thermal);
    }

    private void onImage(ImageReader r) {
        Image img;
        try {
            img = r.acquireLatestImage();
        } catch (IllegalStateException e) {
            return;
        }
        if (img == null) return;
        try {
            int w = img.getWidth(), h = img.getHeight();
            int rot = frontFacing ? (360 - (sensorOrientation + displayDegrees()) % 360) % 360
                                  : (sensorOrientation - displayDegrees() + 360) % 360;
            int ow = (rot == 90 || rot == 270) ? h : w;
            int oh = (rot == 90 || rot == 270) ? w : h;
            if (rgba == null || rgba.capacity() != ow * oh * 4) {
                rgba = ByteBuffer.allocateDirect(ow * oh * 4).order(ByteOrder.nativeOrder());
            }
            if (bitmap == null || bitmap.getWidth() != ow || bitmap.getHeight() != oh) {
                bitmap = Bitmap.createBitmap(ow, oh, Bitmap.Config.ARGB_8888);
            }
            Image.Plane[] p = img.getPlanes();
            nativeConvertFrame(p[0].getBuffer(), p[1].getBuffer(), p[2].getBuffer(), w, h, p[0].getRowStride(), p[1].getRowStride(),
                    p[1].getPixelStride(), rot, rgba, ow, oh);
            img.close();
            img = null;
            ensureTrackers();
            rgba.rewind();
            bitmap.copyPixelsFromBuffer(rgba);
            rgba.rewind();
            MPImage mp = new BitmapImageBuilder(bitmap).build();
            long now = SystemClock.uptimeMillis();
            if (pose != null) {
                long ts = Math.max(now, lastPoseTs + 1);
                lastPoseTs = ts;
                long t0 = System.nanoTime();
                PoseLandmarkerResult res = pose.detectForVideo(mp, ts);
                statDetectMs += (System.nanoTime() - t0) * 1e-6;
                statFrames++;
                List<List<NormalizedLandmark>> bodies = res.landmarks();
                int n = Math.min(2, bodies.size());
                for (int b = 0; b < n; ++b) {
                    List<NormalizedLandmark> lm = bodies.get(b);
                    for (int k = 0; k < 33 && k < lm.size(); ++k) {
                        NormalizedLandmark l = lm.get(k);
                        int o = (b * 33 + k) * 5;
                        poseBuf[o] = l.x();
                        poseBuf[o + 1] = l.y();
                        poseBuf[o + 2] = l.z();
                        poseBuf[o + 3] = l.visibility().orElse(1.0f);
                        poseBuf[o + 4] = l.presence().orElse(1.0f);
                    }
                }
                nativeOnPoses(poseBuf, n, System.nanoTime());
            }
            reportLoad(now);
            frameCount++;
            if (wantFaces && face != null && frameCount % 2 == 0) {
                long ts = Math.max(now, lastFaceTs + 1);
                lastFaceTs = ts;
                FaceLandmarkerResult fr = face.detectForVideo(mp, ts);
                List<List<NormalizedLandmark>> faces = fr.faceLandmarks();
                int n = Math.min(2, faces.size());
                float[] pts = new float[n * 478 * 3];
                float[] mats = new float[n * 16];
                for (int f = 0; f < n; ++f) {
                    List<NormalizedLandmark> lm = faces.get(f);
                    for (int k = 0; k < 478 && k < lm.size(); ++k) {
                        NormalizedLandmark l = lm.get(k);
                        int o = (f * 478 + k) * 3;
                        pts[o] = l.x();
                        pts[o + 1] = l.y();
                        pts[o + 2] = l.z();
                    }
                }
                if (fr.facialTransformationMatrixes().isPresent()) {
                    List<float[]> ms = fr.facialTransformationMatrixes().get();
                    for (int f = 0; f < n && f < ms.size(); ++f) System.arraycopy(ms.get(f), 0, mats, f * 16, 16);
                }
                nativeOnFaces(pts, mats, n);
            }
        } catch (Exception e) {
            Log.w(TAG, "frame failed", e);
        } finally {
            if (img != null) img.close();
        }
    }
}
