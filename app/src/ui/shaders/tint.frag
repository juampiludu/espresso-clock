// SPDX-License-Identifier: MIT
// Paints a white icon mask in any color: color x mask alpha, premultiplied.
// Compiled at build time to every GL variant we need (qt_add_shaders).
#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec4 tint;
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    float a = texture(source, qt_TexCoord0).a * tint.a * qt_Opacity;
    fragColor = vec4(tint.rgb * a, a);
}
