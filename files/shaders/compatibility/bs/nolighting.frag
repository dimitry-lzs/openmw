#version 120
#pragma import_defines(FORCE_OPAQUE, CRT_SCREEN)

#if @useGPUShader4
    #extension GL_EXT_gpu_shader4: require
#endif

#if @diffuseMap
uniform sampler2D diffuseMap;
varying vec2 diffuseMapUV;
#if defined(CRT_SCREEN)
varying vec2 crtUV;
#endif
#endif

varying vec3 passViewPos;
varying vec3 passNormal;
varying float euclideanDepth;
varying float linearDepth;
varying float passFalloff;

uniform vec2 screenRes;
uniform bool useFalloff;
uniform float far;
uniform float near;
uniform float alphaRef;
// What an animation makes of the material's emissive colour, times its emissive multiple; white otherwise.
uniform vec3 selfIllumination;

#include "lib/core/fragment.h.glsl"
#include "lib/material/alpha.glsl"

#if defined(CRT_SCREEN) && @diffuseMap
#include "lib/crt/screen.glsl"
#endif

#include "compatibility/vertexcolors.glsl"
#include "compatibility/fog.glsl"
#include "compatibility/shadows_fragment.glsl"

#if @softParticles
#include "lib/particle/soft.glsl"

uniform float particleSize;
uniform bool particleFade;
uniform float softFalloffDepth;
#endif

void main()
{
#if @diffuseMap
    vec2 baseUV = diffuseMapUV;
#if defined(CRT_SCREEN)
#if CRT_SCREEN == 1
    baseUV.x += crtLineJitter(crtUV);
#endif
#endif
    gl_FragData[0] = texture2D(diffuseMap, baseUV);
    gl_FragData[0].a *= coveragePreservingAlphaScale(diffuseMap, diffuseMapUV);
#else
    gl_FragData[0] = vec4(1.0);
#endif

    gl_FragData[0] *= getDiffuseColor();
    gl_FragData[0].rgb *= selfIllumination;

#if defined(CRT_SCREEN) && @diffuseMap
    // The face of a cathode ray tube: 1 is its picture, 2 a layer added over the picture, which takes the
    // raster and the rim with it but no light of its own.
#if CRT_SCREEN == 1
    gl_FragData[0].rgb += vec3(crtGlowingLine(crtUV));
#endif
    gl_FragData[0].rgb = crtRaster(gl_FragData[0].rgb, crtUV) * crtRim(crtUV);
#endif

    if (useFalloff)
        gl_FragData[0].a *= passFalloff;

    gl_FragData[0].a = alphaTest(gl_FragData[0].a, alphaRef);

    gl_FragData[0] = applyFogAtDist(gl_FragData[0], euclideanDepth, linearDepth, far);

#if !defined(FORCE_OPAQUE) && @softParticles
    vec2 screenCoords = gl_FragCoord.xy / screenRes;
    vec3 viewVec = normalize(passViewPos.xyz);
    vec3 viewNormal = normalize(gl_NormalMatrix * passNormal);

    gl_FragData[0].a *= calcSoftParticleFade(
        viewVec,
        passViewPos,
        viewNormal,
        near,
        far,
        sampleOpaqueDepthTex(screenCoords).x,
        particleSize,
        particleFade,
        softFalloffDepth
    );
#endif

#if defined(FORCE_OPAQUE) && FORCE_OPAQUE
    gl_FragData[0].a = 1.0;
#endif

#if !defined(FORCE_OPAQUE) && !@disableNormals
    vec3 viewNormal = normalize(gl_NormalMatrix * passNormal);
    gl_FragData[1].xyz = viewNormal * 0.5 + 0.5;
#endif

    applyShadowDebugOverlay();
}
