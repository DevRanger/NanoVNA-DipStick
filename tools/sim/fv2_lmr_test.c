// F V2 Rev.D: the real sweep, storage and UI code with a RAM flash bank and synthetic RF.
// GPL v3 or later, like DipStick.
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include "../../NANOVNA_F_V2/dipstick.c"

static int fail_after = -1;
static uint8_t *bank;
static void check_addr(uint32_t a, uint32_t n) {
  assert(a >= FLASH2_BASE && n && n <= FLASH2_SIZE && a <= FLASH2_BASE + FLASH2_SIZE - n);
}
int flash2_erase(uint32_t a, uint32_t n) {
  check_addr(a, n);
  assert(!(a % FLASH2_SECTOR) && !(n % FLASH2_SECTOR));
  if (fail_after == 0) { memset((void *)(uintptr_t)a, 255, n / 2); return 0; }
  if (fail_after > 0) fail_after--;
  memset((void *)(uintptr_t)a, 255, n);
  return 1;
}
int flash2_write(uint32_t a, const void *data, uint32_t n) {
  check_addr(a, n);
  assert(!(a & 1) && !(n & 1));
  uint8_t *dst = (void *)(uintptr_t)a;
  for (unsigned i = 0; i < n; i++) {
    if (!fail_after && i == n / 2) return 0;
    assert(dst[i] == 255);
    dst[i] = ((const uint8_t *)data)[i];
  }
  if (fail_after > 0) fail_after--;
  return 1;
}

static void test_store(void) {
  lmr_load();
  assert(lmr_book.selected == -1);
  lmr_band_t b = {470000000, 490000000, 480000000, "SITE 1"};
  assert(lmr_range(50000, 3000000000u) && !lmr_range(49999, 60000));
  assert(!lmr_range(50000, 59999) && !lmr_range(50000, 3000000001u));
  assert(!lmr_range(b.hi, b.lo) && !lmr_store(LMR_BANDS, &b, true));
  assert(lmr_store(0, &b, true) && !lmr_store(1, &b, false));
  b.target = b.hi + 1;
  assert(!lmr_store(0, &b, true));
  b.target = b.hi;
  for (int n = 0; n < 4; n++) {
    fail_after = n;
    assert(!lmr_store(0, &b, true));
    lmr_load();
    assert(lmr_book.band[0].target == 480000000);
  }
  fail_after = -1;
  assert(lmr_store(0, &b, true));
  lmr_load();
  assert(lmr_book.selected == 0 && lmr_book.band[0].target == b.hi);
  lmr_header_t *h = (void *)(uintptr_t)(LMR_BASE + FLASH2_SECTOR);
  h->version++;
  lmr_load();
  assert(lmr_locked && !lmr_store(0, &b, false));
  h->version--; h->crc ^= 1;
  lmr_load();
  assert(lmr_book.band[0].target == 480000000);
  for (int i = 0; i < LMR_CUSTOM; i++) {
    snprintf(b.name, sizeof b.name, "SITE%u", i);
    assert(lmr_store(i, &b, true));
  }
  for (int i = 0; i < LMR_CUSTOM; i++) assert(lmr_store(i, NULL, false));
  lmr_load();
  assert(lmr_book.selected == -1 && !lmr_book.band[0].name[0]);
  for (unsigned i = 0; i < LMR_BASE - FLASH2_BASE; i++) assert(bank[i] == 255);
  puts("Catalog boundaries, CRC, version, interrupted writes and capacity passed");
}

static cf_t s11, s21;
static bool rf_ok = true;
static uint16_t lcd[LCD_H][LCD_W];
static uint32_t hz;
uint32_t now_ms(void) { static uint32_t ms; return ++ms; }
int bat_pin_mv(void) { return 1800; }
int buttons(void) { return 0; }
int touch_raw(int *x, int *y) { return 0; }
void lcd_set_orient(int f) {}
void lcd_brightness(int p) {}
void wdt_feed(void) {}
void delay_ms(uint32_t ms) {}
void rf_set_freq(uint32_t f) { assert(f >= FREQUENCY_MIN && f <= FREQUENCY_MAX); hz = f; }
static bool network;
int rf_measure_s11(cf_t *g, uint32_t n) {
  *g = s11;
  if (network) {
    // 60 ohms in series with a reactance that crosses zero at 480 MHz.
    float x = ((float)hz / 1e6f - 480) * 9;
    float den = 110 * 110 + x*x;
    g->re = 0.02f + 0.8f * (1100 + x*x) / den;
    g->im = -0.8f * 100 * x / den;
  }
  return rf_ok;
}
int rf_measure_s11_s21(cf_t *g, cf_t *t, uint32_t n) { *g = s11; *t = s21; return rf_ok; }
void fill(int x, int y, int w, int h, uint16_t c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) lcd[j][i] = c;
}
void lcd_blit_swapped(int x, int y, int w, int h, const uint16_t *p) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) lcd[j][i] = unswap(*p++);
}
void text(int x, int y, const dt_font_t *f, uint16_t fg, uint16_t bg, int align, const char *s) {}
static void snap(const char *name) {
  dt_render();
  assert(!dt_gfx_overflow());
  FILE *out = fopen(name, "wb");
  assert(out);
  fprintf(out, "P6\n%d %d\n255\n", LCD_W, LCD_H);
  for (int y = 0; y < LCD_H; y++) for (int x = 0; x < LCD_W; x++) {
    unsigned c = lcd[y][x];
    fputc((c >> 11) * 255 / 31, out);
    fputc(((c >> 5) & 63) * 255 / 63, out);
    fputc((c & 31) * 255 / 31, out);
  }
  fclose(out);
}
static void tap(int x, int y) { dt_touch(y, LCD_HEIGHT - 1 - x); }
static void row(int i) { tap(30, DT_STATUS_H + DT_LIST_ROW_H * i + 10); }
static void number(int i, const char *s) {
  row(i);
  assert(U.view == V_KEYPAD);
  while (*s) dt_kp_press(*s++);
  dt_key(2); // MHz
}
static void type_name(const char *s) {
  row(0);
  assert(L.page == LMR_TYPE);
  dt_key(2);
  while (*s) {
    const char *keys = DT_LMR_CHARS;
    int i = (int)(strchr(keys, *s++) - keys);
    tap((i % DT_LMR_COLS) * DT_W / DT_LMR_COLS + 15, DT_LMR_TOP + i / DT_LMR_COLS * DT_LMR_ROW + 15);
  }
  snap("name.ppm");
  dt_key(3);
}
static void bands(void) {
  dt_go(V_GROUPS, 0);
  row(LMR_GROUP);
  assert(U.view == V_LMR && L.page == LMR_LIST);
}
static void test_bands(void) {
  dt_custom_set(121000000, 124000000);
  dt_ui_start();
  dt_go(V_GROUPS, 0); snap("groups.ppm");
  bands(); row(0);
  type_name("SITE #1");
  assert(!strcmp(L.draft.name, "SITE #1"));
  for (int i = 0; DT_LMR_CHARS[i]; i++) {
    char ch[] = {DT_LMR_CHARS[i], 0};
    assert(dt_text_width(&dt_font_body, ch) > 0);
  }
  type_name("SITE A");
  number(1, "0.02"); assert(U.view == V_KEYPAD && U.kp_err);
  dt_key(0);
  number(1, "470"); number(2, "469"); dt_key(1); assert(L.error);
  number(2, "490"); number(3, "491"); dt_key(1); assert(L.error);
  number(3, "481.0125"); snap("editor.ppm");
  dt_key(1);
  assert(dt_band == DT_BAND_CUSTOM && U.view == V_CAL_SETUP);
  assert(!strcmp(lmr_label, "SITE A") && dt_band_lo(dt_band) == 470000000);
  memset(&lmr_book, 0, sizeof lmr_book); lmr_use(-1); config_load(); dt_ui_start();
  assert(lmr_active == 0 && dt_custom_lo == 121000000);
  dt_select_band(DT_BAND_CUSTOM);
  assert(frequency0 == 470000000 && frequency1 == 490000000 && dt_target_freq == 481012500);
  dt_tune_open(); dt_build_model();
  assert(U.tune_f == 481012500 && M.uncal && !strcmp(M.band, "SITE A"));
  dt_back();
  bands(); row(0); type_name("SITE B"); number(3, "480"); dt_key(2);
  assert(!strcmp(lmr_label, "SITE B"));
  bands(); snap("bands.ppm"); row(0); dt_key(1); dt_key(0);
  assert(lmr_book.band[0].name[0]);
  dt_key(1); dt_key(1); lmr_load();
  assert(!lmr_book.band[0].name[0] && dt_band == -1 && dt_custom_lo == 121000000);
  puts("Touch, keypad, rename, reboot, Tune, delete and legacy range passed");
}

static void test_presets(void) {
  lmr_v1_t v1 = {.selected = 1};
  v1.band[1] = (lmr_band_t){151000000, 156000000, 155000000, "OLD"};
  lmr_header_t hdr = {LMR_MAGIC, 1, LMR_BASE, 1000, sizeof v1, 0, LMR_DONE};
  hdr.crc = lmr_sum(&hdr, &v1);
  assert(flash2_erase(LMR_BASE, FLASH2_SECTOR * 2));
  assert(flash2_write(LMR_BASE, &hdr, sizeof hdr) && flash2_write(LMR_BASE + sizeof hdr, &v1, sizeof v1));
  lmr_load();
  assert(lmr_book.selected == 1 && !strcmp(lmr_book.band[1].name, "OLD"));
  dt_go(V_GROUPS, 0); row(LMR_RADIO);
  assert(lmr_rows() == 9);
  snap("lmr.ppm");
  for (int i = 0; i < LMR_PRESETS; i++) assert(lmr_band_ok(&lmr_book.band[LMR_CUSTOM + i]));
  row(1);
  assert(L.draft.lo == 150000000 && L.draft.hi == 174000000);
  number(1, "151"); dt_key(2); lmr_load();
  assert(lmr_book.band[LMR_CUSTOM + 1].lo == 151000000 && !strcmp(lmr_book.band[1].name, "OLD"));
  dt_go(V_GROUPS, 0); row(LMR_RADIO); row(1); dt_key(1); dt_key(2); lmr_load();
  assert(lmr_book.band[LMR_CUSTOM + 1].lo == 150000000);
  puts("Catalog v1 migration, editable LMR presets and reset passed");
}

static void profiles(void) {
  dt_go(V_CAL_SETUP, 0); row(LMR_CAL_ROW);
  assert(U.view == V_LMR && L.cal && L.page == LMR_LIST);
}
static void new_profile(int i, const char *name, const char *lo, const char *hi) {
  profiles(); row(i); type_name(name);
  number(1, lo); number(2, hi);
  snap("cal-edit.ppm");
  dt_key(1);
  assert(U.view == V_CAL_STEP && !U.cal_step);
}
// A bridge with 0.02 directivity and 0.8 reflection tracking.
static void osl(void) {
  s11 = (cf_t){0.82f, 0}; dt_key(1); assert(U.cal_step == 1);
  s11.re = -0.78f; dt_key(1); assert(U.cal_step == 2);
  s11.re = 0.02f; dt_key(1);
}
static void test_profiles(void) {
  dt_band = -1;
  new_profile(0, "SHOP", "450", "512");
  rf_ok = false; dt_key(1);
  assert(U.cal_step == 0 && U.cal_warn == 6);
  rf_ok = true;
  osl();
  assert(U.cal_step == 3 && !U.cal_save_bad && !(cal_status & CALSTAT_ET));
  snap("thru.ppm");
  s21 = (cf_t){0, 0}; dt_key(1);
  assert(U.cal_warn == 6 && !(cal_status & CALSTAT_ET));
  s21 = (cf_t){0.5f, 0}; dt_key(1);
  assert(U.view == V_CAL_DONE && (cal_status & CALSTAT_ET) && !U.cal_save_bad);
  snap("cal-done.ppm");
  lmr_profiles_load();
  const properties_t *p = get_properties(SAVEAREA_MAX);
  assert(p && p->_cal_frequency0 == 450000000 && p->_cal_frequency1 == 512000000);
  assert(!strcmp(dt_slot_name(SAVEAREA_MAX), "SHOP"));
  profiles(); snap("profiles.ppm"); row(0); snap("cal-use.ppm"); dt_key(3);
  assert(lmr_manual == SAVEAREA_MAX && lmr_loaded == lmr_manual);
  for (int i = -1; i <= 1; i++) {
    s11 = (cf_t){0.02f + i * 0.8f, 0};
    assert(sweep(false));
    assert(fabsf(measured[0][100][0] - i) < 1e-5f);
    float s, r, x;
    dt_at_freq(480000000, &s, &r, &x);
    if (i == 0) assert(fabsf(r - 50) < 0.001f && fabsf(s - 1) < 1e-5f && fabsf(x) < 1e-5f);
    else assert(s > 1000);
  }
  assert(dt_tune_set(449999999) == -1 && !dt_cal_ok());
  assert(dt_tune_set(450000000) == SAVEAREA_MAX && dt_cal_ok());
  assert(dt_tune_set(512000000) == SAVEAREA_MAX && dt_cal_ok());
  assert(dt_tune_set(512000001) == -1 && !dt_cal_ok());
  assert(!load_properties(SAVEAREA_MAX));
  set_sweep_frequency(ST_STOP, 512000001);
  assert(!sweep(false) && !dt_cal_ok());
  assert(!load_properties(SAVEAREA_MAX));
  strcpy(lmr_pending, "OTHER");
  for (int i = 0; i < 4; i++) {
    fail_after = i;
    assert(caldata_save(SAVEAREA_MAX) != 0);
    lmr_profiles_load();
    assert(!strcmp(dt_slot_name(SAVEAREA_MAX), "SHOP"));
  }
  fail_after = -1;
  // A valid checksum cannot make invalid terms, point counts or grid limits usable.
  cal_data[ETERM_ER][0][0] = NAN;
  assert(caldata_save(7) != 0);
  assert(!load_properties(6)); cal_sweep_points = 0;
  assert(caldata_save(7) != 0);
  assert(!load_properties(6)); cal_frequency1 = cal_frequency0;
  assert(caldata_save(7) != 0);
  assert(!load_properties(6)); cal_status &= ~CALSTAT_ER;
  assert(caldata_save(7) != 0);
  assert(!load_properties(6));
  for (int i = 1; i < LMR_PROFILES; i++) {
    snprintf(lmr_pending, sizeof lmr_pending, "CAL%u", i);
    assert(!caldata_save(i + SAVEAREA_MAX));
  }
  assert(caldata_save(LMR_SLOT_COUNT) != 0);
  for (int i = 1; i < LMR_PROFILES; i++) assert(lmr_save_profile(i + SAVEAREA_MAX, NULL));
  lmr_profiles_load(); assert(!get_properties(7));
  profiles(); row(0); dt_key(2); assert(L.page == LMR_REPLACE);
  dt_key(1); dt_back(); assert(get_properties(6) == p);
  new_profile(1, "TEST", "400", "460"); osl(); dt_key(0);
  assert(get_properties(7) && !(get_properties(7)->_cal_status & CALSTAT_ET));
  profiles(); dt_key(1); assert(L.first == LMR_PAGE); row(7);
  assert(L.id == 15); dt_key(0); dt_key(1); assert(L.first == -SAVEAREA_MAX);
  dt_build_model(); assert(M.n_items == 6); dt_key(1); assert(!L.first);
  profiles(); row(1); type_name("REPLACED"); dt_key(1); dt_key(1); osl(); dt_key(0);
  assert(!strcmp(dt_slot_name(7), "REPLACED"));
  profiles(); row(1); dt_key(1); assert(L.page == LMR_DELETE); dt_key(1);
  lmr_profiles_load();
  assert(!get_properties(7) && get_properties(6));
  puts("Named OSL, THRU, synthetic standards, manual recall, bounds, failed reads, replace and delete passed");
}

static void live(void) {
  assert(sweep(false));
  dt_sweep_fresh = true;
  dt_ui_draw(REDRAW_PLOT);
  assert(!dt_gfx_overflow());
}
static void test_auto(void) {
  bands(); row(0); type_name("UHF SITE");
  number(1, "470"); number(2, "490"); number(3, "480");
  dt_key(1);
  assert(U.view == V_CHECK && lmr_loaded == 6 && !strcmp(dt_slot_name(6), "SHOP"));
  assert(frequency0 == 470000000 && frequency1 == 490000000 && dt_target_freq == 480000000);
  s11 = (cf_t){0.02f, 0};
  live(); snap("auto.ppm");
  assert(M.cal == 1 && M.profile && !M.manual && !strcmp(M.profile, "SHOP"));
  assert(M.t_swr > 0.9999f && M.t_swr < 1.0001f);
  for (int c = 0; c < DT_CHART_COUNT; c++) {
    dt_chart_open(c); live(); assert(M.cal && M.chart_n > 0 && !strcmp(M.band, "UHF SITE"));
  }
  dt_back();
  new_profile(1, "FIELD", "469", "491"); osl(); dt_key(0);
  memset(&current_props, 0, sizeof current_props);
  dt_band = -1; U.have = false;
  config_load(); dt_ui_start();
  assert(dt_band == DT_BAND_CUSTOM && lmr_loaded == 7 && U.view == V_CHECK);
  assert(dt_target_freq == 480000000 && cal_frequency0 == 469000000);
  dt_tune_open(); live();
  assert(U.tune_cal == 7 && !strcmp(M.profile, "FIELD")); dt_back();
  profiles(); row(0); dt_key(3); live();
  assert(lmr_manual == 6 && lmr_loaded == 6 && M.manual);
  profiles(); dt_key(2); assert(lmr_manual == -1 && lmr_loaded == 7);
  // An incompatible manual choice is refused. It must not alter the loaded terms.
  new_profile(2, "OTHER", "800", "870"); osl(); dt_key(0);
  dt_open_check(); profiles(); row(2); dt_key(3);
  assert(L.error && lmr_manual < 0 && lmr_loaded == 7);
  assert(lmr_save_profile(8, NULL));
  dt_s21_open(V_CHART);
  assert(!U.s21_need && lmr_loaded == 6 && frequency0 == 470000000 && frequency1 == 490000000);
  s21 = (cf_t){0.25f, 0};
  live(); snap("loss.ppm");
  assert(fabsf(dt_s21_db(20) + 6.0206f) < 0.01f && !strcmp(M.profile, "SHOP"));
  dt_back(); assert(lmr_loaded == 7);
  dt_s21_open(V_FILTER);
  rf_ok = false; dt_filter_measure(); assert(!U.fl_state && !U.fl_busy);
  rf_ok = true; dt_filter_measure(); snap("filter.ppm");
  assert(U.fl_state && !strcmp(M.profile, "SHOP") && lmr_loaded == 7);
  dt_back();
  assert(dt_cal_slot_for(469000000, 491000000) == 7);
  assert(dt_cal_slot_for(468999999, 491000000) == 6);
  assert(dt_cal_slot_for(468999999, 512000001) == -1);
  assert(dt_cal_slot_for(480000000, 470000000) == -1);
  assert(dt_s21_slot(470000000, 490000000, 470000000, 490000000, 1) == 6);
  assert(lmr_save_profile(6, NULL));
  dt_s21_open(V_CHART); assert(U.s21_need == 1);
  dt_key(1); assert(U.view == V_CAL_STEP && U.cal_step == 3);
  s21.re = 0.5f; dt_key(1);
  assert(U.view == V_CHART && !U.s21_need && lmr_loaded == 7 && !strcmp(dt_slot_name(7), "FIELD"));
  dt_back();
  // Native 2.0 slot, including a missing term and damaged checksum.
  assert(!load_properties(7) && !caldata_save(4));
  lmr_profiles_load();
  assert(dt_cal_slot_for(470000000, 490000000) == 7);
  assert(lmr_save_profile(7, NULL));
  assert(dt_cal_slot_for(470000000, 490000000) == 4);
  properties_t *legacy = (void *)SLOT_ADDR(4);
  legacy->checksum ^= 1; assert(!get_properties(4));
  legacy->_cal_status &= ~CALSTAT_ES;
  legacy->checksum = checksum(legacy, offsetof(properties_t, checksum));
  assert(dt_cal_slot_for(470000000, 490000000) == -1);
  dt_open_band(DT_BAND_CUSTOM);
  assert(!dt_cal_ok() && U.view == V_CAL_SETUP && !U.have);
  dt_back(); dt_open_check(); live(); snap("uncal.ppm");
  assert(!M.cal && M.uncal && !M.profile);
  puts("450-512 -> 470-490, overlap, reboot, S21 fallback, all charts and legacy validation passed");
}

static void test_graph(void) {
  new_profile(0, "SHOP", "450", "512"); osl(); dt_key(0);
  dt_open_check();
  dt_go(V_ADV, A_ANALYZER); snap("advanced.ppm");
  tap(60, DT_STATUS_H + A_ANALYZER * DT_MENU_ROW_H + 10);
  assert(U.view == V_LMR_GRAPH && lmr_loaded == 6);
  s11 = (cf_t){0.42f, 0}; live();
  assert(fabsf(M.plot->data[0].swr - 3) < 1e-5f);
  assert(fabsf(M.plot->data[0].rl - 6.0206f) < 0.001f);
  assert(fabsf(M.plot->data[0].r - 150) < 0.001f);
  assert(fabsf(M.plot->data[0].x) < 0.001f);
  s11 = (cf_t){0.02f, 0}; live();
  assert(isinf(M.plot->data[0].rl));
  s11 = (cf_t){0.02f, -0.4f}; revd_mirror = true; live();
  assert(fabsf(M.plot->data[0].x - 40) < 0.001f);
  network = true; live();
  assert(M.plot->data[50].hz == 480000000 && M.cal == 1 && !strcmp(M.profile, "SHOP"));
  snap("analyzer.ppm");
  tap(LMR_CX + 6, LMR_CY(1)); assert(lmr_plot.marker[0] == 50);
  tap(LMR_X, 120); assert(!lmr_plot.marker[0]);
  dt_select(); tap(LMR_X + LMR_WIDTH, 120);
  assert(lmr_plot.marker[1] == 100); dt_move(1); assert(lmr_plot.marker[1] == 100);
  dt_move(-1); assert(lmr_plot.marker[1] == 99);
  tap(44, 423); assert(!lmr_plot.active);
  dt_key(1); dt_key(2); dt_key(2); dt_key(2); tap(173, 120);
  assert(lmr_plot.kind[0] == LMR_RL && lmr_plot.kind[1] == LMR_RX);
  snap("impedance.ppm");
  for (int i = 0; i < LMR_TRACES; i++) {
    dt_key(1);
    for (int j = 0; j < LMR_TRACES; j++) {
      dt_key(2); dt_render(); assert(!dt_gfx_overflow());
    }
  }
  dt_key(4);
  assert(U.view == V_LMR_RANGE);
  number(0, "495"); dt_key(1);
  assert(U.view == V_LMR_RANGE && lmr_range_error);
  number(0, "0.05"); number(1, "3000"); dt_key(1);
  assert(U.view == V_LMR_GRAPH && !dt_cal_ok() && !U.have);
  network = false; live();
  assert(!M.cal && !M.profile && M.plot->data[0].hz == 50000 && M.plot->data[100].hz == 3000000000u);
  s11 = (cf_t){1, 0}; live();
  assert(isinf(M.plot->data[0].swr) && isinf(M.plot->data[0].r) && !M.plot->data[0].rl);
  s11.re = -1; live();
  assert(!M.plot->data[0].r && !M.plot->data[0].x && !M.plot->data[0].rl);
  dt_key(0);
  assert(U.view == V_ADV && dt_band == DT_BAND_CUSTOM && frequency0 == 470000000 && frequency1 == 490000000);
  puts("Analyzer full range, trace combinations, both markers, corrected phase, SWR, RL and impedance passed");
}

int main(void) {
  bank = mmap((void *)FLASH2_BASE, FLASH2_SIZE, PROT_READ | PROT_WRITE,
              MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  assert((uintptr_t)bank == FLASH2_BASE);
  memset(bank, 255, FLASH2_SIZE);
  test_store();
  test_bands();
  test_presets();
  test_profiles();
  test_auto();
  test_graph();
  puts("F V2 Rev.D LMR ALL PASSED");
  return 0;
}
