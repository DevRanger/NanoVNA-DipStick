// F V2 Rev.D named calibration profiles. Included by dipstick.c. GPL v3 or later.
#define LMR_PROFILES 16
#define LMR_SLOT_COUNT (SAVEAREA_MAX + LMR_PROFILES)
#define LMR_CAL_BASE (LMR_BASE + 2 * FLASH2_SECTOR)
#define LMR_COPY 0x2000u
#define LMR_ADDR(i) (LMR_CAL_BASE + 2 * LMR_COPY * (i))
#define LMR_SOLVED (CALSTAT_ED | CALSTAT_ES | CALSTAT_ER | CALSTAT_APPLY)
typedef struct {
  char name[12];
  properties_t props;
} lmr_profile_t;
_Static_assert(sizeof(lmr_header_t) + sizeof(lmr_profile_t) <= LMR_COPY, "profile fits four sectors");
_Static_assert(sizeof(lmr_profile_t) <= sizeof spi_buffer, "profile scratch");
_Static_assert(LMR_ADDR(LMR_PROFILES) <= FLASH2_BASE + FLASH2_SIZE, "profiles stay in bank two");

// Validate the native 2.0 record too. A correct checksum does not establish
// that a slot contains a completed, usable calibration.
static bool lmr_valid(const properties_t *p) {
  if (!p || p->magic != FV2_MAGIC || p->checksum != checksum(p, offsetof(properties_t, checksum)) ||
      !lmr_range(p->_cal_frequency0, p->_cal_frequency1) ||
      p->_cal_sweep_points < SWEEP_POINTS_MIN || p->_cal_sweep_points > SWEEP_POINTS_MAX ||
      p->_sweep_points != p->_cal_sweep_points || p->_frequency0 != p->_cal_frequency0 ||
      p->_frequency1 != p->_cal_frequency1 || (p->_cal_status & ~CALSTAT_ET) != LMR_SOLVED) return false;
  int terms = (p->_cal_status & CALSTAT_ET) ? 4 : 3;
  for (int k = 0; k < terms; k++)
    for (int i = 0; i < p->_cal_sweep_points; i++) {
      const float *v = p->_cal_data[k][i];
      float mag = v[0] * v[0] + v[1] * v[1];
      if (!isfinite(mag) || (k >= ETERM_ER && !(mag > 0))) return false;
    }
  return true;
}

// Pointers into flash, not sixteen copies of the error arrays. Scan once
// at boot and after programming, then verify again on recall.
static const lmr_profile_t *lmr_profiles[LMR_PROFILES];
static bool lmr_readonly[LMR_PROFILES];
static int lmr_loaded = -1, lmr_manual = -1;
static char lmr_pending[LMR_NAME + 1];
static void lmr_scan(int i) {
  const lmr_header_t *h = lmr_read(LMR_ADDR(i), LMR_COPY, sizeof(lmr_profile_t), &lmr_readonly[i]);
  const lmr_profile_t *p = h ? (const void *)(h + 1) : NULL;
  lmr_profiles[i] = p && lmr_name(p->name) && lmr_valid(&p->props) ? p : NULL;
}
static void lmr_profiles_load(void) {
  // main may have already restored the 2.0 slot zero before UI startup.
  lmr_manual = -1;
  if (lmr_loaded >= SAVEAREA_MAX || !(cal_status & CALSTAT_APPLY)) lmr_loaded = -1;
  for (int i = 0; i < LMR_PROFILES; i++) lmr_scan(i);
}
static bool lmr_unique(int i, const char *name) {
  for (int j = 0; j < LMR_PROFILES; j++)
    if (i != j && lmr_profiles[j] && !strcmp(name, lmr_profiles[j]->name)) return false;
  return true;
}
static bool lmr_save_profile(int id, const char *name) {
  if (id < SAVEAREA_MAX || id >= LMR_SLOT_COUNT) return false;
  int i = id - SAVEAREA_MAX;
  if (lmr_readonly[i]) return false;
  // The screen has flushed before saving. Reuse the aligned strip buffer.
  lmr_profile_t *p = (void *)spi_buffer;
  memset(p, 0, sizeof *p);
  if (name) {
    if (!lmr_name(name) || !lmr_unique(i, name) || !lmr_valid(&current_props)) return false;
    strcpy(p->name, name);
    p->props = current_props;
  }
  // A deleted slot has a committed empty record, so the old copy stays superseded.
  if (!lmr_write(LMR_ADDR(i), LMR_COPY, p, sizeof *p)) return false;
  lmr_scan(i);
  if (name) return lmr_profiles[i] && !memcmp(p, lmr_profiles[i], sizeof *p);
  if (lmr_manual == id) lmr_manual = -1;
  if (lmr_loaded == id) { cal_status = 0; lmr_loaded = -1; dt_sweep_fresh = false; }
  return !lmr_profiles[i];
}

static bool lmr_covers(const properties_t *p, freq_t lo, freq_t hi, bool thru) {
  return p && hi >= lo && lo >= p->_cal_frequency0 && hi <= p->_cal_frequency1 &&
         (!thru || (p->_cal_status & CALSTAT_ET));
}
