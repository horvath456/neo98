// SPDX-License-Identifier: GPL-2.0-or-later
// Turns the text src/d3d_shader_msl.cpp writes into another shader language.
// These helpers know only the expressions of that text: balanced parentheses,
// no strings and no comments.
#pragma once
#include <string>
#include <vector>
namespace ShaderText
{
inline void Replace(std::string &s, const std::string &from, const std::string &to)
{
    size_t at = 0;
    while ((at = s.find(from, at)) != std::string::npos)
    {
        s.replace(at, from.size(), to);
        at += to.size();
    }
}
inline bool InName(char c)
{ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
// The arguments of a call, as they stand there.
inline std::vector<std::string> Arguments(const std::string &text)
{
    std::vector<std::string> args;
    size_t start = 0;
    int depth = 0;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '(' || text[i] == '[') ++depth;
        else if (text[i] == ')' || text[i] == ']') --depth;
        else if (text[i] == ',' && !depth)
        {
            args.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    args.push_back(text.substr(start));
    return args;
}
// A comparison of vectors, for which GLSL has functions instead of operators.
inline std::string Comparison(const std::string &s, unsigned size)
{
    int depth = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '(' || s[i] == '[') ++depth;
        else if (s[i] == ')' || s[i] == ']') --depth;
        else if (!depth && (s[i] == '<' || s[i] == '>'))
        {
            const bool equal = i + 1 < s.size() && s[i + 1] == '=';
            const char *op = s[i] == '<' ? (equal ? "lessThanEqual" : "lessThan")
                                         : (equal ? "greaterThanEqual" : "greaterThan");
            const std::string type = "vec" + std::to_string(size);
            return std::string(op) + "(" + type + "(" + s.substr(0, i) + ")," + type + "(" + s.substr(i + 1 + equal) + "))";
        }
    }
    return s;
}
// Every call `replace(name, arguments)` has an answer for becomes that answer;
// an empty one leaves the call. The calls in its arguments are done by then.
template <class Replacement> std::string Calls(const std::string &s, Replacement &&replace)
{
    std::string out;
    for (size_t i = 0; i < s.size();)
    {
        if (!InName(s[i])) { out += s[i++]; continue; }
        size_t open = i;
        while (open < s.size() && InName(s[open])) ++open;
        const std::string name = s.substr(i, open - i);
        size_t end = open + 1;
        unsigned depth = open < s.size() && s[open] == '(';
        if (!depth) { out += name; i = open; continue; }
        for (; end < s.size() && depth; ++end)
        {
            if (s[end] == '(') ++depth;
            else if (s[end] == ')') --depth;
        }
        if (depth) return out + s.substr(i);
        auto args = Arguments(s.substr(open + 1, end - open - 2));
        for (auto &a : args) a = Calls(a, replace);
        std::string text = replace(name, args);
        if (text.empty())
        {
            text = name + "(";
            for (size_t a = 0; a < args.size(); ++a) text += (a ? "," : "") + args[a];
            text += ")";
        }
        out += text;
        i = end;
    }
    return out;
}
} // namespace ShaderText
