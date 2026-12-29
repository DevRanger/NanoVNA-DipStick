// Named calibration pages. Reuse the band editor and the standard OSL / THRU guide.
// GPL v3 or later, like DipStick.
#define LMR_CAL_ROW (DT_CAL_PRESETS + (dt_band >= 0))
#define LMR_NAMED (DT_CAL_PRESETS + 1)
static void dt_cal_begin(uint8_t range);
static int lmr_profile_id(void) { return L.id + SAVEAREA_MAX; }
static void lmr_cal_list(int first) {
  L.first = first;
  L.cal = true;
  lmr_go(LMR_LIST, 0);
}
static bool lmr_changed(const properties_t *p) {
  return L.draft.lo != p->_cal_frequency0 || L.draft.hi != p->_cal_frequency1 ||
         strcmp(L.draft.name, dt_slot_name(lmr_profile_id()));
}
static void lmr_profile_model(void) {
  static char lines[LMR_PAGE][32], note[90];
  int id = lmr_profile_id();
  const properties_t *p = get_properties(id);
  if (L.page == LMR_LIST) {
    M.title = L.first < 0 ? "DIPSTICK 2.0" : L.first ? "PROFILES  2/2" : "PROFILES  1/2";
    for (int j = 0; j < M.n_items; j++) {
      int slot = L.first + j + SAVEAREA_MAX;
      const properties_t *q = get_properties(slot);
      M.items[j].label = q ? dt_slot_name(slot) : L.first < 0 ? "Unused" :
                          lmr_readonly[L.first + j] ? "New format" : "+ New profile";
      if (!q) continue;
      char *t = dt_fmt_mhz3(lines[j], q->_cal_frequency0);
      *t++ = '-'; dt_fmt_mhz3(t, q->_cal_frequency1);
      M.items[j].value = lines[j];
      M.items[j].value_good = slot == lmr_loaded && dt_cal_ok();
    }
    strcpy(note, "MHz. ");
    if (lmr_manual >= 0) { strcat(note, "Manual: "); strcat(note, dt_slot_name(lmr_manual)); }
    else strcat(note, "Automatic selection.");
    M.note = note;
    dt_set_keys("BACK", "PAGE", "AUTO", "OPEN");
  } else if (L.page == LMR_DELETE || L.page == LMR_REPLACE) {
    M.title = L.page == LMR_DELETE ? "DELETE PROFILE?" : "REPLACE PROFILE?";
    M.n_items = 1;
    M.items[0].label = dt_slot_name(id);
    M.note = L.page == LMR_DELETE ? "Remove this calibration?" :
             "A successful LOAD replaces the old calibration. Repeat THRU to use PORT 2.";
    dt_set_keys("CANCEL", L.page == LMR_DELETE ? "DELETE" : "START", NULL, NULL);
  } else {
    M.title = "CAL PROFILE";
    M.items[0].label = "Name"; M.items[0].value = *L.draft.name ? L.draft.name : "Tap to name";
    M.items[1].label = "Start"; M.items[2].label = "Stop";
    freq_t f[] = {L.draft.lo, L.draft.hi};
    for (int j = 0; j < 2; j++) {
      strcpy(lmr_mhz(lines[j], f[j]), " MHz");
      M.items[j + 1].value = f[j] ? lines[j] : "Tap to set";
    }
    M.items[3].label = "Saved";
    M.items[3].value = !p ? "No calibration" : p->_cal_status & CALSTAT_ET ? "OSL + THRU" : "OSL only";
    M.items[3].value_good = p != NULL;
    M.note = "Name a range and press START to measure OPEN, SHORT and LOAD. THRU is optional.";
    dt_set_keys("BACK", "START", NULL, NULL);
    if (p) {
      bool match = dt_band < 0 || lmr_covers(p, dt_band_lo(dt_band), dt_band_hi(dt_band), false);
      M.note = match ? "USE selects this saved profile when compatible. AUTO returns to automatic selection." :
                       "Outside this band. Choose a covered band before USE.";
      if (L.id < 0) dt_set_keys("BACK", "USE", NULL, NULL);
      else {
        dt_set_keys("BACK", "DELETE", "RECAL", "USE");
        if (lmr_changed(p)) {
          M.note = "Unsaved edits. RECAL starts new measurements.";
          dt_set_keys("BACK", "RECAL", NULL, NULL);
        }
      }
    }
  }
  if (L.error) M.note = L.error;
}
static void lmr_profile_select(void) {
  if (L.page == LMR_LIST) {
    L.id = L.first + U.sel;
    const properties_t *p = get_properties(lmr_profile_id());
    if (!p && (L.id < 0 || lmr_readonly[L.id])) return;
    memset(&L.draft, 0, sizeof L.draft);
    if (p) {
      strcpy(L.draft.name, dt_slot_name(lmr_profile_id()));
      L.draft.lo = p->_cal_frequency0; L.draft.hi = p->_cal_frequency1;
    } else if (dt_band >= 0) {
      L.draft.lo = dt_band_lo(dt_band); L.draft.hi = dt_band_hi(dt_band);
    }
    lmr_go(LMR_EDIT, 0);
  }
}
static void lmr_reselect(void) {
  dt_tune_reset();
  U.have = false; U.tune_have = U.fl_state = 0;
  if (dt_band >= 0) dt_select_band(dt_band);
  else if (lmr_manual >= 0) load_properties(lmr_manual);
  else { cal_status = 0; lmr_loaded = -1; }
}
static void lmr_profile_key(int k) {
  int id = lmr_profile_id();
  if (L.page == LMR_LIST) {
    if (!k) dt_go(V_CAL_SETUP, LMR_CAL_ROW);
    if (k == 1) lmr_cal_list(L.first < 0 ? 0 : L.first ? -SAVEAREA_MAX : LMR_PAGE);
    if (k == 2) { lmr_manual = -1; lmr_reselect(); L.error = NULL; }
    if (k == 3) lmr_profile_select();
    return;
  }
  if (!k) {
    if (L.page == LMR_EDIT) lmr_cal_list(L.first);
    else lmr_go(LMR_EDIT, 0);
    return;
  }
  if (L.page == LMR_DELETE) {
    if (!lmr_save_profile(id, NULL)) { L.error = "Delete failed."; return; }
    lmr_reselect();
    lmr_cal_list(L.first);
    return;
  }
  if (L.page == LMR_REPLACE) { dt_cal_begin(LMR_NAMED + L.id); return; }
  const properties_t *p = get_properties(id);
  if (L.id >= 0 && p && !lmr_changed(p) && k == 1) { lmr_go(LMR_DELETE, 0); return; }
  if (L.id < 0 || k == 3) {
    if (!p || (dt_band >= 0 && !lmr_covers(p, dt_band_lo(dt_band), dt_band_hi(dt_band), false))) {
      L.error = "This profile does not cover the band."; return;
    }
    lmr_manual = id;
    lmr_reselect();
    dt_go(dt_band < 0 ? V_MENU : V_CHECK, 0);
    return;
  }
  if (!lmr_name(L.draft.name) || !lmr_unique(L.id, L.draft.name)) L.error = "Enter a unique name, up to 10 characters.";
  else if (!lmr_range(L.draft.lo, L.draft.hi)) L.error = "Use an ascending range, at least 10 kHz wide.";
  else if (get_properties(id)) lmr_go(LMR_REPLACE, 0);
  else dt_cal_begin(LMR_NAMED + L.id);
}
