#pragma once
// GLSL sources. Each program = "#version 330 core" + optional defines + COMMON + body.

[[maybe_unused]] static const char* SH_COMMON = R"GLSL(
uniform vec3 uCamPos;
uniform float uTime;
uniform vec3 uLightDir;     // direction towards main light (sun or moon)
uniform vec3 uLightCol;     // linear radiance of main light
uniform vec3 uSkyAmb;
uniform vec3 uGroundAmb;
uniform vec3 uFogCol;       // horizon color
uniform vec3 uZenith;
uniform vec3 uSunDir;
uniform vec3 uSunGlow;
uniform float uFogDensity;   // haze extinction at sea level (1/m); under water: 1 / murk distance
uniform float uFogHeight;    // haze scale height (m); 0 = plain distance fog (under water)
uniform float uFogEnd;       // horizontal distance where the drawn world ends (fully hazed there); 0 = none
uniform float uMist;
uniform float uHaze;         // dense near haze (jungle interior, blizzard, mists), applied in full even on summits
uniform float uExposure;
uniform float uNight;
uniform vec3 uOffset;        // chunk origin relative to the render origin
uniform vec2 uNoiseOffset;   // render origin (mod 65536) so procedural patterns stay continuous
// cascaded shadow maps
uniform sampler2DArrayShadow uShadowMap;
uniform mat4 uShadowMats[4];
uniform vec4 uCascadeEnds;   // distance from the camera where each cascade ends
uniform vec4 uCascadeTexel;  // world size of one texel per cascade (normal offset)
uniform vec4 uCascadeBias;   // depth bias per cascade (depth units)
uniform int uCascadeCount;
uniform int uPcf;            // filter radius in texels (1 = 3x3, 2 = 5x5)
uniform float uShadowOn;     // 0..1 weight
uniform float uShadowFar;
uniform float uFarCut;       // >0: discard fragments closer than this (distant terrain under the loaded chunks)
uniform float uFarOuter;     // >0: discard fragments farther than this (where the next, coarser level takes over)
uniform float uFarFill;      // 1: distant terrain drawn in the near pass, only where no chunk is loaded yet
uniform sampler2D uChunkMask;  // 1 texel per chunk around the player: 1 = loaded and drawn by the near pass
uniform vec3 uMaskInfo;        // xy: position of texel (0,0)'s corner, z: mask size in texels
uniform sampler2D uStormMap;   // blizzard around the player (storm.h): r strength 0..1, g top of the storm (world y)
uniform vec4 uStormInfo;       // xy: render-local corner of texel (0,0), z: texel size, w: texels (0 = no storm)
uniform vec3 uStormCol;        // colour of the driven snow
uniform float uStormSigma;     // extinction inside the storm (1/m), breathing with the gusts
uniform float uStormTop;       // highest top of the storm in the map (world y): nothing above
uniform vec4 uStormBox;        // render-local x0, z0, x1, z1 around the stormy cells: nothing outside

bool chunkDrawn(vec2 p) {
  ivec2 t = ivec2(floor((p - uMaskInfo.xy) / 128.0));
  int n = int(uMaskInfo.z);
  if (t.x < 0 || t.y < 0 || t.x >= n || t.y >= n) return false;
  return texelFetch(uChunkMask, t, 0).r > 0.5;
}
// distant tiles under the loaded world: hidden where a chunk covers them; where a chunk is still missing
// (fast flight outruns the streaming) they fill the hole instead of leaving the sky showing through
bool farDiscard(vec3 wp) {
  float hd = length(wp.xz - uCamPos.xz);
  if (uFarOuter > 0.0 && hd >= uFarOuter) return true;
  if (uFarCut <= 0.0) return false;
  bool inside = hd < uFarCut;
  bool covered = inside && chunkDrawn(wp.xz);
  return uFarFill > 0.5 ? (covered || !inside) : covered;
}

vec3 toLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }

float hash12(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
             mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
// value noise whose lattice repeats every 'period' cells: (local + uNoiseOffset) * f stays
// continuous when the origin offset wraps at 65536 m, as long as 65536 * f is a whole number.
float vnoiseP(vec2 p, float period) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  vec2 i0 = mod(i, period), i1 = mod(i + 1.0, period);
  return mix(mix(hash12(i0), hash12(vec2(i1.x, i0.y)), u.x),
             mix(hash12(vec2(i0.x, i1.y)), hash12(i1), u.x), u.y);
}
// value noise with 'n' cycles per 4096 m: continuous where p wraps (p = position mod 4096)
float pn(vec2 p, float n) { return vnoiseP(p * (n / 4096.0), n); }
// octave weight that fades a feature of size 'cell' metres once a pixel covers a good part of it
float lodK(float cell, float fw) { return 1.0 - smoothstep(0.2 * cell, 0.7 * cell, fw); }
// a faded octave: pn blended to its mean 0.5 with weight k, not evaluated at all once fully faded
float pnFade(vec2 p, float n, float k) { return k > 0.001 ? mix(0.5, pn(p, n), k) : 0.5; }
float vnoisePFade(vec2 p, float period, float k) { return k > 0.001 ? mix(0.5, vnoiseP(p, period), k) : 0.5; }
float fbm2(vec2 p) {
  float s = 0.0, a = 0.5;
  for (int i = 0; i < 5; i++) { s += a * vnoise(p); p = mat2(1.6, 1.2, -1.2, 1.6) * p; a *= 0.5; }
  return s;
}

vec3 fogColorDir(vec3 d) {
  float s = max(dot(d, uSunDir), 0.0);
  return uFogCol + uSunGlow * (pow(s, 8.0) * 0.6 + pow(s, 48.0) * 0.4);
}
// Haze between the camera and wp: exponential height fog integrated along the ray (the air thins with
// altitude, so summits and the view from them stay clear), faded completely where the world ends.
float hazeAmount(vec3 wp) {
  vec3 dv = wp - uCamPos;
  float dist = length(dv);
  if (uFogHeight <= 0.0) return 1.0 - exp(-pow(dist * uFogDensity, 1.7));
  float a = 1.0 / uFogHeight;
  float y0 = max(uCamPos.y - 10.0, 0.0), y1 = max(wp.y - 10.0, 0.0);
  float dy = y1 - y0;
  float e0 = exp(-y0 * a);
  float g = abs(dy) > 1.0 ? (e0 - exp(-y1 * a)) / (dy * a) : e0;
  float f = 1.0 - exp(-uFogDensity * dist * g);
  if (uFogEnd > 0.0) f = max(f, smoothstep(uFogEnd * 0.70, uFogEnd, length(dv.xz)));
  return f;
}
#ifdef FRAGMENT
// Blizzard: the storm map integrated along the ray from the camera (at most 2.5 km), denser samples near the
// eye (where the storm is seen through), jittered per pixel against banding. Returns the opacity 0..1.
float stormDensity(vec3 p) {
  vec2 s = texture(uStormMap, (p.xz - uStormInfo.xy) / (uStormInfo.z * uStormInfo.w)).rg;
  if (s.r <= 0.0) return 0.0;
  s.r = smoothstep(0.0, 80.0, s.r);  // the distance inside the mountains -> strength (STORM_RAMP in storm.cpp)
  // drifting billows of snow, a ragged top
  vec2 q = p.xz + uNoiseOffset;
  float drift = vnoise(q * 0.011 + vec2(uTime * 0.09, uTime * 0.03));
  float billow = vnoise(q * 0.031 - vec2(uTime * 0.14, uTime * 0.05));
  float top = s.g - 60.0 * billow - 30.0 * drift - 90.0 * (1.0 - s.r);  // lower towards its edge (storm.cpp)
  return s.r * (1.0 - smoothstep(top - 70.0, top, p.y)) * (0.6 + 0.8 * drift);
}
float stormAmount(vec3 wp) {
  if (uStormInfo.w <= 0.0) return 0.0;
  vec3 dv = wp - uCamPos;
  float len = length(dv);
  if (len < 0.01) return 0.0;
  vec3 d = dv / len;
  // only the stretch of the ray below the highest storm top
  float t0 = 0.0, t1 = min(len, 2500.0);
  if (d.y > 1e-4) t1 = min(t1, max(uStormTop - uCamPos.y, 0.0) / d.y);
  else if (uCamPos.y > uStormTop) t0 = d.y < -1e-4 ? (uCamPos.y - uStormTop) / -d.y : t1;
  // and only the stretch inside the box around the storm (most rays miss it: no integration at all)
  vec2 dd = vec2(abs(d.x) < 1e-6 ? 1e-6 : d.x, abs(d.z) < 1e-6 ? 1e-6 : d.z);
  vec2 ta = (uStormBox.xy - uCamPos.xz) / dd, tb = (uStormBox.zw - uCamPos.xz) / dd;
  vec2 tn = min(ta, tb), tf = max(ta, tb);
  t0 = max(t0, max(tn.x, tn.y));
  t1 = min(t1, min(tf.x, tf.y));
  if (t1 <= t0) return 0.0;
  float L = t1 - t0;
  float j = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  const int N = 20;
  float tau = 0.0;
  for (int i = 0; i < N; i++) {
    float a = float(i) / float(N), b = float(i + 1) / float(N);
    a *= a * L; b *= b * L;
    tau += stormDensity(uCamPos + d * (t0 + mix(a, b, j))) * (b - a);
    if (tau * uStormSigma > 6.0) break;
  }
  return 1.0 - exp(-tau * uStormSigma);
}
#endif
#ifdef FRAGMENT
// dense near haze of the biome air (jungle humidity, snowstorm, marsh mist): limits the sight distance
float nearHaze(vec3 wp) { return 1.0 - exp(-pow(length(wp - uCamPos) * uHaze, 1.7)); }
vec3 applyFog(vec3 c, vec3 wp) {
  vec3 dv = wp - uCamPos;
  float dist = length(dv);
  vec3 d = dv / max(dist, 1e-3);
  float f = max(hazeAmount(wp), nearHaze(wp));
  float mh = exp(-max(wp.y - 9.0, 0.0) * 0.07);
  float m = uMist * mh * (1.0 - exp(-dist * 0.008));
  f = clamp(f + m * (1.0 - f), 0.0, 1.0);
  return mix(mix(c, fogColorDir(d), f), uStormCol, stormAmount(wp));
}
#endif
float sampleCascade(int i, vec3 wp, vec3 n) {
  vec3 p = wp + n * (uCascadeTexel[i] * 1.5);
  vec3 c = (uShadowMats[i] * vec4(p, 1.0)).xyz * 0.5 + 0.5;
  if (c.x <= 0.0 || c.x >= 1.0 || c.y <= 0.0 || c.y >= 1.0 || c.z >= 1.0) return 1.0;
  float texel = 1.0 / float(textureSize(uShadowMap, 0).x);
  float z = c.z - uCascadeBias[i];
  float sum = 0.0, cnt = 0.0;
  for (int y = -uPcf; y <= uPcf; y++)
    for (int x = -uPcf; x <= uPcf; x++) {
      // tent weights give a soft, stable penumbra (hardware PCF adds bilinear smoothing)
      float w = (float(uPcf) + 1.0 - abs(float(x)) * 0.5) * (float(uPcf) + 1.0 - abs(float(y)) * 0.5);
      sum += w * texture(uShadowMap, vec4(c.xy + vec2(float(x), float(y)) * texel, float(i), z));
      cnt += w;
    }
  return sum / cnt;
}
float shadowFactor(vec3 wp, vec3 n) {
  if (uShadowOn <= 0.0 || uCascadeCount == 0) return 1.0;
  float d = length(wp - uCamPos);
  if (d > uShadowFar) return 1.0;
  int i = 0;
  for (; i < uCascadeCount - 1; i++)
    if (d < uCascadeEnds[i]) break;
  float s = sampleCascade(i, wp, n);
  float end = uCascadeEnds[i];
  float start = i > 0 ? uCascadeEnds[i - 1] : 0.0;
  float zone = (end - start) * 0.15;
  if (i < uCascadeCount - 1 && d > end - zone) s = mix(s, sampleCascade(i + 1, wp, n), smoothstep(end - zone, end, d));
  float fade = smoothstep(uShadowFar * 0.82, uShadowFar, d);
  return mix(1.0, mix(s, 1.0, fade), uShadowOn);
}
// n faces the viewer. Foliage (sss > 0): soft wrap lighting on the lit side, and on the shadow side only the
// light shining through the thin leaves, so leaves seen from below or against the light stay darker than
// sunlit ones (their ambient comes from the ground side too).
vec3 shade(vec3 albedo, vec3 n, vec3 wp, float ao, float sss) {
  float ndl = dot(n, uLightDir);
  float w = sss * 0.6;
  float direct = sss > 0.0 ? max((ndl + w) / (1.0 + w), 0.0) + max(-ndl, 0.0) * sss * 0.45 : max(ndl, 0.0);
  float sh = shadowFactor(wp, ndl < 0.0 ? -n : n);
  vec3 amb = mix(uGroundAmb, uSkyAmb, n.y * 0.5 + 0.5);
  return albedo * (amb * ao + uLightCol * direct * sh);
}
vec3 finalColor(vec3 c) {
  float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = mix(c, vec3(lum), 0.12);                                   // tame saturation
  c = mix(c, lum * vec3(0.55, 0.72, 1.0) * 1.1, uNight * 0.6);  // scotopic night vision
  c *= uExposure;
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}
)GLSL";

// ------------------------------------------------------------------ terrain
[[maybe_unused]] static const char* SH_TERRAIN_VS = R"GLSL(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNrm;   // xyz normal, w snow cover (> 0) or sand (< 0)
layout(location = 2) in vec4 aCol;   // rgb albedo, a bare rock
layout(location = 3) in float aIce;  // lake ice
uniform mat4 uViewProj;
out vec3 vWPos;
out vec3 vNrm;
out vec3 vCol;
out vec3 vMat;                       // rock, snow, sand
out float vIce;
void main() {
  vWPos = aPos + uOffset;
  vIce = aIce;
  vNrm = aNrm.xyz;
  vCol = toLinear(aCol.rgb);
  vMat = vec3(aCol.a, max(aNrm.w, 0.0), max(-aNrm.w, 0.0));
  gl_Position = uViewProj * vec4(vWPos, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_TERRAIN_FS = R"GLSL(
in vec3 vWPos;
in vec3 vNrm;
in vec3 vCol;
in vec3 vMat;
in float vIce;
out vec4 oColor;
uniform float uUnderwater;
uniform float uWaterY;
uniform float uWet;   // 0..1 ground wet from the rain
void main() {
#ifdef SHADOW
  oColor = vec4(1.0);
#else
  if (farDiscard(vWPos)) discard;
  vec3 n = normalize(vNrm);
  vec2 np = vWPos.xz + uNoiseOffset;
  float rock = clamp(vMat.x, 0.0, 1.0), snow = clamp(vMat.y, 0.0, 1.0), sand = clamp(vMat.z, 0.0, 1.0);
  // lake ice: the vertex value is a wide ramp across the shore; the shoreline is where it crosses 0.5,
  // wobbled by noise and anti-aliased (a per-vertex step drew the terrain triangles as a sawtooth)
  float iceRaw = clamp(vIce, 0.0, 1.0), ice = 0.0;
  if (iceRaw > 0.01) {
    vec2 ip = mod(np, 4096.0);
    float e = iceRaw + (pn(ip, 520.0) * 0.65 + pn(ip + vec2(13.0, 57.0), 1900.0) * 0.35 - 0.5) * 0.22;
    float aa = fwidth(e) * 0.8 + 0.003;
    ice = smoothstep(0.5 - aa, 0.5 + aa, e);
    snow *= 1.0 - ice;
    rock *= 1.0 - ice;
  }
  // small-scale relief in the shading: wind-sculpted ripples on snow, facets on bare rock (fades with distance)
  float camD = length(vWPos - uCamPos);
  float bumpK = (snow * 0.22 + rock * (1.0 - snow) * 0.35) * (1.0 - smoothstep(80.0, 450.0, camD));
  if (bumpK > 0.01) {
    vec2 q = np * 0.25;
    float b0 = vnoiseP(q, 16384.0), bx = vnoiseP(q + vec2(0.35, 0.0), 16384.0), bz = vnoiseP(q + vec2(0.0, 0.35), 16384.0);
    vec2 q2 = np * 0.07;
    float c0 = vnoiseP(q2, 4096.0), cx = vnoiseP(q2 + vec2(0.35, 0.0), 4096.0), cz = vnoiseP(q2 + vec2(0.0, 0.35), 4096.0);
    vec2 g = vec2(bx - b0, bz - b0) * 2.0 + vec2(cx - c0, cz - c0) * 0.8;
    // a gentle tilt within the surface plane only: strong or flipped normals read as dark blotches on cliffs
    vec3 tilt = vec3(-g.x, 0.0, -g.y) * bumpK * 1.6;
    n = normalize(n + tilt - n * dot(tilt, n));
  }
  // Ground detail: domain-warped multi-octave noise (no lattice shows), soft contrasts, each octave fading out
  // once a pixel covers it (no shimmering, no "QR code" squares at a distance).
  vec2 p4 = mod(np, 4096.0);
  float fw = max(length(fwidth(vWPos.xz)), 0.002);
  vec2 wq = p4 + (vec2(pn(p4, 200.0), pn(p4 + vec2(37.1, 11.7), 200.0)) - 0.5) * 9.0;  // ~20 m warp
  float kw = lodK(4.5, fw);
  if (kw > 0.001) wq += (vec2(pn(wq + vec2(5.3, 71.9), 900.0), pn(wq + vec2(63.2, 4.4), 900.0)) - 0.5) * 2.2 * kw;
  float big = pn(wq, 300.0);                                                    // ~14 m mottling
  float mid = pnFade(wq + vec2(17.3, 3.1), 1500.0, lodK(2.7, fw));        // ~2.7 m tufts and patches
  float fine = pnFade(wq * 1.37 + vec2(3.7, 9.1), 5000.0, lodK(0.8, fw)); // ~0.8 m grain
  float grain = 0.86 + 0.20 * big + 0.16 * (mid - 0.5) + 0.10 * (fine - 0.5);
  grain = mix(grain, 0.95 + 0.05 * big + 0.04 * (fine - 0.5), snow);
  vec3 alb = vCol * grain;
  float soft = (1.0 - rock) * (1.0 - snow);
  // vegetated ground: drier and fresher swathes (a few metres, warped, soft edges) and tufts
  float veg = soft * (1.0 - sand);
  float hue = smoothstep(0.35, 0.75, pn(wq * 0.8 + vec2(41.0, 7.0), 520.0));
  alb = mix(alb, alb * mix(vec3(1.14, 1.04, 0.72), vec3(0.80, 1.04, 0.86), hue), veg * 0.85);
  alb *= 1.0 + veg * ((big - 0.5) * 0.22 + (mid - 0.5) * 0.12);  // patchy density of the sward
  // sand: wind ripples (~0.5 m, bent by the warp) with a light crest / shaded trough, fading with distance
  if (sand > 0.05) {
    float rk = sand * soft * lodK(0.9, fw) * (0.55 + 0.45 * smoothstep(0.3, 0.7, big));
    if (rk > 0.001) {
      vec2 rq = wq + (vec2(pn(wq + vec2(3.0, 9.0), 1800.0), pn(wq + vec2(8.0, 2.0), 1800.0)) - 0.5) * 0.8;
      float ph = dot(rq, vec2(0.83, 0.56)) * 12.0 + pn(rq, 700.0) * 5.0;
      float rip = 0.5 + 0.5 * sin(ph);
      rip = rip * rip;
      alb *= 1.0 + (rip - 0.35) * 0.16 * rk;
    }
    alb = mix(alb, alb * vec3(1.05, 1.0, 0.92), sand * (big - 0.5) * 0.5);
  }
  // bare rock: blotches, facets and grit. The lookups are sheared by the height (two different
  // directions) so steep faces get a 2D pattern too, with no horizontal layering (it read as stripes).
  if (rock > 0.01) {
    float y = vWPos.y;
    float blotch = vnoiseP(np * 0.25 + vec2(y * 0.21, -y * 0.17), 16384.0);
    float facet = vnoisePFade(np * 1.0 + vec2(-y * 0.83, y * 0.61), 65536.0, lodK(1.5, fw));
    float grit = vnoisePFade(np * 0.5 + vec2(y * 0.37, y * 0.44), 32768.0, lodK(3.0, fw));
    alb *= mix(1.0, (0.86 + 0.28 * blotch) * (0.84 + 0.22 * facet + 0.1 * grit), rock * (1.0 - snow));
  }
  // grassy speckles on flat, soft ground
  float flatK = smoothstep(0.75, 0.95, n.y) * (1.0 - rock) * (1.0 - snow);
  alb = mix(alb, alb * vec3(0.88, 1.10, 0.82), flatK * smoothstep(0.50, 0.72, mid) * 0.45);  // fresher grass tufts
  // wet darkening near the water line; on sand the swash runs up and drains back with the waves (~5 s)
  float wetTop = 10.6;
  if (sand > 0.3) {
    float sw = 0.5 + 0.5 * sin(uTime * 1.2566 + pn(wq, 35.0) * 3.0);
    wetTop = 10.2 + 0.4 * sw * sw;
  }
  alb *= mix(0.62, 1.0, smoothstep(wetTop - 0.5, wetTop, vWPos.y));
  alb *= 1.0 - uWet * 0.3 * (1.0 - snow);  // soaked by the rain
  // underwater caustics
  if (uUnderwater > 0.5 && vWPos.y < uWaterY) {
    vec2 cp = np * 0.34375 + vec2(uTime * 0.13, uTime * 0.09);
    float cst = pow(1.0 - abs(vnoiseP(cp, 22528.0) - vnoiseP(cp * 1.75 + 3.1, 39424.0)), 6.0);
    alb *= 0.8 + 0.9 * cst * exp(-(uWaterY - vWPos.y) * 0.3);
  }
  // lake ice: smooth (none of the ground grain), with white cracks, frosted patches and trapped bubbles
  if (ice > 0.01) {
    vec2 cq = wq + (vec2(pn(wq + vec2(9.0, 4.0), 900.0), pn(wq + vec2(2.0, 7.0), 900.0)) - 0.5) * 2.0;
    // cracks: hairlines one or two pixels wide (fwidth keeps them thin at any distance)
    float l1 = abs(pn(cq, 520.0) - 0.5), l2 = abs(pn(cq * 1.3 + vec2(31.0, 5.0), 1400.0) - 0.5);
    float crack = (1.0 - smoothstep(0.0, fwidth(l1) * 1.2 + 0.0008, l1)) * 0.7 * lodK(3.0, fw) +
                  (1.0 - smoothstep(0.0, fwidth(l2) * 1.0 + 0.0015, l2)) * 0.45 * lodK(1.2, fw);
    // clear black ice and white frosted / snow-dusted patches
    float clear = smoothstep(0.55, 0.75, pn(wq + vec2(70.0, 13.0), 160.0));
    // dark clear ice in the middle, whiter (snow-dusted, frosted) patches and a frosted rim along the shore
    float frost = smoothstep(0.3, 0.7, pn(wq + vec2(4.0, 6.0), 50.0)) * 0.6;
    frost = max(frost, (1.0 - smoothstep(0.5, 0.6, iceRaw)) * 0.7);
    vec3 iceC = toLinear(mix(vec3(0.24, 0.36, 0.44), vec3(0.66, 0.74, 0.80), frost));
    vec3 iceAlb = iceC * (0.96 + 0.08 * big) * mix(1.0, 0.55, clear * (1.0 - frost));
    iceAlb = mix(iceAlb, toLinear(vec3(0.82, 0.88, 0.93)), clamp(crack, 0.0, 1.0) * 0.38);
    alb = mix(alb, iceAlb, ice);
    n = normalize(mix(n, vec3(0.0, 1.0, 0.0), ice));
  }
  vec3 c = shade(alb, n, vWPos, 1.0, 0.0);
  if (ice > 0.01) {  // glossy: the sky and the sun mirrored in the clear ice
    vec3 v = normalize(uCamPos - vWPos);
    float fres = 0.03 + 0.97 * pow(1.0 - max(v.y, 0.0), 5.0);
    vec3 r = reflect(-v, vec3(0.0, 1.0, 0.0));
    vec3 sky = mix(fogColorDir(r), uZenith, pow(clamp(r.y, 0.0, 1.0), 0.6));
    c = mix(c, sky * 0.8, fres * 0.35 * ice);
    float spec = pow(max(dot(r, uLightDir), 0.0), 220.0) * 2.5 * ice;
    if (spec > 0.001) c += uLightCol * spec * shadowFactor(vWPos, vec3(0.0, 1.0, 0.0));
  }
  // snow sparkle: tiny glints facing the light (the shadow is only looked up under a glint)
  float kGlint = lodK(0.6, fw);
  if (snow > 0.3 && kGlint > 0.001 && vnoiseP(np * 9.0, 589824.0) > 0.985) {
    vec3 v = normalize(uCamPos - vWPos);
    c += uLightCol * kGlint * snow * 0.6 * max(dot(reflect(-uLightDir, n), v), 0.0) * shadowFactor(vWPos, n);
  }
  c = applyFog(c, vWPos);
  oColor = vec4(finalColor(c), 1.0);
#endif
}
)GLSL";

// ------------------------------------------------------------------ vegetation (instanced)
[[maybe_unused]] static const char* SH_VEG_VS = R"GLSL(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in float aFlex;
layout(location = 4) in vec4 iPosScale;
layout(location = 5) in vec4 iRotTint;
uniform mat4 uViewProj;
uniform float uWind;
uniform float uSway;
uniform float uFadeFar;   // >0 : shrink with distance
out vec3 vWPos;
out vec3 vNrm;
out vec3 vCol;
void main() {
  float c = cos(iRotTint.x), s = sin(iRotTint.x);
  vec3 p = aPos * iPosScale.w;
  p = vec3(c * p.x - s * p.z, p.y, s * p.x + c * p.z);
  vec3 n = vec3(c * aNrm.x - s * aNrm.z, aNrm.y, s * aNrm.x + c * aNrm.z);
  if (uFadeFar > 0.0) {
    float d = length(iPosScale.xz + uOffset.xz - uCamPos.xz);
    p *= 1.0 - smoothstep(uFadeFar * 0.6, uFadeFar, d);
  }
  vec3 wp = iPosScale.xyz + uOffset + p;
  float ph = dot(iPosScale.xz + uOffset.xz + uNoiseOffset, vec2(0.110255, 0.169696));
  float w = sin(uTime * 1.1 + ph) * 0.55 + sin(uTime * 2.3 + ph * 1.9) * 0.3 + sin(uTime * 4.7 + ph * 3.1 + aPos.y * 2.0) * 0.15;
  float gust = 0.6 + 0.4 * sin(uTime * 0.23 + (iPosScale.x + uOffset.x + uNoiseOffset.x) * 0.0099709);
  wp.xz += vec2(0.8, 0.55) * (w * aFlex * uWind * uSway * gust * iPosScale.w);
  wp.y -= abs(w) * aFlex * uWind * uSway * 0.15 * iPosScale.w;
  vWPos = wp;
  vNrm = n;
  // tint: rgb in iRotTint.yzw (around 1.0)
  vCol = toLinear(aCol) * iRotTint.yzw;
  gl_Position = uViewProj * vec4(wp, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_VEG_FS = R"GLSL(
in vec3 vWPos;
in vec3 vNrm;
in vec3 vCol;
out vec4 oColor;
uniform float uSSS;
void main() {
#ifdef SHADOW
  oColor = vec4(1.0);
#else
  vec3 n = normalize(vNrm);
  if (!gl_FrontFacing) n = -n;
  vec3 c = shade(vCol, n, vWPos, 1.0, uSSS);
  c = applyFog(c, vWPos);
  oColor = vec4(finalColor(c), 1.0);
#endif
}
)GLSL";

// ------------------------------------------------------------------ creatures (instanced, part-animated)
[[maybe_unused]] static const char* SH_CREATURE_VS = R"GLSL(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec3 aPivot;
layout(location = 4) in float aPart;
layout(location = 5) in vec4 iPosYaw;   // xyz, yaw
layout(location = 6) in vec4 iAnim;     // scale, phase, amplitude, headDown
layout(location = 7) in vec4 iTilt;     // pitch, roll, bodyLift, tint
uniform mat4 uViewProj;
out vec3 vWPos;
out vec3 vNrm;
out vec3 vCol;

mat3 rotX(float a) { float c = cos(a), s = sin(a); return mat3(1, 0, 0, 0, c, s, 0, -s, c); }
mat3 rotY(float a) { float c = cos(a), s = sin(a); return mat3(c, 0, -s, 0, 1, 0, s, 0, c); }
mat3 rotZ(float a) { float c = cos(a), s = sin(a); return mat3(c, s, 0, -s, c, 0, 0, 0, 1); }

void main() {
  int part = int(aPart + 0.5);
  float ph = iAnim.y, amp = iAnim.z;
  mat3 R = mat3(1.0);
  if (part == 1 || part == 4) R = rotX(sin(ph) * 0.75 * amp);
  else if (part == 2 || part == 3) R = rotX(sin(ph + 3.14159) * 0.75 * amp);
  else if (part == 5) R = rotY(sin(ph * 0.5 + 1.0) * (0.12 + 0.25 * amp)) * rotX(0.05 * sin(ph));
  else if (part == 6) R = rotX(iAnim.w + sin(ph * 2.0) * 0.04 * amp);
  else if (part == 7) R = rotZ(sin(ph) * amp);
  else if (part == 8) R = rotZ(-sin(ph) * amp);
  else if (part == 9) R = rotZ(sin(ph - 2.0) * 0.8 * amp);    // rear flipper pair: same stroke, a beat later
  else if (part == 10) R = rotZ(-sin(ph - 2.0) * 0.8 * amp);
  vec3 p = aPivot + R * (aPos - aPivot);
  vec3 n = R * aNrm;
  if (part == 0 || part == 5 || part == 6) p.y += abs(sin(ph)) * 0.04 * amp;
  mat3 M = rotY(-iPosYaw.w + 1.5707963) * rotX(-iTilt.x) * rotZ(iTilt.y);
  p = M * (p * iAnim.x);
  n = M * n;
  vec3 wp = iPosYaw.xyz + p + vec3(0.0, iTilt.z, 0.0);
  vWPos = wp;
  vNrm = n;
  vCol = toLinear(aCol) * (0.85 + 0.3 * iTilt.w);
  gl_Position = uViewProj * vec4(wp, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_CREATURE_FS = R"GLSL(
in vec3 vWPos;
in vec3 vNrm;
in vec3 vCol;
out vec4 oColor;
void main() {
#ifdef SHADOW
  oColor = vec4(1.0);
#else
  vec3 n = normalize(vNrm);
  if (!gl_FrontFacing) n = -n;
  vec3 c = shade(vCol, n, vWPos, 1.0, 0.0);
  // rim light for readability
  vec3 v = normalize(uCamPos - vWPos);
  c += vCol * uSkyAmb * pow(1.0 - max(dot(n, v), 0.0), 3.0) * 0.6;
  c = applyFog(c, vWPos);
  oColor = vec4(finalColor(c), 1.0);
#endif
}
)GLSL";

// ------------------------------------------------------------------ water
[[maybe_unused]] static const char* SH_WATER_VS = R"GLSL(
layout(location = 0) in vec3 aPos;
layout(location = 1) in float aDepth;
layout(location = 2) in float aMarsh;
layout(location = 3) in float aSea;
uniform mat4 uViewProj;
out vec3 vWPos;
out float vDepth;
out float vMarsh;
out float vSea;
void main() {
  vWPos = aPos + uOffset;
  vDepth = aDepth;
  vMarsh = aMarsh;
  vSea = aSea;
  gl_Position = uViewProj * vec4(vWPos, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_WATER_FS = R"GLSL(
in vec3 vWPos;
in float vDepth;
in float vMarsh;
in float vSea;
out vec4 oColor;
uniform float uUnderwater;

float lod(float cell, float fw) { return lodK(cell, fw); }

// Marsh surface film: x = scum cover (0..1), y = scum tone, z = foam streaks (0..1).
// Domain-warped, multi-octave value noise with soft thresholds so no lattice or axis shows through.
vec3 marshFilm(vec2 p, float t, float fw) {
  vec2 q = p + vec2(t * 0.021, t * 0.013);  // the film drifts very slowly
  // two warp layers (about 27 m and 7 m) bend the lattice into organic shapes
  vec2 w1 = vec2(pn(q, 150.0), pn(q + vec2(57.3, 21.9), 150.0)) - 0.5;
  q += w1 * 16.0;
  vec2 w2 = vec2(pn(q + vec2(13.7, 71.1), 560.0), pn(q + vec2(93.2, 37.4), 560.0)) - 0.5;
  q += w2 * 4.5 * lod(7.3, fw);
  // cover: patches of 10 m, broken edges of 3 m and 1.2 m; faded octaves fall back to their mean
  float o1 = pn(q, 400.0);
  float o2 = pnFade(q + vec2(31.1, 8.3), 1340.0, lod(3.0, fw));
  float o3 = pnFade(q + vec2(7.7, 53.9), 3420.0, lod(1.2, fw));
  float s = o1 * 0.58 + o2 * 0.28 + o3 * 0.14;
  float region = pn(p + vec2(211.0, 97.0), 48.0);           // some pools are clean, others choked
  float thr = mix(0.62, 0.44, smoothstep(0.25, 0.75, region));
  float soft = 0.035 + 0.12 * smoothstep(0.5, 12.0, fw);      // wider transition far away (no aliasing)
  float cover = smoothstep(thr - soft, thr + soft, s);
  // tone: greener duckweed vs brown scum, with a fine mottling inside the film
  float tone = pn(q + vec2(5.3, 17.9), 220.0);
  tone += (pn(q * 1.0 + vec2(3.1, 2.7), 6830.0) - 0.5) * 0.5 * lod(0.6, fw);
  // foam: thin ridged lines along the warped flow, only in a few places
  vec2 fq = q + w2 * 6.0;
  float ridge = 1.0 - abs(2.0 * pn(fq + vec2(19.0, 41.0), 820.0) - 1.0);
  float fw5 = lod(2.5, fw);
  float streak = smoothstep(0.80, 0.95, ridge) * fw5;
  streak *= smoothstep(0.55, 0.75, pn(p + vec2(77.0, 3.0), 110.0));
  streak *= 0.6 + 0.4 * pn(fq, 2600.0);
  return vec3(cover, tone, streak * (1.0 - cover * 0.7));
}

float wavesH(vec2 p, float t, float fw) {
  float h = 0.0;
  // frequencies are whole multiples of 2*pi/4096 so the pattern tiles seamlessly every 4096 m
  h += sin(dot(p, vec2(0.360486, 0.219359)) + t * 1.3) * 0.05;
  h += sin(dot(p, vec2(-0.210155, 0.469398)) + t * 1.7) * 0.04;
  h += sin(dot(p, vec2(0.829880, -0.610528)) + t * 2.6) * 0.02;
  h += (vnoisePFade(p * 1.25 + vec2(t * 0.4, t * 0.25), 5120.0, lodK(2.4, fw)) - 0.5) * 0.06;
  h += (vnoisePFade(p * 3.0 - vec2(t * 0.3, -t * 0.5), 12288.0, lodK(1.0, fw)) - 0.5) * 0.03;
  return h;
}
void main() {
  float depth = vDepth;
  if (depth < -0.05) discard;
  if (farDiscard(vWPos)) discard;
  float t = uTime;
  vec2 p = mod(vWPos.xz + uNoiseOffset, 4096.0);
  float e = 0.15;
  float fwW = max(length(fwidth(vWPos.xz)), 0.002);
  float h0 = wavesH(p, t, fwW), hx = wavesH(p + vec2(e, 0.0), t, fwW), hz = wavesH(p + vec2(0.0, e), t, fwW);
  vec3 n = normalize(vec3(h0 - hx, e, h0 - hz));
  vec3 v = normalize(uCamPos - vWPos);
  float dist = length(uCamPos - vWPos);
  if (uUnderwater > 0.5) {
    // seen from below: bright Snell window overhead, total internal reflection at grazing angles
    float cosT = clamp(-v.y, 0.0, 1.0);
    float window = smoothstep(0.62, 0.72, cosT);
    vec3 above = mix(uFogCol, uZenith, 0.5) * 1.6 + uLightCol * 0.3;
    vec3 col = mix(uFogCol * 0.9, above, window);
    col += uLightCol * pow(max(dot(-v, uLightDir), 0.0), 60.0) * 0.8 * window;
    col = applyFog(col, vWPos);
    oColor = vec4(finalColor(col), 0.92);
    return;
  }
  n = normalize(mix(n, vec3(0, 1, 0), smoothstep(30.0, 300.0, dist)));
  float fres = 0.02 + 0.98 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
  vec3 r = reflect(-v, n);
  r.y = abs(r.y);
  vec3 sky = mix(fogColorDir(r), uZenith, pow(clamp(r.y, 0.0, 1.0), 0.6));
  float spec = pow(max(dot(r, uLightDir), 0.0), 350.0) * 6.0;
  vec3 refl = sky + uLightCol * spec * shadowFactor(vWPos, vec3(0, 1, 0));
  vec3 deep = mix(toLinear(vec3(0.05, 0.16, 0.17)), toLinear(vec3(0.025, 0.09, 0.17)), smoothstep(12.0, 90.0, depth));
  vec3 shallow = toLinear(vec3(0.22, 0.36, 0.28));
  float dk = 1.0 - exp(-max(depth, 0.0) * 0.45);
  vec3 body = mix(shallow, deep, dk) * (uSkyAmb * 0.9 + uLightCol * max(uLightDir.y, 0.0) * 0.35);
  vec3 col = mix(body, refl, fres);
  float alpha = mix(clamp(dk * 1.3, 0.0, 1.0) * 0.85 + 0.1, 1.0, fres);
  float marsh = smoothstep(0.25, 0.7, vMarsh);
  // shore foam: soft lines along the depth contours that roll in towards the beach, broken up by a warped
  // mask and fading with distance; a thin lacy fringe right at the waterline
  vec2 fq = p + (vec2(pn(p + vec2(13.1, 7.7), 600.0), pn(p + vec2(71.3, 29.9), 600.0)) - 0.5) * 3.0;
  float lace = pn(fq, 1400.0) * 0.6 + pnFade(fq * 1.3 + vec2(5.0, 1.0), 3800.0, lodK(1.0, fwW)) * 0.4;
  float roll = 0.5 + 0.5 * sin(depth * 16.0 - t * 1.4 + pn(p, 90.0) * 6.0);
  float band = 1.0 - smoothstep(0.05, 0.55, depth);
  float fringe = 1.0 - smoothstep(0.0, 0.09, depth);
  float foam = (band * smoothstep(0.55, 0.95, roll) * 0.8 + fringe) * smoothstep(0.38, 0.62, lace);
  foam *= (1.0 - marsh) * (1.0 - smoothstep(60.0, 220.0, dist));
  // sea coasts: sets of swell roll in along the depth contours (one every ~5 s) and break in the shallows,
  // each crest leaving a trail of fading foam behind it
  float sea = clamp(vSea, 0.0, 1.0) * (1.0 - marsh);
  if (sea > 0.01) {
    float ph = (depth * 0.9 + t * 0.2 + pn(p, 30.0) * 0.8) * 6.2831853;
    float crest = pow(0.5 + 0.5 * sin(ph), 8.0);
    float trail = pow(0.5 + 0.5 * sin(ph + 0.9), 3.0);
    float shoal = smoothstep(3.5, 0.8, depth) * smoothstep(0.02, 0.3, depth);
    float sets = 0.55 + 0.45 * sin(t * 0.13 + pn(p, 18.0) * 5.0);
    float breakers = (crest * (0.6 + 0.4 * lace) + trail * smoothstep(0.42, 0.7, lace) * 0.45) * shoal * sets;
    float surf = breakers * sea * (1.0 - smoothstep(90.0, 320.0, dist));
    col = mix(col, uSkyAmb * 1.05 + uLightCol * max(uLightDir.y, 0.0) * 0.9, clamp(surf * 1.3, 0.0, 0.9));
    alpha = max(alpha, surf * 0.9);
  }
  col = mix(col, (uSkyAmb + uLightCol * 0.5) * 0.8, foam * 0.6);
  alpha = max(alpha, foam * 0.7);
  if (marsh > 0.0) {
    // marsh: tea-coloured murky water partly covered by a floating film of duckweed and scum
    float fw = max(length(fwidth(vWPos.xz)), 0.01);
    vec3 film = marshFilm(p, t, fw);
    vec3 lit = uSkyAmb * 0.9 + uLightCol * max(uLightDir.y, 0.0) * 0.55;
    vec3 murk = toLinear(vec3(0.16, 0.18, 0.11)) * (uSkyAmb * 0.9 + uLightCol * max(uLightDir.y, 0.0) * 0.35);
    col = mix(col, mix(murk, refl, fres * 0.8), marsh * 0.45);
    vec3 weed = mix(toLinear(vec3(0.24, 0.27, 0.12)), toLinear(vec3(0.33, 0.37, 0.15)), smoothstep(0.3, 0.75, film.y));
    weed = mix(weed, toLinear(vec3(0.30, 0.27, 0.16)), smoothstep(0.6, 0.85, film.y) * 0.6);
    vec3 scum = weed * lit * mix(0.5, 1.0, shadowFactor(vWPos, vec3(0, 1, 0)));
    float cover = film.x * marsh * smoothstep(-0.02, 0.06, depth) * 0.85;
    col = mix(col, scum, cover);
    alpha = mix(alpha, 0.97, cover);
    vec3 froth = toLinear(vec3(0.62, 0.62, 0.52)) * lit;
    float fr = film.z * marsh * 0.6;
    col = mix(col, froth, fr);
    alpha = max(alpha, fr);
  }
  alpha *= smoothstep(-0.05, 0.08, depth);
  col = applyFog(col, vWPos);
  alpha = mix(alpha, 1.0, hazeAmount(vWPos));
  oColor = vec4(finalColor(col), alpha);
}
)GLSL";

// ------------------------------------------------------------------ sky
[[maybe_unused]] static const char* SH_SKY_VS = R"GLSL(
out vec2 vNdc;
void main() {
  vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
  vNdc = p;
  gl_Position = vec4(p, 1.0, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_SKY_FS = R"GLSL(
in vec2 vNdc;
out vec4 oColor;
uniform mat4 uInvViewRot;   // inverse(proj * viewRotationOnly)
uniform vec3 uMoonDir;
uniform float uCloudCover;
uniform float uRain;
uniform float uUnderwater;

float hash13(vec3 p3) {
  p3 = fract(p3 * 0.1031);
  p3 += dot(p3, p3.zyx + 31.32);
  return fract((p3.x + p3.y) * p3.z);
}
void main() {
  vec4 w = uInvViewRot * vec4(vNdc, 1.0, 1.0);
  vec3 d = normalize(w.xyz / w.w);
  // under water the sky is never seen directly: gaps between near and far terrain on deep slopes show the murk
  if (uUnderwater > 0.5) { oColor = vec4(finalColor(uFogCol), 1.0); return; }
  float y = d.y;
  vec3 hor = fogColorDir(d);
  vec3 col = mix(hor, uZenith, pow(clamp(y, 0.0, 1.0), 0.45));
  if (y < 0.0) col = mix(hor, hor * 0.7, clamp(-y * 3.0, 0.0, 1.0));

  // stars
  if (uNight > 0.01 && y > 0.0) {
    vec3 sp = d * 180.0;
    vec3 cell = floor(sp);
    float h = hash13(cell);
    if (h > 0.986) {
      vec3 jitter = vec3(hash13(cell + 1.7), hash13(cell + 5.3), hash13(cell + 9.1));
      vec3 sd = normalize(cell + jitter);
      float a = max(dot(d, sd), 0.0);
      float star = smoothstep(0.999996, 1.0, a) + 0.3 * smoothstep(0.99999, 1.0, a);
      float tw = 0.6 + 0.4 * sin(uTime * (2.0 + h * 10.0) + h * 100.0);
      vec3 sc = mix(vec3(1.0, 0.8, 0.6), vec3(0.7, 0.8, 1.0), hash13(cell + 3.3));
      col += sc * star * tw * uNight * (0.5 + 2.5 * fract(h * 97.0)) * smoothstep(0.0, 0.2, y);
    }
    // faint milky band
    float bd = dot(d, normalize(vec3(0.3, 0.2, 1.0))) * 3.0;
    float band = exp(-bd * bd);
    col += vec3(0.04, 0.045, 0.07) * band * fbm2(d.xz * 6.0 / (y + 0.3)) * uNight;
  }
  // sun
  float sd = dot(d, uSunDir);
  col += uSunGlow * 25.0 * smoothstep(0.9993, 0.9997, sd) * smoothstep(-0.05, 0.02, uSunDir.y);
  // moon
  float md = dot(d, uMoonDir);
  if (md > 0.9985) {
    vec3 mt = normalize(cross(uMoonDir, vec3(0, 1, 0)));
    vec2 mp = vec2(dot(d, mt), dot(d, cross(mt, uMoonDir))) * 400.0;
    float crater = 0.75 + 0.25 * vnoise(mp * 1.5) - 0.15 * vnoise(mp * 4.0);
    col = mix(col, vec3(0.9, 0.92, 1.0) * crater * 1.4, smoothstep(0.9988, 0.9992, md) * smoothstep(-0.1, 0.05, uMoonDir.y));
  }
  col += vec3(0.6, 0.7, 1.0) * 0.08 * pow(max(md, 0.0), 300.0) * uNight;

  // clouds
  if (y > 0.0) {
    vec2 uv = d.xz / (y + 0.12) * 1.4 + vec2(uTime * 0.004, uTime * 0.0015);
    float c = fbm2(uv * 1.1);
    c += 0.5 * fbm2(uv * 3.0 + c);
    float cover = smoothstep(1.0 - uCloudCover, 1.0 - uCloudCover + 0.35, c * 0.68);
    float thick = fbm2(uv * 2.0 + vec2(5.0, 1.0));
    vec3 lit = uLightCol * 0.55 + uSkyAmb * 1.3 + uSunGlow * pow(max(sd, 0.0), 4.0) * 0.6;
    vec3 shadowC = uSkyAmb * 0.9 + uFogCol * 0.25;
    vec3 cc = mix(lit, shadowC, smoothstep(0.3, 0.8, thick)) * (1.0 - 0.3 * uRain);  // rain clouds hang dark
    float fade = smoothstep(0.0, 0.25, y);
    col = mix(col, cc, cover * fade * 0.92);
  }
  // thick near haze hides the sky too; so does a blizzard on the way
  col = mix(col, fogColorDir(d), smoothstep(0.004, 0.04, uHaze));
  col = mix(col, uStormCol, stormAmount(uCamPos + d * 2500.0));
  oColor = vec4(finalColor(col), 1.0);
}
)GLSL";

// ------------------------------------------------------------------ particles (fireflies / pollen)
[[maybe_unused]] static const char* SH_PART_VS = R"GLSL(
layout(location = 0) in vec4 aPosSize;
layout(location = 1) in vec4 aCol;
layout(location = 2) in vec4 aShape;   // shape (0 additive glow, 1 leaf, 2 dark speck, 3 streak), then
                                       // angle, squash (leaf) or velocity xyz (streak)
uniform mat4 uViewProj;
uniform float uViewportH;
out vec4 vCol;
out vec3 vWPos;
out vec3 vShape;
void main() {
  vWPos = aPosSize.xyz;
  vec4 cp = uViewProj * vec4(aPosSize.xyz, 1.0);
  gl_Position = cp;
  float px = aPosSize.w * uViewportH / max(cp.w, 0.1);
  vCol = aCol;
  vShape = aShape.xyz;
  if (aShape.x > 2.5) {
    // wind-driven snow: a short motion streak along the flake's screen-space velocity (~1/30 s of travel)
    vec4 cq = uViewProj * vec4(aPosSize.xyz - aShape.yzw * 0.035, 1.0);
    vec2 sd = (cp.xy / max(cp.w, 0.1) - cq.xy / max(cq.w, 0.1)) * 0.5 * uViewportH;
    float len = length(sd);
    float size = max(px, len);
    vShape = vec3(3.0, atan(-sd.y, sd.x), clamp(px / max(size, 1e-3), 0.12, 1.0));
    px = size;
  }
  gl_PointSize = clamp(px, 1.0, 64.0);
  vCol.a *= clamp(px, 0.35, 1.0);   // sub-pixel particles fade instead of turning into full pixels
}
)GLSL";

// Premultiplied output, blended with (ONE, ONE_MINUS_SRC_ALPHA): glows add light (alpha 0),
// leaves and specks cover what is behind them.
[[maybe_unused]] static const char* SH_PART_FS = R"GLSL(
in vec4 vCol;
in vec3 vWPos;
in vec3 vShape;
out vec4 oColor;
void main() {
  vec2 q = gl_PointCoord * 2.0 - 1.0;
  float a, cover = 1.0;
  vec3 col = vCol.rgb;
  if (vShape.x < 0.5) {
    float r2 = dot(q, q);
    if (r2 > 1.0) discard;
    a = exp(-r2 * 3.0) * vCol.a;
    cover = 0.0;
  } else if (vShape.x < 1.5) {   // leaf: pointed lens, rotated, squashed across when tumbling edge-on
    float cs = cos(vShape.y), sn = sin(vShape.y);
    vec2 r = vec2(cs * q.x - sn * q.y, sn * q.x + cs * q.y);
    float hw = 0.42 * max(abs(vShape.z), 0.1) * (1.0 - r.y * r.y);
    if (abs(r.x) > hw || abs(r.y) > 0.98) discard;
    col *= 0.8 + 0.2 * smoothstep(0.0, 0.35, abs(r.x) / max(hw, 1e-3));   // midrib
    // lit like the foliage: sunlight only where the canopy lets it through, brighter when facing the light
    float facing = 0.55 + 0.45 * abs(vShape.z);
    col *= mix(uGroundAmb, uSkyAmb, 0.6) * 0.85 + uLightCol * (0.5 * facing * shadowFactor(vWPos, uLightDir));
    oColor = vec4(finalColor(applyFog(col, vWPos)) * vCol.a, vCol.a);
    return;
  } else if (vShape.x < 2.5) {
    float r2 = dot(q, q);
    if (r2 > 1.0) discard;
    a = smoothstep(1.0, 0.2, r2) * vCol.a;
  } else {   // streak: an ellipse stretched along the motion (angle in point coordinates, y down)
    float cs = cos(vShape.y), sn = sin(vShape.y);
    vec2 r = vec2(cs * q.x + sn * q.y, -sn * q.x + cs * q.y);
    float r2 = r.x * r.x + (r.y * r.y) / (vShape.z * vShape.z);
    if (r2 > 1.0) discard;
    a = smoothstep(1.0, 0.1, r2) * vCol.a;
  }
  a *= (1.0 - max(hazeAmount(vWPos), nearHaze(vWPos))) * (1.0 - stormAmount(vWPos));
  vec3 c = finalColor(col);
  oColor = vec4(c * a, a * cover);
}
)GLSL";

// ------------------------------------------------------------------ post-process (underwater look)
[[maybe_unused]] static const char* SH_POST_VS = R"GLSL(
out vec2 vUv;
void main() {
  vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
  vUv = p * 0.5 + 0.5;
  gl_Position = vec4(p, 0.0, 1.0);
}
)GLSL";

[[maybe_unused]] static const char* SH_POST_FS = R"GLSL(
in vec2 vUv;
out vec4 oColor;
uniform sampler2D uScene;
uniform float uUnderwater;   // 0..1 (eases in after a dive, out after surfacing)
uniform float uSurfaced;     // 1: the eye is above the water (what is left of the tint drains down the screen)
uniform float uWet;          // 0..1 water running off the eyes after surfacing: drops sliding down
uniform float uDepthBelow;   // metres below the surface
uniform float uTime;
uniform float uMenuDim;      // 0..1 darkening when the pause menu is open
float h21(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}
void main() {
  vec2 uv = vUv;
  float uw = uUnderwater;
  if (uSurfaced > 0.5) {  // the line of the water film slides from the top of the screen to the bottom
    float line = 1.2 * (1.0 - uUnderwater) - 0.1;
    uw = smoothstep(line - 0.1, line + 0.1, 1.0 - vUv.y) * min(uUnderwater * 2.0, 1.0);
  }
  if (uw > 0.0) uv += uw * 0.0035 * vec2(sin(uv.y * 24.0 + uTime * 1.7), cos(uv.x * 19.0 + uTime * 1.3));
  if (uWet > 0.0) {  // drops on the eyes: small lenses sliding down at their own pace, fewer as they drain
    vec2 ts = vec2(textureSize(uScene, 0));
    vec2 p = vec2(vUv.x * ts.x / ts.y, vUv.y) * 7.0;
    float colm = floor(p.x);
    p.y += uTime * (0.25 + 0.9 * h21(vec2(colm, 3.7))) + h21(vec2(colm, 9.1)) * 7.0;
    vec2 c = floor(p), f = fract(p) - 0.5;
    float h = h21(c);
    vec2 dd = f - (vec2(h21(c + 3.1), h21(c + 7.7)) - 0.5) * 0.5;
    dd.y *= 0.8;
    float r = 0.10 + 0.16 * h;
    float k = smoothstep(r, r * 0.5, length(dd)) * step(1.0 - uWet * 0.85, h);
    uv -= dd * k * 0.12 + uWet * uWet * 0.003 * vec2(sin(vUv.y * 31.0 + uTime * 2.3), 0.0);
  }
  vec3 c = texture(uScene, uv).rgb;
  if (uw > 0.0) {
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    vec3 tint = mix(vec3(0.20, 0.55, 0.55), vec3(0.08, 0.28, 0.36), clamp(uDepthBelow / 12.0, 0.0, 1.0));
    tint = mix(tint, vec3(0.04, 0.14, 0.34), smoothstep(12.0, 80.0, uDepthBelow));  // deep blue further down
    vec3 uwc = mix(c * vec3(0.55, 0.85, 0.9), tint * (0.4 + lum), 0.35);
    float vig = smoothstep(1.25, 0.35, length(vUv - 0.5) * 1.6);
    uwc *= mix(0.55, 1.0, vig);
    c = mix(c, uwc, uw);
  }
  c *= 1.0 - 0.45 * uMenuDim;
  oColor = vec4(c, 1.0);
}
)GLSL";
