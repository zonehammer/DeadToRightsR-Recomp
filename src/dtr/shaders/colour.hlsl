// Brightness, contrast, gamma, saturation and the screen filters.
cbuffer P : register(b1) {
    float2 fsize;
    float brightness, contrast, gamma_inv, saturation;
    uint filter, frame;
    float filter_strength;
    uint swapped;  // the picture holds blue first
};
#define size uint2(fsize)
Texture2D<float4> img : register(t0);
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
// Screen filters: one cheap pass over the final picture, no extra textures.
float Hash(uint2 p, uint f) {
  uint h = p.x * 1973u + p.y * 9277u + f * 26699u;
  h = (h << 13u) ^ h;
  h = h * (h * h * 15731u + 789221u) + 1376312589u;
  return float(h & 0xFFFFu) * (1.0f / 65535.0f);
}

float3 Filter(float3 c, uint2 p) {
  float2 uv = (float2(p) + 0.5f) / float2(size);
  float2 d = uv - 0.5f;
  float vig = saturate(1.0f - dot(d, d) * 1.6f);
  float l = dot(c, float3(0.299f, 0.587f, 0.114f));
  // Grain at about 1080p-sized cells whatever the internal resolution.
  uint2 gp = uint2(float2(p) * (1080.0f / float(size.y)));
  float n = Hash(gp, frame) - 0.5f;
  float3 o = c;
  if (filter == 1u) {
    // Gritty: grain strongest in the mid tones, slight crush and vignette.
    o = saturate((c - 0.5f) * 1.12f + 0.5f);
    o += n * 0.16f * (1.0f - abs(l * 2.0f - 1.0f) * 0.6f);
    o *= lerp(0.75f, 1.0f, vig);
  } else if (filter == 2u) {
    // Horror: drained colour but reds (blood) kept, cold shadows, dark edges.
    float red = saturate((c.r - max(c.g, c.b)) * 3.0f);
    o = lerp(l.xxx, c, 0.15f + 0.85f * red);
    o *= lerp(float3(0.85f, 0.92f, 1.05f), float3(1.05f, 1.0f, 0.95f), l);
    o = saturate((o - 0.5f) * 1.15f + 0.5f);
    o *= lerp(0.55f, 1.0f, vig);
  } else if (filter == 3u) {
    // Comic: punchy contrast and colour, posterised into a few ink bands.
    o = lerp(l.xxx, c, 1.5f);
    o = saturate((o - 0.5f) * 1.35f + 0.5f);
    o = floor(o * 6.0f + 0.5f) / 6.0f;
    o *= l < 0.12f ? 0.4f : 1.0f;
  } else if (filter == 5u) {
    // CRT: scanlines about 360 per screen, aperture-grille tint, vignette.
    float scan = 0.5f + 0.5f * cos(uv.y * 360.0f * 6.2831853f);
    o = c * lerp(1.0f, 0.65f + 0.35f * scan, 0.9f) * 1.15f;
    uint m = uint(float(p.x) * (1440.0f / float(size.y))) % 3u;
    o *= m == 0u ? float3(1.1f, 0.9f, 0.9f)
                 : (m == 1u ? float3(0.9f, 1.1f, 0.9f) : float3(0.9f, 0.9f, 1.1f));
    o *= lerp(0.6f, 1.0f, vig);
  } else if (filter == 9u) {
    // Vivid: richer colour and a little extra contrast, nothing else.
    o = lerp(l.xxx, c, 1.35f);
    o = saturate((o - 0.5f) * 1.08f + 0.5f);
  }
  return saturate(o);
}

float4 colour_main(float4 at : SV_Position) : SV_Target {
    float3 o = img.Load(int3(at.xy, 0)).rgb;
    if (swapped) o = o.bgr;
    o = pow(saturate(o), gamma_inv);
    o = lerp(dot(o, float3(0.299f, 0.587f, 0.114f)).xxx, o, saturation);
    o = saturate((o - 0.5f) * contrast + 0.5f + brightness);
    if (filter != 0u) o = lerp(o, Filter(o, uint2(at.xy)), filter_strength);
    float luma = dot(o, float3(0.299f, 0.587f, 0.114f));  // for FXAA
    return float4(swapped ? o.bgr : o, luma);
}
