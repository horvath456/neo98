// SPDX-License-Identifier: GPL-2.0-or-later
#include "gles_program.h"
#include "../src/d3d_shader_msl.h"
#include "shader_text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace HostGles::Shaders
{
namespace
{
using ShaderText::InName;
std::string N(unsigned v) { return std::to_string(v); }
bool Starts(const std::string &s, const char *with) { return s.compare(0, strlen(with), with) == 0; }
bool Digits(const std::string &s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }
std::string Trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(' ') - a + 1);
}
std::string Number(float v)
{
    if (!std::isfinite(v)) return std::isnan(v) ? "0.0" : v > 0 ? "1.0e37" : "-1.0e37";
    char text[40];
    snprintf(text, sizeof text, "%.9g", double(v));
    return strpbrk(text, ".e") ? text : std::string(text) + ".0";
}
// The variables the translation declares first: here only the used ones are.
bool Declares(const std::string &line)
{
    for (const char *start : {"const float range", "constant float4 *k", "float4 r[", "float4 t[", "float4 k[", "float d[", "float4 v[",
                              "float4 oC[", "float oDepth", "int4 a0", "int4 ki[", "uint kb[", "for (uint i", "(void)"})
        if (Starts(line, start)) return true;
    return false;
}

class Reader
{
    Unit &u;
    const bool coordinates_first;   // t0 to t7 hold the coordinates until something else is written there
    unsigned defined[256 / 32] = {}, temporaries = 0, textures = 0, outputs = 0, dots = 0;
    std::vector<Unit::Definition> literals;
    std::vector<short> place;       // of a constant register in the array

    bool Literal(unsigned n) const { return n < 256 && defined[n / 32] >> (n % 32) & 1; }
    // A constant register, by its place in the array or as the number it is.
    std::string Constant(unsigned n)
    { return Literal(n) ? "k_" + N(n) : std::string(ConstantsName[u.pixel]) + "[" + N(Place(n)) + "]"; }
    unsigned Place(unsigned n)
    {
        if (n >= place.size()) place.resize(n + 1, -1);
        if (place[n] < 0)
        {
            place[n] = short(u.constants.size());
            u.constants.push_back((unsigned short)n);
        }
        return unsigned(place[n]);
    }
    std::string Register(const std::string &name, unsigned n)
    {
        const unsigned bit = 1u << (n & 31);
        if (name == "k") return Constant(n);
        if (name == "r") temporaries |= bit;
        else if (name == "t") textures |= bit;
        else if (name == "d") dots |= bit;
        else if (name == "oC") outputs |= bit;
        else if (name == "coords") u.coordinates |= bit;
        else if (name == "ki") u.integers |= bit;
        else if (name == "kb") u.booleans |= bit;
        else if (name == "v" && u.pixel) { u.colors |= bit; return n ? "specular" : "diffuse"; }
        else if (name == "v") { u.inputs |= bit; return "v" + N(n); }
        return name + "_" + N(n);
    }
    // k[clamp(int(5) + a0.x, 0, 95)]. Half a step more: a0 is a float here.
    static std::string Address(const std::string &index)
    {
        const auto inside = ShaderText::Arguments(index.substr(6, index.size() - 7));
        const size_t open = inside[0].find("int("), close = inside[0].find(')'), plus = inside[0].find("+ ", close);
        return std::string(ConstantsName[0]) + "[int(clamp(" + inside[0].substr(open + 4, close - open - 4) + ".5 + float(" + inside[0].substr(plus + 2) +
               "), 0.0, " + Trim(inside[2]) + ".5))]";
    }
    std::string Names(const std::string &line)
    {
        std::string out;
        for (size_t i = 0; i < line.size();)
        {
            if (!InName(line[i])) { out += line[i++]; continue; }
            size_t end = i;
            while (end < line.size() && InName(line[end])) ++end;
            std::string word = line.substr(i, end - i);
            i = end;
            if (word.size() > 1 && word.back() == 'u' && Digits(word.substr(0, word.size() - 1))) word.pop_back();
            else if (i < line.size() && line[i] == '[')
            {
                const size_t close = line.find(']', i);
                const std::string index = line.substr(i + 1, close - i - 1);
                word = Digits(index) ? Register(word, unsigned(strtoul(index.c_str(), nullptr, 10))) : Address(index);
                i = close + 1;
            }
            else if (word == "float4" || word == "int4") word = "vec4";   // a0 is the only one of int4
            else if (word == "float3") word = "vec3";
            else if (word == "float2") word = "vec2";
            else if (word == "dfdx") word = "dFdx";
            else if (word == "dfdy") word = "dFdy";
            else if (u.pixel && word == "v0") word = Register("v", 0);
            else if (u.pixel && word == "v1") word = Register("v", 1);
            out += word;
        }
        return out;
    }
    std::string Functions(const std::string &line)
    {
        return ShaderText::Calls(line, [&](const std::string &name, const std::vector<std::string> &args) -> std::string {
            if (name == "select") return "mix(" + args[0] + "," + args[1] + ",vec4(" + ShaderText::Comparison(args[2], 4) + "))";
            if (name == "any") return "any(" + ShaderText::Comparison(args[0], 3) + ")";
            // Every instruction of a pixel shader 1.x keeps its result within
            // the range the driver names. Two comparisons a component are too
            // dear for a limit of 8 no card of the time had in common.
            if (name == "clamp" && args.size() == 3 && Trim(args[1]) == "-range") return "(" + args[0] + ")";
            if (name == "discard_fragment") return "discard";
            const bool bump = name == "texbem", matrix = name == "bem";
            if (!bump && !matrix && name != "shader_sample" && name != "shader_sample2") return "";
            const unsigned stage = unsigned(strtoul(Trim(args[1]).c_str(), nullptr, 10));
            if (stage >= 8) return "vec4(0.0,0.0,0.0,1.0)";
            if (bump || matrix) u.matrices |= 1u << stage;
            if (matrix) return "matrix" + N(stage) + "(" + args[2] + "," + args[3] + ")";
            u.samplers |= 1u << stage;
            const std::string how = Trim(args[bump ? 4 : 3]);
            if (bump && how == "true") u.luminance |= 1u << stage;
            if (bump) return (how == "true" ? "offset_lit" : "offset") + N(stage) + "(" + args[2] + "," + args[3] + ")";
            return (how == "true" ? "project" : how == "1" ? "biased" : "sample") + N(stage) + "(" + args[2] + ")";
        });
    }
    // k[5] = float4(...); and its kin are numbers, not statements.
    bool Defines(const std::string &line)
    {
        const bool integer = Starts(line, "ki["), boolean = Starts(line, "kb[");
        if (!integer && !boolean && !Starts(line, "k[")) return false;
        const unsigned n = unsigned(strtoul(line.c_str() + line.find('[') + 1, nullptr, 10));
        if (n >= (integer || boolean ? 16u : 256u)) return true;
        const char *at = line.c_str() + line.find("= ") + 2;
        if (boolean) { fixed_booleans |= 1u << n; numbers += "const int kb_" + N(n) + "=" + (*at == '1' ? "1" : "0") + ";\n"; return true; }
        at = strchr(at, '(') + 1;
        if (integer)
        {
            fixed_integers |= 1u << n;
            numbers += "const ivec4 ki_" + N(n) + "=ivec4(" + std::string(at, strchr(at, ')')) + ");\n";
            return true;
        }
        Unit::Definition d{n, {}};
        for (float &value : d.value)
        {
            char *end;
            value = strtof(at, &end);
            at = end + strspn(end, ", ");
        }
        defined[n / 32] |= 1u << (n % 32);
        literals.push_back(d);
        return true;
    }
    static std::string Variables(const char *name, unsigned used, const char *type, const char *value)
    {
        std::string out;
        for (unsigned i = 0; i < 32; ++i)
            if (used >> i & 1) out += std::string(type) + " " + name + "_" + N(i) + "=" + value + ";\n";
        return out;
    }
    unsigned fixed_integers = 0, fixed_booleans = 0;
    std::string numbers;

  public:
    Reader(Unit &unit, bool first) : u(unit), coordinates_first(first) {}
    void Read(const std::string &text)
    {
        std::vector<std::string> lines;
        for (size_t at = text.find("{\n") + 2; at < text.size();)
        {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = Trim(text.substr(at, end - at));
            at = end + 1;
            if (!line.empty() && !Declares(line) && !Defines(line)) lines.push_back(line);
        }
        if (!lines.empty()) lines.pop_back();   // the end of the function
        if (!u.pixel && text.find("k[clamp(") != std::string::npos)
        {
            // Which ones is known only when it runs: the array is the register file.
            const unsigned count = text.find("0, 255)]") != std::string::npos ? 256 : Direct3D::VertexShaderConstants;
            for (unsigned i = 0; i < count; ++i) Place(i);
            for (auto &d : literals)
                if (d.at < count) u.definitions.push_back(d);
        }
        unsigned written = 0;   // t registers whose first use is a write
        for (std::string line : lines)
        {
            unsigned set = 0, loop = 0;
            if (sscanf(line.c_str(), "{ int aL = ki[%u].y; for (int loop%u", &set, &loop) == 2)
            {
                const std::string k = "ki[" + N(set) + "]", l = "loop" + N(loop);
                line = "{ for (int " + l + " = 0; " + l + " < " + k + ".x; ++" + l + ") { int aL = " + k + ".y + " + l + " * " + k + ".z;";
            }
            if (Starts(line, "return ")) line = "current = " + line.substr(7);
            const unsigned before = textures;
            line = Functions(Names(line));
            if (Starts(line, "t_") && line[3] == ' ' && !(before >> (line[2] - '0') & 1) &&
                line.find(line.substr(0, 3), 3) == std::string::npos)
                written |= 1u << (line[2] - '0');
            u.body += line + "\n";
        }
        if (coordinates_first) u.coordinates |= textures & ~written;
        u.integers &= ~fixed_integers;
        u.booleans &= ~fixed_booleans;
        for (const auto &d : literals)
            if (u.body.find("k_" + N(d.at)) != std::string::npos)
                numbers += "const vec4 k_" + N(d.at) + "=vec4(" + Number(d.value[0]) + "," + Number(d.value[1]) + "," + Number(d.value[2]) + "," +
                           Number(d.value[3]) + ");\n";
        u.locals = numbers + Variables("r", temporaries, "vec4", "vec4(0.0)") + Variables("d", dots, "float", "0.0") +
                   Variables("oC", outputs, "vec4", "vec4(0.0)");
        for (unsigned i = 0; i < 8; ++i)
            if (textures >> i & 1)
                u.locals += "vec4 t_" + N(i) + (u.coordinates >> i & 1 && !(written >> i & 1) ? "=coords_" + N(i) : "=vec4(0.0,0.0,0.0,1.0)") + ";\n";
        if (u.body.find("a0") != std::string::npos) u.locals += "vec4 a0=vec4(0.0);\n";
        if (u.body.find("oDepth") != std::string::npos) u.locals += "float oDepth=0.0;\n";
    }
};
} // namespace

bool Translate(const unsigned *tokens, unsigned count, bool pixel, Unit &unit, std::string &error)
{
    std::string text;
    if (!(pixel ? Direct3D::PixelShaderToMsl(tokens, count, "translated", text, error)
                : Direct3D::VertexShaderToMsl(tokens, count, "translated", text, error)))
        return false;
    unit = {};
    unit.pixel = pixel;
    Reader(unit, pixel).Read(text);
    return true;
}
std::string Helpers(const std::string &text)
{
    // 1.0e37 stands for infinity: nothing times it is nothing.
    static const char *const functions[][2] = {
        {"saturate", "vec3 saturate(vec3 x){return clamp(x,0.0,1.0);}\nvec4 saturate(vec4 x){return clamp(x,0.0,1.0);}\n"},
        {"rint", "vec4 rint(vec4 x){return floor(x+0.5);}\n"},
        {"vs_rcp", "float vs_rcp(float x){return x==0.0?1.0e37:1.0/x;}\n"},
        {"vs_rsq", "float vs_rsq(float x){return x==0.0?1.0e37:inversesqrt(abs(x));}\n"},
        {"vs_log", "float vs_log(float x){return x==0.0?-1.0e37:log2(abs(x));}\n"},
        {"vs_expp", "vec4 vs_expp(float x){float f=floor(x);return vec4(exp2(f),x-f,exp2(x),1.0);}\n"},
        {"vs_logp", "vec4 vs_logp(float x){float a=abs(x);if(a==0.0)return vec4(-1.0e37,1.0,-1.0e37,1.0);\n"
                    "float l=log2(a),e=floor(l);return vec4(e,a/exp2(e),l,1.0);}\n"},
        {"vs_lit", "vec4 vs_lit(vec4 s){vec4 d=vec4(1.0,0.0,0.0,1.0);\n"
                   "if(s.x>0.0){d.y=s.x;if(s.y>0.0)d.z=pow(s.y,clamp(s.w,-128.0,128.0));}return d;}\n"},
        {"vs_nrm", "vec4 vs_nrm(vec4 v){float l=dot(v.xyz,v.xyz);return l>0.0?v*inversesqrt(l):v;}\n"},
        {"reflect_eye", "vec3 reflect_eye(vec3 n,vec3 e){float l=dot(n,n);return l!=0.0?2.0*dot(n,e)/l*n-e:-e;}\n"},
    };
    std::string out;
    for (const auto &f : functions)
        if (text.find(std::string(f[0]) + "(") != std::string::npos) out += f[1];
    return out;
}
} // namespace HostGles::Shaders
