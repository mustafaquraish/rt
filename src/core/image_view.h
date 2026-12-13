#pragma once
#include <core/math.h>

// Non-owning RGB view. Images and packed textures use the same addressing,
// wrapping and filtering; neither needs to know who allocated the pixels.
struct ImageView {
  const RT_DEVICE float *data;
  int width, height;

  Colour pixel(int x, int y) const {
    int i = 3 * (y * width + x);
    return Colour(data[i], data[i + 1], data[i + 2]);
  }
  Colour get(float u, float v) const {
    float x = clamp(modulus(u, 1.0f) * (width - 1), 0.0f, float(width - 1));
    float y = clamp(modulus(v, 1.0f) * (height - 1), 0.0f, float(height - 1));
    int x0 = int(x), y0 = int(y), x1 = int(ceil(x)), y1 = int(ceil(y));
    return bilerp(x - x0, y - y0, pixel(x0, y0), pixel(x1, y0),
                                  pixel(x0, y1), pixel(x1, y1));
  }
  Colour get(Vec2 uv) const { return get(uv.x, 1 - uv.y); }
};
