#include <Arduino.h>
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "LVGL_Driver.h"
#include "cat_frames.h"
#include "runner_frames.h"
extern const lv_img_dsc_t youtube_logo;
extern const lv_img_dsc_t claude_logo;

static lv_obj_t *screen_main;
static lv_obj_t *badge;
static lv_obj_t *title;
static lv_obj_t *status_label;
static lv_obj_t *mode_label;
static lv_obj_t *payload_label;

static lv_obj_t *panel_channel;
static lv_obj_t *panel_video;
static lv_obj_t *panel_sys;
static lv_obj_t *panel_cld;
static lv_obj_t *sm_lbl_cpu;
static lv_obj_t *sm_lbl_ram;
static lv_obj_t *sm_lbl_disk;
static lv_obj_t *sm_lbl_up;
static lv_obj_t *sm_cpu_val;
static lv_obj_t *sm_cpu_img;
static lv_obj_t *sm_ram_val;
static lv_obj_t *sm_disk_val;
static lv_obj_t *sm_up_val;
static lv_obj_t *sm_ram_bar;
static lv_obj_t *sm_disk_bar;
static lv_obj_t *sm_up_bar;
static lv_obj_t *cld_session_val;
static lv_obj_t *cld_reset_val;
static lv_obj_t *cld_week_val;
static lv_obj_t *cld_week_reset_val;
static lv_obj_t *cld_session_bar;
static lv_obj_t *cld_week_bar;
static int cld_session_view = 1; // 0=num, 1=bar
static int cld_week_view = 1;    // 0=num, 1=bar

static lv_obj_t *ch_views_val;
static lv_obj_t *ch_subs_val;

static lv_obj_t *vd_views_val;
static lv_obj_t *vd_likes_val;
static lv_obj_t *vd_comments_val;
static lv_obj_t *vd_thumb_img;
static lv_obj_t *vd_thumb_lbl;

static int view_mode = 1;
static int mode3_choice = 1;
static int current_screen = 0; // 0=YouTube, 1=Monitor, 2=Claude
static float sm_cpu_percent = 0.0f;
static float sm_ram_percent = 0.0f;
static float sm_disk_percent = 0.0f;
static int sm_up_seconds = 0;
static int sm_cpu_view = 0;   // 0=cat, 1=numeric
static int sm_ram_view = 0;   // 0=numeric, 1=bar
static int sm_disk_view = 0;  // 0=numeric, 1=bar
static int sm_up_view = 0;    // 0=numeric, 1=bar
static lv_color_t sm_metric_color = lv_color_white();
static int sm_cat_threshold = 2;
static unsigned long sm_last_cat_frame_ms = 0;
static uint8_t sm_cat_frame_idx = 0;
static int sm_runner_kind = 0; // 0=cat, 1=horse, 2=parrot

static const lv_img_dsc_t *CAT_IDLE_FRAME = &cat_idle_0;
static const lv_img_dsc_t *CAT_ACTIVE_FRAMES[] = {
  &cat_active_0, &cat_active_1, &cat_active_2, &cat_active_3, &cat_active_4
};
static const uint8_t CAT_ACTIVE_FRAMES_COUNT =
    (uint8_t)(sizeof(CAT_ACTIVE_FRAMES) / sizeof(CAT_ACTIVE_FRAMES[0]));
static const lv_img_dsc_t *HORSE_IDLE_FRAME = &horse_0;
static const lv_img_dsc_t *HORSE_ACTIVE_FRAMES[] = {
  &horse_0, &horse_1, &horse_2, &horse_3, &horse_4
};
static const uint8_t HORSE_ACTIVE_FRAMES_COUNT =
    (uint8_t)(sizeof(HORSE_ACTIVE_FRAMES) / sizeof(HORSE_ACTIVE_FRAMES[0]));
static const lv_img_dsc_t *PARROT_IDLE_FRAME = &parrot_0;
static const lv_img_dsc_t *PARROT_ACTIVE_FRAMES[] = {
  &parrot_0, &parrot_1, &parrot_2, &parrot_3, &parrot_4,
  &parrot_5, &parrot_6, &parrot_7, &parrot_8, &parrot_9
};
static const uint8_t PARROT_ACTIVE_FRAMES_COUNT =
    (uint8_t)(sizeof(PARROT_ACTIVE_FRAMES) / sizeof(PARROT_ACTIVE_FRAMES[0]));
static const lv_coord_t centered_y_channel = 62;
static const lv_coord_t centered_y_video = 54;

static char serial_buf[4096];
static size_t serial_len = 0;
static bool serial_overflow_drop = false;

static uint8_t thumb_buf[172 * 97 * 2];
static size_t thumb_expected = 0;
static size_t thumb_received = 0;
static bool thumb_ready = false;
static lv_img_dsc_t thumb_dsc;
static int thumb_w = 0;
static int thumb_h = 0;
static const int boot_btn_pin = 9;
static int boot_last_raw = HIGH;
static int boot_stable = HIGH;
static unsigned long boot_last_change_ms = 0;
static const unsigned long boot_debounce_ms = 35;
static unsigned long boot_press_start_ms = 0;
static bool boot_long_fired = false;
static const unsigned long boot_long_press_ms = 3000;
static bool sync_event_from_button = false;
static int display_rot180 = 0;
static unsigned long touch_last_action_ms = 0;
static const unsigned long touch_action_cooldown_ms = 180;
static bool touch_prev_pressed = false;
static lv_coord_t touch_start_x = 0;
static lv_coord_t touch_start_y = 0;
static unsigned long touch_press_start_ms = 0;

static void apply_sysmon_visuals();
static void update_sys_cat(bool force);
static void apply_visibility();

static const char *screen_id_str() {
  if (current_screen == 1) return "MON";
  if (current_screen == 2) return "CLD";
  return "YT";
}

static const char *cpu_view_token() {
  if (sm_cpu_view == 1) return "NUM";
  if (sm_runner_kind == 1) return "HORSE";
  if (sm_runner_kind == 2) return "PARROT";
  return "CAT";
}

static void emit_state_update(const char *src) {
  Serial.printf("STA;SCR=%s;MODE=%d;MODE3=%d;ROT=%d;CPUV=%s;SRC=%s\n",
                screen_id_str(),
                view_mode, mode3_choice, display_rot180, cpu_view_token(), src);
}

static bool touch_action_allowed() {
  unsigned long now = millis();
  if ((now - touch_last_action_ms) < touch_action_cooldown_ms) return false;
  touch_last_action_ms = now;
  return true;
}

static void apply_short_action_like_button() {
  if (current_screen == 0) {
    view_mode++;
    if (view_mode > 2) view_mode = 1;
    char tbuf[24];
    snprintf(tbuf, sizeof(tbuf), "Modo: %d", view_mode);
    lv_label_set_text(mode_label, tbuf);
    sync_event_from_button = true;
    emit_state_update("BTN");
    apply_visibility();
    return;
  }
  if (current_screen == 1) {
    sm_cpu_view = 0;
    if (sm_cpu_img) lv_obj_add_flag(sm_cpu_img, LV_OBJ_FLAG_HIDDEN);
    sm_runner_kind = (sm_runner_kind + 1) % 3;
    sm_cat_frame_idx = 0;
    sm_last_cat_frame_ms = 0;
    apply_sysmon_visuals();
    update_sys_cat(true);
    sync_event_from_button = true;
    emit_state_update("BTN");
  }
}

static void change_screen_by_swipe(bool to_right) {
  if (to_right) current_screen = (current_screen + 2) % 3;
  else current_screen = (current_screen + 1) % 3;
  sync_event_from_button = true;
  emit_state_update("BTN");
  apply_visibility();
}

static void on_touch_tap(lv_event_t *e) {
  (void)e;
  if (!touch_action_allowed()) return;
  apply_short_action_like_button();
}

static void on_touch_gesture(lv_event_t *e) {
  if (!touch_action_allowed()) return;
  lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
  if (dir == LV_DIR_LEFT) {
    change_screen_by_swipe(false);
  } else if (dir == LV_DIR_RIGHT) {
    change_screen_by_swipe(true);
  }
}

static void handle_touch_input() {
  lv_coord_t x = 0;
  lv_coord_t y = 0;
  bool pressed = false;
  if (!Lvgl_GetTouchPoint(&x, &y, &pressed)) return;

  if (pressed && !touch_prev_pressed) {
    touch_start_x = x;
    touch_start_y = y;
    touch_press_start_ms = millis();
  } else if (!pressed && touch_prev_pressed) {
    int dx = (int)x - (int)touch_start_x;
    int dy = (int)y - (int)touch_start_y;
    int adx = abs(dx);
    int ady = abs(dy);
    unsigned long press_ms = millis() - touch_press_start_ms;

    if (adx >= 36 && adx > (ady + 10)) {
      if (touch_action_allowed()) change_screen_by_swipe(dx < 0);
    } else if (press_ms <= 350 && adx <= 12 && ady <= 12) {
      if (touch_action_allowed()) apply_short_action_like_button();
    }
  }
  touch_prev_pressed = pressed;
}

static void set_text_num(lv_obj_t *obj, long value) {
  char tmp[24];
  snprintf(tmp, sizeof(tmp), "%ld", value);
  lv_label_set_text(obj, tmp);
}

static void set_text_channel_views_k(lv_obj_t *obj, long value) {
  char tmp[24];
  if (value >= 1000) {
    float v = (float)value / 1000.0f;
    snprintf(tmp, sizeof(tmp), "%.1f K", v);
  } else {
    snprintf(tmp, sizeof(tmp), "%ld", value);
  }
  lv_label_set_text(obj, tmp);
}

static long extract_long(const char *line, const char *key, long fallback) {
  const char *pos = strstr(line, key);
  if (!pos) return fallback;
  pos += strlen(key);
  return strtol(pos, nullptr, 10);
}

static int extract_int(const char *line, const char *key, int fallback) {
  return (int)extract_long(line, key, fallback);
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

static size_t decode_hex_bytes(const char *hex, uint8_t *out, size_t out_max) {
  size_t n = 0;
  while (hex[0] && hex[1] && n < out_max) {
    int hi = hex_nibble(hex[0]);
    int lo = hex_nibble(hex[1]);
    if (hi < 0 || lo < 0) break;
    out[n++] = (uint8_t)((hi << 4) | lo);
    hex += 2;
  }
  return n;
}

static void swap_rgb565_bytes(uint8_t *buf, size_t n) {
  for (size_t i = 0; i + 1 < n; i += 2) {
    uint8_t t = buf[i];
    buf[i] = buf[i + 1];
    buf[i + 1] = t;
  }
}

static void set_text_str(lv_obj_t *obj, const char *value) {
  if (!obj || !value) return;
  lv_label_set_text(obj, value);
}

static lv_color_t parse_hex_color(const char *hex, lv_color_t fallback) {
  if (!hex) return fallback;
  if (hex[0] != '#') return fallback;
  if (strlen(hex) != 7) return fallback;
  char *endp = nullptr;
  unsigned long v = strtoul(hex + 1, &endp, 16);
  if (endp == nullptr || *endp != '\0') return fallback;
  return lv_color_hex((uint32_t)v);
}

static int parse_uptime_seconds(const char *uptime) {
  if (!uptime) return 0;
  int dd = 0, hh = 0, mm = 0, ss = 0;
  if (sscanf(uptime, "%d:%d:%d:%d", &dd, &hh, &mm, &ss) != 4) return 0;
  if (dd < 0) dd = 0;
  if (hh < 0) hh = 0;
  if (mm < 0) mm = 0;
  if (ss < 0) ss = 0;
  return (dd * 86400) + (hh * 3600) + (mm * 60) + ss;
}

static void apply_sysmon_visuals() {
  if (!sm_cpu_img || !sm_cpu_val || !sm_ram_val || !sm_disk_val || !sm_up_val ||
      !sm_ram_bar || !sm_disk_bar || !sm_up_bar) {
    return;
  }

  lv_obj_set_style_text_color(sm_cpu_val, sm_metric_color, 0);
  lv_obj_set_style_text_color(sm_ram_val, sm_metric_color, 0);
  lv_obj_set_style_text_color(sm_disk_val, sm_metric_color, 0);
  lv_obj_set_style_text_color(sm_up_val, sm_metric_color, 0);

  lv_obj_set_style_bg_color(sm_ram_bar, sm_metric_color, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sm_disk_bar, sm_metric_color, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sm_up_bar, sm_metric_color, LV_PART_INDICATOR);
  lv_obj_set_style_border_color(sm_ram_bar, sm_metric_color, LV_PART_MAIN);
  lv_obj_set_style_border_color(sm_disk_bar, sm_metric_color, LV_PART_MAIN);
  lv_obj_set_style_border_color(sm_up_bar, sm_metric_color, LV_PART_MAIN);

  if (sm_cpu_view == 0) {
    lv_obj_clear_flag(sm_cpu_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sm_cpu_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_img_recolor(sm_cpu_img, lv_color_white(), 0);
    lv_obj_set_style_img_recolor_opa(sm_cpu_img, LV_OPA_COVER, 0);
    if (sm_runner_kind == 1) lv_img_set_zoom(sm_cpu_img, 637);
    else if (sm_runner_kind == 2) lv_img_set_zoom(sm_cpu_img, 507);
    else lv_img_set_zoom(sm_cpu_img, 390);
    lv_obj_align(sm_cpu_img, LV_ALIGN_TOP_MID, 0, 42);
  } else {
    lv_obj_add_flag(sm_cpu_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sm_cpu_val, LV_OBJ_FLAG_HIDDEN);
  }

  if (sm_ram_view == 0) {
    lv_obj_clear_flag(sm_ram_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sm_ram_bar, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(sm_ram_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sm_ram_bar, LV_OBJ_FLAG_HIDDEN);
  }

  if (sm_disk_view == 0) {
    lv_obj_clear_flag(sm_disk_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sm_disk_bar, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(sm_disk_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sm_disk_bar, LV_OBJ_FLAG_HIDDEN);
  }

  if (sm_up_view == 0) {
    lv_obj_clear_flag(sm_up_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(sm_up_bar, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(sm_up_val, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(sm_up_bar, LV_OBJ_FLAG_HIDDEN);
  }

  int ram_v = (int)roundf(sm_ram_percent);
  int disk_v = (int)roundf(sm_disk_percent);
  int up_v = (sm_up_seconds % 86400) * 100 / 86400;
  if (ram_v < 0) ram_v = 0; if (ram_v > 100) ram_v = 100;
  if (disk_v < 0) disk_v = 0; if (disk_v > 100) disk_v = 100;
  if (up_v < 0) up_v = 0; if (up_v > 100) up_v = 100;
  lv_bar_set_value(sm_ram_bar, ram_v, LV_ANIM_ON);
  lv_bar_set_value(sm_disk_bar, disk_v, LV_ANIM_ON);
  lv_bar_set_value(sm_up_bar, up_v, LV_ANIM_ON);
}

static uint32_t get_runner_animation_interval_ms(float cpu_percent_value, uint8_t frame_count) {
  float cpu = cpu_percent_value;
  if (cpu < 0.0f) cpu = 0.0f;
  if (cpu > 100.0f) cpu = 100.0f;
  if (frame_count == 0) frame_count = 1;

  const float cpu_norm = cpu / 100.0f;
  float ms = ((25.0f / sqrtf(cpu_norm * 100.0f + 30.0f)) - 2.0f) * 1000.0f /
             (float)frame_count;
  ms *= 0.45f;
  if (ms < 25.0f) ms = 25.0f;
  if (ms > 2000.0f) ms = 2000.0f;
  return (uint32_t)ceilf(ms);
}

static void update_sys_cat(bool force) {
  if (sm_cpu_img == nullptr) return;
  const lv_img_dsc_t *idle = CAT_IDLE_FRAME;
  const lv_img_dsc_t **active = CAT_ACTIVE_FRAMES;
  uint8_t active_count = CAT_ACTIVE_FRAMES_COUNT;
  if (sm_runner_kind == 1) {
    idle = HORSE_IDLE_FRAME;
    active = HORSE_ACTIVE_FRAMES;
    active_count = HORSE_ACTIVE_FRAMES_COUNT;
  } else if (sm_runner_kind == 2) {
    idle = PARROT_IDLE_FRAME;
    active = PARROT_ACTIVE_FRAMES;
    active_count = PARROT_ACTIVE_FRAMES_COUNT;
  }
  if (sm_cpu_percent <= (float)sm_cat_threshold) {
    sm_cat_frame_idx = 0;
    lv_img_set_src(sm_cpu_img, idle);
    return;
  }

  const uint32_t now = millis();
  const uint32_t interval = get_runner_animation_interval_ms(sm_cpu_percent, active_count);
  if (force || (now - sm_last_cat_frame_ms >= interval)) {
    sm_last_cat_frame_ms = now;
    if (!force) {
      sm_cat_frame_idx =
          (uint8_t)((sm_cat_frame_idx + 1) % active_count);
    }
    lv_img_set_src(sm_cpu_img, active[sm_cat_frame_idx]);
  }
}

static void apply_visibility() {
  if (current_screen == 1) {
    lv_obj_add_flag(panel_channel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(panel_video, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(vd_thumb_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mode_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(payload_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(panel_sys, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(panel_cld, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  if (current_screen == 2) {
    lv_obj_add_flag(panel_channel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(panel_video, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(vd_thumb_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(panel_sys, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(payload_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mode_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(title, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(panel_cld, LV_OBJ_FLAG_HIDDEN);
    return;
  }

  lv_obj_add_flag(panel_sys, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(panel_cld, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(payload_label, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(title, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(title, "YouTube");

  bool show_channel = true;
  bool show_video = true;

  if (view_mode == 2) {
    show_channel = false;
    show_video = true;
  }

  lv_obj_add_flag(panel_channel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(panel_video, LV_OBJ_FLAG_HIDDEN);

  if (show_channel) lv_obj_clear_flag(panel_channel, LV_OBJ_FLAG_HIDDEN);
  if (show_video) lv_obj_clear_flag(panel_video, LV_OBJ_FLAG_HIDDEN);

  if (view_mode == 1) {
    lv_obj_align(panel_channel, LV_ALIGN_TOP_LEFT, 8, 58);
    lv_obj_align(panel_video, LV_ALIGN_BOTTOM_LEFT, 8, -24);
  } else {
    lv_obj_align(panel_channel, LV_ALIGN_TOP_LEFT, 8, centered_y_channel);
    lv_obj_align(panel_video, LV_ALIGN_TOP_LEFT, 8, 56);
  }

  bool show_thumb_mode = (view_mode == 2);
  bool show_thumb_img = (show_thumb_mode && thumb_ready);
  if (show_thumb_img) {
    lv_obj_clear_flag(vd_thumb_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(vd_thumb_img, LV_OBJ_FLAG_HIDDEN);
    if (show_thumb_mode) {
      lv_obj_clear_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);
    }
  }

  // Keep YouTube header (badge + title) visible in both modes.
  lv_obj_clear_flag(badge, LV_OBJ_FLAG_HIDDEN);

  // Hide mode text on mode 1 and mode 2.
  if (view_mode == 1) {
    lv_obj_add_flag(mode_label, LV_OBJ_FLAG_HIDDEN);
  } else if (view_mode == 2) {
    lv_obj_add_flag(mode_label, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_clear_flag(mode_label, LV_OBJ_FLAG_HIDDEN);
  }

  // Ensure panel positions are committed before reading Y/H for thumbnail placement.
  lv_obj_update_layout(screen_main);

  // Thumbnail area: remaining space under the video card.
  lv_coord_t area_top = lv_obj_get_y(panel_video) + lv_obj_get_height(panel_video);
  lv_coord_t area_bottom = LV_VER_RES - 4;
  if (area_bottom < area_top) area_bottom = area_top;
  lv_coord_t area_h = area_bottom - area_top;

  lv_coord_t draw_w = (thumb_w > 0) ? (lv_coord_t)thumb_w : 172;
  lv_coord_t draw_h = (thumb_h > 0) ? (lv_coord_t)thumb_h : 97;
  lv_coord_t thumb_x = (LV_HOR_RES - draw_w) / 2;
  lv_coord_t thumb_y = area_top;
  lv_obj_set_pos(vd_thumb_img, thumb_x, thumb_y);

  // Center loading label in the same free area.
  lv_obj_set_width(vd_thumb_lbl, LV_HOR_RES);
  lv_obj_set_style_text_align(vd_thumb_lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(vd_thumb_lbl, 0, area_top + 4);
}

static lv_obj_t *make_stat_row(lv_obj_t *parent, const char *label, lv_coord_t y) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_set_size(row, lv_pct(100), 30);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_pos(row, 0, y);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);

  lv_obj_t *k = lv_label_create(row);
  char lbuf[24];
  snprintf(lbuf, sizeof(lbuf), "%s:", label);
  lv_label_set_text(k, lbuf);
  lv_obj_set_style_text_color(k, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(k, &lv_font_montserrat_16, 0);
  lv_obj_align(k, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t *v = lv_label_create(row);
  lv_label_set_text(v, "-");
  lv_obj_set_style_text_color(v, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(v, &lv_font_montserrat_20, 0);
  lv_obj_align(v, LV_ALIGN_RIGHT_MID, -4, 0);
  return v;
}

static void build_ui() {
  screen_main = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(screen_main, lv_color_hex(0x0F0F0F), 0);
  lv_obj_set_style_border_width(screen_main, 0, 0);
  lv_obj_set_style_pad_all(screen_main, 0, 0);

  badge = lv_obj_create(screen_main);
  lv_obj_set_size(badge, 52, 52);
  lv_obj_align(badge, LV_ALIGN_TOP_LEFT, 4, 0);
  lv_obj_set_style_bg_opa(badge, LV_OPA_TRANSP, 0);
  lv_obj_set_style_radius(badge, 0, 0);
  lv_obj_set_style_border_width(badge, 0, 0);
  lv_obj_set_style_pad_all(badge, 0, 0);

  lv_obj_t *yt = lv_img_create(badge);
  lv_img_set_src(yt, &youtube_logo);
  lv_img_set_zoom(yt, 307);
  lv_obj_center(yt);

  title = lv_label_create(screen_main);
  lv_label_set_text(title, "YouTube");
  lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
  lv_obj_align(title, LV_ALIGN_TOP_LEFT, 60, 16);

  mode_label = lv_label_create(screen_main);
  lv_label_set_text(mode_label, "Modo: 1");
  lv_obj_set_style_text_color(mode_label, lv_color_hex(0xFF4D4D), 0);
  lv_obj_set_style_text_font(mode_label, &lv_font_montserrat_12, 0);
  lv_obj_align(mode_label, LV_ALIGN_TOP_RIGHT, -6, 12);

  status_label = lv_label_create(screen_main);
  lv_label_set_text(status_label, "");
  lv_obj_set_style_text_color(status_label, lv_color_hex(0xCCCCCC), 0);
  lv_obj_set_style_text_font(status_label, &lv_font_montserrat_10, 0);
  lv_obj_align(status_label, LV_ALIGN_TOP_LEFT, 8, 42);
  lv_obj_add_flag(status_label, LV_OBJ_FLAG_HIDDEN);

  panel_channel = lv_obj_create(screen_main);
  lv_obj_set_size(panel_channel, LV_HOR_RES - 16, 116);
  lv_obj_align(panel_channel, LV_ALIGN_TOP_LEFT, 8, 58);
  lv_obj_set_style_bg_color(panel_channel, lv_color_hex(0x1A1A1A), 0);
  lv_obj_set_style_border_color(panel_channel, lv_color_hex(0xFF0000), 0);
  lv_obj_set_style_border_width(panel_channel, 2, 0);
  lv_obj_set_style_radius(panel_channel, 10, 0);
  lv_obj_set_style_pad_all(panel_channel, 8, 0);
  lv_obj_clear_flag(panel_channel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(panel_channel, LV_SCROLLBAR_MODE_OFF);

  lv_obj_t *ch_title = lv_label_create(panel_channel);
  lv_label_set_text(ch_title, "Canal");
  lv_obj_set_style_text_color(ch_title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(ch_title, &lv_font_montserrat_14, 0);
  lv_obj_align(ch_title, LV_ALIGN_TOP_MID, 0, 0);

  ch_views_val = make_stat_row(panel_channel, "Views", 30);
  ch_subs_val = make_stat_row(panel_channel, "Subs.", 64);

  panel_video = lv_obj_create(screen_main);
  lv_obj_set_size(panel_video, LV_HOR_RES - 16, 132);
  lv_obj_align(panel_video, LV_ALIGN_BOTTOM_LEFT, 8, -24);
  lv_obj_set_style_bg_color(panel_video, lv_color_hex(0x1A1A1A), 0);
  lv_obj_set_style_border_color(panel_video, lv_color_hex(0xFF0000), 0);
  lv_obj_set_style_border_width(panel_video, 2, 0);
  lv_obj_set_style_radius(panel_video, 10, 0);
  lv_obj_set_style_pad_all(panel_video, 8, 0);
  lv_obj_clear_flag(panel_video, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(panel_video, LV_SCROLLBAR_MODE_OFF);

  lv_obj_t *vd_title = lv_label_create(panel_video);
  lv_label_set_text(vd_title, "Video");
  lv_obj_set_style_text_color(vd_title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(vd_title, &lv_font_montserrat_14, 0);
  lv_obj_align(vd_title, LV_ALIGN_TOP_MID, 0, 0);

  vd_views_val = make_stat_row(panel_video, "Views", 24);
  vd_likes_val = make_stat_row(panel_video, "Likes", 56);
  vd_comments_val = make_stat_row(panel_video, "Comm.", 88);

  vd_thumb_img = lv_img_create(screen_main);
  lv_obj_set_pos(vd_thumb_img, (LV_HOR_RES - 96) / 2, 154);
  lv_obj_add_flag(vd_thumb_img, LV_OBJ_FLAG_HIDDEN);

  vd_thumb_lbl = lv_label_create(screen_main);
  lv_label_set_text(vd_thumb_lbl, "Cargando...");
  lv_obj_set_style_text_color(vd_thumb_lbl, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(vd_thumb_lbl, &lv_font_montserrat_12, 0);
  lv_obj_set_width(vd_thumb_lbl, LV_HOR_RES);
  lv_obj_set_style_text_align(vd_thumb_lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(vd_thumb_lbl, 0, 172);
  lv_obj_add_flag(vd_thumb_lbl, LV_OBJ_FLAG_HIDDEN);

  payload_label = lv_label_create(screen_main);
  lv_label_set_text(payload_label, "");
  lv_obj_set_style_text_color(payload_label, lv_color_hex(0xAAAAAA), 0);
  lv_obj_set_style_text_font(payload_label, &lv_font_montserrat_10, 0);
  lv_obj_align(payload_label, LV_ALIGN_BOTTOM_LEFT, 8, -6);

  panel_sys = lv_obj_create(screen_main);
  lv_obj_set_size(panel_sys, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(panel_sys, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(panel_sys, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(panel_sys, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(panel_sys, 0, 0);
  lv_obj_set_style_radius(panel_sys, 0, 0);
  lv_obj_set_style_pad_all(panel_sys, 0, 0);
  lv_obj_clear_flag(panel_sys, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(panel_sys, LV_SCROLLBAR_MODE_OFF);

  const lv_coord_t w = LV_HOR_RES;
  const lv_coord_t left = 10;
  const lv_coord_t top = 14;
  const lv_coord_t block_h = 76;
  const lv_coord_t label_y = 0;
  const lv_coord_t value_y = 22;
  const lv_color_t matrix_green = lv_color_hex(0x00FF41);

  sm_lbl_cpu = lv_label_create(panel_sys);
  sm_lbl_ram = lv_label_create(panel_sys);
  sm_lbl_disk = lv_label_create(panel_sys);
  sm_lbl_up = lv_label_create(panel_sys);
  sm_cpu_val = lv_label_create(panel_sys);
  sm_cpu_img = lv_img_create(panel_sys);
  sm_ram_val = lv_label_create(panel_sys);
  sm_disk_val = lv_label_create(panel_sys);
  sm_up_val = lv_label_create(panel_sys);
  sm_ram_bar = lv_bar_create(panel_sys);
  sm_disk_bar = lv_bar_create(panel_sys);
  sm_up_bar = lv_bar_create(panel_sys);

  lv_obj_set_style_text_font(sm_lbl_cpu, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_font(sm_lbl_ram, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_font(sm_lbl_disk, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_font(sm_lbl_up, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_font(sm_cpu_val, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_font(sm_ram_val, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_font(sm_disk_val, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_font(sm_up_val, &lv_font_montserrat_20, 0);

  lv_obj_set_style_text_color(sm_lbl_cpu, matrix_green, 0);
  lv_obj_set_style_text_color(sm_lbl_ram, matrix_green, 0);
  lv_obj_set_style_text_color(sm_lbl_disk, matrix_green, 0);
  lv_obj_set_style_text_color(sm_lbl_up, matrix_green, 0);
  lv_obj_set_style_text_color(sm_cpu_val, lv_color_white(), 0);
  lv_obj_set_style_text_color(sm_ram_val, lv_color_white(), 0);
  lv_obj_set_style_text_color(sm_disk_val, lv_color_white(), 0);
  lv_obj_set_style_text_color(sm_up_val, lv_color_white(), 0);
  lv_obj_set_style_text_align(sm_ram_val, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_align(sm_disk_val, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_align(sm_up_val, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_set_width(sm_lbl_cpu, w - (2 * left));
  lv_obj_set_width(sm_lbl_ram, w - (2 * left));
  lv_obj_set_width(sm_lbl_disk, w - (2 * left));
  lv_obj_set_width(sm_lbl_up, w - (2 * left));
  lv_obj_set_width(sm_ram_val, w - (2 * left));
  lv_obj_set_width(sm_disk_val, w - (2 * left));
  lv_obj_set_width(sm_up_val, w - (2 * left));
  lv_obj_set_size(sm_ram_bar, w - (2 * left), 16);
  lv_obj_set_size(sm_disk_bar, w - (2 * left), 16);
  lv_obj_set_size(sm_up_bar, w - (2 * left), 16);
  lv_bar_set_range(sm_ram_bar, 0, 100);
  lv_bar_set_range(sm_disk_bar, 0, 100);
  lv_bar_set_range(sm_up_bar, 0, 100);
  lv_obj_set_style_bg_color(sm_ram_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_bg_color(sm_disk_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_bg_color(sm_up_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_bg_color(sm_ram_bar, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sm_disk_bar, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sm_up_bar, lv_color_white(), LV_PART_INDICATOR);
  lv_obj_set_style_radius(sm_ram_bar, 8, LV_PART_MAIN);
  lv_obj_set_style_radius(sm_disk_bar, 8, LV_PART_MAIN);
  lv_obj_set_style_radius(sm_up_bar, 8, LV_PART_MAIN);
  lv_obj_set_style_radius(sm_ram_bar, 8, LV_PART_INDICATOR);
  lv_obj_set_style_radius(sm_disk_bar, 8, LV_PART_INDICATOR);
  lv_obj_set_style_radius(sm_up_bar, 8, LV_PART_INDICATOR);
  lv_obj_set_style_border_width(sm_ram_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_border_width(sm_disk_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_border_width(sm_up_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_pad_all(sm_ram_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_pad_all(sm_disk_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_pad_all(sm_up_bar, 1, LV_PART_MAIN);

  lv_label_set_text(sm_lbl_cpu, "CPU%:");
  lv_label_set_text(sm_lbl_ram, "RAM%:");
  lv_label_set_text(sm_lbl_disk, "DISC%:");
  lv_label_set_text(sm_lbl_up, "UpTime:");
  lv_label_set_text(sm_cpu_val, "--.-%");
  lv_img_set_zoom(sm_cpu_img, 390);
  lv_img_set_src(sm_cpu_img, CAT_IDLE_FRAME);
  lv_label_set_text(sm_ram_val, "--.-%");
  lv_label_set_text(sm_disk_val, "--.-%");
  lv_label_set_text(sm_up_val, "000:00:00:00");

  lv_obj_align(sm_lbl_cpu, LV_ALIGN_TOP_LEFT, left, top + (0 * block_h) + label_y);
  lv_obj_align(sm_cpu_val, LV_ALIGN_TOP_LEFT, left + 54, top + (0 * block_h) + label_y);
  lv_obj_align(sm_cpu_img, LV_ALIGN_TOP_MID, 0, 42);
  lv_obj_align(sm_lbl_ram, LV_ALIGN_TOP_LEFT, left, top + (1 * block_h) + label_y + 8);
  lv_obj_align(sm_ram_val, LV_ALIGN_TOP_LEFT, left, top + (1 * block_h) + value_y + 8);
  lv_obj_align(sm_ram_bar, LV_ALIGN_TOP_LEFT, left, top + (1 * block_h) + 28);
  lv_obj_align(sm_lbl_disk, LV_ALIGN_TOP_LEFT, left, top + (2 * block_h) + label_y);
  lv_obj_align(sm_disk_val, LV_ALIGN_TOP_LEFT, left, top + (2 * block_h) + value_y);
  lv_obj_align(sm_disk_bar, LV_ALIGN_TOP_LEFT, left, top + (2 * block_h) + 20);
  lv_obj_align(sm_lbl_up, LV_ALIGN_TOP_LEFT, left, top + (3 * block_h) + label_y);
  lv_obj_align(sm_up_val, LV_ALIGN_TOP_LEFT, left, top + (3 * block_h) + value_y);
  lv_obj_align(sm_up_bar, LV_ALIGN_TOP_LEFT, left, top + (3 * block_h) + 20);
  lv_obj_add_flag(sm_ram_bar, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(sm_disk_bar, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(sm_up_bar, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(panel_sys, LV_OBJ_FLAG_HIDDEN);
  apply_sysmon_visuals();

  panel_cld = lv_obj_create(screen_main);
  lv_obj_set_size(panel_cld, LV_HOR_RES, LV_VER_RES);
  lv_obj_align(panel_cld, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(panel_cld, lv_color_hex(0x1A1A1A), 0);
  lv_obj_set_style_border_width(panel_cld, 0, 0);
  lv_obj_set_style_radius(panel_cld, 0, 0);
  lv_obj_set_style_pad_all(panel_cld, 8, 0);
  lv_obj_clear_flag(panel_cld, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(panel_cld, LV_SCROLLBAR_MODE_OFF);

  lv_obj_t *cld_logo = lv_img_create(panel_cld);
  lv_img_set_src(cld_logo, &claude_logo);
  lv_img_set_zoom(cld_logo, 224);
  lv_obj_align(cld_logo, LV_ALIGN_TOP_MID, 0, 4);

  lv_obj_t *cld_l1 = lv_label_create(panel_cld);
  lv_obj_t *cld_l2 = lv_label_create(panel_cld);
  lv_obj_t *cld_l3 = lv_label_create(panel_cld);
  lv_obj_t *cld_l4 = lv_label_create(panel_cld);
  lv_label_set_text(cld_l1, "Sesion:");
  lv_label_set_text(cld_l2, "Reset sesion:");
  lv_label_set_text(cld_l3, "Semanal:");
  lv_label_set_text(cld_l4, "Reset semanal:");
  lv_obj_set_style_text_font(cld_l1, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_font(cld_l2, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_font(cld_l3, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_font(cld_l4, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(cld_l1, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_l2, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_l3, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_l4, lv_color_hex(0xFFFFFF), 0);
  lv_obj_align(cld_l1, LV_ALIGN_TOP_LEFT, 0, 56);
  lv_obj_align(cld_l2, LV_ALIGN_TOP_LEFT, 0, 122);
  lv_obj_align(cld_l3, LV_ALIGN_TOP_LEFT, 0, 188);
  lv_obj_align(cld_l4, LV_ALIGN_TOP_LEFT, 0, 256);

  cld_session_val = lv_label_create(panel_cld);
  cld_reset_val = lv_label_create(panel_cld);
  cld_week_val = lv_label_create(panel_cld);
  cld_week_reset_val = lv_label_create(panel_cld);
  lv_label_set_text(cld_session_val, "--%");
  lv_label_set_text(cld_reset_val, "-- min");
  lv_label_set_text(cld_week_val, "--%");
  lv_label_set_text(cld_week_reset_val, "--");
  lv_obj_set_style_text_color(cld_session_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_reset_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_week_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_color(cld_week_reset_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(cld_session_val, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_font(cld_reset_val, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_font(cld_week_val, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_font(cld_week_reset_val, &lv_font_montserrat_16, 0);
  lv_obj_align(cld_session_val, LV_ALIGN_TOP_LEFT, 0, 78);
  lv_obj_align(cld_reset_val, LV_ALIGN_TOP_LEFT, 0, 140);
  lv_obj_align(cld_week_val, LV_ALIGN_TOP_LEFT, 0, 208);
  lv_obj_align(cld_week_reset_val, LV_ALIGN_TOP_LEFT, 0, 274);

  cld_session_bar = lv_bar_create(panel_cld);
  cld_week_bar = lv_bar_create(panel_cld);
  lv_obj_set_size(cld_session_bar, LV_HOR_RES - 16, 16);
  lv_obj_set_size(cld_week_bar, LV_HOR_RES - 16, 16);
  lv_bar_set_range(cld_session_bar, 0, 100);
  lv_bar_set_range(cld_week_bar, 0, 100);
  lv_obj_set_style_bg_color(cld_session_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_bg_color(cld_week_bar, lv_color_hex(0x2A2A2A), LV_PART_MAIN);
  lv_obj_set_style_bg_color(cld_session_bar, lv_color_hex(0xD97706), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(cld_week_bar, lv_color_hex(0xD97706), LV_PART_INDICATOR);
  lv_obj_set_style_border_color(cld_session_bar, lv_color_hex(0xD97706), LV_PART_MAIN);
  lv_obj_set_style_border_color(cld_week_bar, lv_color_hex(0xD97706), LV_PART_MAIN);
  lv_obj_set_style_border_width(cld_session_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_border_width(cld_week_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_pad_all(cld_session_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_pad_all(cld_week_bar, 1, LV_PART_MAIN);
  lv_obj_set_style_radius(cld_session_bar, 8, LV_PART_MAIN);
  lv_obj_set_style_radius(cld_week_bar, 8, LV_PART_MAIN);
  lv_obj_set_style_radius(cld_session_bar, 8, LV_PART_INDICATOR);
  lv_obj_set_style_radius(cld_week_bar, 8, LV_PART_INDICATOR);
  lv_obj_align(cld_session_bar, LV_ALIGN_TOP_LEFT, 0, 80);
  lv_obj_align(cld_week_bar, LV_ALIGN_TOP_LEFT, 0, 212);
  lv_obj_add_flag(cld_session_val, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(cld_week_val, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(panel_cld, LV_OBJ_FLAG_HIDDEN);

  lv_scr_load(screen_main);
  apply_visibility();
}

static void handle_thumb_line(char *line) {
  if (strncmp(line, "THMS;", 5) == 0) {
    int w = extract_int(line, "W=", 0);
    int h = extract_int(line, "H=", 0);
    int n = extract_int(line, "N=", 0);
    if (w > 0 && h > 0 && w <= 172 && h <= 97 && n > 0 && n <= (int)sizeof(thumb_buf) && n == (w * h * 2)) {
      thumb_expected = (size_t)n;
      thumb_received = 0;
      thumb_ready = false;
      thumb_w = w;
      thumb_h = h;
      lv_label_set_text(vd_thumb_lbl, "Cargando...");
    }
    return;
  }

  if (strncmp(line, "THMD;", 5) == 0) {
    const char *p = strstr(line, "D=");
    if (!p || thumb_expected == 0) return;
    p += 2;
    if (thumb_received >= thumb_expected) return;
    size_t rem = thumb_expected - thumb_received;
    size_t got = decode_hex_bytes(p, thumb_buf + thumb_received, rem);
    thumb_received += got;
    return;
  }

  if (strncmp(line, "THME;", 5) == 0) {
    if (thumb_expected > 0 && thumb_received == thumb_expected) {
      thumb_dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
      thumb_dsc.header.always_zero = 0;
      thumb_dsc.header.reserved = 0;
      thumb_dsc.header.w = thumb_w;
      thumb_dsc.header.h = thumb_h;
      thumb_dsc.data_size = thumb_expected;
      thumb_dsc.data = thumb_buf;
      lv_img_set_src(vd_thumb_img, &thumb_dsc);
      lv_img_set_zoom(vd_thumb_img, 256);
      thumb_ready = true;
      apply_visibility();
    } else {
      lv_label_set_text(vd_thumb_lbl, "Cargando...");
    }
    thumb_expected = 0;
    thumb_received = 0;
  }
}

static void handle_serial_line(char *line) {
  if (strncmp(line, "QRY;", 4) == 0) {
    Serial.printf("STA;SCR=%s;MODE=%d;MODE3=%d;ROT=%d;CPUV=%s;SRC=%s\n",
                  screen_id_str(),
                  view_mode, mode3_choice, display_rot180, cpu_view_token(),
                  sync_event_from_button ? "BTN" : "IDLE");
    sync_event_from_button = false;
    return;
  }

  if (strncmp(line, "SCR;", 4) == 0) {
    if (strstr(line, "ID=MON")) current_screen = 1;
    if (strstr(line, "ID=CLD")) current_screen = 2;
    if (strstr(line, "ID=YT")) current_screen = 0;
    Serial.printf("STA;SCR=%s;MODE=%d;MODE3=%d;ROT=%d;CPUV=%s;SRC=AGT\n",
                  screen_id_str(),
                  view_mode, mode3_choice, display_rot180, cpu_view_token());
    sync_event_from_button = false;
    apply_visibility();
    return;
  }

  if (strncmp(line, "CFG;", 4) == 0) {
    int rot = extract_int(line, "ROT=", display_rot180);
    display_rot180 = rot ? 1 : 0;
    // Avoid residual fragments: clear panel before and after runtime rotation.
    LCD_ClearBlack();
    LCD_SetRotate180(display_rot180);
    LCD_ClearBlack();
    apply_visibility();
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    Serial.printf("STA;SCR=%s;MODE=%d;MODE3=%d;ROT=%d;CPUV=%s;SRC=AGT\n",
                  screen_id_str(),
                  view_mode, mode3_choice, display_rot180, cpu_view_token());
    return;
  }

  if (strncmp(line, "CLD;", 4) == 0) {
    int sp = extract_int(line, "SP=", -1);
    int sm = extract_int(line, "SM=", -1);
    int wp = extract_int(line, "WP=", -1);
    const char *spv = strstr(line, "SPV=");
    const char *wpv = strstr(line, "WPV=");
    const char *wr = strstr(line, "WR=");

    char b1[24], b2[24], b3[24], b4[96];
    if (sp >= 0) snprintf(b1, sizeof(b1), "%d%%", sp); else snprintf(b1, sizeof(b1), "--");
    if (sm >= 0) snprintf(b2, sizeof(b2), "%d min", sm); else snprintf(b2, sizeof(b2), "--");
    if (wp >= 0) snprintf(b3, sizeof(b3), "%d%%", wp); else snprintf(b3, sizeof(b3), "--");
    if (wr && strlen(wr) > 3) {
      const char *start = wr + 3;
      const char *end = strchr(start, ';');
      size_t n = end ? (size_t)(end - start) : strlen(start);
      if (n >= sizeof(b4)) n = sizeof(b4) - 1;
      memcpy(b4, start, n);
      b4[n] = '\0';
    } else {
      snprintf(b4, sizeof(b4), "--");
    }
    lv_label_set_text(cld_session_val, b1);
    lv_label_set_text(cld_reset_val, b2);
    lv_label_set_text(cld_week_val, b3);
    lv_label_set_text(cld_week_reset_val, b4);

    if (spv) cld_session_view = (strncmp(spv + 4, "BAR", 3) == 0) ? 1 : 0;
    if (wpv) cld_week_view = (strncmp(wpv + 4, "BAR", 3) == 0) ? 1 : 0;
    if (sp >= 0) {
      int v = sp; if (v < 0) v = 0; if (v > 100) v = 100;
      lv_bar_set_value(cld_session_bar, v, LV_ANIM_ON);
    }
    if (wp >= 0) {
      int v = wp; if (v < 0) v = 0; if (v > 100) v = 100;
      lv_bar_set_value(cld_week_bar, v, LV_ANIM_ON);
    }
    if (cld_session_view == 1) {
      lv_obj_add_flag(cld_session_val, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(cld_session_bar, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_clear_flag(cld_session_val, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(cld_session_bar, LV_OBJ_FLAG_HIDDEN);
    }
    if (cld_week_view == 1) {
      lv_obj_add_flag(cld_week_val, LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(cld_week_bar, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_clear_flag(cld_week_val, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(cld_week_bar, LV_OBJ_FLAG_HIDDEN);
    }
    return;
  }

  if (strncmp(line, "SYS;", 4) == 0) {
    char buf[256];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char *token = strtok(buf, ";");
    while (token != nullptr) {
      char *eq = strchr(token, '=');
      if (eq != nullptr) {
        *eq = '\0';
        const char *k = token;
        const char *v = eq + 1;
        if (strcmp(k, "CPU") == 0) {
          char tmp[24];
          strncpy(tmp, v, sizeof(tmp) - 1);
          tmp[sizeof(tmp) - 1] = '\0';
          size_t n = strlen(tmp);
          if (n > 0 && tmp[n - 1] == '%') tmp[n - 1] = '\0';
          sm_cpu_percent = strtof(tmp, nullptr);
          set_text_str(sm_cpu_val, v);
        } else if (strcmp(k, "RAM") == 0) {
          set_text_str(sm_ram_val, v);
          char tmp[24];
          strncpy(tmp, v, sizeof(tmp) - 1);
          tmp[sizeof(tmp) - 1] = '\0';
          size_t n = strlen(tmp);
          if (n > 0 && tmp[n - 1] == '%') tmp[n - 1] = '\0';
          sm_ram_percent = strtof(tmp, nullptr);
        } else if (strcmp(k, "DISC") == 0) {
          set_text_str(sm_disk_val, v);
          char tmp[24];
          strncpy(tmp, v, sizeof(tmp) - 1);
          tmp[sizeof(tmp) - 1] = '\0';
          size_t n = strlen(tmp);
          if (n > 0 && tmp[n - 1] == '%') tmp[n - 1] = '\0';
          sm_disk_percent = strtof(tmp, nullptr);
        } else if (strcmp(k, "UP") == 0) {
          set_text_str(sm_up_val, v);
          sm_up_seconds = parse_uptime_seconds(v);
        } else if (strcmp(k, "CPUV") == 0) {
          if (strcmp(v, "NUM") == 0) {
            sm_cpu_view = 1;
          } else {
            sm_cpu_view = 0;
            if (strcmp(v, "HORSE") == 0) sm_runner_kind = 1;
            else if (strcmp(v, "PARROT") == 0) sm_runner_kind = 2;
            else sm_runner_kind = 0;
          }
        } else if (strcmp(k, "RAMV") == 0) {
          sm_ram_view = (strcmp(v, "BAR") == 0) ? 1 : 0;
        } else if (strcmp(k, "DISCV") == 0) {
          sm_disk_view = (strcmp(v, "BAR") == 0) ? 1 : 0;
        } else if (strcmp(k, "UPV") == 0) {
          sm_up_view = (strcmp(v, "BAR") == 0) ? 1 : 0;
        } else if (strcmp(k, "COL") == 0) {
          sm_metric_color = parse_hex_color(v, lv_color_white());
        } else if (strcmp(k, "CATH") == 0) {
          int th = atoi(v);
          if (th < 1) th = 1;
          if (th > 20) th = 20;
          sm_cat_threshold = th;
        }
      }
      token = strtok(nullptr, ";");
    }
    apply_sysmon_visuals();
    if (sm_cpu_view == 0) {
      update_sys_cat(true);
    }
    return;
  }

  if (strncmp(line, "THM", 3) == 0) {
    handle_thumb_line(line);
    return;
  }

  if (strncmp(line, "YT;", 3) != 0) {
    return;
  }

  long chv = extract_long(line, "CHV=", 0);
  long chs = extract_long(line, "CHS=", 0);
  long vdv = extract_long(line, "VDV=", 0);
  long vdl = extract_long(line, "VDL=", 0);
  long vdc = extract_long(line, "VDC=", 0);
  int md = extract_int(line, "MODE=", view_mode);
  (void)extract_int(line, "MODE3=", mode3_choice);
  (void)extract_int(line, "SW=", 0);

  set_text_channel_views_k(ch_views_val, chv);
  set_text_num(ch_subs_val, chs);
  set_text_num(vd_views_val, vdv);
  set_text_num(vd_likes_val, vdl);
  set_text_num(vd_comments_val, vdc);

  // Compatibility: accept old MODE=3 as new MODE=2.
  if (md == 3) md = 2;
  if (md < 1 || md > 2) md = 1;
  view_mode = md;
  mode3_choice = 1;

  char tbuf[24];
  snprintf(tbuf, sizeof(tbuf), "Modo: %d", view_mode);
  lv_label_set_text(mode_label, tbuf);
  char pbuf[96];
  snprintf(pbuf, sizeof(pbuf), "CH:%ld/%ld VD:%ld/%ld/%ld", chv, chs, vdv, vdl, vdc);
  (void)pbuf;

  apply_visibility();
}

static void pump_serial() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (!serial_overflow_drop && serial_len > 0) {
        serial_buf[serial_len] = '\0';
        handle_serial_line(serial_buf);
      }
      serial_len = 0;
      serial_overflow_drop = false;
    } else if (serial_len < sizeof(serial_buf) - 1) {
      serial_buf[serial_len++] = c;
    } else {
      // Drop this oversized line until newline to avoid corrupting THMD payload chunks.
      serial_overflow_drop = true;
    }
  }
}

static void handle_boot_button() {
  int raw = digitalRead(boot_btn_pin);
  if (raw != boot_last_raw) {
    boot_last_raw = raw;
    boot_last_change_ms = millis();
  }

  if ((millis() - boot_last_change_ms) < boot_debounce_ms) return;
  if (raw == boot_stable) return;

  boot_stable = raw;
  // BOOT button is active-low.
  if (boot_stable == LOW) {
    boot_press_start_ms = millis();
    boot_long_fired = false;
    return;
  }

  // Released: if long action was not fired, treat as short press => mode change.
  if (!boot_long_fired) {
    if (current_screen == 0) {
      view_mode++;
      if (view_mode > 2) view_mode = 1;

      char tbuf[24];
      snprintf(tbuf, sizeof(tbuf), "Modo: %d", view_mode);
      lv_label_set_text(mode_label, tbuf);
      sync_event_from_button = true;
      emit_state_update("BTN");
      apply_visibility();
    } else if (current_screen == 1) {
      sm_cpu_view = 0;
      if (sm_cpu_img) lv_obj_add_flag(sm_cpu_img, LV_OBJ_FLAG_HIDDEN);
      sm_runner_kind = (sm_runner_kind + 1) % 3;
      sm_cat_frame_idx = 0;
      sm_last_cat_frame_ms = 0;
      apply_sysmon_visuals();
      update_sys_cat(true);
      sync_event_from_button = true;
      emit_state_update("BTN");
    }
  }
}

static void handle_boot_long_press() {
  if (boot_stable != LOW) return;
  if (boot_long_fired) return;
  unsigned long held_ms = millis() - boot_press_start_ms;
  if (held_ms < boot_long_press_ms) return;

  // Long press: change screen only.
  boot_long_fired = true;
  current_screen = (current_screen + 1) % 3;
  sync_event_from_button = true;
  emit_state_update("BTN");
  apply_visibility();
}

void setup() {
  Serial.begin(115200);
  delay(100);
  pinMode(boot_btn_pin, INPUT_PULLUP);

  LCD_Init();
  Lvgl_Init();
  build_ui();
  Serial.println("YTBRD_READY V1_3");
}

void loop() {
  pump_serial();
  handle_boot_button();
  handle_boot_long_press();
  handle_touch_input();
  if (current_screen == 1) {
    update_sys_cat(false);
  }

  Timer_Loop();
  delay(5);
}

