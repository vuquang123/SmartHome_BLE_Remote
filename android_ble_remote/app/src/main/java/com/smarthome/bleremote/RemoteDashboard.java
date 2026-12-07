package com.smarthome.bleremote;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.ClipDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.InsetDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.os.Bundle;
import android.text.Layout;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.util.function.IntConsumer;

final class RemoteDashboard extends LinearLayout {
    static final int BACKGROUND = 0xFF0F172A;
    static final int FOOTER = 0xFF131D30;
    static final int AMBER = 0xFFF9BF5A;
    static final int CYAN = 0xFF7DD3FC;
    static final int GREEN = 0xFF6EE7B7;

    private static final int CARD = 0xFF1B263A;
    private static final int BORDER = 0xFF2B3A50;
    private static final int CONTROL = 0xFF26334A;
    private static final int TEXT = 0xFFF8FAFC;
    private static final int MUTED = 0xFFABBACE;
    private static final int VIOLET = 0xFFC4B5FD;
    private static final int ROSE = 0xFFFFA8B3;
    private static final int GREEN_SURFACE = 0xFF153332;
    private static final int AMBER_SURFACE = 0xFF3A3025;
    private static final int VIOLET_SURFACE = 0xFF312948;
    private static final int CYAN_SURFACE = 0xFF1A334A;
    private static final int ROSE_SURFACE = 0xFF3D283A;
    private static final Typeface MEDIUM = Typeface.create("sans-serif-medium", Typeface.NORMAL);

    interface Actions {
        void setRelay(int relay, boolean on);
        void setPwm(int duty);
        void setServo(int angle);
        void allOff();
        void getStatus();
        void resend();
        void requestBluetoothAccess();
    }

    enum BleStatus {
        READY("Sẵn sàng", GREEN, GREEN_SURFACE),
        STARTING("Đang chuẩn bị", AMBER, AMBER_SURFACE),
        BROADCASTING("Đang phát", AMBER, AMBER_SURFACE),
        SENT("Đã phát", GREEN, GREEN_SURFACE),
        PERMISSION("Thiếu quyền", AMBER, AMBER_SURFACE),
        DISABLED("Bluetooth tắt", AMBER, AMBER_SURFACE),
        UNSUPPORTED("BLE không khả dụng", ROSE, ROSE_SURFACE),
        ERROR("Lỗi BLE", ROSE, ROSE_SURFACE);

        final String label;
        final int color;
        final int surface;

        BleStatus(String label, int color, int surface) {
            this.label = label;
            this.color = color;
            this.surface = surface;
        }
    }

    private final TextView bleBadge;
    private final TextView bleNotice;
    private final Button bluetoothAction;
    private final Button debugButton;
    private final LinearLayout debugPanel;
    private final Button hexToggle;
    private final LinearLayout hexDetails;
    private final TextView packetEmpty;
    private final LinearLayout packetData;
    private final TextView packetCommand;
    private final TextView bleHex;
    private final TextView uartHex;
    private final Button resend;
    private final RelayTile relay1;
    private final RelayTile relay2;
    private final LevelCard pwm;
    private final LevelCard servo;
    private boolean debugEnabled;
    private boolean hexExpanded;

    RemoteDashboard(Context context, Actions actions, Bundle state) {
        super(context);
        setOrientation(VERTICAL);
        setBackgroundColor(BACKGROUND);

        ScrollView scroll = new ScrollView(context);
        scroll.setClipToPadding(false);
        scroll.setVerticalScrollBarEnabled(false);
        addView(scroll, new LayoutParams(LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout body = column();
        body.setPadding(dp(18), dp(16), dp(18), dp(16));
        scroll.addView(body);

        LinearLayout header = row();
        ImageView logo = new ImageView(context);
        logo.setImageResource(R.drawable.ic_launcher);
        header.addView(logo, new LayoutParams(dp(46), dp(46)));

        LinearLayout brand = column();
        brand.addView(heading("SmartHome", 24, TEXT));
        brand.addView(text("BLE Remote", 13, MUTED, Typeface.DEFAULT));
        addWeighted(header, brand, 8, 8);

        bleBadge = text("", 12, GREEN, MEDIUM);
        bleBadge.setGravity(Gravity.CENTER_VERTICAL);
        bleBadge.setMaxWidth(dp(132));
        bleBadge.setPadding(dp(10), dp(7), dp(10), dp(7));
        bleBadge.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        header.addView(bleBadge);
        addBlock(body, header, 0);

        bleNotice = text("", 13, MUTED, Typeface.DEFAULT);
        bleNotice.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        addBlock(body, bleNotice, 8);
        bluetoothAction = button("", R.drawable.ic_remote_bluetooth, AMBER, AMBER_SURFACE);
        bluetoothAction.setOnClickListener(v -> actions.requestBluetoothAccess());
        addBlock(body, bluetoothAction, 8);

        LinearLayout deviceHeader = row();
        addWeighted(deviceHeader, heading("Thiết bị", 18, TEXT), 0, 8);
        debugButton = button("Debug", R.drawable.ic_remote_code, CYAN, CYAN_SURFACE);
        debugButton.setOnClickListener(v -> setDebugEnabled(!debugEnabled));
        deviceHeader.addView(debugButton, new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT));
        addBlock(body, deviceHeader, 10);

        debugPanel = card(12);
        addBlock(debugPanel, text("BLE Adv → ESP32 → STM32F103RCT6", 12, MUTED, Typeface.MONOSPACE), 0);
        hexToggle = button("", 0, CYAN, CYAN_SURFACE);
        hexToggle.setOnClickListener(v -> setHexExpanded(!hexExpanded));
        addBlock(debugPanel, hexToggle, 6);

        hexDetails = column();
        packetEmpty = text("Chưa phát gói BLE.", 13, MUTED, Typeface.DEFAULT);
        addBlock(hexDetails, packetEmpty, 6);
        packetData = column();
        packetData.setVisibility(GONE);
        packetCommand = text("", 12, MUTED, Typeface.MONOSPACE);
        addBlock(packetData, packetCommand, 4);
        addBlock(packetData, text("BLE · Company ID 0xFFFF", 12, MUTED, MEDIUM), 10);
        bleHex = packetBytes(CYAN);
        addBlock(packetData, bleHex, 4);
        addBlock(packetData, text("UART Fig.13 · Khung dự kiến", 12, MUTED, MEDIUM), 10);
        uartHex = packetBytes(TEXT);
        addBlock(packetData, uartHex, 4);
        addBlock(hexDetails, packetData, 0);
        addBlock(debugPanel, hexDetails, 0);

        resend = button("Gửi lại lệnh gần nhất", R.drawable.ic_remote_repeat, TEXT, CONTROL);
        resend.setOnClickListener(v -> actions.resend());
        setResendAvailable(false);
        addBlock(debugPanel, resend, 6);
        addBlock(body, debugPanel, 0);

        LinearLayout relays = row();
        relays.setGravity(Gravity.TOP);
        relay1 = new RelayTile("Relay 1", "PC0 · PA8", 1, actions);
        relay2 = new RelayTile("Relay 2", "PC1 · PD2", 2, actions);
        addWeighted(relays, relay1, 0, 5);
        addWeighted(relays, relay2, 5, 0);
        addBlock(body, relays, 4);

        pwm = new LevelCard("Độ sáng / Quạt", "PWM · 1 kHz", "PB0 · TIM3_CH3", "%",
                R.drawable.ic_remote_sun, AMBER, AMBER_SURFACE, new int[]{0, 25, 50, 75, 100},
                actions::setPwm);
        servo = new LevelCard("Góc Servo", "SG90 · 50 Hz", "PB6 · TIM4_CH1", "°",
                R.drawable.ic_remote_servo, VIOLET, VIOLET_SURFACE, new int[]{0, 45, 90, 135, 180},
                actions::setServo);
        addBlock(body, pwm, 10);
        addBlock(body, servo, 10);
        addBlock(body, text("Các mức đặt hiển thị theo lệnh từ điện thoại.", 12, MUTED, Typeface.DEFAULT), 10);

        View divider = new View(context);
        divider.setBackgroundColor(BORDER);
        addView(divider, new LayoutParams(LayoutParams.MATCH_PARENT, dp(1)));
        LinearLayout footer = column();
        footer.setPadding(dp(18), dp(10), dp(18), dp(10));
        footer.setBackgroundColor(FOOTER);
        addBlock(footer, heading("Lệnh hệ thống", 12, MUTED), 0);
        LinearLayout commandRow = row();
        Button off = button("Tắt tất cả", R.drawable.ic_remote_power, ROSE, ROSE_SURFACE);
        off.setOnClickListener(v -> actions.allOff());
        Button status = button("Hỏi trạng thái", R.drawable.ic_remote_refresh, CYAN, CYAN_SURFACE);
        status.setOnClickListener(v -> actions.getStatus());
        addWeighted(commandRow, off, 0, 5);
        addWeighted(commandRow, status, 5, 0);
        addBlock(footer, commandRow, 4);
        addBlock(this, footer, 0);

        setBleStatus(BleStatus.READY, null, null);
        setDebugEnabled(state != null && state.getBoolean("debugEnabled"));
        setHexExpanded(state != null && state.getBoolean("hexExpanded"));
    }

    void saveState(Bundle state) {
        state.putBoolean("debugEnabled", debugEnabled);
        state.putBoolean("hexExpanded", hexExpanded);
    }

    void setBleStatus(BleStatus status, String notice, String actionLabel) {
        bleBadge.setText(status.label);
        bleBadge.setContentDescription("Bluetooth · " + status.label);
        bleBadge.setTextColor(status.color);
        bleBadge.setBackground(rounded(status.surface, 20, 0));
        GradientDrawable dot = rounded(status.color, 8, 0);
        dot.setBounds(0, 0, dp(6), dp(6));
        bleBadge.setCompoundDrawablesRelative(dot, null, null, null);
        bleBadge.setCompoundDrawablePadding(dp(6));
        bleNotice.setText(notice);
        bleNotice.setVisibility(notice != null ? VISIBLE : GONE);
        bluetoothAction.setText(actionLabel);
        bluetoothAction.setVisibility(actionLabel != null ? VISIBLE : GONE);
    }

    void setRelayMask(int mask) {
        relay1.showState((mask & 1) != 0);
        relay2.showState((mask & 2) != 0);
    }

    void showPwm(int duty) {
        pwm.showValue(duty);
    }

    void showServo(int angle) {
        servo.showValue(angle);
    }

    void setResendAvailable(boolean available) {
        resend.setEnabled(available);
        resend.setAlpha(available ? 1f : 0.55f);
    }

    void showPacket(String command, String ble, CharSequence uart) {
        packetEmpty.setVisibility(GONE);
        packetData.setVisibility(VISIBLE);
        packetCommand.setText(command);
        bleHex.setText(ble);
        uartHex.setText(uart);
    }

    private void setDebugEnabled(boolean enabled) {
        debugEnabled = enabled;
        debugButton.setText(debugEnabled ? "Tắt Debug" : "Debug");
        int visibility = debugEnabled ? VISIBLE : GONE;
        debugPanel.setVisibility(visibility);
        relay1.pins.setVisibility(visibility);
        relay2.pins.setVisibility(visibility);
        pwm.pins.setVisibility(visibility);
        servo.pins.setVisibility(visibility);
    }

    private void setHexExpanded(boolean expanded) {
        hexExpanded = expanded;
        hexToggle.setText(expanded ? "Thu gọn gói HEX" : "Mở gói HEX");
        hexToggle.setCompoundDrawablesRelative(null, null,
                icon(expanded ? R.drawable.ic_remote_chevron_up : R.drawable.ic_remote_chevron_down, CYAN, 18),
                null);
        hexDetails.setVisibility(expanded ? VISIBLE : GONE);
    }

    private final class RelayTile extends LinearLayout {
        private final String label;
        private final ImageView symbol;
        private final FrameLayout track;
        private final View thumb;
        private final TextView state;
        private final TextView pins;
        private boolean on;

        RelayTile(String label, String pinNames, int id, Actions actions) {
            super(RemoteDashboard.this.getContext());
            this.label = label;
            setOrientation(VERTICAL);
            setPadding(dp(12), dp(11), dp(12), dp(11));
            setFocusable(true);
            setOnClickListener(v -> actions.setRelay(id, !on));
            setAccessibilityDelegate(new View.AccessibilityDelegate() {
                @Override
                public void onInitializeAccessibilityNodeInfo(View host, AccessibilityNodeInfo info) {
                    super.onInitializeAccessibilityNodeInfo(host, info);
                    info.setClassName(Switch.class.getName());
                    info.setCheckable(true);
                    info.setChecked(on);
                    info.setContentDescription(label);
                }
            });

            LinearLayout top = row();
            top.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
            symbol = tileIcon(R.drawable.ic_remote_bulb, MUTED, CONTROL);
            top.addView(symbol, new LayoutParams(dp(36), dp(36)));
            addWeighted(top, new View(getContext()), 0, 0);
            track = new FrameLayout(getContext());
            thumb = new View(getContext());
            track.addView(thumb);
            top.addView(track, new LayoutParams(dp(37), dp(22)));
            addBlock(this, top, 0);

            TextView name = text(label, 16, TEXT, MEDIUM);
            name.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            addBlock(this, name, 8);
            state = text("", 12, MUTED, MEDIUM);
            state.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            addBlock(this, state, 2);
            pins = pinLabel(pinNames);
            addBlock(this, pins, 5);
            showState(false);
        }

        void showState(boolean enabled) {
            on = enabled;
            setContentDescription(label);
            setBackground(ripple(enabled ? GREEN_SURFACE : CARD, 16, enabled ? 0xFF37826D : BORDER));
            symbol.setImageTintList(ColorStateList.valueOf(enabled ? GREEN : MUTED));
            symbol.setBackground(rounded(enabled ? 0xFF214B43 : CONTROL, 10, 0));
            track.setBackground(rounded(enabled ? GREEN : CONTROL, 12, enabled ? 0 : 0xFF50617A));
            thumb.setBackground(rounded(enabled ? 0xFF134133 : MUTED, 9, 0));
            FrameLayout.LayoutParams thumbLp = new FrameLayout.LayoutParams(dp(14), dp(14),
                    Gravity.CENTER_VERTICAL | (enabled ? Gravity.END : Gravity.START));
            thumbLp.setMarginStart(dp(4));
            thumbLp.setMarginEnd(dp(4));
            thumb.setLayoutParams(thumbLp);
            state.setText(enabled ? "Bật" : "Tắt");
            state.setTextColor(enabled ? GREEN : MUTED);
        }
    }

    private final class LevelCard extends LinearLayout {
        private final SeekBar slider;
        private final TextView value;
        private final TextView pins;
        private final Button[] presetButtons;
        private final int[] presets;
        private final String unit;
        private boolean dragging;
        private boolean touchCancelled;
        private int committedValue;

        LevelCard(String title, String subtitle, String pinNames, String unit, int iconRes, int accent,
                  int accentSurface, int[] presets, IntConsumer onLevelChosen) {
            super(RemoteDashboard.this.getContext());
            this.presets = presets;
            this.unit = unit;
            this.presetButtons = new Button[presets.length];
            styleCard(this, 12);

            LinearLayout header = row();
            header.addView(tileIcon(iconRes, accent, accentSurface), new LayoutParams(dp(36), dp(36)));
            LinearLayout names = column();
            names.addView(heading(title, 16, TEXT));
            addBlock(names, text(subtitle, 12, MUTED, Typeface.DEFAULT), 2);
            addWeighted(header, names, 9, 8);
            value = text("", 29, accent, MEDIUM);
            value.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
            value.setFontFeatureSettings("tnum");
            value.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            header.addView(value);
            addBlock(this, header, 0);

            pins = pinLabel(pinNames);
            addBlock(this, pins, 5);

            slider = new SeekBar(getContext());
            slider.setContentDescription(title + (unit.equals("%") ? " (phần trăm)" : " (độ)"));
            slider.setMax(presets[presets.length - 1]);
            slider.setPadding(dp(10), 0, dp(10), 0);
            slider.setMinimumHeight(dp(48));
            styleSlider(slider, accent);
            addBlock(this, slider, 0);

            LinearLayout choices = row();
            for (int i = 0; i < presets.length; i++) {
                int preset = presets[i];
                Button option = button(preset + unit, 0, TEXT, CONTROL);
                option.setTextSize(12);
                option.setPadding(dp(2), 0, dp(2), 0);
                int[][] states = {{android.R.attr.state_selected}, {}};
                option.setTextColor(new ColorStateList(states, new int[]{accent, TEXT}));
                StateListDrawable face = new StateListDrawable();
                face.addState(states[0], ripple(accentSurface, 9, accent));
                face.addState(states[1], ripple(CONTROL, 9, 0));
                option.setBackground(new InsetDrawable(face, 0, dp(4), 0, dp(4)));
                option.setOnClickListener(v -> {
                    slider.setProgress(preset);
                    onLevelChosen.accept(preset);
                });
                presetButtons[i] = option;
                addWeighted(choices, option, 0, i == presets.length - 1 ? 0 : 5);
            }
            addBlock(this, choices, 0);

            slider.setOnTouchListener((view, event) -> {
                if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
                    touchCancelled = false;
                } else if (event.getActionMasked() == MotionEvent.ACTION_CANCEL) {
                    touchCancelled = true;
                }
                return false;
            });
            slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override
                public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                    showProgress(progress);
                    if (fromUser && !dragging) {
                        onLevelChosen.accept(progress);
                    }
                }

                @Override
                public void onStartTrackingTouch(SeekBar bar) {
                    dragging = true;
                }

                @Override
                public void onStopTrackingTouch(SeekBar bar) {
                    dragging = false;
                    if (touchCancelled) {
                        showValue(committedValue);
                    } else {
                        onLevelChosen.accept(bar.getProgress());
                    }
                }
            });
            showProgress(0);
        }

        void showValue(int progress) {
            committedValue = progress;
            if (!dragging) {
                slider.setProgress(progress);
            }
        }

        private void showProgress(int progress) {
            value.setText(progress + unit);
            for (int i = 0; i < presets.length; i++) {
                presetButtons[i].setSelected(progress == presets[i]);
            }
        }
    }

    private void styleSlider(SeekBar slider, int accent) {
        ClipDrawable fill = new ClipDrawable(rounded(accent, 4, 0), Gravity.LEFT, ClipDrawable.HORIZONTAL);
        LayerDrawable layers = new LayerDrawable(new Drawable[]{rounded(0xFF3B4A60, 4, 0), fill});
        layers.setId(0, android.R.id.background);
        layers.setId(1, android.R.id.progress);
        for (int i = 0; i < layers.getNumberOfLayers(); i++) {
            layers.setLayerHeight(i, dp(6));
            layers.setLayerGravity(i, Gravity.FILL_HORIZONTAL | Gravity.CENTER_VERTICAL);
        }
        slider.setProgressTintList(null);
        slider.setProgressBackgroundTintList(null);
        slider.setThumbTintList(null);
        slider.setProgressDrawable(layers);
        GradientDrawable thumb = rounded(accent, 10, 0);
        thumb.setSize(dp(20), dp(20));
        slider.setThumb(thumb);
        slider.setThumbOffset(dp(10));
        slider.setSplitTrack(false);
    }

    private TextView packetBytes(int color) {
        TextView bytes = text("", 13, color, Typeface.MONOSPACE);
        bytes.setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE);
        bytes.setTextIsSelectable(true);
        bytes.setPadding(dp(9), dp(7), dp(9), dp(7));
        bytes.setBackground(rounded(BACKGROUND, 8, 0));
        return bytes;
    }

    private TextView pinLabel(String label) {
        return text(label, 11, MUTED, Typeface.MONOSPACE);
    }

    private ImageView tileIcon(int resId, int color, int background) {
        ImageView icon = new ImageView(getContext());
        icon.setScaleType(ImageView.ScaleType.CENTER);
        icon.setImageDrawable(icon(resId, color, 20));
        icon.setBackground(rounded(background, 10, 0));
        icon.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        return icon;
    }

    private Drawable icon(int resId, int color, int size) {
        Drawable icon = getContext().getDrawable(resId).mutate();
        icon.setTint(color);
        icon.setBounds(0, 0, dp(size), dp(size));
        return icon;
    }

    private Button button(String label, int iconRes, int color, int background) {
        Button button = new Button(getContext());
        button.setAllCaps(false);
        button.setText(label);
        button.setTextColor(color);
        button.setTextSize(13);
        button.setTypeface(MEDIUM);
        button.setMinWidth(0);
        button.setMinimumWidth(0);
        button.setMinHeight(dp(48));
        button.setMinimumHeight(dp(48));
        button.setPadding(dp(9), dp(5), dp(9), dp(5));
        button.setGravity(Gravity.CENTER);
        button.setStateListAnimator(null);
        button.setBackgroundTintList(null);
        button.setBackground(new InsetDrawable(ripple(background, 11, 0), 0, dp(3), 0, dp(3)));
        if (iconRes != 0) {
            button.setCompoundDrawablesRelative(icon(iconRes, color, 17), null, null, null);
            button.setCompoundDrawablePadding(dp(5));
        }
        return button;
    }

    private TextView text(String label, float size, int color, Typeface typeface) {
        TextView text = new TextView(getContext());
        text.setText(label);
        text.setTextSize(size);
        text.setTextColor(color);
        text.setTypeface(typeface);
        return text;
    }

    private TextView heading(String label, float size, int color) {
        TextView text = text(label, size, color, MEDIUM);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            text.setAccessibilityHeading(true);
        }
        return text;
    }

    private LinearLayout row() {
        LinearLayout layout = new LinearLayout(getContext());
        layout.setOrientation(HORIZONTAL);
        layout.setGravity(Gravity.CENTER_VERTICAL);
        return layout;
    }

    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(getContext());
        layout.setOrientation(VERTICAL);
        return layout;
    }

    private LinearLayout card(int padding) {
        LinearLayout card = column();
        styleCard(card, padding);
        return card;
    }

    private void styleCard(LinearLayout card, int padding) {
        card.setOrientation(VERTICAL);
        card.setPadding(dp(padding), dp(padding), dp(padding), dp(padding));
        card.setBackground(rounded(CARD, 16, BORDER));
    }

    private void addBlock(LinearLayout parent, View item, int top) {
        LayoutParams lp = new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(top);
        parent.addView(item, lp);
    }

    private void addWeighted(LinearLayout row, View item, int start, int end) {
        LayoutParams lp = new LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
        lp.setMarginStart(dp(start));
        lp.setMarginEnd(dp(end));
        row.addView(item, lp);
    }

    private Drawable ripple(int fill, int radius, int border) {
        return new RippleDrawable(ColorStateList.valueOf(0x22FFFFFF), rounded(fill, radius, border), null);
    }

    private GradientDrawable rounded(int fill, int radius, int border) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill);
        drawable.setCornerRadius(dp(radius));
        if (border != 0) {
            drawable.setStroke(dp(1), border);
        }
        return drawable;
    }

    private int dp(int size) {
        return Math.round(size * getResources().getDisplayMetrics().density);
    }
}
