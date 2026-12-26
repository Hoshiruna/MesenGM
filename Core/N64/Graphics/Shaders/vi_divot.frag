#version 450
#extension GL_GOOGLE_include_directive : require
/* Copyright (c) 2020 Themaister
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#extension GL_EXT_samplerless_texture_functions : require

#include "vi_debug.glsl"

layout(location = 0) out uvec4 FragColor;
#if defined(FETCH_BUG) && FETCH_BUG
layout(location = 1) out uvec4 FragColorFetchBug;
#endif

layout(set = 0, binding = 0) uniform mediump utexture2DArray uFetchCache;

// Only partially covered pixels need the per-channel median.
uvec4 FilterDivot(ivec3 pos)
{
    uvec4 left = texelFetch(uFetchCache, pos, 0);
    uvec4 center = texelFetchOffset(uFetchCache, pos, 0, ivec2(1, 0));
    uvec4 right = texelFetchOffset(uFetchCache, pos, 0, ivec2(2, 0));
    if ((left.a & center.a & right.a) != 7u)
        center.rgb = clamp(center.rgb, min(left.rgb, right.rgb), max(left.rgb, right.rgb));
    return center;
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    FragColor = FilterDivot(ivec3(pixel, 0));
#if defined(FETCH_BUG) && FETCH_BUG
    FragColorFetchBug = FilterDivot(ivec3(pixel, 1));
#endif
}
