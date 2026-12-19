// SPDX-License-Identifier: MIT
// A progress ring: a track circle and an arc from 12 o'clock, clockwise, over
// `fraction` of the turn, with round-free flat ends. The edges are smoothed
// over about one pixel (`soft`), so it needs no multisampling.
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 trackColor;
    vec4 fillColor;
    float fraction;  // 0..1
    float thickness; // in texture units (0..0.5)
    float soft;      // edge width, in texture units
};

void main()
{
    vec2 p = qt_TexCoord0 - vec2(0.5);
    float r = length(p);
    float outer = 0.5 - soft;
    float inner = outer - thickness;
    float band = smoothstep(inner - soft, inner, r) * (1.0 - smoothstep(outer, outer + soft, r));
    // Angle from 12 o'clock, clockwise, 0..1.
    float angle = atan(p.x, -p.y) / 6.2831853;
    if (angle < 0.0)
        angle += 1.0;
    vec4 color = angle <= fraction ? fillColor : trackColor;
    float a = band * color.a * qt_Opacity;
    fragColor = vec4(color.rgb * a, a);
}
