#ifndef LIB_CRT_SCREEN
#define LIB_CRT_SCREEN

// What a cathode ray tube does to the picture on it: the lines of its raster, the bright line that travels
// down it, a darker rim, and lines that do not quite stay in place. Which effects, and their proportions,
// follow the terminal shader of cool-retro-term (github.com/Swordfish90/cool-retro-term, GPL-3.0-or-later):
// its rasterization, glowing line, jitter and the fall-off of its static towards the rim.
//
// All of them take the tube's own coordinates: the shape's texture coordinates before any texture transform,
// taken to span the tube from (0, 0) at its top left to (1, 1).

uniform float osg_SimulationTime;

// The raster's lines over the height of the tube. Few enough to be told apart on a tube that fills a
// quarter of the display's height.
const float crtLines = 96.0;

float crtHash(vec2 p)
{
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

// How far along the texture's u a line of the picture is drawn off its place: half a texel of a 256-texel
// picture at most, anew thirty times a second.
float crtLineJitter(vec2 tube)
{
    float line = floor(tube.y * crtLines);
    return (crtHash(vec2(line, floor(osg_SimulationTime * 30.0))) - 0.5) * 0.004;
}

// The raster: brightest along the middle of a line, dimmer between two. It fades out where a line is
// narrower than four pixels of the display, where it would only shimmer.
vec3 crtRaster(vec3 colour, vec2 tube)
{
    float line = tube.y * crtLines;
    float pixelsPerLine = 1.0 / max(fwidth(line), 0.00001);
    float strength = smoothstep(2.0, 4.0, pixelsPerLine);
    float middle = 1.0 - abs(fract(line) * 2.0 - 1.0);
    vec3 bright = (1.3 - 0.2 * colour) * colour;
    vec3 dim = (0.7 + 0.1 * colour) * colour;
    return mix(colour, mix(dim, bright, middle), strength);
}

// The line that travels down the tube once in 6.7 seconds, its light trailing off above it over a quarter
// of the tube's height.
float crtGlowingLine(vec2 tube)
{
    float front = 1.25 * fract(osg_SimulationTime * 0.15);
    return fract(smoothstep(-0.25, 0.0, tube.y - front)) * 0.05;
}

// A tube is brightest in its middle.
float crtRim(vec2 tube)
{
    return 1.0 - 0.3 * smoothstep(0.2, 0.7, length(tube - vec2(0.5)));
}

#endif
