#include "held.h"

#include <math.h>

static bool known_key(uint32_t page, uint32_t usage) {
  return (page == 0x07 && usage > 0 && usage <= 0xFF) || (page == 0x0C && usage > 0 && usage <= 0xFFFF);
}
static int find(const Held *h, uint64_t key) {
  for (int i = 0; i < h->key_count; i++)
    if (h->keys[i] == key) return i;
  return -1;
}

static bool apply_touch(Held *h, IosmControl *c) {
  if ((c->type == IOSM_TOUCH_DOWN) == h->touching) return false;
  if (isnan(c->v.xy[0]) || isnan(c->v.xy[1])) {
    if (c->type != IOSM_TOUCH_UP) return false;
    c->v.xy[0] = h->x;
    c->v.xy[1] = h->y;
  }
  h->x = c->v.xy[0] = fminf(fmaxf(c->v.xy[0], 0), 1);
  h->y = c->v.xy[1] = fminf(fmaxf(c->v.xy[1], 0), 1);
  h->touching = c->type != IOSM_TOUCH_UP;
  return true;
}

bool held_apply(Held *h, IosmControl *c) {
  if (c->type == IOSM_TOUCH_DOWN || c->type == IOSM_TOUCH_MOVE || c->type == IOSM_TOUCH_UP) return apply_touch(h, c);
  if (c->type != IOSM_KEY_DOWN && c->type != IOSM_KEY_UP) return false;
  const uint32_t page = c->v.key[0], usage = c->v.key[1];
  if (!known_key(page, usage)) return false;
  const uint64_t key = (uint64_t)page << 32 | usage;
  const int at = find(h, key);
  if (c->type == IOSM_KEY_DOWN) {
    if (at >= 0 || h->key_count == HELD_KEYS) return false;
    h->keys[h->key_count++] = key;
  } else {
    if (at < 0) return false;
    h->keys[at] = h->keys[--h->key_count];
  }
  return true;
}

int held_release(Held *h, IosmControl *out, int cap) {
  int n = 0;
  if (h->touching && n < cap) {
    out[n++] = (IosmControl){.type = IOSM_TOUCH_UP, .v.xy = {h->x, h->y}};
    h->touching = false;
  }
  while (h->key_count && n < cap) {
    const uint64_t key = h->keys[--h->key_count];
    out[n++] = (IosmControl){.type = IOSM_KEY_UP, .v.key = {(uint32_t)(key >> 32), (uint32_t)key}};
  }
  return n;
}