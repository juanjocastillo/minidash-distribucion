/****************************************************************************
  | File        :   LVGL_Driver.c
******************************************************************************/
#include "LVGL_Driver.h"
#include <Wire.h>
#include "esp_lcd_touch_axs5106l.h"

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf1[ LVGL_BUF_LEN ];
static lv_color_t buf2[ LVGL_BUF_LEN ];

static lv_coord_t s_touch_x = 0;
static lv_coord_t s_touch_y = 0;
static bool s_touch_pressed = false;
static bool s_touch_ready = false;

static const int TOUCH_SDA = 18;
static const int TOUCH_SCL = 19;
static const int TOUCH_RST = 20;
static const int TOUCH_INT = 21;

void Lvgl_print(const char * buf)
{
  (void)buf;
}

void Lvgl_Display_LCD( lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p )
{
  LCD_addWindow(area->x1, area->y1, area->x2, area->y2, ( uint16_t *)&color_p->full);
  lv_disp_flush_ready( disp_drv );
}

void Lvgl_Touchpad_Read( lv_indev_drv_t * indev_drv, lv_indev_data_t * data )
{
  (void)indev_drv;
  touch_data_t touch_data;

  if (!s_touch_ready) {
    data->state = LV_INDEV_STATE_REL;
    data->point.x = s_touch_x;
    data->point.y = s_touch_y;
    s_touch_pressed = false;
    return;
  }

  bsp_touch_read();
  bool pressed = bsp_touch_get_coordinates(&touch_data);
  if (pressed) {
    s_touch_x = touch_data.coords[0].x;
    s_touch_y = touch_data.coords[0].y;
    s_touch_pressed = true;
    data->state = LV_INDEV_STATE_PR;
    data->point.x = s_touch_x;
    data->point.y = s_touch_y;
  } else {
    s_touch_pressed = false;
    data->state = LV_INDEV_STATE_REL;
    data->point.x = s_touch_x;
    data->point.y = s_touch_y;
  }
}

bool Lvgl_GetTouchPoint(lv_coord_t *x, lv_coord_t *y, bool *pressed)
{
  if (x) *x = s_touch_x;
  if (y) *y = s_touch_y;
  if (pressed) *pressed = s_touch_pressed;
  return s_touch_ready;
}

void example_increase_lvgl_tick(void *arg)
{
  (void)arg;
  lv_tick_inc(EXAMPLE_LVGL_TICK_PERIOD_MS);
}

void Lvgl_Init(void)
{
  lv_init();

  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  bsp_touch_init(&Wire, TOUCH_RST, TOUCH_INT, LCD_GetRotation(), LVGL_WIDTH, LVGL_HEIGHT);
  s_touch_ready = true;

  lv_disp_draw_buf_init( &draw_buf, buf1, buf2, LVGL_BUF_LEN);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init( &disp_drv );
  disp_drv.hor_res = LVGL_WIDTH;
  disp_drv.ver_res = LVGL_HEIGHT;
  disp_drv.flush_cb = Lvgl_Display_LCD;
  disp_drv.full_refresh = 1;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init( &indev_drv );
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = Lvgl_Touchpad_Read;
  lv_indev_drv_register( &indev_drv );

  const esp_timer_create_args_t lvgl_tick_timer_args = {
    .callback = &example_increase_lvgl_tick,
    .name = "lvgl_tick"
  };
  esp_timer_handle_t lvgl_tick_timer = NULL;
  esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer);
  esp_timer_start_periodic(lvgl_tick_timer, EXAMPLE_LVGL_TICK_PERIOD_MS * 1000);
}

void Timer_Loop(void)
{
  lv_timer_handler();
}
