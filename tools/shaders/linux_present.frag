#version 450
layout(set=0,binding=0) uniform sampler2D picture;
layout(push_constant) uniform Format { uvec4 maximum; uvec4 canvas; } format;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
uvec3 Pixel(ivec2 logical)
{
    // Match the guest format's encode and USER's integer decode exactly.
    ivec2 source = logical * textureSize(picture, 0) / ivec2(format.canvas.xy);
    uvec3 bytes = uvec3(round(texelFetch(picture, source, 0).rgb * 255.0));
    uvec3 packed = (bytes * format.maximum.rgb + 127u) / 255u;
    return (packed * 255u + format.maximum.rgb / 2u) / format.maximum.rgb;
}
void main()
{
    // canvas.zw: the size of the picture on the screen, for the host whose
    // CPU copy counts whole pixels.
    if (format.canvas.z == 0u)
    {
        color = vec4(vec3(Pixel(ivec2(uv * vec2(format.canvas.xy)))) / 255.0, 1.0);
        return;
    }
    // StepAt and Mix of tools/host_kms/scale.h: a pixel across the edge of
    // two of the guest's is a mixture of both.
    uvec2 to = format.canvas.zw, from = format.canvas.xy, at = uvec2(uv * vec2(to));
    uvec2 first = at * from / to, end = (at + 1u) * from, second = (end - 1u) / to, part = uvec2(0u);
    for (int i = 0; i < 2; ++i)
    {
        if (from[i] >= to[i] || second[i] == first[i]) second[i] = first[i];
        else part[i] = (end[i] - second[i] * to[i]) * 256u / from[i];
    }
    uvec3 shown = Pixel(ivec2(first));
    if (part.x + part.y > 0u)
    {
        uvec3 upper = shown * (256u - part.x) + Pixel(ivec2(second.x, first.y)) * part.x;
        uvec3 lower = Pixel(ivec2(first.x, second.y)) * (256u - part.x) + Pixel(ivec2(second)) * part.x;
        shown = (upper * (256u - part.y) + lower * part.y + 32768u) >> 16;
    }
    color = vec4(vec3(shown) / 255.0, 1.0);
}
