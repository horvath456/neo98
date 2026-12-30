// SPDX-License-Identifier: GPL-2.0-or-later
// Direct3D's vertex and pixel shader programs in GLSL ES 1.00, for the OpenGL
// ES 2.0 renderer. src/d3d_shader_msl.cpp reads the tokens; this takes its
// text apart into what the small language and the small GPUs allow: single
// variables instead of arrays, only the inputs, constants and textures the
// program really uses, and constants the program defines as constants.
#pragma once
#include <string>
#include <vector>
namespace HostGles::Shaders
{
struct Unit
{
    bool pixel = false;
    // The statements and the variables they need. A vertex program writes
    // oPos, oFog, oPts, oD_0, oD_1 and oT_0 to oT_7; a pixel program reads
    // diffuse, specular and coords_0 to coords_7 and writes current.
    std::string body, locals;
    // Bits by number: the input registers a vertex program reads, the
    // coordinate sets and the colours (v0, v1) a pixel program reads.
    unsigned inputs = 0, coordinates = 0, colors = 0;
    // The stages a pixel program samples, and those whose bump matrix and
    // luminance it reads.
    unsigned samplers = 0, matrices = 0, luminance = 0;
    // The constant registers the array of the program holds, in its order:
    // the ones it reads, or all of them when it computes which.
    std::vector<unsigned short> constants;
    struct Definition { unsigned at; float value[4]; };
    std::vector<Definition> definitions;   // places in that array the program fills itself
    // Integer and boolean constants it takes from the state (shader model 2):
    // loops need their numbers when the shader is compiled.
    unsigned integers = 0, booleans = 0;
};
// The name of the uniform array of the constants, by Unit::pixel.
constexpr const char *ConstantsName[] = {"vertex_constants", "pixel_constants"};
bool Translate(const unsigned *tokens, unsigned count, bool pixel, Unit &unit, std::string &error);
// The functions among those of the translation that `text` calls.
std::string Helpers(const std::string &text);
} // namespace HostGles::Shaders
