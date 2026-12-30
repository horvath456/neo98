#version 450
layout(set=0,binding=0) uniform sampler2D picture;
layout(push_constant) uniform Format { uvec4 maximum; uvec4 canvas; } format;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
// This runs for every pixel of the screen. Few GPUs divide integers, and
// V3D (Raspberry Pi) takes some twenty instructions for each, so what is left
// of the divisions goes through floats: floor((n + 0.5) / d) is n / d as long
// as the float's error stays below 0.5 / d.
vec3 Pixel(uvec2 logical)
{
    // Match the guest format's encode and USER's integer decode exactly.
    uvec2 size = uvec2(textureSize(picture, 0));
    if (size != format.canvas.xy) logical = logical * size / format.canvas.xy;
    vec3 bytes = round(texelFetch(picture, ivec2(logical), 0).rgb * 255.0);
    if (format.maximum.r == 255u) return bytes;
    vec3 maximum = vec3(format.maximum.rgb), packed = floor((bytes * maximum + 127.5) / 255.0);
    return floor((packed * 255.0 + floor(maximum * 0.5) + 0.5) / maximum);
}
// maximum.a: the power of a gamma the card itself applies (Glide), as a
// float; 0 for none.
vec4 Shown(vec3 bytes)
{
    vec3 c = bytes / 255.0;
    if (format.maximum.a != 0u) c = pow(c, vec3(uintBitsToFloat(format.maximum.a)));
    return vec4(c, 1.0);
}
void main()
{
    // canvas.zw: the size of the picture on the screen, for the host whose
    // CPU copy counts whole pixels.
    if (format.canvas.z == 0u)
    {
        color = Shown(Pixel(uvec2(uv * vec2(format.canvas.xy))));
        return;
    }
    // StepAt and Mix of tools/host_kms/scale.h: a pixel across the edge of
    // two of the guest's is a mixture of both.
    uvec2 to = format.canvas.zw, from = format.canvas.xy, at = uvec2(uv * vec2(to));
    uvec2 begin = at * from, first = uvec2(vec2(begin) / vec2(to));
    // The float is at most one off.
    first -= uvec2(greaterThan(first * to, begin));
    first += uvec2(lessThanEqual((first + 1u) * to, begin));
    uvec2 second = first, part = uvec2(0u);
    // How far the screen's pixel reaches into the next one of the guest's.
    ivec2 over = ivec2(begin + from) - ivec2((first + 1u) * to);
    for (int i = 0; i < 2; ++i)
        if (from[i] < to[i] && over[i] > 0)
        {
            second[i] = first[i] + 1u;
            part[i] = uint((float(over[i] * 256) + 0.5) / float(from[i]));
        }
    vec3 shown = Pixel(first);
    if (part.x + part.y > 0u)
    {
        // Sums of whole numbers below 2^24: exact in a float.
        vec2 b = vec2(part), a = 256.0 - b;
        vec3 upper = shown, lower;
        if (part.x > 0u) upper = (shown * a.x + Pixel(uvec2(second.x, first.y)) * b.x) / 256.0;
        if (part.y > 0u)
        {
            lower = Pixel(uvec2(first.x, second.y));
            if (part.x > 0u) lower = (lower * a.x + Pixel(second) * b.x) / 256.0;
            upper = (upper * a.y + lower * b.y) / 256.0;
        }
        shown = floor(upper + 0.5);
    }
    color = Shown(shown);
}
