// SPDX-License-Identifier: GPL-2.0-or-later
// Random vertex and pixel shader programs for tools/test_gles_random.cpp, as
// tokens of d3d8types.h and d3d9types.h. What they compute stays within the
// range of a pixel shader's registers, and they read nothing they did not
// write: outside of that the renderers may differ.
#pragma once
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
template <class Random> class ProgramMaker
{
    enum Type : unsigned { R = 0, V = 1, C = 2, T = 3, A = 3, Rast = 4, D = 5, OT = 6, I = 7, OC = 8, S = 10, B = 14, L = 15 };
    Random &random;
    std::vector<unsigned> out;
    bool two = false;   // shader model 2: tokens carry their length

    static unsigned Register(unsigned type, unsigned n) { return 0x80000000u | (type & 7) << 28 | (type & 0x18) << 8 | n; }
    static unsigned To(unsigned type, unsigned n, unsigned mask = 15, unsigned modifier = 0, unsigned shift = 0)
    { return Register(type, n) | mask << 16 | modifier << 20 | (shift & 15) << 24; }
    static unsigned From(unsigned type, unsigned n, unsigned swizzle = 0xe4, unsigned modifier = 0)
    { return Register(type, n) | swizzle << 16 | modifier << 24; }
    void Op(unsigned opcode, const std::vector<unsigned> &parameters, unsigned control = 0)
    {
        out.push_back(opcode | control << 16 | (two ? unsigned(parameters.size()) << 24 : 0));
        out.insert(out.end(), parameters.begin(), parameters.end());
    }
    void Define(unsigned n, float x, float y, float z, float w)
    {
        std::vector<unsigned> p = {To(C, n)};
        for (const float f : {x, y, z, w}) { unsigned u; memcpy(&u, &f, 4); p.push_back(u); }
        Op(81, p);
    }
    float Part() { return random.Between(-1, 1); }

    // ---- Pixel programs ----
    struct Value { unsigned type, number; float bound; };
    std::vector<Value> values;
    void Know(unsigned type, unsigned number, float bound)
    {
        for (auto &v : values)
            if (v.type == type && v.number == number) { v.bound = bound; return; }
        values.push_back({type, number, bound});
    }
    unsigned Operand(float &bound, unsigned &constants, bool modifiers)
    {
        Value v = values[random.Below(unsigned(values.size()))];
        while (v.type == C && constants >= 2) v = values[random.Below(unsigned(values.size()))];
        constants += v.type == C;
        bound = v.bound;
        const unsigned swizzle = random.OneIn(5) ? 0xff : random.OneIn(6) ? 0xaa : 0xe4;
        unsigned modifier = 0;
        if (two) modifier = random.OneIn(5) ? 1 : 0;
        else if (modifiers && v.type != C && random.OneIn(3))
        {
            // BIAS, BIASNEG, SIGN, SIGNNEG and COMP want values from 0 to 1.
            static const unsigned any[] = {1}, unit[] = {1, 2, 3, 4, 5, 6};
            modifier = v.bound <= 1 ? random.Of(unit) : random.Of(any);
            if (v.bound <= 1 && modifier > 1) bound = 3;
        }
        else if (modifiers && v.type == C && random.OneIn(4)) modifier = 1;
        return From(v.type, v.number, swizzle, modifier);
    }
    void Arithmetic(unsigned minor, unsigned target, unsigned mask, bool paired)
    {
        // mov add sub mul mad lrp dp3, then cnd, cmp, dp4
        static const unsigned ops[] = {1, 2, 3, 5, 5, 4, 4, 18, 8, 80, 88, 9};
        unsigned op = random.Of(ops);
        if (two) while (op == 80) op = random.Of(ops);
        if (!two && minor < 2 && (op == 88 || op == 9)) op = 5;
        if (paired && (op == 8 || op == 9)) op = 2;
        if (!two && minor < 4 && op == 80 && std::none_of(values.begin(), values.end(), [](const Value &v) { return v.type == R && !v.number; })) op = 4;
        const unsigned sources = op == 1 ? 1 : op == 4 || op == 18 || op == 80 || op == 88 ? 3 : 2;
        float bound[3] = {0, 0, 0};
        unsigned constants = 0;
        std::vector<unsigned> p = {0};
        for (unsigned i = 0; i < sources; ++i) p.push_back(Operand(bound[i], constants, op != 88));
        if (op == 80 && !two && minor < 4) p[1] = From(R, 0, 0xff);
        const float most = op == 1 ? bound[0] : op == 2 || op == 3 ? bound[0] + bound[1] : op == 5 ? bound[0] * bound[1]
                         : op == 4 ? bound[0] * bound[1] + bound[2] : op == 18 ? bound[0] * bound[1] + (1 + bound[0]) * bound[2]
                         : op == 8 ? 3 * bound[0] * bound[1] : op == 9 ? 4 * bound[0] * bound[1] : std::max(bound[1], bound[2]);
        const unsigned shift = !two && random.OneIn(4) ? random.OneIn(2) ? 1 : 15 : 0;
        const float shifted = shift == 1 ? most * 2 : most;
        const bool clamp = shifted > 7.5f || random.OneIn(3);
        p[0] = To(R, target, mask, clamp, shift);
        Op(op, p);
        Know(R, target, std::max(clamp ? 1 : shifted, mask == 15 ? 0 : 1.0f));
    }

  public:
    explicit ProgramMaker(Random &r) : random(r) {}
    // `bumps`: the stages with a signed texture; `cubes`: those whose level
    // Vulkan's translation does not move. c4, c5, c8 and c9 are the draw's.
    std::vector<unsigned> Pixel(unsigned version, unsigned bumps, unsigned cubes, std::string &text)
    {
        two = version >= 0x200;
        const unsigned minor = version & 0xff;
        out = {0xffff0000u | version};
        values.clear();
        auto signed_bound = [&](unsigned stage) { return bumps >> stage & 1 ? 1.01f : 1.0f; };
        if (two)
        {
            for (unsigned i = 0; i < 4; ++i) { Op(31, {0x80000000u, To(T, i)}); Op(31, {0x90000000u, To(S, i)}); }
            for (unsigned i = 0; i < 2; ++i) Op(31, {0x80000000u, To(V, i)});
        }
        const unsigned defined = random.Below(4);
        for (unsigned i = 0; i < defined; ++i) { Define(i, Part(), Part(), Part(), Part()); Know(C, i, 1.01f); }
        Know(C, two ? 8 : 4, 1.01f);
        Know(C, two ? 9 : 5, 1.01f);
        Know(V, 0, 1);
        if (random.OneIn(2)) Know(V, 1, 1);
        unsigned temporaries = 2;
        if (two || minor == 4)
        {
            temporaries = 4;
            const unsigned reads = random.Below(4);
            for (unsigned i = 0; i < reads; ++i)
            {
                if (two) Op(66, {To(R, i), From(T, random.Below(4)), From(S, i)}, !(cubes >> i & 1) && random.OneIn(4) ? 2 : 0);
                else Op(66, {To(R, i, 15), From(T, random.Below(4))});
                Know(R, i, signed_bound(i));
            }
            if (!two && random.OneIn(3)) { Op(64, {To(R, 3, 7), From(T, 0)}); Op(1, {To(R, 3, 8), From(V, 0, 0xff)}, 0); Know(R, 3, 7.5f); }
            for (unsigned i = random.Below(3); i--;) Arithmetic(minor, random.Below(temporaries), 15, false);
            if (random.OneIn(2) && reads && !(cubes >> (reads - 1) & 1))
            {
                // A read at a place the program worked out. A grey pixel as
                // the direction into a cube lies between two of its sides.
                const unsigned stage = reads - 1;
                if (!two) Op(0xfffd, {});
                Op(66, two ? std::vector<unsigned>{To(R, stage), From(R, stage), From(S, stage)} : std::vector<unsigned>{To(R, stage), From(R, stage)});
                Know(R, stage, signed_bound(stage));
                // The alpha of the others is gone after a phase.
                if (!two) values.erase(std::remove_if(values.begin(), values.end(), [&](const Value &v) { return v.type == R && v.number != stage; }), values.end());
            }
            else if (!two && random.OneIn(2) && reads > 1)
            {
                Op(89, {To(R, 0, 3), From(R, 0), From(R, 1)});
                Know(R, 0, 3);
            }
        }
        else
            for (unsigned i = 0; i < 4; ++i)
            {
                const bool before = i && std::any_of(values.begin(), values.end(), [&](const Value &v) { return v.type == T && v.number == i - 1; });
                const bool bump = i && bumps >> (i - 1) & 1;
                unsigned what = random.Below(before ? 9 : 3);
                // Two coordinates: no direction, which a cube would want.
                if (cubes >> i & 1 && (what == 3 || what == 4 || what == 6)) what = 1;
                float bound = signed_bound(i);
                if (what == 0) continue;
                if (what == 2 && random.OneIn(3)) { Op(65, {To(T, i)}); continue; }
                if (what == 1 && random.OneIn(2)) { Op(64, {To(T, i)}); bound = 1; }
                else if (bump && before) Op(67 + random.Below(2), {To(T, i), From(T, i - 1)});
                else if (what == 3) Op(69, {To(T, i), From(T, i - 1)});
                else if (what == 4) Op(70, {To(T, i), From(T, i - 1)});
                else if (what == 5 && minor > 1) Op(82, {To(T, i), From(T, i - 1)});
                else if (what == 6 && minor > 1) Op(83, {To(T, i), From(T, i - 1)});
                else if (what == 7 && i < 3 && !(cubes >> (i + 1) & 1))
                {
                    Op(71, {To(T, i), From(T, i - 1, 0xe4, 4)});
                    Op(72, {To(T, i + 1), From(T, i - 1, 0xe4, 4)});
                    ++i;
                    bound = signed_bound(i);
                }
                else if (what == 8 && i == 1)
                {
                    Op(73, {To(T, 1), From(T, 0, 0xe4, 4)});
                    Op(73, {To(T, 2), From(T, 0, 0xe4, 4)});
                    if (random.OneIn(2)) Op(74, {To(T, 3), From(T, 0, 0xe4, 4)});
                    else if (random.OneIn(2)) Op(77, {To(T, 3), From(T, 0, 0xe4, 4)});
                    else Op(76, {To(T, 3), From(T, 0, 0xe4, 4), From(C, 5)});
                    i = 3;
                    bound = signed_bound(i);
                }
                else Op(66, {To(T, i)});
                Know(T, i, bound);
            }
        const unsigned count = 1 + random.Below(5);
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned target = i + 1 == count ? 0 : random.Below(temporaries);
            const bool known = std::any_of(values.begin(), values.end(), [&](const Value &v) { return v.type == R && v.number == target; });
            if (!two && random.OneIn(4))
            {
                // Colour and alpha at once: both read what was before.
                const auto before = values;
                Arithmetic(minor, target, 7, true);
                const auto after = values;
                values = before;
                const size_t at = out.size();
                Arithmetic(minor, target, 8, true);
                out[at] |= 0x40000000u;
                float most = 0;
                for (const auto *list : {&after, const_cast<const std::vector<Value> *>(&values)})
                    for (const auto &v : *list)
                        if (v.type == R && v.number == target) most = std::max(most, v.bound);
                Know(R, target, most);
            }
            else Arithmetic(minor, target, known && random.OneIn(5) ? 7 : 15, false);
        }
        if (two)
        {
            Op(1, {To(OC, 0), From(R, 0)});
        }
        out.push_back(0xffff);
        text += " ps" + std::to_string(version >> 8) + "." + std::to_string(minor);
        return out;
    }

    // ---- Vertex programs ----
    // v0 the position in clip space, v1 and v2 colours, v3 to v6 coordinates;
    // c0 to c3 a matrix close to the identity, c10 to c19 numbers from .1 to 1,
    // c20 0, 1, 2 and 3; b0, b1 and i0 = 3, 11, 1. `cubes`: the sets a cube
    // is read with, which need a direction.
    std::vector<unsigned> Vertex(bool model2, unsigned inputs, unsigned cubes, std::string &text)
    {
        two = model2;
        out = {two ? 0xfffe0200u : 0xfffe0101u};
        if (two)
            for (unsigned i = 0; i < inputs; ++i) Op(31, {0x80000000u | i << 16, To(V, i)});
        if (random.OneIn(2)) Define(30, random.Between(.1f, 1), random.Between(.1f, 1), .5f, 1);
        else Op(1, {To(R, 7), From(C, 10)});
        if (random.OneIn(2)) Op(20, {To(Rast, 0), From(V, 0), From(C, 0)});   // m4x4
        else for (unsigned i = 0; i < 4; ++i) Op(9, {To(Rast, 0, 1u << i), From(V, 0), From(C, i)});
        unsigned known = 0;
        auto operand = [&](unsigned swizzle = 0) {
            const unsigned s = swizzle ? swizzle : random.OneIn(4) ? 0x1b : 0xe4, m = random.OneIn(6) ? 1 : 0;
            switch (random.Below(known ? 4 : 3))
            {
            case 0: return From(V, 1 + random.Below(inputs - 1), s, m);
            case 1: return From(C, 10 + random.Below(10), s, m);
            case 2: return From(V, 1 + random.Below(2), s, m);
            default: return From(R, random.Below(known), s, m);
            }
        };
        auto one = [&](unsigned target) {
            // rcp and rsq read a constant: near nothing they are not alike.
            static const unsigned ops[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 17, 19, 23, 78, 79, 16};
            static const unsigned more[] = {18, 32, 33, 34, 35, 36, 37, 14, 15};
            unsigned op = two && random.OneIn(3) ? random.Of(more) : random.Of(ops);
            if (two && op >= 78) op = 14;
            const unsigned to = To(R, target), single = random.OneIn(2) ? 0x00 : 0xff;
            switch (op)
            {
            case 1: case 19: case 35: Op(op, {to, operand()}); break;
            case 6: case 7: case 14: case 15: case 78: case 79: Op(op, {to, From(C, 10 + random.Below(10), single)}); break;
            case 16: Op(16, {to, From(C, 10 + random.Below(10), 0x24)}); break;
            case 36: Op(36, {to, From(C, 10 + random.Below(10))}); break;
            case 34: Op(34, {to, operand(), From(R, 8), From(R, 9)}); break;
            case 37: Op(37, {To(R, target, 3), operand(0xff), From(C, 11), From(C, 12)}); break;
            case 32: Op(32, {to, From(C, 10 + random.Below(10), single), From(C, 10 + random.Below(10), 0x55)}); break;
            case 33: Op(33, {To(R, target, 7), operand(), operand()}); break;
            case 23: Op(23, {To(R, target, 7), operand(0xe4), From(C, 10)}); break;
            case 4: case 18: Op(op, {to, operand(), operand(), operand()}); break;
            default: Op(op, {to, operand(), operand()}); break;
            }
        };
        // The masks above leave parts of a register as they were: nothing.
        for (unsigned i = 0; i < 5; ++i) Op(1, {To(R, i), From(C, 10 + i)});
        known = 5;
        for (unsigned i = random.Below(5); i--;) one(random.Below(5));
        if (random.OneIn(3))
        {
            // c[a0.x + 10] with a0 from 0 to 3
            Op(two ? 46 : 1, {To(A, 0, 1), From(C, 20, random.Below(4) * 0x55)});
            if (two) Op(5, {To(R, 0), From(R, 0), From(C, 10) | 0x2000, From(A, 0, 0)});
            else Op(5, {To(R, 0), From(R, 0), From(C, 10) | 0x2000});
        }
        if (two && random.OneIn(3))
        {
            Op(40, {From(B, random.Below(2))});
            one(0);
            if (random.OneIn(2)) { Op(42, {}); one(1); }
            Op(43, {});
        }
        if (two && random.OneIn(3))
        {
            // r1 += c[aL] * .25, aL 11 to 13; or three times the same
            const bool loop = random.OneIn(2);
            Op(loop ? 27 : 38, loop ? std::vector<unsigned>{From(L, 0), From(I, 0)} : std::vector<unsigned>{From(I, 0)});
            if (loop) Op(4, {To(R, 1), From(C, 0) | 0x2000, From(L, 0, 0), From(C, 10), From(R, 1)});
            else Op(4, {To(R, 1), From(C, 12), From(C, 10), From(R, 1)});
            Op(loop ? 29 : 39, {});
        }
        auto scale = [&](unsigned type, unsigned n, unsigned mask) {
            // Between the values and what is shown: a part of them each time.
            Op(5, {To(R, 6), From(R, random.Below(5)), From(C, 10 + random.Below(10), 0x55)});
            Op(2, {To(type, n, mask), From(R, 6), type == OT ? From(V, 3 + random.Below(inputs - 3)) : operand()});
        };
        if (!random.OneIn(6)) scale(D, 0, 15);
        if (random.OneIn(2)) scale(D, 1, 15);
        for (unsigned i = 0; i < 4; ++i)
            if (!random.OneIn(5) || cubes >> i & 1)
            {
                if (random.OneIn(2) || cubes >> i & 1) Op(1, {To(OT, i), From(V, 3 + random.Below(inputs - 3))});
                else scale(OT, i, random.OneIn(2) ? 15 : 3);
            }
        if (random.OneIn(2)) Op(1, {To(Rast, 1, two ? 15 : 1), From(R, random.Below(5), 0)});
        out.push_back(0xffff);
        text += two ? " vs2.0" : " vs1.1";
        return out;
    }
};
