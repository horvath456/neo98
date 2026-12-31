// SPDX-License-Identifier: GPL-2.0-or-later
// The shaders of the OpenGL ES 2.0 renderer (host_gles.cpp), written for one
// pipeline each: a Recipe names what a draw computes, and Write turns it into
// GLSL ES 1.00 that holds nothing else. The small GPUs this renderer is for
// (VideoCore IV of a Raspberry Pi Zero 2 W) have no cheap branches, so what
// tools/shaders/linux_basic.frag and linux_glide.frag decide per pixel is
// decided here. The formulas are the ones of those files.
#pragma once
#include "gles_program.h"
#include <cstring>
#include <string>
namespace HostGles::Shaders
{
// Where the vertices come from: Direct3D's screen coordinates (XYZRHW) and
// OpenGL's clip coordinates as the guest wrote them, vertices the CPU worked
// out (small draws in model space, flat shading, texture matrices), a vertex
// program, Glide's, and model space the GPU transforms and lights.
enum Vertices : unsigned char { Screen, Clip, Packed, Programmed, Glide, Model };
enum Depth : unsigned char { NoDepth, DepthW, DepthZ, DepthPacked, DepthEye };
enum TextureKind : unsigned char { NoTexture, Flat, Cube };
enum StageFlags : unsigned char
{
    ColorKey = 1, Opaque = 2, BorderU = 4, BorderV = 8, Biased = 16,
    // Every vertex of the draw has the same divisor: the vertex shader divides.
    DivideEarly = 32,
    // The filter blends the last texels with the border.
    SoftBorder = 64
};
struct Stage
{
    unsigned char op, arg1, arg2, alpha_op, alpha_arg1, alpha_arg2;
    unsigned char kind, flags;
    unsigned char divisor;   // the coordinate (1 to 4) the others are divided by, or 0
    // Coordinates from the guest's vertices: the set and how many floats it
    // has (0: none). Packed: the first float and how many there are.
    unsigned char set, size;
    unsigned char is_signed;   // a pixel program reads this many channels of the texture from -1 to 1
    // Model: the coordinates are the normal (1), the position (2) or the
    // reflection (3) as the camera sees them, and the matrix of the stage applies.
    unsigned char generated, moved;
};
// The fixed function pipeline of DirectX 7 for vertices in model space, as
// Convert of vulkan_fixed.h computes it.
struct Fixed
{
    static constexpr unsigned MostLights = 4;
    unsigned char lighting, normalize, local_viewer, highlights;   // D3DRENDERSTATE_ 137, 143, 142, 29
    unsigned char fog, range_fog;                   // D3DFOG_ of the vertex or 0, and 48
    unsigned char normal, diffuse, specular;        // what the vertices carry and the program reads
    unsigned char lights, light[MostLights];        // D3DLIGHT_: 1 point, 2 spot, 3 directional
    // Where the colours of the material come from: 0 the material, 1 the
    // diffuse, 2 the specular colour of the vertex.
    unsigned char emissive_from, ambient_from, diffuse_from, specular_from;
};
struct Tmu
{
    unsigned char rgb_function, rgb_factor, alpha_function, alpha_factor;
    unsigned char rgb_invert, alpha_invert, textured, mipmapped, divide_early;
    unsigned char slopes;   // the vertices carry how fast the coordinates change (no GL_OES_standard_derivatives)
};
// All bytes, and zeroed as a whole before it is filled in: it is compared and
// looked up by its bytes.
struct Recipe
{
    unsigned char vertices, diffuse, specular, point_size, points;
    unsigned char stages, alpha_function /* 0: no test */, add_specular, fog /* 0 off, 1 + the table mode */;
    unsigned char depth, w_buffer, planes, floats;
    Stage stage[8];
    unsigned char color[4], alpha[4];   // Glide: function, factor, local, other
    Tmu tmu[2];
    unsigned char color_invert, alpha_invert, chroma_key, alpha_mask, fog_mode, fog_flags, depth_mode;
    Fixed fixed;
    unsigned char round_corners;        // the GPU cuts corners off to its grid instead of rounding them (UGrid)
    unsigned short vertex_program, pixel_program;   // numbers of the renderer for a Variant each, or 0
};
// A Direct3D program with the numbers its loops and conditions need.
struct Variant
{
    const Unit *unit = nullptr;
    std::string numbers;
};
// The detail and the trilinear factors of Glide need the level of the pixel.
inline bool WantsLevel(const Tmu &t)
{ return t.textured && ((t.rgb_factor & 7) == 4 || (t.rgb_factor & 7) == 5 || (t.alpha_factor & 7) == 4 || (t.alpha_factor & 7) == 5); }
// The uniforms a program may have, four floats each.
enum Uniform : unsigned
{
    UScreen, UFactor, UFogColor, UFog, UAlphaReference, UWRange, UBiasLow, UBiasHigh,
    UBump, ULuminance = UBump + 8, UGrid = ULuminance + 8, UEnd,   // UScreen of a vertex program: half a pixel, the sizes of points
    // Glide's, in places the fixed function ones do not need at the same time.
    UConstant = UFactor, UOther = UBump, UChroma, UScale0, UScale1, UDetail0, UDetail1, USize, UDepth
};
struct Source
{
    std::string vertex, fragment;
};
// Where the constants of a Model program lie in its array, four floats each.
// The renderer fills them in this order, the program reads what it needs.
struct FixedConstants
{
    // The rows of a matrix as a vector to multiply the position with: into
    // clip space as OpenGL has it (four), into camera space, and the normal
    // into camera space (three each).
    static constexpr unsigned Clip = 0;
    unsigned eye = 0, normal = 0;
    // What light no vertex colour changes gives, with the alpha of the
    // material; the ambient light for a colour of the vertex; the material's
    // specular colour and its power.
    unsigned base = 0, ambient = 0, highlight = 0;
    // Of a light: the way to it (directional) or its place and range, its
    // diffuse, specular and ambient colour, the attenuation, the way a spot
    // shines with the cosine of its outer cone, and 1 / (inner - outer) with
    // the falloff.
    struct { unsigned at, diffuse, specular, ambient, attenuation, direction, cone; } light[Fixed::MostLights] = {};
    unsigned fog = 0, planes = 0, texture[8] = {}, count = 4;
    explicit FixedConstants(const Recipe &r)
    {
        const Fixed &f = r.fixed;
        auto take = [&](unsigned &at, unsigned n, bool wanted) { if (wanted) { at = count; count += n; } };
        bool normals = f.lighting, eyes = f.fog || r.depth == DepthEye || (f.lighting && f.highlights && f.local_viewer), falls_off = false;
        for (const Stage &s : r.stage) { normals |= s.generated & 1; eyes |= s.generated >= 2; }
        for (unsigned i = 0; i < f.lights; ++i) falls_off |= f.light[i] != 3;
        take(eye, 3, eyes || falls_off);
        take(normal, 3, normals && f.normal);
        take(base, 1, f.lighting);
        take(ambient, 1, f.lighting && f.ambient_from);
        take(highlight, 1, f.lighting && f.highlights);
        for (unsigned i = 0; i < f.lights; ++i)
        {
            auto &l = light[i];
            take(l.at, 1, true);
            take(l.diffuse, 1, true);
            take(l.specular, 1, f.highlights);
            take(l.ambient, 1, f.light[i] != 3);
            take(l.attenuation, 1, f.light[i] != 3);
            take(l.direction, 1, f.light[i] == 2);
            take(l.cone, 1, f.light[i] == 2);
        }
        take(fog, 1, f.fog);
        take(planes, r.planes, r.planes);
        for (unsigned i = 0; i < 8; ++i) take(texture[i], 4, r.stage[i].moved);
    }
};

namespace Detail
{
inline std::string N(unsigned v) { return std::to_string(v); }
inline std::string BumpName(unsigned i) { return "bump" + N(i); }
inline std::string LuminanceName(unsigned i) { return "luminance" + N(i); }
// Half a step of the grid away from the middle, towards which the GPU cuts.
inline std::string RoundCorners(const Recipe &r) { return r.round_corners ? "gl_Position.xy+=sign(gl_Position.xy)*grid.xy*gl_Position.w;\n" : ""; }

// The Direct3D pipeline: its own stages, or programs in their place.
class Direct3DPipeline
{
    const Recipe &r;
    const Variant *const vertex, *const pixel;
    bool diffuse = false, specular = false, factor = false;

    std::string Value(unsigned arg, unsigned stage)
    {
        switch (arg & 15)
        {
        case 0: diffuse = true; return "diffuse";
        case 2: return "t" + N(stage);
        case 3: factor = true; return "factor";
        case 4: specular = true; return "specular";
        default: return "current";
        }
    }
    // D3DTA_: the colour or the alpha of an argument, with
    // ALPHAREPLICATE (32) and COMPLEMENT (16).
    std::string Argument(unsigned arg, bool alpha, unsigned stage)
    {
        std::string v = Value(arg, stage);
        if (alpha) v += ".a";
        else v = arg & 32 ? "vec3(" + v + ".a)" : v + ".rgb";
        return arg & 16 ? "(1.0-" + v + ")" : v;
    }
    // D3DTOP_ as linux_basic.frag's operate().
    std::string Operate(unsigned op, unsigned arg1, unsigned arg2, bool alpha, unsigned stage)
    {
        const std::string a = Argument(arg1, alpha, stage), b = Argument(arg2, alpha, stage);
        const std::string own = alpha ? "current.a" : "current.rgb", t = "t" + N(stage) + ".a";
        if (alpha && op >= 18 && op <= 21) return a;
        const std::string strength = op >= 18 && op <= 21 ? Argument(arg1, true, stage) : "";
        std::string v;
        bool inside = true;   // the result cannot leave 0 to 1
        switch (op)
        {
        case 2: return a;
        case 3: return b;
        case 4: return a + "*" + b;
        case 5: inside = false; v = a + "*" + b + "*2.0"; break;
        case 6: inside = false; v = a + "*" + b + "*4.0"; break;
        case 7: inside = false; v = a + "+" + b; break;
        case 8: inside = false; v = a + "+" + b + "-0.5"; break;
        case 9: inside = false; v = "(" + a + "+" + b + "-0.5)*2.0"; break;
        case 10: inside = false; v = a + "-" + b; break;
        case 11: v = a + "+" + b + "-" + a + "*" + b; break;
        case 12: diffuse = true; v = "mix(" + b + "," + a + ",diffuse.a)"; break;
        case 13: v = "mix(" + b + "," + a + "," + t + ")"; break;
        case 14: factor = true; v = "mix(" + b + "," + a + ",factor.a)"; break;
        case 15: inside = false; v = a + "+" + b + "*(1.0-" + t + ")"; break;
        case 16: v = "mix(" + b + "," + a + ",current.a)"; break;
        case 17: return alpha ? own : "current.rgb*" + t;
        case 18: inside = false; v = a + "+" + b + "*" + strength; break;
        case 19: inside = false; v = a + "*" + b + "+vec3(" + strength + ")"; break;
        case 20: inside = false; v = a + "+" + b + "*(1.0-" + strength + ")"; break;
        case 21: inside = false; v = "(1.0-" + a + ")*" + b + "+vec3(" + strength + ")"; break;
        case 24:
            inside = false;
            v = "dot(" + Argument(arg1, false, stage) + "*2.0-1.0," + Argument(arg2, false, stage) + "*2.0-1.0)";
            if (!alpha) v = "vec3(" + v + ")";
            break;
        default: return own;
        }
        return inside ? v : "clamp(" + v + ",0.0,1.0)";
    }

    // Outside a texture with D3DTADDRESS_BORDER: transparent black. A linear
    // filter fades to it over the texel around the edge; the sampler itself
    // repeats the last texel there.
    static std::string Border(const Stage &s, unsigned i, const std::string &uv, const std::string &value)
    {
        std::string out;
        for (unsigned axis = 0; axis < 2; ++axis)
            if (s.kind == Flat && (s.flags & (axis ? BorderV : BorderU)))
            {
                const std::string c = uv + (axis ? ".y" : ".x");
                if (s.flags & SoftBorder)
                    out += value + "*=clamp((0.5-abs(" + c + "-0.5))*" + LuminanceName(i) + (axis ? ".w" : ".z") + "+0.5,0.0,1.0);\n";
                else out += "if(" + c + "<0.0||" + c + ">=1.0)" + value + "=vec4(0.0);\n";
            }
        return out;
    }
    static std::string Bias(const Stage &s, unsigned i)
    { return s.flags & Biased ? std::string(i < 4 ? "bias_low." : "bias_high.") + "xyzw"[i & 3] : ""; }
    // How the pixel program reads the texture of stage i: the functions its
    // text calls (gles_program.h).
    std::string Sampling(unsigned i) const
    {
        const Stage &s = r.stage[i];
        const std::string n = N(i), &text = pixel->unit->body;
        std::string out;
        auto function = [&](const char *name, const char *more, const std::string &uv, const std::string &bias, const std::string &last) {
            if (!Calls(text, name + n)) return;
            out += std::string("vec4 ") + name + n + "(vec4 c" + more + "){";
            if (s.kind == NoTexture) { out += "return vec4(0.0,0.0,0.0,1.0);}\n"; return; }
            std::string by = Bias(s, i);
            if (!bias.empty()) by = by.empty() ? bias : bias + "+" + by;
            if (!by.empty()) by = "," + by;
            if (s.kind == Cube) out += "vec4 v=textureCube(s" + n + "," + (*more ? "vec3(" + uv + ",0.0)" : "c.xyz") + by + ");\n";
            else out += "vec2 uv=" + uv + ";vec4 v=texture2D(s" + n + ",uv" + by + ");\n" + Border(s, i, "uv", "v");
            if (s.flags & Opaque) out += "v.a=1.0;\n";
            if (s.is_signed == 2) out += "v.xy=(v.xy*255.0-128.0)/127.0;\n";
            if (s.is_signed == 4) out += "v=(v*255.0-128.0)/127.0;\n";
            out += last + "return v;}\n";
        };
        const std::string divisor = s.divisor ? std::string("c.") + "xyzw"[(s.divisor - 1) & 3] : "";
        const std::string moved = "c.xy+vec2(dot(b.xy," + BumpName(i) + ".xz),dot(b.xy," + BumpName(i) + ".yw))";
        function("sample", "", "c.xy", "", "");
        function("project", "", s.divisor ? "c.xy/(" + divisor + "!=0.0?" + divisor + ":1.0)" : "c.xy", "", "");
        function("biased", "", "c.xy", "c.w", "");
        function("offset", ",vec4 b", moved, "", "");
        function("offset_lit", ",vec4 b", moved, "", "v.rgb*=clamp(b.z*" + LuminanceName(i) + ".x+" + LuminanceName(i) + ".y,0.0,1.0);");
        if (Calls(text, "matrix" + n))
            out += "vec4 matrix" + n + "(vec4 a,vec4 b){return vec4(a.xy+vec2(dot(b.xy," + BumpName(i) + ".xz),dot(b.xy," + BumpName(i) + ".yw)),a.zw);}\n";
        return out;
    }
    static bool Calls(const std::string &text, const std::string &function) { return text.find(function + "(") != std::string::npos; }
    bool WantsCoordinates(unsigned i) const { return pixel ? pixel->unit->coordinates >> i & 1 : i < r.stages && r.stage[i].kind != NoTexture; }
    unsigned Width(unsigned i) const { return pixel ? 4 : Coordinates(r.stage[i]); }

  public:
    Direct3DPipeline(const Recipe &recipe, const Variant *vertex_program, const Variant *pixel_program)
        : r(recipe), vertex(vertex_program), pixel(pixel_program) {}
    static unsigned Coordinates(const Stage &s)
    { return s.kind == Cube || (s.divisor && !(s.flags & DivideEarly)) ? 3 : 2; }

    Source Write()
    {
        std::string body, uniforms, varyings, functions;
        bool bump = false, luminance = false;
        if (pixel)
        {
            const Unit &u = *pixel->unit;
            for (unsigned i = 0; i < 8; ++i)
            {
                const std::string n = N(i);
                if (WantsCoordinates(i))
                {
                    varyings += "varying vec4 v_t" + n + ";\n";
                    body += "vec4 coords_" + n + "=v_t" + n + ";\n";
                }
                if ((u.samplers | u.matrices) >> i & 1) functions += Sampling(i);
                if (u.samplers >> i & 1 && r.stage[i].kind != NoTexture)
                    uniforms += std::string("uniform ") + (r.stage[i].kind == Cube ? "samplerCube" : "sampler2D") + " s" + n + ";\n";
                if (u.matrices >> i & 1) uniforms += "uniform vec4 " + BumpName(i) + ";\n";
                if (u.luminance >> i & 1 || r.stage[i].flags & SoftBorder) uniforms += "uniform vec4 " + LuminanceName(i) + ";\n";
            }
            uniforms += Constants(*pixel) + Helpers(u.body);
            body += u.locals + u.body;
            specular = u.colors & 2;
        }
        for (unsigned i = 0; !pixel && i < r.stages; ++i)
        {
            const Stage &s = r.stage[i];
            const std::string n = N(i), t = "t" + n;
            if (s.kind == NoTexture) body += "vec4 " + t + "=vec4(1.0);\n";
            else
            {
                varyings += "varying vec" + N(Coordinates(s)) + " v_t" + n + ";\n";
                uniforms += std::string("uniform ") + (s.kind == Cube ? "samplerCube" : "sampler2D") + " s" + n + ";\n";
                std::string at = "v_t" + n;
                if (s.kind == Flat)
                {
                    if (s.divisor && !(s.flags & DivideEarly)) at = "v_t" + n + ".xy/v_t" + n + ".z";
                    if (bump) at += "+bump";
                    if (bump || Coordinates(s) == 3 || (s.flags & (BorderU | BorderV)))
                    {
                        body += "vec2 uv" + n + "=" + at + ";\n";
                        at = "uv" + n;
                    }
                }
                const std::string bias = Bias(s, i);
                body += "vec4 " + t + "=" + (s.kind == Cube ? "textureCube" : "texture2D") + "(s" + n + "," + at + (bias.empty() ? "" : "," + bias) + ");\n";
                body += Border(s, i, "uv" + n, t);
                if (s.kind == Flat && s.flags & SoftBorder && s.op != 23) uniforms += "uniform vec4 " + LuminanceName(i) + ";\n";
                if (s.flags & Opaque) body += t + ".a=1.0;\n";
                if (luminance) body += t + ".rgb*=lum;\n";
                if (s.flags & ColorKey) body += "if(" + t + ".a<0.5)discard;\n";
            }
            luminance = false;
            bump = false;
            if (s.op == 22 || s.op == 23)
            {
                // BUMPENVMAP: the texture moves the coordinates of the next stage.
                uniforms += "uniform vec4 " + BumpName(i) + ";\n";
                body += "d=(" + t + ".rg*255.0-128.0)/127.0;\n"
                        "bump=vec2(dot(d," + BumpName(i) + ".xz),dot(d," + BumpName(i) + ".yw));\n";
                bump = true;
                if (s.op == 23)
                {
                    uniforms += "uniform vec4 " + LuminanceName(i) + ";\n";
                    body += "lum=clamp(" + t + ".b*" + LuminanceName(i) + ".x+" + LuminanceName(i) + ".y,0.0,1.0);\n";
                    luminance = true;
                }
                continue;
            }
            const std::string rgb = Operate(s.op, s.arg1, s.arg2, false, i);
            const std::string alpha = s.alpha_op <= 1 ? "current.a" : Operate(s.alpha_op, s.alpha_arg1, s.alpha_arg2, true, i);
            body += "current=vec4(" + rgb + "," + alpha + ");\n";
        }
        if (r.alpha_function)
        {
            // Direct3D compares bytes; an interpolated constant may be a
            // little below the reference it equals.
            static const char *const compare[] = {"", "false", "a<alpha_reference.x", "a==alpha_reference.x", "a<=alpha_reference.x",
                                                  "a>alpha_reference.x", "a!=alpha_reference.x", "a>=alpha_reference.x"};
            uniforms += "uniform vec4 alpha_reference;\n";
            body += "float a=floor(clamp(current.a,0.0,1.0)*255.0+0.5);\n"
                    "if(!(" + std::string(compare[r.alpha_function & 7]) + "))discard;\n";
        }
        if (r.add_specular)
        {
            specular = true;
            body += "current.rgb=clamp(current.rgb+specular.rgb,0.0,1.0);\n";
        }
        const bool depth = r.fog > 1;
        if (r.fog)
        {
            uniforms += "uniform vec4 fog_color;\n";
            if (depth) uniforms += "uniform vec4 fog;\n";
            else specular = true;
            // Table fog 1 EXP, 2 EXP2, 3 LINEAR; else the vertex's factor.
            body += r.fog == 4   ? "float f=(fog.y-abs(v_depth))*fog.x;\n"
                    : r.fog == 2 ? "float f=exp(-fog.z*abs(v_depth));\n"
                    : r.fog == 3 ? "float f=fog.z*v_depth;f=exp(-f*f);\n"
                                 : "float f=specular.a;\n";
            body += "current.rgb=mix(fog_color.rgb,current.rgb,clamp(f,0.0,1.0));\n";
        }
        body += "gl_FragColor=current;\n";
        if (r.w_buffer)
        {
            uniforms += "uniform vec4 w_range;\n";
            body += "gl_FragDepthEXT=clamp((1.0/gl_FragCoord.w-w_range.x)*w_range.y,0.0,1.0);\n";
        }
        // Without a stage the diffuse colour is the result; with one that
        // does not look at it the compiler drops it again.
        diffuse = true;
        if (factor) uniforms += "uniform vec4 factor;\n";
        for (unsigned i = 0; i < r.stages; ++i)
            if (r.stage[i].flags & Biased)
            {
                const char *name = i < 4 ? "uniform vec4 bias_low;\n" : "uniform vec4 bias_high;\n";
                if (uniforms.find(name) == std::string::npos) uniforms += name;
            }
        const bool colour = diffuse && r.diffuse;
        const bool second = specular && r.specular;
        if (colour) varyings += "varying vec4 v_diffuse;\n";
        if (second) varyings += "varying vec4 v_specular;\n";
        if (depth) varyings += "varying float v_depth;\n";
        if (r.planes) varyings += "varying vec4 v_planes;\n";
        if (r.planes > 4) varyings += "varying vec2 v_more_planes;\n";
        std::string head;
        // Colours are linear on the screen, not in space (Direct3D 7 and the
        // cards of its time): they come multiplied by w.
        head += colour ? "vec4 diffuse=v_diffuse*gl_FragCoord.w;\n" : "vec4 diffuse=vec4(1.0);\n";
        if (specular) head += second ? "vec4 specular=v_specular*gl_FragCoord.w;\n" : "vec4 specular=vec4(0.0,0.0,0.0,1.0);\n";
        std::string clipped;
        for (unsigned i = 0; i < r.planes; ++i)
            clipped += (i ? "||" : "") + std::string(i < 4 ? "v_planes." : "v_more_planes.") + "xyzw"[i & 3] + "<0.0";
        if (r.planes) head = "if(" + clipped + ")discard;\n" + head;
        Source out;
        out.fragment = std::string(r.w_buffer ? "#extension GL_EXT_frag_depth : require\n" : "") +
                       (pixel && (Calls(pixel->unit->body, "dFdx") || Calls(pixel->unit->body, "dFdy")) ? "#extension GL_OES_standard_derivatives : require\n" : "") +
                       "precision highp float;\n" + uniforms + varyings + functions +
                       "void main(){\n" + head + "vec4 current=diffuse;vec2 bump,d;float lum;\n" + body + "}\n";
        out.vertex = Vertex(varyings, colour, second, depth);
        return out;
    }

  private:
    // What a program is told besides its inputs.
    static std::string Constants(const Variant &program)
    {
        const Unit &u = *program.unit;
        return (u.constants.empty() ? "" : std::string("uniform vec4 ") + ConstantsName[u.pixel] + "[" + N(unsigned(u.constants.size())) + "];\n") + program.numbers;
    }
    // The packed floats: one component of the attributes p0, p1, ...
    static std::string Float(unsigned at) { return "p" + N(at / 4) + "." + "xyzw"[at & 3]; }
    static std::string Floats(unsigned at, unsigned count)
    {
        std::string v = "vec" + N(count) + "(";
        for (unsigned i = 0; i < count; ++i) v += (i ? "," : "") + Float(at + i);
        return v + ")";
    }
    // The vertex program and what Direct3D does with its results, as
    // tools/shaders/linux_program_vert_main.glsl.
    std::string VertexProgram(const std::string &varyings, bool colour, bool second, bool depth) const
    {
        const Unit &u = *vertex->unit;
        std::string inputs, body = u.locals;
        for (unsigned i = 0; i < 16; ++i)
            if (u.inputs >> i & 1) inputs += "attribute vec4 v" + N(i) + ";\n";
        body += "vec4 none=vec4(0.0,0.0,0.0,1.0),oPos=none,oFog=vec4(1.0),oPts=vec4(1.0),oD_0=vec4(1.0),oD_1=vec4(0.0);\nvec4 oT_0=none";
        for (unsigned i = 1; i < 8; ++i) body += ",oT_" + N(i) + "=none";
        body += ";\n" + u.body + "float w=oPos.w;\ngl_Position=vec4(oPos.x+w*screen.x,w*screen.y-oPos.y,oPos.z*2.0-w,w);\n";
        if (colour) body += "v_diffuse=clamp(oD_0,0.0,1.0)*w;\n";
        if (second) body += std::string("v_specular=vec4(clamp(oD_1.rgb,0.0,1.0),") + (r.fog == 1 ? "oFog.x" : "clamp(oD_1.a,0.0,1.0)") + ")*w;\n";
        if (depth) body += "v_depth=w!=0.0?oPos.z/w:0.0;\n";
        if (r.points) body += "gl_PointSize=clamp(oPts.x,screen.z,screen.w);\n";
        for (unsigned i = 0; i < 8; ++i)
            if (WantsCoordinates(i))
            {
                const std::string t = "oT_" + N(i), divisor = t + "." + "xyzw"[(r.stage[i].divisor - 1) & 3];
                body += "v_t" + N(i) + "=" + (Width(i) == 4 ? t : Width(i) == 2 ? t + ".xy" : r.stage[i].kind == Cube ? t + ".xyz"
                        : "vec3(" + t + ".xy," + divisor + "!=0.0?" + divisor + ":1.0)") + ";\n";
            }
        if (r.round_corners) { inputs += "uniform vec4 grid;\n"; body += RoundCorners(r); }
        return "precision highp float;\ninvariant gl_Position;\n" + inputs + "uniform vec4 screen;\n" + varyings + Constants(*vertex) + Helpers(u.body) +
               "void main(){\n" + body + "}\n";
    }
    // Transform and lighting: Convert of vulkan_fixed.h, one vertex at a time
    // on the GPU. What is the same for all vertices comes worked out.
    std::string FixedProgram(const std::string &varyings, bool colour, bool second, bool depth) const
    {
        const Fixed &f = r.fixed;
        const FixedConstants at(r);
        auto c = [](unsigned i) { return std::string(ConstantsName[0]) + "[" + N(i) + "]"; };
        auto times = [&](unsigned first, unsigned count, const std::string &v, const char *part = "") {
            std::string out = "vec" + N(count) + "(";
            for (unsigned i = 0; i < count; ++i) out += (i ? ",dot(" : "dot(") + v + "," + c(first + i) + part + ")";
            return out + ")";
        };
        std::string attributes = "attribute vec4 position;\n", functions, body;
        body = "gl_Position=" + times(at.Clip, 4, "position") + ";\nfloat w=gl_Position.w;\n";
        if (at.eye) body += "vec3 eye=" + times(at.eye, 3, "position") + ";\n";
        if (f.normal)
        {
            attributes += "attribute vec3 normal;\n";
            body += "vec3 n=" + times(at.normal, 3, "normal", ".xyz") + ";\n";
            if (f.normalize) body += "n=unit(n);\n";
        }
        else body += "vec3 n=vec3(0.0);\n";
        if (f.diffuse) { attributes += "attribute vec4 diffuse;\n"; body += "vec4 own1=diffuse.bgra;\n"; }
        if (f.specular) { attributes += "attribute vec4 specular;\n"; body += "vec4 own2=specular.bgra;\n"; }
        // A normal of no length stays one.
        functions += "vec3 unit(vec3 v){return v*inversesqrt(max(dot(v,v),1e-20));}\n";
        if (f.lighting)
        {
            auto own = [](unsigned from) { return "own" + N(from); };
            body += "vec3 ambient=" + (at.ambient ? c(at.ambient) + ".rgb" : std::string("vec3(0.0)")) + ",lit=vec3(0.0),shine=vec3(0.0);\nfloat facing;\n";
            if (f.highlights) body += std::string("vec3 viewer=") + (f.local_viewer ? "-unit(eye)" : "vec3(0.0,0.0,-1.0)") + ";\n";
            for (unsigned i = 0; i < f.lights; ++i)
            {
                const auto &l = at.light[i];
                const std::string n = N(i), to = "to" + n, by = f.light[i] == 3 ? "" : "*by" + n;
                if (f.light[i] == 3) body += "vec3 " + to + "=" + c(l.at) + ".xyz;\n";
                else
                {
                    const std::string far = "far" + n, fall = c(l.attenuation);
                    body += "vec3 " + to + "=" + c(l.at) + ".xyz-eye;\nfloat " + far + "=length(" + to + ");\n" +
                            to + "=" + far + ">0.0?" + to + "/" + far + ":vec3(0.0,0.0,-1.0);\n"
                            "float by" + n + "=" + fall + ".x+" + far + "*(" + fall + ".y+" + far + "*" + fall + ".z);\n"
                            "by" + n + "=" + far + ">" + c(l.at) + ".w?0.0:by" + n + ">0.0?1.0/by" + n + ":1.0;\n";
                    if (f.light[i] == 2)
                        body += "float cone" + n + "=-dot(" + to + "," + c(l.direction) + ".xyz)-" + c(l.direction) + ".w;\n"
                                "by" + n + "*=cone" + n + ">0.0?power(min(cone" + n + "*" + c(l.cone) + ".x,1.0)," + c(l.cone) + ".y):0.0;\n";
                    body += "ambient+=" + c(l.ambient) + ".rgb" + by + ";\n";
                }
                body += "facing=max(dot(n," + to + "),0.0);\nlit+=" + c(l.diffuse) + ".rgb*facing" + by + ";\n";
                if (f.highlights)
                    body += "if(facing>0.0)shine+=" + c(l.specular) + ".rgb*power(dot(n,unit(" + to + "+viewer))," + c(at.highlight) + ".w)" + by + ";\n";
            }
            functions += "float power(float v,float e){return exp2(e*log2(max(v,1e-30)));}\n";
            body += "vec4 first=vec4(" + c(at.base) + ".rgb+lit" + (f.diffuse_from ? "*" + own(f.diffuse_from) + ".rgb" : "") +
                    "+ambient" + (f.ambient_from ? "*" + own(f.ambient_from) + ".rgb" : "") +
                    (f.emissive_from ? "+" + own(f.emissive_from) + ".rgb" : "") + "," + (f.diffuse_from ? own(f.diffuse_from) : c(at.base)) + ".a);\n";
            if (second)
                body += std::string("vec4 other=vec4(") + (f.highlights ? "shine*" + (f.specular_from ? own(f.specular_from) : c(at.highlight)) + ".rgb" : "vec3(0.0)") + ",1.0);\n";
        }
        else
        {
            body += std::string("vec4 first=") + (f.diffuse ? "own1" : "vec4(1.0)") + ";\n";
            if (second) body += std::string("vec4 other=") + (f.specular ? "own2" : "vec4(0.0,0.0,0.0,1.0)") + ";\n";
        }
        if (f.fog && second)
        {
            body += std::string("float d=") + (f.range_fog ? "length(eye)" : "abs(eye.z)") + ";\n";
            const std::string fog = c(at.fog);
            body += "other.a=" + (f.fog == 3 ? "(" + fog + ".y-d)*" + fog + ".x" : f.fog == 1 ? "exp(-" + fog + ".z*d)" : "exp(-" + fog + ".z*" + fog + ".z*d*d)") + ";\n";
        }
        if (colour) body += "v_diffuse=clamp(first,0.0,1.0)*w;\n";
        if (second) body += "v_specular=clamp(other,0.0,1.0)*w;\n";
        if (depth) body += r.depth == DepthEye ? "v_depth=eye.z;\n" : "v_depth=w!=0.0?(gl_Position.z/w+1.0)*0.5:0.0;\n";
        if (r.planes)
        {
            auto plane = [&](unsigned i) { return i < r.planes ? "dot(position," + c(at.planes + i) + ")" : std::string("0.0"); };
            body += "v_planes=vec4(" + plane(0) + "," + plane(1) + "," + plane(2) + "," + plane(3) + ");\n";
            if (r.planes > 4) body += "v_more_planes=vec2(" + plane(4) + "," + plane(5) + ");\n";
        }
        bool declared[8] = {};
        for (unsigned i = 0; i < 8; ++i)
        {
            const Stage &s = r.stage[i];
            if (!WantsCoordinates(i)) continue;
            const std::string t = "t" + N(i), set = "c" + N(s.set & 7);
            const char *const generated[] = {"", "vec4(n,1.0)", "vec4(eye,1.0)", "vec4(reflect(unit(eye),n),1.0)"};
            // The value after the last coordinate a vertex carries counts as one.
            const std::string carried = s.size > 3 ? set : s.size == 3 ? "vec4(" + set + ".xyz,1.0)" : s.size == 2 ? "vec4(" + set + ".xy,1.0,0.0)"
                                        : s.size ? "vec4(" + set + ".x,1.0,0.0,0.0)" : "vec4(0.0,0.0,1.0,0.0)";
            if (!s.generated && s.size && !declared[s.set & 7])
            {
                attributes += "attribute vec4 " + set + ";\n";
                declared[s.set & 7] = true;
            }
            body += "vec4 " + t + "=" + (s.generated ? generated[s.generated & 3] : carried) + ";\n";
            if (s.moved) body += t + "=" + times(at.texture[i], 4, t) + ";\n";
            const std::string divisor = t + "." + "xyzw"[(s.divisor - 1) & 3];
            body += "v_t" + N(i) + "=" + (Width(i) == 4 ? t : Width(i) == 2 ? t + ".xy" : s.kind == Cube ? t + ".xyz"
                    : "vec3(" + t + ".xy," + divisor + "!=0.0?" + divisor + ":1.0)") + ";\n";
        }
        if (r.round_corners) { attributes += "uniform vec4 grid;\n"; body += RoundCorners(r); }
        return "precision highp float;\ninvariant gl_Position;\n" + attributes + "uniform vec4 " + ConstantsName[0] + "[" + N(at.count) + "];\n" + varyings +
               functions + "void main(){\n" + body + "}\n";
    }
    std::string Vertex(const std::string &varyings, bool colour, bool second, bool depth) const
    {
        if (vertex) return VertexProgram(varyings, colour, second, depth);
        if (r.vertices == Model) return FixedProgram(varyings, colour, second, depth);
        std::string attributes = "attribute vec4 position;\n", body;
        if (r.vertices == Screen)
        {
            attributes += "uniform vec4 screen;\n";
            // z runs from 0 to w in Direct3D and from -w to w in OpenGL.
            body = "float w=position.w!=0.0?1.0/position.w:1.0;\n"
                   "gl_Position=vec4((position.xy*screen.xy+screen.zw)*w,(position.z*2.0-1.0)*w,w);\n";
        }
        else if (r.vertices == Clip)
            body = "float w=position.w;\n"
                   "gl_Position=vec4(position.x,-position.y,position.z*2.0-w,w);\n";
        else
            body = "float w=position.w;\n"
                   "gl_Position=vec4(position.xy,position.z*2.0-w,w);\n";
        if (colour) { attributes += "attribute vec4 diffuse;\n"; body += "v_diffuse=diffuse.bgra*w;\n"; }
        if (second) { attributes += "attribute vec4 specular;\n"; body += "v_specular=specular.bgra*w;\n"; }
        for (unsigned i = 0; r.vertices == Packed && i * 4 < r.floats; ++i) attributes += "attribute vec4 p" + N(i) + ";\n";
        if (depth)
            body += r.depth == DepthW        ? "v_depth=w;\n"
                    : r.depth == DepthPacked ? "v_depth=" + Float(0) + ";\n"
                    : r.vertices == Clip     ? "v_depth=w!=0.0?position.z/w:0.0;\n"
                                             : "v_depth=position.z;\n";
        unsigned at = r.depth == DepthPacked;
        if (r.points)
        {
            if (!r.point_size) body += "gl_PointSize=1.0;\n";
            else if (r.vertices == Packed) body += "gl_PointSize=" + Float(at++) + ";\n";
            else { attributes += "attribute float point_size;\n"; body += "gl_PointSize=point_size;\n"; }
        }
        if (r.planes)
        {
            std::string first = "v_planes=vec4(", more = "v_more_planes=vec2(";
            for (unsigned i = 0; i < 4; ++i) first += (i ? "," : "") + (i < r.planes ? Float(at + i) : std::string("0.0"));
            for (unsigned i = 4; i < 6; ++i) more += (i > 4 ? "," : "") + (i < r.planes ? Float(at + i) : std::string("0.0"));
            body += first + ");\n";
            if (r.planes > 4) body += more + ");\n";
        }
        bool declared[8] = {};
        for (unsigned i = 0; i < 8; ++i)
        {
            const Stage &s = r.stage[i];
            if (!WantsCoordinates(i)) continue;
            const unsigned wanted = Width(i);
            std::string value;
            if (r.vertices == Packed) value = Floats(s.set, wanted);
            else if (!s.size) value = wanted == 4 ? "vec4(0.0,0.0,1.0,0.0)" : wanted == 3 ? "vec3(0.0,0.0,1.0)" : "vec2(0.0)";
            else
            {
                const std::string name = "c" + N(s.set);
                if (!declared[s.set & 7]) attributes += "attribute vec4 " + name + ";\n";
                declared[s.set & 7] = true;
                // The value after the last coordinate a vertex carries counts
                // as one (vulkan_fixed.h), where OpenGL has 0, 0, 1.
                const std::string y = s.size > 1 ? name + ".y" : "1.0", z = s.size > 2 ? name + ".z" : s.size == 2 ? "1.0" : "0.0";
                const std::string divisor = s.divisor ? name + "." + "xyzw"[(s.divisor - 1) & 3] : "";
                if (wanted == 4)
                    value = s.size > 3 ? name : s.size > 2 ? "vec4(" + name + ".xyz,1.0)" : "vec4(" + name + ".x," + y + "," + z + ",0.0)";
                else if (s.divisor && (s.flags & DivideEarly))
                    value = "vec2(" + name + ".x," + y + ")/(" + divisor + "!=0.0?" + divisor + ":1.0)";
                else if (s.divisor)
                    value = "vec3(" + name + ".x," + y + "," + divisor + "!=0.0?" + divisor + ":1.0)";
                else if (wanted == 3) value = "vec3(" + name + ".x," + y + "," + z + ")";
                else value = "vec2(" + name + ".x," + y + ")";
            }
            body += "v_t" + N(i) + "=" + value + ";\n";
        }
        if (r.round_corners) { attributes += "uniform vec4 grid;\n"; body += RoundCorners(r); }
        // Passes that draw the same triangles again must hit the same depth.
        return "precision highp float;\ninvariant gl_Position;\n" + attributes + varyings + "void main(){\n" + body + "}\n";
    }
};

// Glide's combine units, linux_glide.frag with every choice made.
class GlidePixels
{
    const Recipe &r;
    static std::string Function(unsigned f, const std::string &factor, const std::string &local, const std::string &other,
                                const std::string &local_alpha, bool alpha)
    {
        const std::string la = alpha ? local_alpha : "vec3(" + local_alpha + ")";
        switch (f)
        {
        case 0x1: return local;
        case 0x2: return la;
        case 0x3: return factor + "*" + other;
        case 0x4: return factor + "*" + other + "+" + local;
        case 0x5: return factor + "*" + other + "+" + la;
        case 0x6: return factor + "*(" + other + "-" + local + ")";
        case 0x7: return factor + "*(" + other + "-" + local + ")+" + local;
        case 0x8: return factor + "*(" + other + "-" + local + ")+" + la;
        case 0x9: return local + "-" + factor + "*" + local;
        case 0x10: return la + "-" + factor + "*" + local;
        default: return alpha ? "0.0" : "vec3(0.0)";
        }
    }
    static std::string Factor(unsigned f, const std::string &local, const std::string &other_alpha, const std::string &local_alpha,
                              const std::string &value4, const std::string &value5, bool alpha)
    {
        auto wide = [&](const std::string &v) { return alpha ? v : "vec3(" + v + ")"; };
        std::string v;
        switch (f & 7)
        {
        case 1: v = local; break;
        case 2: v = wide(other_alpha); break;
        case 3: v = wide(local_alpha); break;
        case 4: v = value4; break;
        case 5: v = value5; break;
        default: return wide(f & 8 ? "1.0" : "0.0");
        }
        return f & 8 ? "(1.0-" + v + ")" : v;
    }
    static bool NeedsDerivatives(const Tmu &t) { return WantsLevel(t) && !t.slopes; }
    std::string Unit(unsigned i, const std::string &above) const
    {
        const Tmu &t = r.tmu[i];
        const std::string n = N(i), x = "x" + n;
        std::string body = "vec4 " + x + "=vec4(0.0);float lod" + n + "=0.0;\n";
        if (t.textured)
        {
            const std::string scale = "scale" + n;
            body += "vec2 uv" + n + "=v_t" + n + (t.divide_early ? "" : ".xy/v_t" + n + ".z") + "*" + scale + ".xy;\n";
            if (WantsLevel(t))
            {
                const std::string size = i ? "size.zw" : "size.xy";
                if (t.slopes)
                {
                    const std::string by = "*" + scale + ".xy*" + size + (t.divide_early ? "" : "/(v_t" + n + ".z*v_t" + n + ".z)");
                    body += "vec2 dx" + n + "=v_slopes" + n + ".xy" + by + ",dy" + n + "=v_slopes" + n + ".zw" + by + ";\n";
                }
                else
                    body += "vec2 dx" + n + "=dFdx(uv" + n + "*" + size + "),dy" + n + "=dFdy(uv" + n + "*" + size + ");\n";
                if (t.mipmapped)
                    body += "lod" + n + "=0.5*log2(max(max(dot(dx" + n + ",dx" + n + "),dot(dy" + n + ",dy" + n + ")),1e-12))+" + scale + ".z;\n";
            }
            body += x + "=texture2D(s" + n + ",uv" + n + (t.mipmapped ? "," + scale + ".z" : "") + ");\n";
        }
        const std::string detail = "detail" + n + ".z", fraction = "fract(lod" + n + ")";
        std::string value4 = "0.0";
        if (WantsLevel(t) || (t.rgb_factor & 7) == 4 || (t.alpha_factor & 7) == 4)
            value4 = "clamp((detail" + n + ".x-lod" + n + "*4.0)*detail" + n + ".y,0.0," + detail + ")";
        const std::string rgb_factor = Factor(t.rgb_factor, x + ".rgb", above + ".a", x + ".a", "vec3(" + value4 + ")", "vec3(" + fraction + ")", false);
        const std::string alpha_factor = Factor(t.alpha_factor, x + ".a", above + ".a", x + ".a", value4, fraction, true);
        std::string rgb = "clamp(" + Function(t.rgb_function, rgb_factor, x + ".rgb", above + ".rgb", x + ".a", false) + ",0.0,1.0)";
        std::string alpha = "clamp(" + Function(t.alpha_function, alpha_factor, x + ".a", above + ".a", x + ".a", true) + ",0.0,1.0)";
        if (t.rgb_invert) rgb = "1.0-" + rgb;
        if (t.alpha_invert) alpha = "1.0-" + alpha;
        return body + "vec4 unit" + n + "=vec4(" + rgb + "," + alpha + ");\n";
    }

  public:
    explicit GlidePixels(const Recipe &recipe) : r(recipe) {}
    Source Write() const
    {
        const bool w_depth = r.depth_mode == 2 || r.depth_mode == 4;
        const bool table = r.fog_mode == 2;
        std::string body = "vec4 iterated=clamp(v_color,0.0,1.0);\nfloat z=clamp(v_depth.x,0.0,65535.0);\n";
        body += "vec4 none=vec4(0.0);\n" + Unit(1, "none") + Unit(0, "unit1");
        const std::string local = r.color[2] == 1   ? "constant.rgb"
                                  : r.color[2] == 2 ? "(unit0.a>=0.5?constant.rgb:iterated.rgb)"
                                                    : "iterated.rgb";
        body += "vec3 color_local=" + local + ";\n";
        body += "vec3 color_other=" + std::string(r.color[3] == 1 ? "unit0.rgb" : r.color[3] == 2 ? "other.rgb" : "iterated.rgb") + ";\n";
        body += "float alpha_local=" + std::string(r.alpha[2] == 1 ? "constant.a" : r.alpha[2] == 2 ? "floor(z/256.0)/255.0" : "iterated.a") + ";\n";
        body += "float alpha_other=" + std::string(r.alpha[3] == 1 ? "unit0.a" : r.alpha[3] == 2 ? "other.a" : "iterated.a") + ";\n";
        if (r.alpha_mask) body += "if(mod(floor(alpha_other*255.0+0.5),2.0)<0.5)discard;\n";
        if (r.chroma_key) body += "if(all(equal(floor(color_other*255.0+0.5),chroma.rgb)))discard;\n";
        const std::string color_factor = Factor(r.color[1], "color_local", "alpha_other", "alpha_local", "vec3(unit0.a)", "unit0.rgb", false);
        const std::string alpha_factor = Factor(r.alpha[1], "alpha_local", "alpha_other", "alpha_local", "unit0.a", "unit0.a", true);
        body += "vec3 rgb=clamp(" + Function(r.color[0], color_factor, "color_local", "color_other", "alpha_local", false) + ",0.0,1.0);\n";
        body += "float alpha=clamp(" + Function(r.alpha[0], alpha_factor, "alpha_local", "alpha_other", "alpha_local", true) + ",0.0,1.0);\n";
        if (r.color_invert) body += "rgb=1.0-rgb;\n";
        if (r.alpha_invert) body += "alpha=1.0-alpha;\n";
        if (r.alpha_function != 7)
        {
            static const char *const compare[] = {"false", "a<alpha_reference.x", "a==alpha_reference.x", "a<=alpha_reference.x",
                                                  "a>alpha_reference.x", "a!=alpha_reference.x", "a>=alpha_reference.x"};
            body += "float a=floor(alpha*255.0+0.5);\nif(!(" + std::string(compare[r.alpha_function % 7]) + "))discard;\n";
        }
        if (table || w_depth) body += "float wdepth=w_depth(v_depth.y);\n";
        const std::string add = r.fog_flags & 2 ? "vec3(0.0)" : "fog_color.rgb";
        if (r.fog_mode == 4)
            body += r.fog_flags & 1 ? "rgb=fog_color.rgb;\n" : "rgb+=fog_color.rgb;\n";
        else if (r.fog_mode)
        {
            // The table of 64 steps is a texture; between two steps the
            // sampler interpolates.
            body += "float f=" + std::string(r.fog_mode == 1   ? "iterated.a"
                                             : r.fog_mode == 3 ? "floor(z/256.0)/255.0"
                                                               : "texture2D(fog_table,vec2((floor(wdepth)/1024.0+0.5)/64.0,0.5)).r") + ";\n";
            body += r.fog_flags & 1 ? "rgb=f*" + add + ";\n" : "rgb+=f*(" + add + "-rgb);\n";
        }
        body += "gl_FragColor=vec4(clamp(rgb,0.0,1.0),alpha);\n";
        if (w_depth && r.w_buffer) body += "gl_FragDepthEXT=clamp(wdepth+depth.x,0.0,65535.0)/65535.0;\n";
        std::string varyings = "varying vec4 v_color;\nvarying vec2 v_depth;\n";
        for (unsigned i = 0; i < 2; ++i)
        {
            if (r.tmu[i].textured) varyings += "varying vec" + N(r.tmu[i].divide_early ? 2 : 3) + " v_t" + N(i) + ";\n";
            if (r.tmu[i].slopes) varyings += "varying vec4 v_slopes" + N(i) + ";\n";
        }
        Source out;
        out.fragment = std::string(w_depth && r.w_buffer ? "#extension GL_EXT_frag_depth : require\n" : "") +
            (NeedsDerivatives(r.tmu[0]) || NeedsDerivatives(r.tmu[1]) ? "#extension GL_OES_standard_derivatives : require\n" : "") +
            "precision highp float;\n"
            "uniform vec4 constant,other,chroma,scale0,scale1,detail0,detail1,size,depth,fog_color,alpha_reference;\n"
            "uniform sampler2D s0,s1,fog_table;\n" + varyings +
            // The W buffer value of a pixel: a 4.12 floating point number of
            // 1/w. It grows with w; 65535 is the farthest.
            "float w_depth(float oow){\n"
            "float e=floor(-log2(clamp(oow,1e-6,1.0)));\n"
            "float d=min(65535.0,e*4096.0+floor((1.0-oow*exp2(e))*8192.0));\n"
            "return oow>=1.0?0.0:(oow<=0.0||e>=16.0)?65535.0:d;}\n"
            "void main(){\n" + body + "}\n";
        std::string z = "0.0";
        if (r.depth_mode)
            z = w_depth ? "clamp(1.0-position.w,0.0,1.0)*2.0-1.0" : "clamp((position.z+depth.x)/65535.0,0.0,1.0)*2.0-1.0";
        out.vertex = "precision highp float;\ninvariant gl_Position;\n"
                     "attribute vec4 position,color,c2,c3;\nattribute vec3 c0,c1;\nuniform vec4 screen,depth,grid;\n" + varyings +
                     "void main(){\ngl_Position=vec4(position.xy*screen.xy+screen.zw," + z + ",1.0);\n" + RoundCorners(r) +
                     "v_color=color/255.0;v_depth=position.zw;\n" + (r.points ? "gl_PointSize=depth.y;\n" : "");
        for (unsigned i = 0; i < 2; ++i)
            if (r.tmu[i].textured)
                out.vertex += "v_t" + N(i) + "=c" + N(i) + (r.tmu[i].divide_early ? ".xy/c" + N(i) + ".z" : "") + ";\n" + (r.tmu[i].slopes ? "v_slopes" + N(i) + "=c" + N(i + 2) + ";\n" : "");
        out.vertex += "}\n";
        return out;
    }
};
} // namespace Detail

inline Source Write(const Recipe &r, const Variant *vertex, const Variant *pixel)
{
    return r.vertices == Glide ? Detail::GlidePixels(r).Write() : Detail::Direct3DPipeline(r, vertex, pixel).Write();
}
// The names of the uniforms of a recipe's program, by Uniform.
inline std::string Name(const Recipe &r, unsigned uniform)
{
    if (uniform == UScreen) return "screen";
    if (uniform == UGrid) return "grid";
    if (uniform == UFogColor) return "fog_color";
    if (uniform == UAlphaReference) return "alpha_reference";
    if (r.vertices == Glide)
        switch (uniform)
        {
        case UConstant: return "constant";
        case UOther: return "other";
        case UChroma: return "chroma";
        case UScale0: return "scale0";
        case UScale1: return "scale1";
        case UDetail0: return "detail0";
        case UDetail1: return "detail1";
        case USize: return "size";
        case UDepth: return "depth";
        default: return "";
        }
    if (uniform == UFactor) return "factor";
    if (uniform == UFog) return "fog";
    if (uniform == UWRange) return "w_range";
    if (uniform == UBiasLow) return "bias_low";
    if (uniform == UBiasHigh) return "bias_high";
    if (uniform >= UBump && uniform < UBump + 8) return Detail::BumpName(uniform - UBump);
    if (uniform >= ULuminance && uniform < ULuminance + 8) return Detail::LuminanceName(uniform - ULuminance);
    return "";
}
} // namespace HostGles::Shaders
