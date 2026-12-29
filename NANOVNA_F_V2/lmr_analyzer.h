// Independent live S11 display. Included in dt_ui.c. GPL v3 or later.
static dt_lmr_plot_t lmr_plot;
static freq_t lmr_left, lmr_right;
static const char *lmr_range_error;

static void lmr_plot_start(freq_t lo, freq_t hi) {
  int slot = dt_cal_slot_for(lo, hi);
  if (slot < 0 || load_properties(slot)) { lmr_loaded = -1; cal_status = 0; }
  set_sweep_points(SWEEP_POINTS_MAX);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
  U.have = false;
  dt_go(V_LMR_GRAPH, 0);
}
static void lmr_plot_open(void) {
  static bool initialized;
  if (!initialized) {
    lmr_plot.kind[1] = LMR_SMITH;
    lmr_plot.marker[0] = 50; lmr_plot.marker[1] = 75;
    initialized = true;
  }
  freq_t lo = dt_band >= 0 ? dt_band_lo(dt_band) : frequency0;
  freq_t hi = dt_band >= 0 ? dt_band_hi(dt_band) : frequency1;
  if (!lmr_range(lo, hi)) { lo = 150000000; hi = 174000000; }
  lmr_plot_start(lo, hi);
}
static void lmr_plot_back(void) {
  U.have = false;
  if (dt_band >= 0) dt_select_band(dt_band);
  else { cal_status = 0; lmr_loaded = -1; }
  dt_go(V_ADV, A_ANALYZER);
}

// Cache a complete frame so a marker move during the next sweep cannot
// present a mixture of old and new readings. Same grid as the classic charts.
static void lmr_plot_update(void) {
  for (int j = 0; j < DT_CHART_MAX; j++) {
    int i = j * (sweep_points - 1) / (DT_CHART_MAX - 1);
    dt_lmr_sample_t *p = &lmr_plot.data[j];
    p->hz = getFrequency(i);
    dt_point(i, &p->re, &p->im, &p->r, &p->x);
    float mag2 = p->re * p->re + p->im * p->im;
    p->rl = mag2 > 0 ? -10.0f * log10f(mag2) : INFINITY;
    p->swr = dt_swr_point(i);
  }
}
static void lmr_plot_model(void) {
  static char lo[20], hi[20], markers[2][20];
  bool graph = U.view == V_LMR_GRAPH;
  strcpy(lmr_mhz(lo, graph ? frequency0 : lmr_left), " MHz");
  strcpy(lmr_mhz(hi, graph ? frequency1 : lmr_right), " MHz");
  M.items[0].value = lo;
  M.items[1].value = hi;
  M.title = graph ? "ANALYZER" : "SWEEP RANGE";
  if (!graph) {
    M.screen = DT_SCR_LIST; M.n_items = 2;
    M.items[0].label = "Start"; M.items[1].label = "Stop";
    M.note = lmr_range_error ? lmr_range_error : "Tap an endpoint to edit. APPLY changes only this analyzer sweep.";
    dt_set_keys("BACK", "APPLY", NULL, NULL);
    return;
  }
  M.screen = DT_SCR_LMR_GRAPH;
  M.cal = dt_cal_state();
  M.plot = U.have ? &lmr_plot : NULL;
  for (int i = 0; i < 2 && U.have; i++) {
    strcpy(lmr_mhz(markers[i], lmr_plot.data[lmr_plot.marker[i]].hz), " MHz");
    M.items[i].label = markers[i];
  }
  dt_set_keys("BACK", "TR 1", "TR 2", "A / B");
  M.keys[4] = "RANGE";
}
static void lmr_plot_key(int k) {
  if (U.view == V_LMR_RANGE) {
    if (!k) dt_go(V_LMR_GRAPH, 0);
    else if (lmr_range(lmr_left, lmr_right)) lmr_plot_start(lmr_left, lmr_right);
    else { lmr_range_error = "Stop must be at least 10 kHz above start."; U.dirty = true; }
    return;
  }
  if (!k) { lmr_plot_back(); return; }
  if (k == 1 || k == 2) {
    uint8_t *mode = &lmr_plot.kind[k - 1];
    *mode = (*mode + 1) % LMR_TRACES;
  }
  if (k == 3) lmr_plot.active ^= 1;
  if (k == 4) {
    lmr_left = frequency0; lmr_right = frequency1;
    lmr_range_error = NULL;
    dt_go(V_LMR_RANGE, 0);
  }
  U.dirty = true;
}
#define LMR_AXIS 8
static void lmr_axis_number(freq_t f) {
  if (U.kp[0]) {
    if (f < FREQUENCY_MIN || f > FREQUENCY_MAX) {
      U.kp_err = "Use 50 kHz to 3000 MHz"; U.dirty = true; return;
    }
    if (U.kp_target == LMR_AXIS) lmr_left = f;
    else lmr_right = f;
  }
  lmr_range_error = NULL;
  dt_go(V_LMR_RANGE, U.kp_target - LMR_AXIS);
}
static void lmr_marker(int i) {
  if (i < 0 || i >= DT_CHART_MAX) return;
  lmr_plot.marker[lmr_plot.active] = i;
  U.dirty = true;
}
static void lmr_plot_touch(int x, int y) {
  if (y < LMR_TOP) { lmr_plot_key(4); return; }
  int t = (y - LMR_TOP) / LMR_HEIGHT;
  if (t > 1) { lmr_plot.active = x >= DT_W / 2; U.dirty = true; return; }
  if ((y - LMR_TOP) % LMR_HEIGHT < 24) { lmr_plot_key(t + 1); return; }
  if (!U.have) return;
  if (lmr_plot.kind[t] == LMR_SMITH) {
    int best = 0;
    float min = INFINITY;
    for (int j = 0; j < DT_CHART_MAX; j++) {
      const dt_lmr_sample_t *p = &lmr_plot.data[j];
      float scale = lmr_smith_scale(p);
      float dx = x - LMR_CX - p->re * scale, dy = y - LMR_CY(t) + p->im * scale;
      float d = dx * dx + dy * dy;
      if (d < min) { best = j; min = d; }
    }
    lmr_marker(best);
  } else {
    int i = ((x - LMR_X) * (DT_CHART_MAX - 1) + LMR_WIDTH / 2) / LMR_WIDTH;
    lmr_marker(i < 0 ? 0 : i >= DT_CHART_MAX ? DT_CHART_MAX - 1 : i);
  }
}
