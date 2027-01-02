// The picture to the size it is shown at, after AMD's FidelityFX Super Resolution 1.0 (EASU, then RCAS) and
// Contrast Adaptive Sharpening:
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
// permit persons to whom the Software is furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of
// the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
// WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS
// OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
cbuffer P : register(b1) {
    float2 in_size, out_size;
    float sharp;
};
Texture2D<float4> img : register(t0);
SamplerState ls : register(s0);
float4 vs(uint id : SV_VertexID) : SV_Position {
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
}
float4 linear_main(float4 at : SV_Position) : SV_Target { return float4(img.SampleLevel(ls, at.xy / out_size, 0).rgb, 1); }

void Tap(inout float3 c, inout float w, float2 off, float2 dir, float2 len, float lob, float clp, float3 texel) {
    float2 v = float2(dot(off, dir), dot(off, float2(-dir.y, dir.x))) * len;
    float d2 = min(dot(v, v), clp);
    float b = 2.0 / 5.0 * d2 - 1;
    float a = lob * d2 - 1;
    b = 25.0 / 16.0 * b * b - (25.0 / 16.0 - 1);
    float k = b * a * a;
    c += texel * k;
    w += k;
}
void Direction(inout float2 dir, inout float len, float w, float a, float b, float c, float d, float e) {
    float2 reach = float2(max(abs(d - c), abs(c - b)), max(abs(e - c), abs(c - a)));
    float2 to = float2(d - b, e - a);
    dir += to * w;
    float2 l = saturate(abs(to) / max(reach, 1e-6));
    len += dot(l * l, 1) * w;
}
float4 easu_main(float4 at : SV_Position) : SV_Target {
    float2 pp = floor(at.xy) * (in_size / out_size) + 0.5 * in_size / out_size - 0.5;
    float2 fp = floor(pp);
    pp -= fp;
    float2 px = 1 / in_size;
    float2 p0 = (fp + float2(1, -1)) * px;
    float2 p1 = p0 + float2(-1, 2) * px;
    float2 p2 = p0 + float2(1, 2) * px;
    float2 p3 = p0 + float2(0, 4) * px;
    float4 r0 = img.GatherRed(ls, p0), g0 = img.GatherGreen(ls, p0), b0 = img.GatherBlue(ls, p0);
    float4 r1 = img.GatherRed(ls, p1), g1 = img.GatherGreen(ls, p1), b1 = img.GatherBlue(ls, p1);
    float4 r2 = img.GatherRed(ls, p2), g2 = img.GatherGreen(ls, p2), b2 = img.GatherBlue(ls, p2);
    float4 r3 = img.GatherRed(ls, p3), g3 = img.GatherGreen(ls, p3), b3 = img.GatherBlue(ls, p3);
    float4 l0 = (r0 + b0) * 0.5 + g0, l1 = (r1 + b1) * 0.5 + g1, l2 = (r2 + b2) * 0.5 + g2, l3 = (r3 + b3) * 0.5 + g3;
    float bL = l0.x, cL = l0.y, iL = l1.x, jL = l1.y, fL = l1.z, eL = l1.w;
    float kL = l2.x, lL = l2.y, hL = l2.z, gL = l2.w, oL = l3.z, nL = l3.w;
    float2 dir = 0;
    float len = 0;
    Direction(dir, len, (1 - pp.x) * (1 - pp.y), bL, eL, fL, gL, jL);
    Direction(dir, len, pp.x * (1 - pp.y), cL, fL, gL, hL, kL);
    Direction(dir, len, (1 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    Direction(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    float d = dot(dir, dir);
    dir = d < 1.0 / 32768.0 ? float2(1, 0) : dir / sqrt(d);
    len = len * 0.5;
    len *= len;
    float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
    float2 len2 = float2(1 + (stretch - 1) * len, 1 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = 1 / lob;
    float3 f = float3(r1.z, g1.z, b1.z), g = float3(r2.w, g2.w, b2.w), j = float3(r1.y, g1.y, b1.y), k = float3(r2.x, g2.x, b2.x);
    float3 c = 0;
    float w = 0;
    Tap(c, w, float2(0, -1) - pp, dir, len2, lob, clp, float3(r0.x, g0.x, b0.x));
    Tap(c, w, float2(1, -1) - pp, dir, len2, lob, clp, float3(r0.y, g0.y, b0.y));
    Tap(c, w, float2(-1, 1) - pp, dir, len2, lob, clp, float3(r1.x, g1.x, b1.x));
    Tap(c, w, float2(0, 1) - pp, dir, len2, lob, clp, j);
    Tap(c, w, float2(0, 0) - pp, dir, len2, lob, clp, f);
    Tap(c, w, float2(-1, 0) - pp, dir, len2, lob, clp, float3(r1.w, g1.w, b1.w));
    Tap(c, w, float2(1, 1) - pp, dir, len2, lob, clp, k);
    Tap(c, w, float2(2, 1) - pp, dir, len2, lob, clp, float3(r2.y, g2.y, b2.y));
    Tap(c, w, float2(2, 0) - pp, dir, len2, lob, clp, float3(r2.z, g2.z, b2.z));
    Tap(c, w, float2(1, 0) - pp, dir, len2, lob, clp, g);
    Tap(c, w, float2(1, 2) - pp, dir, len2, lob, clp, float3(r3.z, g3.z, b3.z));
    Tap(c, w, float2(0, 2) - pp, dir, len2, lob, clp, float3(r3.w, g3.w, b3.w));
    return float4(clamp(c / w, min(min(f, g), min(j, k)), max(max(f, g), max(j, k))), 1);
}

float3 At(int2 p) { return img.Load(int3(clamp(p, 0, int2(in_size) - 1), 0)).rgb; }
float4 rcas_main(float4 at : SV_Position) : SV_Target {
    int2 p = int2(at.xy);
    float3 b = At(p + int2(0, -1)), d = At(p + int2(-1, 0)), e = At(p), f = At(p + int2(1, 0)), h = At(p + int2(0, 1));
    float3 low = min(min(b, d), min(f, h)), high = max(max(b, d), max(f, h));
    float3 hit_low = min(low, e) / max(4 * high, 1e-5);
    float3 hit_high = (1 - max(high, e)) / min(4 * low - 4, -1e-5);
    float3 lobes = max(-hit_low, hit_high);
    float lobe = max(-(0.25 - 1.0 / 16.0), min(max(lobes.r, max(lobes.g, lobes.b)), 0)) * sharp;
    return float4((lobe * (b + d + f + h) + e) / (4 * lobe + 1), 1);
}
float3 Square(int2 p) { float3 c = At(p); return c * c; }
float4 cas_main(float4 at : SV_Position) : SV_Target {
    int2 p = int2(at.xy);
    float3 b = Square(p + int2(0, -1)), d = Square(p + int2(-1, 0)), e = Square(p), f = Square(p + int2(1, 0)), h = Square(p + int2(0, 1));
    float low = min(min(min(d.g, e.g), min(f.g, b.g)), h.g), high = max(max(max(d.g, e.g), max(f.g, b.g)), h.g);
    float w = sqrt(saturate(min(low, 1 - high) / max(high, 1e-5))) * sharp;
    return float4(sqrt(saturate(((b + d + f + h) * w + e) / (1 + 4 * w))), 1);
}
