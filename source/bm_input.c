/* ---------------------------------------------------------------------------
 * bm_input.c -- expose the Switch touchscreen & gamepad to UnityEngine.Input
 * and OpenBonk's MyInputManager, plus lightweight runtime graphics tuning.
 * ------------------------------------------------------------------------- */

#include <stdint.h>
#include <switch.h>
#include <string.h>

#include "bm_managed.h"
#include "bm_touch.h"

uint32_t port_frame_count(void);
#include "config.h"
#include "diag.h"
#include "so_util.h"
#include "util.h"

/* UnityEngine.Vector3 / Vector2 -- plain float triples/pairs. */
typedef struct { float x, y, z; } V3;
typedef struct { float x, y; }    V2;

/* UnityEngine.Touch (0x44 bytes). */
typedef struct {
  int32_t fingerId;
  V2      position;
  V2      rawPosition;
  V2      positionDelta;
  float   timeDelta;
  int32_t tapCount;
  int32_t phase;
  int32_t type;
  float   pressure;
  float   maxPressure;
  float   radius;
  float   radiusVariance;
  float   altitudeAngle;
  float   azimuthAngle;
} UTouch;

/* UnityEngine.TouchPhase */
enum { UTP_BEGAN = 0, UTP_MOVED = 1, UTP_STATIONARY = 2, UTP_ENDED = 3, UTP_CANCELED = 4 };

/* ------------------------------------------------------------ frame state */

static bm_touch g_cur[NX_MAX_TOUCH];
static int      g_n;
static V2       g_prev_pos[NX_MAX_TOUCH];
static int      g_prev_valid[NX_MAX_TOUCH];
static V2       g_last_pos = { 0.0f, 0.0f };

static uint32_t g_last_refresh_frame = 0xffffffffu;
static int      g_frame_is_new;

static void refresh(void) {
  uint32_t f = port_frame_count();
  g_frame_is_new = (f != g_last_refresh_frame);
  g_last_refresh_frame = f;

  g_n = bm_touch_poll(g_cur, NX_MAX_TOUCH);

#if DEBUG_LOG
  {
    static int said_polled, said_touch;
    if (!said_polled) {
      said_polled = 1;
      debugPrintf("[input] first Input poll from the engine (hooks are live)\n");
    }
    if (!said_touch && g_n > 0) {
      said_touch = 1;
      debugPrintf("[input] first finger: n=%d id=%d at %.0f,%.0f phase=%d\n",
                  g_n, g_cur[0].id, (double)g_cur[0].x, (double)g_cur[0].y,
                  g_cur[0].phase);
    }
  }
#endif
  for (int i = 0; i < g_n; i++) {
    if (g_cur[i].phase != BM_TOUCH_UP) {
      g_last_pos.x = g_cur[i].x;
      g_last_pos.y = g_cur[i].y;
      break;
    }
  }
}

static int live_count(void) {
  int n = 0;
  for (int i = 0; i < g_n; i++)
    if (g_cur[i].phase != BM_TOUCH_NONE) n++;
  return n;
}

/* ------------------------------------------------------------------ hooks */

static int32_t bmi_touchCount(void)     { refresh(); return live_count(); }
static int32_t bmi_touchSupported(void) { return 1; }
static int32_t bmi_mousePresent(void)   { return 1; }

static void bmi_GetTouch_fill(int32_t index, UTouch *ret);

static V3 bmi_mousePosition(void) {
  refresh();
  V3 v; v.x = g_last_pos.x; v.y = g_last_pos.y; v.z = 0.0f;
  return v;
}

static UTouch bmi_GetTouch(int32_t index) {
  UTouch t;
  bmi_GetTouch_fill(index, &t);
  return t;
}

static void bmi_mousePosition_Injected(V3 *ret) {
  refresh();
  if (!ret) return;
  ret->x = g_last_pos.x;
  ret->y = g_last_pos.y;
  ret->z = 0.0f;
}

static void bmi_GetTouch_Injected(int32_t index, UTouch *ret) {
  bmi_GetTouch_fill(index, ret);
}

static void bmi_GetTouch_fill(int32_t index, UTouch *ret) {
  if (!ret) return;
  memset(ret, 0, sizeof *ret);
  refresh();

  int seen = 0;
  for (int i = 0; i < g_n; i++) {
    if (g_cur[i].phase == BM_TOUCH_NONE) continue;
    if (seen++ != index) continue;

    int slot = g_cur[i].id;
    if (slot < 0 || slot >= NX_MAX_TOUCH) slot = 0;

    ret->fingerId    = g_cur[i].id;
    ret->position.x  = g_cur[i].x;
    ret->position.y  = g_cur[i].y;
    ret->rawPosition = ret->position;

    if (g_prev_valid[slot]) {
      ret->positionDelta.x = g_cur[i].x - g_prev_pos[slot].x;
      ret->positionDelta.y = g_cur[i].y - g_prev_pos[slot].y;
    }
    if (g_frame_is_new) {
      g_prev_pos[slot]   = ret->position;
      g_prev_valid[slot] = (g_cur[i].phase != BM_TOUCH_UP);
    }

    switch (g_cur[i].phase) {
      case BM_TOUCH_DOWN: ret->phase = UTP_BEGAN; break;
      case BM_TOUCH_UP:   ret->phase = UTP_ENDED; break;
      default:
        ret->phase = (ret->positionDelta.x == 0.0f && ret->positionDelta.y == 0.0f)
                   ? UTP_STATIONARY : UTP_MOVED;
        break;
    }

    ret->tapCount    = 1;
    ret->timeDelta   = 1.0f / 60.0f;
    ret->pressure    = 1.0f;
    ret->maxPressure = 1.0f;
    ret->type        = 0;
    return;
  }
  ret->fingerId = -1;
}

static int32_t bmi_GetMouseButton(int32_t button) {
  if (button != 0) return 0;
  refresh();
  for (int i = 0; i < g_n; i++)
    if (g_cur[i].phase == BM_TOUCH_DOWN || g_cur[i].phase == BM_TOUCH_MOVE) return 1;
  return 0;
}

static int32_t bmi_GetMouseButtonDown(int32_t button) {
  if (button != 0) return 0;
  refresh();
  for (int i = 0; i < g_n; i++) if (g_cur[i].phase == BM_TOUCH_DOWN) return 1;
  return 0;
}

static int32_t bmi_GetMouseButtonUp(int32_t button) {
  if (button != 0) return 0;
  refresh();
  for (int i = 0; i < g_n; i++) if (g_cur[i].phase == BM_TOUCH_UP) return 1;
  return 0;
}

static int32_t bmi_anyKey(void)     { refresh(); return bm_touch_any_down(); }
static int32_t bmi_anyKeyDown(void) { return bmi_GetMouseButtonDown(0); }

/* Switch gamepad -> Unity KeyCode mapping for OpenBonk */
static int keycode_held(int32_t kc) {
  static PadState pad;
  static int inited = 0;
  if (!inited) { padInitializeDefault(&pad); inited = 1; }
  padUpdate(&pad);
  u64 h = padGetButtons(&pad);
  HidAnalogStickState ls = padGetStickPos(&pad, 0);
  const int dz = 8000;
  switch (kc) {
    case 119: case 273: return ls.y >  dz || (h & HidNpadButton_Up);            /* W / Up */
    case 115: case 274: return ls.y < -dz || (h & HidNpadButton_Down);          /* S / Down */
    case 97:  case 276: return ls.x < -dz || (h & HidNpadButton_Left);          /* A / Left */
    case 100: case 275: return ls.x >  dz || (h & HidNpadButton_Right);         /* D / Right */
    case 13:  case 101: case 102: return (h & HidNpadButton_A) != 0;            /* Return/E/F -> A */
    case 27:  return (h & (HidNpadButton_B | HidNpadButton_Plus)) != 0;         /* Escape -> B / Plus */
    case 32:  return (h & HidNpadButton_ZR) != 0;                               /* Space  -> ZR (Jump) */
    case 304: return (h & HidNpadButton_ZL) != 0;                               /* LShift -> ZL (Slide) */
    default:  return 0;
  }
}

static uint8_t g_kc_prev[512];
static int32_t bmi_GetKeyInt(int32_t kc) {
  int v = keycode_held(kc);
  if (kc >= 0 && kc < 512) g_kc_prev[kc] = (uint8_t)v;
  return v;
}
static int32_t bmi_GetKeyDownInt(int32_t kc) {
  int v = keycode_held(kc);
  int prev = (kc >= 0 && kc < 512) ? g_kc_prev[kc] : 0;
  if (kc >= 0 && kc < 512) g_kc_prev[kc] = (uint8_t)v;
  return v && !prev;
}
static int32_t bmi_GetKeyUpInt(int32_t kc) {
  int v = keycode_held(kc);
  int prev = (kc >= 0 && kc < 512) ? g_kc_prev[kc] : 0;
  if (kc >= 0 && kc < 512) g_kc_prev[kc] = (uint8_t)v;
  return !v && prev;
}

/* ---- OpenBonk MyInputManager + StandaloneInputModule hooks ---- */
static PadState g_ob_pad;
static int g_ob_pad_init = 0;
static void ob_pad_poll(u64 *held_out, HidAnalogStickState *ls_out, HidAnalogStickState *rs_out) {
  if (!g_ob_pad_init) { padInitializeDefault(&g_ob_pad); g_ob_pad_init = 1; }
  padUpdate(&g_ob_pad);
  if (held_out) *held_out = padGetButtons(&g_ob_pad);
  if (ls_out)   *ls_out   = padGetStickPos(&g_ob_pad, 0);
  if (rs_out)   *rs_out   = padGetStickPos(&g_ob_pad, 1);
}

static int il2cpp_str_eq(void *s, const char *ascii) {
  if (!s || !ascii) return 0;
  int32_t len = *(const int32_t *)((const uint8_t *)s + 0x10);
  const uint16_t *chars = (const uint16_t *)((const uint8_t *)s + 0x14);
  for (int32_t i = 0; i < len; i++) {
    if (!ascii[i] || chars[i] != (uint16_t)(unsigned char)ascii[i]) return 0;
  }
  return ascii[len] == '\0';
}

static float ob_stick_norm(int32_t v) {
  const int32_t dz = 3000;
  if (v > -dz && v < dz) return 0.0f;
  float f = (float)v / 32767.0f;
  if (f >  1.0f) f =  1.0f;
  if (f < -1.0f) f = -1.0f;
  return f;
}

static float bmi_MyInput_GetAxis(void *action_str) {
  u64 h = 0; HidAnalogStickState ls = {0}, rs = {0};
  ob_pad_poll(&h, &ls, &rs);
  if (il2cpp_str_eq(action_str, "Move Horizontal") ||
      il2cpp_str_eq(action_str, "UIHorizontal") ||
      il2cpp_str_eq(action_str, "Horizontal") ||
      il2cpp_str_eq(action_str, "DPadHorizontal") ||
      il2cpp_str_eq(action_str, "NativeMoveHorizontal") ||
      il2cpp_str_eq(action_str, "NativeStickMoveHorizontal") ||
      il2cpp_str_eq(action_str, "NativeChestHorizontal")) {
    float v = ob_stick_norm(ls.x);
    if (h & HidNpadButton_Right) v =  1.0f;
    if (h & HidNpadButton_Left)  v = -1.0f;
    return v;
  }
  if (il2cpp_str_eq(action_str, "Move Vertical") ||
      il2cpp_str_eq(action_str, "UIVertical") ||
      il2cpp_str_eq(action_str, "Vertical") ||
      il2cpp_str_eq(action_str, "DPadVertical") ||
      il2cpp_str_eq(action_str, "NativeMoveVertical") ||
      il2cpp_str_eq(action_str, "NativeStickMoveVertical")) {
    float v = ob_stick_norm(ls.y);
    if (h & HidNpadButton_Up)   v =  1.0f;
    if (h & HidNpadButton_Down) v = -1.0f;
    return v;
  }
  if (il2cpp_str_eq(action_str, "Look Horizontal") ||
      il2cpp_str_eq(action_str, "ControllerLookHorizontal")) {
    return ob_stick_norm(rs.x);
  }
  if (il2cpp_str_eq(action_str, "Look Vertical") ||
      il2cpp_str_eq(action_str, "ControllerLookVertical")) {
    return -ob_stick_norm(rs.y);
  }
  return 0.0f;
}

static int ob_action_held(void *action_str, int *slot_out) {
  u64 h = 0;
  ob_pad_poll(&h, NULL, NULL);
  if (il2cpp_str_eq(action_str, "Jump")) {
    if (slot_out) *slot_out = 0;
    return (h & HidNpadButton_ZR) != 0;
  }
  if (il2cpp_str_eq(action_str, "Interact")) {
    if (slot_out) *slot_out = 1;
    return (h & HidNpadButton_A) != 0;
  }
  if (il2cpp_str_eq(action_str, "Pause")) {
    if (slot_out) *slot_out = 2;
    return (h & HidNpadButton_Plus) != 0;
  }
  if (il2cpp_str_eq(action_str, "Confirm") || il2cpp_str_eq(action_str, "Submit") ||
      il2cpp_str_eq(action_str, "UISubmit")) {
    if (slot_out) *slot_out = 3;
    return (h & HidNpadButton_A) != 0;
  }
  if (il2cpp_str_eq(action_str, "Cancel") || il2cpp_str_eq(action_str, "Back") ||
      il2cpp_str_eq(action_str, "UICancel") || il2cpp_str_eq(action_str, "UIAbort")) {
    if (slot_out) *slot_out = 4;
    return (h & HidNpadButton_B) != 0;
  }
  if (il2cpp_str_eq(action_str, "Ability") || il2cpp_str_eq(action_str, "Dash") ||
      il2cpp_str_eq(action_str, "Slide")   || il2cpp_str_eq(action_str, "Crouch")) {
    if (slot_out) *slot_out = 5;
    return (h & HidNpadButton_ZL) != 0;
  }
  if (slot_out) *slot_out = -1;
  return 0;
}

static uint8_t g_ob_btn_down_prev[8];
static uint8_t g_ob_btn_up_prev[8];
static uint8_t g_ui_btn_prev[8];

static int32_t bmi_MyInput_GetButton(void *action_str) {
  return ob_action_held(action_str, NULL);
}
static int32_t bmi_MyInput_GetButtonDown(void *action_str) {
  int slot = -1;
  int v = ob_action_held(action_str, &slot);
  if (slot < 0) return 0;
  int prev = g_ob_btn_down_prev[slot];
  g_ob_btn_down_prev[slot] = (uint8_t)v;
  return v && !prev;
}
static int32_t bmi_MyInput_GetButtonUp(void *action_str) {
  int slot = -1;
  int v = ob_action_held(action_str, &slot);
  if (slot < 0) return 0;
  int prev = g_ob_btn_up_prev[slot];
  g_ob_btn_up_prev[slot] = (uint8_t)v;
  return !v && prev;
}
static int32_t bmi_Input_GetButtonDown(void *action_str) {
  int slot = -1;
  int v = ob_action_held(action_str, &slot);
  if (slot < 0) return 0;
  int prev = g_ui_btn_prev[slot];
  g_ui_btn_prev[slot] = (uint8_t)v;
  return v && !prev;
}

/* ---- Lightweight QualitySettings overrides + load-time CPU boost ---- */
typedef void *(*il2cpp_resolve_icall_fn)(const char *name);
static il2cpp_resolve_icall_fn g_resolve_icall = NULL;

static void bmi_set_shadows(int32_t v) {
  (void)v;
  if (!g_resolve_icall) return;
  void (*fn)(int32_t) = (void (*)(int32_t))g_resolve_icall(
      "UnityEngine.QualitySettings::set_shadows(UnityEngine.ShadowQuality)");
  if (fn) fn(0);
}
static void bmi_set_shadowDistance(float v) {
  (void)v;
  if (!g_resolve_icall) return;
  void (*fn)(float) = (void (*)(float))g_resolve_icall(
      "UnityEngine.QualitySettings::set_shadowDistance(System.Single)");
  if (fn) fn(0.0f);
}
static void bmi_set_softParticles(int32_t v) {
  (void)v;
  if (!g_resolve_icall) return;
  void (*fn)(int32_t) = (void (*)(int32_t))g_resolve_icall(
      "UnityEngine.QualitySettings::set_softParticles(System.Boolean)");
  if (fn) fn(0);
}
static void bmi_set_antiAliasing(int32_t v) {
  (void)v;
  if (!g_resolve_icall) return;
  void (*fn)(int32_t) = (void (*)(int32_t))g_resolve_icall(
      "UnityEngine.QualitySettings::set_antiAliasing(System.Int32)");
  if (fn) fn(0);
}

void bm_gfx_opt_tick(void) {
  static int gfx_applied = 0;
  if (!gfx_applied && port_frame_count() >= 60) {
    gfx_applied = 1;
    bmi_set_shadows(0);
    bmi_set_shadowDistance(0.0f);
    bmi_set_softParticles(0);
    bmi_set_antiAliasing(0);
  }

  static uint64_t last_tick = 0, boost_until = 0, cooldown_until = 0;
  static int boost_on = 0;
  uint64_t now = armGetSystemTick();
  uint64_t freq = armGetSystemTickFreq();
  if (boost_on && now >= boost_until) {
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    boost_on = 0;
    cooldown_until = now + freq * 2ULL;
  } else if (!boost_on && last_tick != 0 && now >= cooldown_until &&
             (now - last_tick) > (freq / 2ULL)) {
    appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad);
    boost_on = 1;
    boost_until = now + freq * 3ULL;
  }
  last_tick = now;
}

/* ---------------------------------------------------------------- install */

int bm_input_install(so_module *il2cpp) {
  static const uint32_t g_mp   [3] = BMM_G3_Input_get_mousePosition_Injected;
  static const uint32_t g_mpre [3] = BMM_G3_Input_get_mousePresent;
  static const uint32_t g_tsup [3] = BMM_G3_Input_get_touchSupported;
  static const uint32_t g_tcnt [3] = BMM_G3_Input_get_touchCount;
  static const uint32_t g_mb   [3] = BMM_G3_Input_GetMouseButton;
  static const uint32_t g_mbd  [3] = BMM_G3_Input_GetMouseButtonDown;
  static const uint32_t g_mbu  [3] = BMM_G3_Input_GetMouseButtonUp;
  static const uint32_t g_gt   [3] = BMM_G3_Input_GetTouch_Injected;
  static const uint32_t g_ak   [3] = BMM_G3_Input_get_anyKey;
  static const uint32_t g_akd  [3] = BMM_G3_Input_get_anyKeyDown;
  static const uint32_t g_mp2  [3] = BMM_G3_Input_get_mousePosition;
  static const uint32_t g_gt2  [3] = BMM_G3_Input_GetTouch;

  int n = 0;
  n += bm_managed_hook(il2cpp, "Input.get_mousePosition_Injected",
                       BMM_RVA_Input_get_mousePosition_Injected, g_mp,   (void *)&bmi_mousePosition_Injected);
  n += bm_managed_hook(il2cpp, "Input.get_mousePresent",
                       BMM_RVA_Input_get_mousePresent,           g_mpre, (void *)&bmi_mousePresent);
  n += bm_managed_hook(il2cpp, "Input.get_touchSupported",
                       BMM_RVA_Input_get_touchSupported,         g_tsup, (void *)&bmi_touchSupported);
  n += bm_managed_hook(il2cpp, "Input.get_touchCount",
                       BMM_RVA_Input_get_touchCount,             g_tcnt, (void *)&bmi_touchCount);
  n += bm_managed_hook(il2cpp, "Input.GetMouseButton",
                       BMM_RVA_Input_GetMouseButton,             g_mb,   (void *)&bmi_GetMouseButton);
  n += bm_managed_hook(il2cpp, "Input.GetMouseButtonDown",
                       BMM_RVA_Input_GetMouseButtonDown,         g_mbd,  (void *)&bmi_GetMouseButtonDown);
  n += bm_managed_hook(il2cpp, "Input.GetMouseButtonUp",
                       BMM_RVA_Input_GetMouseButtonUp,           g_mbu,  (void *)&bmi_GetMouseButtonUp);
  n += bm_managed_hook(il2cpp, "Input.GetTouch_Injected",
                       BMM_RVA_Input_GetTouch_Injected,          g_gt,   (void *)&bmi_GetTouch_Injected);
  n += bm_managed_hook(il2cpp, "Input.get_anyKey",
                       BMM_RVA_Input_get_anyKey,                 g_ak,   (void *)&bmi_anyKey);
  n += bm_managed_hook(il2cpp, "Input.get_anyKeyDown",
                       BMM_RVA_Input_get_anyKeyDown,             g_akd,  (void *)&bmi_anyKeyDown);

  n += bm_managed_hook(il2cpp, "Input.get_mousePosition  [REAL]",
                       BMM_RVA_Input_get_mousePosition, g_mp2, (void *)&bmi_mousePosition);
  n += bm_managed_hook(il2cpp, "Input.GetTouch           [REAL]",
                       BMM_RVA_Input_GetTouch,          g_gt2, (void *)&bmi_GetTouch);

  static const uint32_t g_gki [3] = BMM_G3_Input_GetKeyInt;
  static const uint32_t g_gkd [3] = BMM_G3_Input_GetKeyDownInt;
  static const uint32_t g_gku [3] = BMM_G3_Input_GetKeyUpInt;
  n += bm_managed_hook(il2cpp, "Input.GetKeyInt",     BMM_RVA_Input_GetKeyInt,     g_gki, (void *)&bmi_GetKeyInt);
  n += bm_managed_hook(il2cpp, "Input.GetKeyDownInt", BMM_RVA_Input_GetKeyDownInt, g_gkd, (void *)&bmi_GetKeyDownInt);
  n += bm_managed_hook(il2cpp, "Input.GetKeyUpInt",   BMM_RVA_Input_GetKeyUpInt,   g_gku, (void *)&bmi_GetKeyUpInt);

  static const uint32_t g_mia [3] = BMM_G3_MyInput_GetAxis;
  static const uint32_t g_mib [3] = BMM_G3_MyInput_GetButton;
  static const uint32_t g_mibd[3] = BMM_G3_MyInput_GetButtonDown;
  static const uint32_t g_mibu[3] = BMM_G3_MyInput_GetButtonUp;
  n += bm_managed_hook(il2cpp, "MyInputManager.GetAxis",       BMM_RVA_MyInput_GetAxis,       g_mia,  (void *)&bmi_MyInput_GetAxis);
  n += bm_managed_hook(il2cpp, "MyInputManager.GetButton",     BMM_RVA_MyInput_GetButton,     g_mib,  (void *)&bmi_MyInput_GetButton);
  n += bm_managed_hook(il2cpp, "MyInputManager.GetButtonDown", BMM_RVA_MyInput_GetButtonDown, g_mibd, (void *)&bmi_MyInput_GetButtonDown);
  n += bm_managed_hook(il2cpp, "MyInputManager.GetButtonUp",   BMM_RVA_MyInput_GetButtonUp,   g_mibu, (void *)&bmi_MyInput_GetButtonUp);

  /* Unity UI StandaloneInputModule (via BaseInput) calls these directly. */
  static const uint32_t g_iar[3] = { 0x14000001u, 0xd10143ffu, 0xf9001bfeu };
  static const uint32_t g_ibd[3] = { 0x14000001u, 0xd10143ffu, 0xf9001bfeu };
  n += bm_managed_hook(il2cpp, "Input.GetAxisRaw",    0x035d8b78u, g_iar, (void *)&bmi_MyInput_GetAxis);
  n += bm_managed_hook(il2cpp, "Input.GetButtonDown", 0x035d8ce8u, g_ibd, (void *)&bmi_Input_GetButtonDown);

  /* OpenBonk hardcodes MyInputManager.IsUsingController() to return false.
   * Patch only its first instruction (4 bytes): mov w0, wzr -> mov w0, #1. */
  {
    uint32_t *p = (uint32_t *)((uintptr_t)il2cpp->load_virtbase + 0x01b16dc4u);
    if (p[0] == 0x2a1f03e0u && p[1] == 0xd65f03c0u) {
      static const uint32_t mov_w0_1 = 0x52800020u;
      if (so_patch_code(p, &mov_w0_1, sizeof(mov_w0_1)) == 0) {
        debugPrintf("[input] patched MyInputManager.IsUsingController -> true\n");
        n++;
      }
    }
  }

  g_resolve_icall = (il2cpp_resolve_icall_fn)so_try_find_addr_rx(il2cpp, "il2cpp_resolve_icall");
  static const uint32_t g_qs[3] = { 0xf81e0ffeu, 0xa9014ff4u, 0xd0004c94u };
  n += bm_managed_hook(il2cpp, "QualitySettings.set_shadows",        0x03564ca4u, g_qs, (void *)&bmi_set_shadows);
  n += bm_managed_hook(il2cpp, "QualitySettings.set_shadowDistance", 0x03564ce0u, g_qs, (void *)&bmi_set_shadowDistance);
  n += bm_managed_hook(il2cpp, "QualitySettings.set_softParticles",  0x03564dccu, g_qs, (void *)&bmi_set_softParticles);
  n += bm_managed_hook(il2cpp, "QualitySettings.set_antiAliasing",   0x03564e44u, g_qs, (void *)&bmi_set_antiAliasing);

  debugPrintf("[input] %d hooks/patches installed (touch + gamepad + menu UI + gfx opt)\n", n);
  if (n == 0)
    debugPrintf("[input] NONE installed -- the game will be unplayable. Regenerate\n"
                "        bm_managed.h from a dump.cs matching THIS libil2cpp.\n");
  return n;
}