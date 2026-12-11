#pragma once
// Internal: tileable noise textures for the volumetric clouds (built once on the CPU).
#include <cstdint>

namespace ember::clouds {
// 3D RGBA8 texture, `size`^3, repeats in every direction:
//   r = Perlin-Worley (big round shapes), g/b/a = Worley at 3 frequencies (detail erosion)
uint32_t CreateShapeNoise(int size);
// 2D RGBA8 weather map, `size`^2, repeating: r = coverage, g = cloud height (type), b = local density
uint32_t CreateWeatherMap(int size);
} // namespace ember::clouds
