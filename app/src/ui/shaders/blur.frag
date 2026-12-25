// SPDX-License-Identifier: MIT
// One pass of a separable Gaussian blur (FrozenBlur runs it twice: across,
// then down). It runs once per snapshot, on a quarter-size texture, never
// per frame.
//
// Linear sampling: each fetch lands between two texels, at the point where
// the GPU's bilinear filter weighs them like the two kernel taps would, so
// one fetch does the work of two (Rakos, "Efficient Gaussian blur with
// linear sampling"). The edges clamp (the texture's wrap mode).
//
// `dim` darkens the result toward `dimColor` (the scrim, baked in here so
// the screen needs no extra translucent layer). The first pass passes 0.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 texel;     // one texel along the blur direction, in texture coordinates
    float sigma;    // in texels
    vec4 dimColor;
    float dim;
};

layout(binding = 1) uniform sampler2D source;

// Taps up to 2 * kPairs texels away on each side: enough for sigma <= 8.
const int kPairs = 12;

float gauss(float x)
{
    return exp(-x * x / (2.0 * sigma * sigma));
}

void main()
{
    float total = gauss(0.0);
    vec3 sum = texture(source, qt_TexCoord0).rgb * total;
    for (int i = 0; i < kPairs; ++i) {
        float a = float(2 * i + 1);
        float wa = gauss(a);
        float wb = gauss(a + 1.0);
        float w = wa + wb;
        vec2 d = texel * ((a * wa + (a + 1.0) * wb) / w);
        sum += (texture(source, qt_TexCoord0 + d).rgb + texture(source, qt_TexCoord0 - d).rgb) * w;
        total += 2.0 * w;
    }
    vec3 rgb = mix(sum / total, dimColor.rgb, dim);
    fragColor = vec4(rgb, 1.0) * qt_Opacity;
}
