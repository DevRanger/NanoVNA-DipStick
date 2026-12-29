// Dual trace renderer for the F V2. Uses DipStick's portrait primitives.
// GPL v3 or later, like DipStick.
static float lmr_clamp(float v, float lo, float hi) {
  return !(v >= lo) ? lo : v > hi ? hi : v;
}
static char *lmr_value(char *p, float v, int decimals) {
  if (isnan(v)) return cat(p, "--");
  if (isinf(v)) return cat(p, v < 0 ? "-INF" : "INF");
  if (v > 9999) return cat(p, ">9999");
  if (v < -9999) return cat(p, "<-9999");
  return dt_fmt_fixed(p, v, decimals);
}
static void lmr_z(char *s, const dt_lmr_sample_t *p) {
  char *t = lmr_value(s, p->r, 1);
  t = cat(t, p->x < 0 ? " - j" : " + j");
  cat(lmr_value(t, fabsf(p->x), 1), " " OHM);
}
static void lmr_smith_grid(int cy) {
  // Constant resistance circles and constant reactance arcs, normalized to Z0.
  for (int n = 0; n < 4; n++) {
    float r = n == 0 ? 0 : n == 1 ? 0.5f : n == 2 ? 1 : 2;
    float a = LMR_RADIUS / (1 + r);
    float x = a, y = 0;
    for (int i = 0; i <= 32; i++) {
      dt_pts[2*i] = (int16_t)(LMR_CX + r*a + x + 0.5f);
      dt_pts[2*i+1] = (int16_t)(cy - y + 0.5f);
      float nx = x * 0.98078528f - y * 0.19509032f;
      y = y * 0.98078528f + x * 0.19509032f;
      x = nx;
    }
    dt_polyline(dt_pts, 33, 1, n ? T->rule : T->border);
  }
  for (int j = -2; j <= 2; j++) {
    if (!j) continue;
    float x = j * 0.5f;
    for (int i = 0; i <= 10; i++) {
      float a = 1.0f + i / (10.1f - i), den = a*a + x*x;
      dt_pts[2*i] = (int16_t)(LMR_CX + LMR_RADIUS * (1 - 2*a / den) + 0.5f);
      dt_pts[2*i+1] = (int16_t)(cy - LMR_RADIUS * 2*x / den + 0.5f);
    }
    dt_polyline(dt_pts, 11, 1, T->rule);
  }
  dt_hline(LMR_CX - LMR_RADIUS, cy, 2 * LMR_RADIUS, 1, T->border);
}
static void lmr_panel(const dt_lmr_plot_t *p, int t) {
  static const char *const names[] = {"SWR", "Return loss", "R + jX", "Smith"};
  static const char *const high[] = {"5", "40", "150"};
  static const char *const low[] = {"1", "0", "-150"};
  int kind = p->kind[t], y = LMR_TOP + LMR_HEIGHT * t, top = y + 32, h = LMR_HEIGHT - 44;
  const dt_lmr_sample_t *a = &p->data[p->marker[p->active]];
  char b[48];
  dt_rect(0, y, DT_W, 24, T->panel);
  dt_text(9, y + 4, &dt_font_bodyb, T->accent_text, DT_LEFT, t ? "2" : "1");
  dt_text(28, y + 4, &dt_font_body, T->text, DT_LEFT, names[kind]);
  if (kind == LMR_SWR) lmr_value(b, a->swr, 2);
  else if (kind == LMR_RL) cat(lmr_value(b, a->rl, 2), " dB");
  else lmr_z(b, a);
  dt_text(DT_W - 10, y + 5, &dt_font_small, T->strong, DT_RIGHT, dt_strdup(b));

  if (kind == LMR_SMITH) lmr_smith_grid(LMR_CY(t));
  else {
    dt_frame(LMR_X, top, LMR_WIDTH + 1, h + 1, 1, T->border);
    for (int i = 1; i < 4; i++) {
      dt_hline(LMR_X, top + i*h/4, LMR_WIDTH, 1, T->rule);
      dt_vline(LMR_X + i*LMR_WIDTH/4, top, h, 1, T->rule);
    }
    dt_text(LMR_X - 5, top - 4, &dt_font_small, T->muted, DT_RIGHT, high[kind]);
    dt_text(LMR_X - 5, top + h - 9, &dt_font_small, T->muted, DT_RIGHT, low[kind]);
    if (kind == LMR_RX) {
      dt_text(LMR_X - 5, top + h/2 - 6, &dt_font_small, T->muted, DT_RIGHT, "0");
      dt_text(85, y + 5, &dt_font_small, T->trace_color, DT_LEFT, "R");
      dt_text(103, y + 5, &dt_font_small, T->good, DT_LEFT, "X");
    }
  }
  for (int ch = 0; ch <= (kind == LMR_RX); ch++) {
    for (int i = 0; i < DT_CHART_MAX; i++) {
      const dt_lmr_sample_t *v = &p->data[i];
      if (kind == LMR_SMITH) {
        float scale = lmr_smith_scale(v);
        dt_pts[2*i] = (int16_t)(LMR_CX + v->re * scale + 0.5f);
        dt_pts[2*i+1] = (int16_t)(LMR_CY(t) - v->im * scale + 0.5f);
      } else {
        float f = kind == LMR_SWR ? (v->swr - 1) / 4 : kind == LMR_RL ? v->rl / 40 :
                  0.5f + (ch ? v->x : v->r) / 300;
        dt_pts[2*i] = LMR_X + (i * LMR_WIDTH + (DT_CHART_MAX - 1) / 2) / (DT_CHART_MAX - 1);
        dt_pts[2*i+1] = top + h - (int)(h * lmr_clamp(f, 0, 1) + 0.5f);
      }
    }
    dt_polyline(dt_pts, DT_CHART_MAX, 2, ch ? T->good : T->trace_color);
    if (ch) continue;
    for (int j = 0; j < 2; j++) {
      int m = j ^ 1 ^ p->active;
      int idx = p->marker[m], x = dt_pts[2*idx], py = dt_pts[2*idx+1];
      dt_color_t c = m == p->active ? T->strong : T->muted;
      if (kind != LMR_SMITH) dt_vdash(x, top, h, 1, 4, 3, c);
      dt_rect(x - 2, py - 2, 5, 5, c);
      dt_text(x + (x > 292 ? -10 : 5), py + (py < top + 14 ? 3 : -14), &dt_font_small, c, DT_LEFT, m ? "B" : "A");
    }
  }
}
static void build_lmr_graph(const dt_model_t *m) {
  dt_text(10, 32, &dt_font_small, T->para, DT_LEFT, m->items[0].value);
  dt_text(DT_W - 10, 32, &dt_font_small, T->para, DT_RIGHT, m->items[1].value);
  const dt_lmr_plot_t *p = m->plot;
  if (!p) {
    dt_text(DT_W / 2, 211, &dt_font_body, T->muted, DT_CENTER, "Waiting for sweep");
    return;
  }
  for (int i = 0; i < 2; i++) {
    lmr_panel(p, i);
    int x = i * (DT_W / 2), y = LMR_TOP + LMR_HEIGHT * 2;
    dt_rect(x + 2, y, DT_W / 2 - 4, DT_KEYS_Y - y - 4, i == p->active ? T->band_fill : T->panel);
    dt_color_t c = i == p->active ? T->accent_text : T->text;
    dt_text(x + 9, y + 7, &dt_font_bodyb, c, DT_LEFT, i ? "B" : "A");
    dt_text(x + 28, y + 9, &dt_font_small, c, DT_LEFT, m->items[i].label);
    char z[48];
    lmr_z(z, &p->data[p->marker[i]]);
    dt_text(x + 9, y + 32, &dt_font_small, T->para, DT_LEFT, dt_strdup(z));
  }
}
