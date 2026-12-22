package com.fict513.riskconsole;

import android.app.Activity;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.PowerManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.content.res.AssetFileDescriptor;
import android.os.Bundle;
import android.view.WindowInsets;
import android.widget.FrameLayout;
import android.webkit.*;
import java.io.IOException;
import java.io.InputStream;
import java.io.FilterInputStream;
import java.util.HashMap;
import java.util.Map;

// Serve the bundled game on a stable, isolated origin for offline autosaves.
public final class Game extends Activity {
    private static final String ORIGIN = "https://riskconsole.invalid/";
    private WebView view;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean resumed, constrained;
    private AudioFocusRequest focus;
    private ValueCallback<android.net.Uri[]> selection;
    private int thermal=-1;

    @Override protected void onActivityResult(int request, int result, android.content.Intent data) {
        super.onActivityResult(request,result,data);
        if (request==175 && selection!=null) {
            selection.onReceiveValue(WebChromeClient.FileChooserParams.parseResult(result,data));
            selection=null;
        }
    }

    // The WebView still cannot make arbitrary network loads. Only support a
    // small numeric request to a private IPv4 address on the table port.
    public final class Table {
        @JavascriptInterface public void refreshRate(int fps) {
            runOnUiThread(() -> {
                android.view.WindowManager.LayoutParams p=getWindow().getAttributes();
                p.preferredRefreshRate=fps==120 ? 120f : 0;
                getWindow().setAttributes(p);
            });
        }
        @JavascriptInterface public void exchange(String ip, String message) {
            if (ip==null || message==null || !ip.matches("[0-9]{1,3}([.][0-9]{1,3}){3}") ||
                !message.matches("[0-9]{6} -?[0-9]{1,6}( -?[0-9]{1,9}){0,4}")) return;
            new Thread(() -> {
                String result="ERROR";
                try (java.net.Socket socket=new java.net.Socket()) {
                    java.net.InetAddress addr=java.net.InetAddress.getByName(ip);
                    if (!addr.isSiteLocalAddress() || !ip.equals(addr.getHostAddress())) return;
                    socket.connect(new java.net.InetSocketAddress(addr,39175),2300);
                    socket.setSoTimeout(2200);
                    socket.getOutputStream().write((message+"\n").getBytes("US-ASCII"));
                    InputStream in=socket.getInputStream();
                    java.io.ByteArrayOutputStream data=new java.io.ByteArrayOutputStream();
                    byte[] bytes=new byte[4096];
                    int n;
                    while ((n=in.read(bytes))!=-1) {
                        if (data.size()+n>800000) throw new IOException();
                        data.write(bytes,0,n);
                    }
                    result=data.toString("US-ASCII");
                } catch (IOException ex) {
                    result="ERROR "+ex.getClass().getSimpleName();
                }
                String script="window.lanReply("+org.json.JSONObject.quote(result)+")";
                handler.post(() -> { if (!isDestroyed()) view.evaluateJavascript(script,null); });
            },"RiskTable").start();
        }
    }
    private final Runnable power = new Runnable() {
        @Override public void run() {
            if (!resumed) return;
            PowerManager pm = getSystemService(PowerManager.class);
            boolean next = pm.isPowerSaveMode() || (Build.VERSION.SDK_INT >= 29 &&
                pm.getCurrentThermalStatus() >= PowerManager.THERMAL_STATUS_SEVERE);
            int level=Build.VERSION.SDK_INT>=29?pm.getCurrentThermalStatus():-1;
            if (constrained != next || thermal!=level) {
                thermal=level;
                constrained = next;
                updatePower();
            }
            handler.postDelayed(this, 10000);
        }
    };
    private void updatePower() {
        String[] levels={"Nominal","Light","Moderate","Severe","Critical","Emergency","Shutdown"};
        String label=thermal>=0 && thermal<levels.length?levels[thermal]:"No sensor";
        view.evaluateJavascript("window.thermalLabel='"+label+"';window.powerState && window.powerState(" + constrained + ")", null);
    }
    private void audio(boolean paused) {
        view.evaluateJavascript("window.audioState && window.audioState(" + paused + ")", null);
    }

    // Media decoders seek through the bundled MP4s. Return a bounded view of the
    // uncompressed APK member rather than copying whole movies onto the heap.
    private WebResourceResponse stream(String file, WebResourceRequest request) throws IOException {
        String type = file.endsWith(".m4a") ? "audio/mp4" : "video/mp4";
        String range = null;
        for (Map.Entry<String,String> h : request.getRequestHeaders().entrySet())
            if ("Range".equalsIgnoreCase(h.getKey())) range = h.getValue();
        AssetFileDescriptor fd = getAssets().openFd(file);
        long length = fd.getLength(), start = 0, end = length - 1;
        Map<String,String> headers = new HashMap<>();
        headers.put("Accept-Ranges", "bytes");
        try {
            if (range != null) {
                if (!range.matches("bytes=[0-9]*-[0-9]*")) throw new NumberFormatException();
                String[] pieces = range.substring(6).split("-", -1);
                if (pieces[0].isEmpty()) start = Math.max(0, length - Long.parseLong(pieces[1]));
                else {
                    start = Long.parseLong(pieces[0]);
                    if (!pieces[1].isEmpty()) end = Math.min(end, Long.parseLong(pieces[1]));
                }
                if (start > end) throw new NumberFormatException();
                headers.put("Content-Range", "bytes " + start + "-" + end + "/" + length);
            }
            final long size = end - start + 1;
            headers.put("Content-Length", Long.toString(size));
            InputStream input = fd.createInputStream();
            while (start > 0) {
                long skipped = input.skip(start);
                if (skipped <= 0) throw new IOException("Unable to seek");
                start -= skipped;
            }
            InputStream bounded = new FilterInputStream(input) {
                long left = size;
                @Override public int read() throws IOException {
                    if (left == 0) return -1;
                    int value = in.read();
                    if (value >= 0) left--;
                    return value;
                }
                @Override public int read(byte[] bytes, int off, int n) throws IOException {
                    if (left == 0) return -1;
                    int count = in.read(bytes, off, (int)Math.min(left,n));
                    if (count > 0) left -= count;
                    return count;
                }
            };
            return new WebResourceResponse(type, null, range == null ? 200 : 206,
                range == null ? "OK" : "Partial Content", headers, bounded);
        } catch (NumberFormatException invalid) {
            fd.close();
            headers.put("Content-Range", "bytes */" + length);
            return new WebResourceResponse(type, null, 416, "Range Not Satisfiable", headers, null);
        } catch (IOException error) {
            fd.close();
            throw error;
        }
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).build())
            .setOnAudioFocusChangeListener(change -> {
                if (resumed) audio(change != AudioManager.AUDIOFOCUS_GAIN);
            }).build();
        view = new WebView(this);
        view.setBackgroundColor(0xff091820);
        WebSettings settings = view.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setMediaPlaybackRequiresUserGesture(false);
        settings.setDomStorageEnabled(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        settings.setBlockNetworkLoads(true);
        view.addJavascriptInterface(new Table(),"RiskLAN");
        view.setWebChromeClient(new WebChromeClient(){
            @Override public boolean onShowFileChooser(WebView web,ValueCallback<android.net.Uri[]> callback,
                                                        FileChooserParams params) {
                if (selection!=null) selection.onReceiveValue(null);
                selection=callback;
                android.content.Intent choose=new android.content.Intent(android.content.Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(android.content.Intent.CATEGORY_OPENABLE).setType("*/*");
                startActivityForResult(choose,175);
                return true;
            }
        });
        view.setWebViewClient(new WebViewClient() {
            @Override public void onPageFinished(WebView v, String url) { updatePower(); }
            @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest req) {
                return true;
            }
            @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest req) {
                String url = req.getUrl().toString();
                if (url.startsWith(ORIGIN)) {
                    String file = url.substring(ORIGIN.length());
                    if (file.matches("[A-Za-z0-9_-]+[.](mp4|m4a)")) {
                        try { return stream(file, req); } catch (IOException ignored) { }
                    }
                    if (file.matches("[A-Za-z0-9_-]+[.](html|css|js|png|wav)")) {
                        String type = file.endsWith(".wav") ? "audio/wav" : file.endsWith(".js") ? "application/javascript" :
                            file.endsWith(".css") ? "text/css" : file.endsWith(".png") ? "image/png" : "text/html";
                        try {
                            return new WebResourceResponse(type, "UTF-8", getAssets().open(file));
                        } catch (IOException ignored) { }
                    }
                }
                return new WebResourceResponse("text/plain", "UTF-8", null);
            }
        });
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xff091820);
        root.addView(view);
        if (android.os.Build.VERSION.SDK_INT >= 35) {
            root.setOnApplyWindowInsetsListener((v, insets) -> {
                android.graphics.Insets safe = insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout());
                v.setPadding(safe.left, safe.top, safe.right, safe.bottom);
                return WindowInsets.CONSUMED;
            });
        }
        setContentView(root);
        view.loadUrl(ORIGIN + "index.html");
    }
    @Override protected void onPause() {
        resumed = false;
        handler.removeCallbacks(power);
        getSystemService(AudioManager.class).abandonAudioFocusRequest(focus);
        audio(true);
        view.onPause();
        super.onPause();
    }
    @Override protected void onResume() {
        super.onResume();
        view.onResume();
        resumed = true;
        power.run();
        audio(getSystemService(AudioManager.class).requestAudioFocus(focus) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED);
    }
    @Override protected void onDestroy() { view.destroy(); super.onDestroy(); }
    @Override public void onBackPressed() {
        view.evaluateJavascript("window.gameBack && window.gameBack()", handled -> {
            if (!"true".equals(handled)) moveTaskToBack(true);
        });
    }
}
