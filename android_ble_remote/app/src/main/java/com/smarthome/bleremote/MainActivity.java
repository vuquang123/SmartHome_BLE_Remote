package com.smarthome.bleremote;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.bluetooth.le.AdvertiseCallback;
import android.bluetooth.le.AdvertiseData;
import android.bluetooth.le.AdvertiseSettings;
import android.bluetooth.le.BluetoothLeAdvertiser;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;
import android.widget.Toast;

import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** Broadcasts SmartHome commands as BLE manufacturer data for the ESP32 bridge. */
public class MainActivity extends Activity implements RemoteDashboard.Actions {
    private static final int COMPANY_ID = 0xFFFF;
    private static final byte MAGIC_0 = 0x53;
    private static final byte MAGIC_1 = 0x48;
    private static final String BLE_GROUP_ID = "Nhom5";
    private static final byte[] BLE_GROUP_BYTES = BLE_GROUP_ID.getBytes(StandardCharsets.US_ASCII);
    private static final int BLE_GROUP_OFFSET = 2;
    private static final int BLE_SEQ = BLE_GROUP_OFFSET + BLE_GROUP_BYTES.length;
    private static final int BLE_CMD = BLE_SEQ + 1;
    private static final int BLE_PARAM_LEN = BLE_CMD + 1;
    private static final int BLE_PARAMS = BLE_PARAM_LEN + 1;
    private static final String STATE_PACKET = "transmittedNhom5Payload";

    private static final byte CMD_SET_RELAY = 0x01;
    private static final byte CMD_SET_PWM = 0x02;
    private static final byte CMD_SET_SERVO = 0x03;
    private static final byte CMD_ALL_OFF = 0x04;
    private static final byte CMD_GET_STATUS = 0x05;

    private static final byte FRAME_H1 = (byte) 0xAB;
    private static final byte FRAME_H2 = (byte) 0xCD;
    private static final byte FRAME_T1 = (byte) 0xE1;
    private static final byte FRAME_T2 = (byte) 0xE2;

    private static final int REQ_BLE_PERMS = 1001;
    private static final int REQ_ENABLE_BT = 1002;
    private static final String PERMISSIONS_REQUESTED = "blePermissionsRequested";
    private static final long BURST_DURATION_MS = 1500L;
    private static final long RESTART_GAP_MS = 45L;
    private static final byte[] NO_PARAMS = new byte[0];

    private final Handler handler = new Handler(Looper.getMainLooper());
    private RemoteDashboard dashboard;
    private BluetoothAdapter btAdapter;
    private BluetoothLeAdvertiser advertiser;
    private BluetoothLeAdvertiser activeAdvertiser;
    private AdvertiseCallback activeCallback;
    private Runnable pendingStop;
    private Runnable pendingStart;
    private byte pendingCommand;

    private int seqCounter = 1;
    private byte lastCmd;
    private byte[] lastParams;
    private byte[] transmittedPayload;
    private int relayMask;
    private int pwmDuty;
    private int servoAngle;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (state != null) {
            seqCounter = state.getInt("seqCounter", 1);
            lastCmd = state.getByte("lastCmd");
            lastParams = state.getByteArray("lastParams");
            transmittedPayload = state.getByteArray(STATE_PACKET);
            relayMask = state.getInt("relayMask");
            pwmDuty = state.getInt("pwmDuty");
            servoAngle = state.getInt("servoAngle");
        }

        BluetoothManager manager = getSystemService(BluetoothManager.class);
        btAdapter = manager != null ? manager.getAdapter() : null;
        getWindow().setStatusBarColor(RemoteDashboard.BACKGROUND);
        getWindow().setNavigationBarColor(RemoteDashboard.FOOTER);
        getWindow().getDecorView().setSystemUiVisibility(0);

        dashboard = new RemoteDashboard(this, this, state);
        setContentView(dashboard);
        dashboard.setRelayMask(relayMask);
        dashboard.showPwm(pwmDuty);
        dashboard.showServo(servoAngle);
        dashboard.setResendAvailable(lastParams != null);
        if (transmittedPayload != null) {
            updatePacketInspector(transmittedPayload);
        }

        refreshBleStatus();
        if (btAdapter != null && !hasBlePermissions()
                && !getPreferences(MODE_PRIVATE).getBoolean(PERMISSIONS_REQUESTED, false)) {
            requestBluetoothAccess();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        refreshBleStatus();
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putInt("seqCounter", seqCounter);
        state.putByte("lastCmd", lastCmd);
        state.putByteArray("lastParams", lastParams);
        state.putByteArray(STATE_PACKET, transmittedPayload);
        state.putInt("relayMask", relayMask);
        state.putInt("pwmDuty", pwmDuty);
        state.putInt("servoAngle", servoAngle);
        dashboard.saveState(state);
    }

    @Override
    protected void onDestroy() {
        stopCurrentAdvertising();
        super.onDestroy();
    }

    @Override
    public void setRelay(int relay, boolean on) {
        sendBleCommand(CMD_SET_RELAY, new byte[]{(byte) relay, (byte) (on ? 1 : 0)});
    }

    @Override
    public void setPwm(int duty) {
        sendBleCommand(CMD_SET_PWM, new byte[]{1, (byte) duty});
    }

    @Override
    public void setServo(int angle) {
        sendBleCommand(CMD_SET_SERVO, new byte[]{(byte) angle});
    }

    @Override
    public void allOff() {
        sendBleCommand(CMD_ALL_OFF, NO_PARAMS);
    }

    @Override
    public void getStatus() {
        sendBleCommand(CMD_GET_STATUS, NO_PARAMS);
    }

    @Override
    public void resend() {
        if (lastParams != null) {
            sendBleCommand(lastCmd, lastParams);
        }
    }

    private boolean hasBlePermissions() {
        return Build.VERSION.SDK_INT < Build.VERSION_CODES.S
                || (checkSelfPermission(Manifest.permission.BLUETOOTH_ADVERTISE) == PackageManager.PERMISSION_GRANTED
                && checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED);
    }

    @Override
    public void requestBluetoothAccess() {
        if (btAdapter == null) {
            return;
        }
        if (!hasBlePermissions()) {
            if (getPreferences(MODE_PRIVATE).getBoolean(PERMISSIONS_REQUESTED, false)
                    && !shouldShowRequestPermissionRationale(Manifest.permission.BLUETOOTH_ADVERTISE)
                    && !shouldShowRequestPermissionRationale(Manifest.permission.BLUETOOTH_CONNECT)) {
                Intent settings = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                        Uri.fromParts("package", getPackageName(), null));
                startActivity(settings);
            } else {
                getPreferences(MODE_PRIVATE).edit().putBoolean(PERMISSIONS_REQUESTED, true).apply();
                requestPermissions(new String[]{
                        Manifest.permission.BLUETOOTH_ADVERTISE, Manifest.permission.BLUETOOTH_CONNECT
                }, REQ_BLE_PERMS);
            }
        } else if (!btAdapter.isEnabled()) {
            try {
                startActivityForResult(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE), REQ_ENABLE_BT);
            } catch (SecurityException ex) {
                refreshBleStatus();
            }
        }
    }

    private boolean prepareBluetooth() {
        if (btAdapter == null) {
            dashboard.setBleStatus(RemoteDashboard.BleStatus.UNSUPPORTED,
                    "Điện thoại không có Bluetooth.", null);
            return false;
        }
        if (!hasBlePermissions()) {
            dashboard.setBleStatus(RemoteDashboard.BleStatus.PERMISSION,
                    "Cấp quyền Thiết bị ở gần để phát lệnh.", "Cấp quyền BLE");
            return false;
        }
        if (!btAdapter.isEnabled()) {
            dashboard.setBleStatus(RemoteDashboard.BleStatus.DISABLED,
                    "Bật Bluetooth để điều khiển thiết bị.", "Bật Bluetooth");
            return false;
        }
        advertiser = btAdapter.getBluetoothLeAdvertiser();
        if (advertiser == null) {
            dashboard.setBleStatus(RemoteDashboard.BleStatus.UNSUPPORTED,
                    "Điện thoại không hỗ trợ phát gói BLE Advertising.", null);
            return false;
        }
        return true;
    }

    private void refreshBleStatus() {
        if (prepareBluetooth() && activeCallback == null && pendingStart == null) {
            dashboard.setBleStatus(RemoteDashboard.BleStatus.READY, null, null);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_BLE_PERMS) {
            refreshBleStatus();
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_ENABLE_BT) {
            refreshBleStatus();
        }
    }

    private void stopCurrentAdvertising() {
        if (pendingStop != null) {
            handler.removeCallbacks(pendingStop);
            pendingStop = null;
        }
        if (pendingStart != null) {
            handler.removeCallbacks(pendingStart);
            pendingStart = null;
        }
        if (activeCallback != null) {
            try {
                activeAdvertiser.stopAdvertising(activeCallback);
            } catch (SecurityException ignored) {
                // Android also stops the advertiser when Bluetooth access is lost.
            }
            activeCallback = null;
            activeAdvertiser = null;
        }
    }

    private void sendBleCommand(byte cmd, byte[] params) {
        lastCmd = cmd;
        lastParams = params;
        dashboard.setResendAvailable(true);

        if (!prepareBluetooth()) {
            restoreLevel(cmd);
            requestBluetoothAccess();
            return;
        }

        int seq = seqCounter;
        seqCounter = seqCounter >= 255 ? 1 : seqCounter + 1;

        byte[] payload = buildBlePayload(seq, cmd, params);

        boolean restarting = activeCallback != null || pendingStart != null;
        if (pendingCommand != cmd) {
            restoreLevel(pendingCommand);
        }
        stopCurrentAdvertising();
        pendingCommand = cmd;
        dashboard.setBleStatus(RemoteDashboard.BleStatus.STARTING, null, null);

        if (restarting) {
            pendingStart = () -> startAdvertiseBurst(cmd, params, payload);
            handler.postDelayed(pendingStart, RESTART_GAP_MS);
        } else {
            startAdvertiseBurst(cmd, params, payload);
        }
    }

    private void startAdvertiseBurst(byte cmd, byte[] params, byte[] payload) {
        pendingStart = null;
        AdvertiseSettings settings = new AdvertiseSettings.Builder()
                .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                .setConnectable(false)
                .setTimeout(0)
                .build();
        AdvertiseData data = new AdvertiseData.Builder()
                .setIncludeDeviceName(false)
                .setIncludeTxPowerLevel(false)
                .addManufacturerData(COMPANY_ID, payload)
                .build();

        AdvertiseCallback callback = new AdvertiseCallback() {
            @Override
            public void onStartSuccess(AdvertiseSettings settingsInEffect) {
                runOnUiThread(() -> {
                    if (activeCallback != this) {
                        return;
                    }
                    pendingCommand = 0;
                    applyTransmittedCommand(cmd, params);
                    transmittedPayload = payload;
                    updatePacketInspector(payload);
                    dashboard.setBleStatus(RemoteDashboard.BleStatus.BROADCASTING, null, null);
                    if (cmd == CMD_GET_STATUS) {
                        Toast.makeText(MainActivity.this, "Xem phản hồi trong log ESP32.", Toast.LENGTH_SHORT).show();
                    }
                    pendingStop = () -> {
                        stopCurrentAdvertising();
                        if (prepareBluetooth()) {
                            dashboard.setBleStatus(RemoteDashboard.BleStatus.SENT, null, null);
                        }
                    };
                    handler.postDelayed(pendingStop, BURST_DURATION_MS);
                });
            }

            @Override
            public void onStartFailure(int errorCode) {
                runOnUiThread(() -> {
                    if (activeCallback != this) {
                        return;
                    }
                    activeCallback = null;
                    activeAdvertiser = null;
                    pendingCommand = 0;
                    restoreLevel(cmd);
                    if (prepareBluetooth()) {
                        dashboard.setBleStatus(RemoteDashboard.BleStatus.ERROR,
                                "Không phát được gói BLE (mã " + errorCode + ").", null);
                    }
                });
            }
        };

        activeCallback = callback;
        activeAdvertiser = advertiser;
        try {
            activeAdvertiser.startAdvertising(settings, data, callback);
        } catch (SecurityException | IllegalStateException ex) {
            activeCallback = null;
            activeAdvertiser = null;
            pendingCommand = 0;
            restoreLevel(cmd);
            if (prepareBluetooth()) {
                dashboard.setBleStatus(RemoteDashboard.BleStatus.ERROR, "Không thể phát lệnh BLE.", null);
            }
        }
    }

    private void restoreLevel(byte cmd) {
        if (cmd == CMD_SET_PWM) {
            dashboard.showPwm(pwmDuty);
        } else if (cmd == CMD_SET_SERVO) {
            dashboard.showServo(servoAngle);
        }
    }

    private void applyTransmittedCommand(byte cmd, byte[] params) {
        switch (cmd) {
            case CMD_SET_RELAY:
                int bit = 1 << (params[0] - 1);
                relayMask = params[1] == 1 ? relayMask | bit : relayMask & ~bit;
                dashboard.setRelayMask(relayMask);
                break;
            case CMD_SET_PWM:
                pwmDuty = params[1] & 0xFF;
                dashboard.showPwm(pwmDuty);
                break;
            case CMD_SET_SERVO:
                servoAngle = params[0] & 0xFF;
                dashboard.showServo(servoAngle);
                break;
            case CMD_ALL_OFF:
                relayMask = 0;
                pwmDuty = 0;
                servoAngle = 0;
                dashboard.setRelayMask(relayMask);
                dashboard.showPwm(pwmDuty);
                dashboard.showServo(servoAngle);
                break;
            default:
                break;
        }
    }

    private void updatePacketInspector(byte[] payload) {
        int seq = payload[BLE_SEQ] & 0xFF;
        byte cmd = payload[BLE_CMD];
        byte[] frame = buildUartFrame(payload);
        int trailer = frame.length - 4;
        SpannableStringBuilder uart = new SpannableStringBuilder();
        appendHex(uart, frame, 0, 2, 0xFFABBACE);
        appendHex(uart, frame, 2, 4, RemoteDashboard.AMBER);
        appendHex(uart, frame, 4, trailer, RemoteDashboard.CYAN);
        appendHex(uart, frame, trailer, trailer + 2, 0xFFABBACE);
        appendHex(uart, frame, trailer + 2, frame.length, RemoteDashboard.GREEN);

        dashboard.showPacket(BLE_GROUP_ID + " · " + cmdName(cmd) + " · SEQ " + seq,
                toHex(payload, 0, payload.length), uart);
    }

    private static byte[] buildBlePayload(int seq, byte cmd, byte[] params) {
        byte[] payload = new byte[BLE_PARAMS + params.length];
        payload[0] = MAGIC_0;
        payload[1] = MAGIC_1;
        System.arraycopy(BLE_GROUP_BYTES, 0, payload, BLE_GROUP_OFFSET, BLE_GROUP_BYTES.length);
        payload[BLE_SEQ] = (byte) seq;
        payload[BLE_CMD] = cmd;
        payload[BLE_PARAM_LEN] = (byte) params.length;
        System.arraycopy(params, 0, payload, BLE_PARAMS, params.length);
        return payload;
    }

    private static byte[] buildUartFrame(byte[] payload) {
        int paramLength = payload.length - BLE_PARAMS;
        int bodyLength = 7 + paramLength;
        byte[] frame = new byte[bodyLength + 2];
        frame[0] = FRAME_H1;
        frame[1] = FRAME_H2;
        frame[2] = payload[BLE_CMD];
        frame[3] = (byte) (1 + paramLength);
        frame[4] = payload[BLE_SEQ];
        System.arraycopy(payload, BLE_PARAMS, frame, 5, paramLength);
        frame[bodyLength - 2] = FRAME_T1;
        frame[bodyLength - 1] = FRAME_T2;
        int crc = crc16CcittFalse(frame, bodyLength);
        frame[bodyLength] = (byte) (crc >> 8);
        frame[bodyLength + 1] = (byte) crc;
        return frame;
    }

    private static void appendHex(SpannableStringBuilder text, byte[] bytes, int start, int end, int color) {
        if (text.length() > 0) {
            text.append(' ');
        }
        int spanStart = text.length();
        text.append(toHex(bytes, start, end));
        text.setSpan(new ForegroundColorSpan(color), spanStart, text.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }

    private static int crc16CcittFalse(byte[] buffer, int length) {
        int crc = 0xFFFF;
        for (int i = 0; i < length; i++) {
            crc ^= (buffer[i] & 0xFF) << 8;
            for (int bit = 0; bit < 8; bit++) {
                if ((crc & 0x8000) != 0) {
                    crc = ((crc << 1) ^ 0x1021) & 0xFFFF;
                } else {
                    crc = (crc << 1) & 0xFFFF;
                }
            }
        }
        return crc;
    }

    private static String toHex(byte[] bytes, int start, int end) {
        StringBuilder hex = new StringBuilder((end - start) * 3);
        for (int i = start; i < end; i++) {
            if (i > start) {
                hex.append(' ');
            }
            hex.append(String.format(Locale.ROOT, "%02X", bytes[i] & 0xFF));
        }
        return hex.toString();
    }

    private static String cmdName(byte cmd) {
        switch (cmd) {
            case CMD_SET_RELAY:
                return "SET_RELAY";
            case CMD_SET_PWM:
                return "SET_PWM";
            case CMD_SET_SERVO:
                return "SET_SERVO";
            case CMD_ALL_OFF:
                return "ALL_OFF";
            case CMD_GET_STATUS:
                return "GET_STATUS";
            default:
                return String.format(Locale.ROOT, "0x%02X", cmd & 0xFF);
        }
    }
}
