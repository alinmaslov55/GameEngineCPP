#type vertex
#version 410 core

layout(location = 0) in vec3 a_LocalPosition;
layout(location = 1) in vec2 a_SplatUV;

uniform mat4 u_ViewProjection;
uniform vec3 u_TerrainOrigin;
uniform vec2 u_TerrainSizeXZ;

layout(std140) uniform SceneBlock {
    mat4 u_LightSpaceMatrix;
    mat4 u_TorchLightMatrices[4];
    vec4 u_SunDirIntensity;       // xyz = SunDirection, w = SunIntensity
    vec4 u_SunColorShadowTexel;   // xyz = SunColor, w = ShadowTexelSize
    vec4 u_AmbientColorIntensity; // xyz = AmbientColor, w = AmbientIntensity
    vec4 u_ShadowParams;          // x = ShadowsEnabled, y = Softness, z = Bias, w = TorchShadowsEnabled
    vec4 u_TorchShadowPosRadius;  // xyz = TorchPos, w = TorchRadius
    vec4 u_TorchShadowParams;     // xy = TexelSize, z = Softness, w = Bias
    vec4 u_WindParamsA;           // x = WindActive, y = Time, z = Strength, w = Speed
    vec4 u_WindParamsB;           // x = Gustiness, y = GustFreq, z/w = reserved
};

out vec2 v_SplatUV;
out vec3 v_WorldPos;
out vec4 v_LightSpacePos;

void main() {
    vec3 worldPos = u_TerrainOrigin + vec3(
        a_LocalPosition.x * u_TerrainSizeXZ.x,
        0.0,
        a_LocalPosition.z * u_TerrainSizeXZ.y
    );
    v_SplatUV = a_SplatUV;
    v_WorldPos = worldPos;
    v_LightSpacePos = (u_ShadowParams.x > 0.5)
        ? (u_LightSpaceMatrix * vec4(worldPos - u_SunDirIntensity.xyz * 0.015, 1.0))
        : vec4(0.0);
    gl_Position = u_ViewProjection * vec4(worldPos, 1.0);
}

#type fragment
#version 410 core

layout(location = 0) out vec4 o_Color;

in vec2 v_SplatUV;
in vec3 v_WorldPos;
in vec4 v_LightSpacePos;

// 8-Layer Terrain Splatweight Textures (Slot 0: 0..3, Slot 1: 4..7)
uniform sampler2D u_SplatWeights0;
uniform sampler2D u_SplatWeights1;

// GL_TEXTURE_2D_ARRAY Samplers (Slot 2: Diffuse RGB + Height A, Slot 3: Tangent Normal RGB + Glossiness A)
uniform sampler2DArray u_AlbedoHeightArray;
uniform sampler2DArray u_NormalRoughnessArray;

// Hardware PCF Shadow Maps
uniform sampler2DShadow u_ShadowMap;
uniform sampler2DShadow u_TorchShadowMap;

uniform float u_LayerTilingScales[8];
uniform float u_LayerGlossiness[8];
uniform float u_BlendSharpness;
uniform float u_EdgeDarkening;
uniform vec3 u_CameraPos;

// 2.5D Scene Lighting & Cutout Shadow Uniforms
uniform int u_LightingEnabled;

layout(std140) uniform SceneBlock {
    mat4 u_LightSpaceMatrix;
    mat4 u_TorchLightMatrices[4];
    vec4 u_SunDirIntensity;       // xyz = SunDirection, w = SunIntensity
    vec4 u_SunColorShadowTexel;   // xyz = SunColor, w = ShadowTexelSize
    vec4 u_AmbientColorIntensity; // xyz = AmbientColor, w = AmbientIntensity
    vec4 u_ShadowParams;          // x = ShadowsEnabled, y = Softness, z = Bias, w = TorchShadowsEnabled
    vec4 u_TorchShadowPosRadius;  // xyz = TorchPos, w = TorchRadius
    vec4 u_TorchShadowParams;     // xy = TexelSize, z = Softness, w = Bias
    vec4 u_WindParamsA;           // x = WindActive, y = Time, z = Strength, w = Speed
    vec4 u_WindParamsB;           // x = Gustiness, y = GustFreq, z/w = reserved
};

// Per-chunk 32-bit bitmask of PointLights intersecting this chunk AABB
uniform uint u_ChunkLightMask;

struct PointLightStd140 {
    vec4 PosRadius;      // xyz = world pos, w = radius
    vec4 ColorIntensity; // rgb = color, a = effective intensity
    vec4 Params;         // x = falloff, y = castsShadow (0/1), z = softness, w = bias
};

layout(std140) uniform PointLightBlock {
    ivec4 u_PointLightHeader; // x = active point light count [0..32], y = primary shadow light active
    PointLightStd140 u_PointLights[32];
};

// Live 3D Editor Brush Ring Uniforms
uniform int u_BrushEnabled;
uniform vec2 u_BrushCenterXZ;
uniform float u_BrushRadius;
uniform float u_BrushFalloff;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i + vec2(0.0, 0.0)), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

float organicBreakup(vec2 xz) {
    return 0.65 * valueNoise(xz * 3.1) + 0.35 * valueNoise(xz * 7.3 + vec2(11.7, 5.3));
}

float computeShadowVisibility(vec4 lightClip) {
    if (u_ShadowParams.x < 0.5) {
        return 1.0;
    }
    vec3 projCoords = (lightClip.xyz / max(lightClip.w, 1e-5)) * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 1.0;
    }

    // 4-tap rotated grid with hardware 2x2 bilinear PCF (= 16 compared depth samples)
    const vec2 rotGrid[4] = vec2[4](
        vec2(-0.375, -0.875),
        vec2( 0.875, -0.375),
        vec2( 0.375,  0.875),
        vec2(-0.875,  0.375)
    );

    float radiusUV = u_SunColorShadowTexel.w * max(u_ShadowParams.y, 0.25);
    float currentDepth = projCoords.z - u_ShadowParams.z;
    float litSum = 0.0;
    for (int i = 0; i < 4; ++i) {
        litSum += texture(u_ShadowMap, vec3(projCoords.xy + rotGrid[i] * radiusUV, currentDepth));
    }
    return litSum * 0.25;
}

void evaluatePointLights(vec3 worldPos,
                         vec3 normalWorld,
                         vec3 viewDir,
                         float glossiness,
                         out vec3 outDiffuse,
                         out vec3 outSpecular) {
    outDiffuse = vec3(0.0);
    outSpecular = vec3(0.0);

    int count = clamp(u_PointLightHeader.x, 0, 32);
    if (count == 0) {
        return;
    }

    uint mask = u_ChunkLightMask;
    if (count < 32) {
        mask &= (1u << uint(count)) - 1u;
    }
    if (mask == 0u) {
        return;
    }

    float shininess = mix(8.0, 96.0, glossiness);

    while (mask != 0u) {
        int i = findLSB(mask);
        mask &= (mask - 1u);

        vec4 posRadius = u_PointLights[i].PosRadius;
        vec3 toLight = posRadius.xyz - worldPos;
        float distSq = dot(toLight, toLight);
        float radius = max(posRadius.w, 0.05);
        if (distSq < radius * radius) {
            float dist = sqrt(distSq);
            vec3 lightDir = toLight / max(dist, 1e-4);

            float x = clamp(1.0 - (dist / radius), 0.0, 1.0);
            float falloff = max(u_PointLights[i].Params.x, 0.25);
            float atten = pow(x * x * (3.0 - 2.0 * x), falloff);
            float torchVis = 1.0;

            if (i == 0 && u_ShadowParams.w > 0.5 && u_PointLightHeader.y == 1) {
                vec3 toSample = worldPos - u_TorchShadowPosRadius.xyz;
                float horizDist = length(toSample.xz);
                if (horizDist >= 0.45) {
                    int quad = 0;
                    if (abs(toSample.x) > abs(toSample.z)) {
                        quad = (toSample.x >= 0.0) ? 1 : 3;
                    } else {
                        quad = (toSample.z >= 0.0) ? 2 : 0;
                    }
                    vec4 lightClip = u_TorchLightMatrices[quad] * vec4(worldPos, 1.0);
                    if (lightClip.w > 1e-5) {
                        vec3 projCoords = (lightClip.xyz / lightClip.w) * 0.5 + 0.5;
                        if (projCoords.z <= 1.0 && projCoords.x >= 0.0 && projCoords.x <= 1.0 &&
                            projCoords.y >= 0.0 && projCoords.y <= 1.0) {
                            const vec2 rotGrid[4] = vec2[4](
                                vec2(-0.375, -0.875),
                                vec2( 0.875, -0.375),
                                vec2( 0.375,  0.875),
                                vec2(-0.875,  0.375)
                            );
                            float distRatio = clamp(horizDist / max(u_TorchShadowPosRadius.w, 1.0), 0.0, 1.0);
                            float softnessScale = mix(0.65, 2.6, distRatio) * max(u_TorchShadowParams.z, 0.25);
                            vec2 radiusUV = u_TorchShadowParams.xy * softnessScale;
                            float halfTexelU = u_TorchShadowParams.x * 0.5;
                            float halfTexelV = u_TorchShadowParams.y * 0.5;
                            float quadMinU = float(quad) * 0.25 + halfTexelU;
                            float quadMaxU = float(quad + 1) * 0.25 - halfTexelU;
                            float baseU = float(quad) * 0.25 + projCoords.x * 0.25;
                            float baseV = projCoords.y;
                            float bias = max(0.00015, u_TorchShadowParams.w * (1.0 - projCoords.z));
                            float currentDepth = projCoords.z - bias;
                            float litSum = 0.0;
                            for (int s = 0; s < 4; ++s) {
                                vec2 tapUV = vec2(
                                    clamp(baseU + rotGrid[s].x * radiusUV.x, quadMinU, quadMaxU),
                                    clamp(baseV + rotGrid[s].y * radiusUV.y, halfTexelV, 1.0 - halfTexelV)
                                );
                                litSum += texture(u_TorchShadowMap, vec3(tapUV, currentDepth));
                            }
                            torchVis = litSum * 0.25;
                        }
                    }
                }
            }

            vec4 colInt = u_PointLights[i].ColorIntensity;
            vec3 lightIntensity = colInt.rgb * (colInt.a * atten * torchVis);

            float nDotL = max(dot(normalWorld, lightDir), 0.0);
            float diffFactor = mix(1.0, nDotL, 0.35);
            outDiffuse += lightIntensity * diffFactor;

            if (glossiness > 0.01) {
                vec3 halfDir = lightDir + viewDir;
                float halfLenSq = dot(halfDir, halfDir);
                vec3 halfVec = halfLenSq > 1e-6 ? halfDir * inversesqrt(halfLenSq) : normalWorld;
                float nDotH = max(dot(normalWorld, halfVec), 0.0);
                float specFactor = pow(nDotH, shininess) * glossiness;
                outSpecular += lightIntensity * specFactor;
            }
        }
    }
}

void insertTop4(int layerIdx, float w, inout ivec4 idx, inout vec4 weights) {
    if (w < 0.004 || w <= weights.w) {
        return;
    }
    if (w > weights.x) {
        weights = vec4(w, weights.xyz);
        idx = ivec4(layerIdx, idx.xyz);
    } else if (w > weights.y) {
        weights = vec4(weights.x, w, weights.yz);
        idx = ivec4(idx.x, layerIdx, idx.yz);
    } else if (w > weights.z) {
        weights = vec4(weights.xy, w, weights.z);
        idx = ivec4(idx.xy, layerIdx, idx.z);
    } else {
        weights.w = w;
        idx.w = layerIdx;
    }
}

vec3 decodeTangentNormal(vec3 nrRgb) {
    vec2 xy = nrRgb.xy * 2.0 - 1.0;
    float nz = (nrRgb.z < 0.01)
        ? sqrt(max(1.0 - dot(xy, xy), 0.0025))
        : max(nrRgb.z * 2.0 - 1.0, 0.05);
    return normalize(vec3(xy.x, nz, -xy.y));
}

void main() {
    vec2 worldXZ = v_WorldPos.xz;

    vec4 w0 = texture(u_SplatWeights0, v_SplatUV);
    vec4 w1 = texture(u_SplatWeights1, v_SplatUV);

    float weightSum = max(dot(w0, vec4(1.0)) + dot(w1, vec4(1.0)), 1e-4);
    float invSum = 1.0 / weightSum;
    w0 *= invSum;
    w1 *= invSum;

    vec2 dX_world = dFdx(worldXZ);
    vec2 dY_world = dFdy(worldXZ);

    // Check dominant single-layer weight for the 85%+ non-blended interior fast path
    float maxW0 = max(max(w0.x, w0.y), max(w0.z, w0.w));
    float maxW1 = max(max(w1.x, w1.y), max(w1.z, w1.w));
    float maxWeight = max(maxW0, maxW1);

    vec3 finalAlbedo = vec3(0.0);
    vec3 blendedNormal = vec3(0.0, 1.0, 0.0);
    float blendedGloss = 0.0;

    if (maxWeight >= 0.996) {
        int domIdx = 0;
        if (maxW0 >= maxW1) {
            if (w0.y == maxW0) domIdx = 1;
            else if (w0.z == maxW0) domIdx = 2;
            else if (w0.w == maxW0) domIdx = 3;
        } else {
            if (w1.x == maxW1) domIdx = 4;
            else if (w1.y == maxW1) domIdx = 5;
            else if (w1.z == maxW1) domIdx = 6;
            else domIdx = 7;
        }
        float scale = u_LayerTilingScales[domIdx];
        vec2 uv = worldXZ * scale;
        vec2 dX = dX_world * scale;
        vec2 dY = dY_world * scale;
        finalAlbedo = textureGrad(u_AlbedoHeightArray, vec3(uv, float(domIdx)), dX, dY).rgb;
        vec4 nr = textureGrad(u_NormalRoughnessArray, vec3(uv, float(domIdx)), dX, dY);
        blendedNormal = decodeTangentNormal(nr.rgb);
        blendedGloss = nr.a * u_LayerGlossiness[domIdx];
    } else {
        // Transition pixel path: track only top-4 layers in registers, defer normal fetches until after blend
        ivec4 topIdx = ivec4(-1);
        vec4 topW = vec4(0.0);
        insertTop4(0, w0.x, topIdx, topW);
        insertTop4(1, w0.y, topIdx, topW);
        insertTop4(2, w0.z, topIdx, topW);
        insertTop4(3, w0.w, topIdx, topW);
        insertTop4(4, w1.x, topIdx, topW);
        insertTop4(5, w1.y, topIdx, topW);
        insertTop4(6, w1.z, topIdx, topW);
        insertTop4(7, w1.w, topIdx, topW);

        float noiseVal = (u_BlendSharpness > 0.001) ? organicBreakup(worldXZ) : 0.5;

        vec3 alb0 = vec3(0.0), alb1 = vec3(0.0), alb2 = vec3(0.0), alb3 = vec3(0.0);
        vec4 heights = vec4(0.5);

        if (topIdx.x >= 0) {
            float sc = u_LayerTilingScales[topIdx.x];
            vec4 ah = textureGrad(u_AlbedoHeightArray, vec3(worldXZ * sc, float(topIdx.x)), dX_world * sc, dY_world * sc);
            alb0 = ah.rgb;
            heights.x = mix(ah.a, (topIdx.x % 2 == 0) ? noiseVal : (1.0 - noiseVal), 0.28);
        }
        if (topIdx.y >= 0) {
            float sc = u_LayerTilingScales[topIdx.y];
            vec4 ah = textureGrad(u_AlbedoHeightArray, vec3(worldXZ * sc, float(topIdx.y)), dX_world * sc, dY_world * sc);
            alb1 = ah.rgb;
            heights.y = mix(ah.a, (topIdx.y % 2 == 0) ? noiseVal : (1.0 - noiseVal), 0.28);
        }
        if (topIdx.z >= 0) {
            float sc = u_LayerTilingScales[topIdx.z];
            vec4 ah = textureGrad(u_AlbedoHeightArray, vec3(worldXZ * sc, float(topIdx.z)), dX_world * sc, dY_world * sc);
            alb2 = ah.rgb;
            heights.z = mix(ah.a, (topIdx.z % 2 == 0) ? noiseVal : (1.0 - noiseVal), 0.28);
        }
        if (topIdx.w >= 0) {
            float sc = u_LayerTilingScales[topIdx.w];
            vec4 ah = textureGrad(u_AlbedoHeightArray, vec3(worldXZ * sc, float(topIdx.w)), dX_world * sc, dY_world * sc);
            alb3 = ah.rgb;
            heights.w = mix(ah.a, (topIdx.w % 2 == 0) ? noiseVal : (1.0 - noiseVal), 0.28);
        }

        vec4 bw = topW;
        if (u_BlendSharpness > 0.001) {
            vec4 modRamp = smoothstep(vec4(0.02), vec4(0.28), topW);
            vec4 scores = topW + heights * (u_BlendSharpness * 0.68) * modRamp;
            if (topIdx.x < 0) scores.x = -1000.0;
            if (topIdx.y < 0) scores.y = -1000.0;
            if (topIdx.z < 0) scores.z = -1000.0;
            if (topIdx.w < 0) scores.w = -1000.0;

            float maxScore = max(max(scores.x, scores.y), max(scores.z, scores.w));
            float blendDepth = mix(0.90, 0.07, u_BlendSharpness);
            bw = max(scores - (maxScore - blendDepth), vec4(0.0));
            if (topIdx.x < 0) bw.x = 0.0;
            if (topIdx.y < 0) bw.y = 0.0;
            if (topIdx.z < 0) bw.z = 0.0;
            if (topIdx.w < 0) bw.w = 0.0;
            bw /= max(dot(bw, vec4(1.0)), 1e-5);
        }

        finalAlbedo = alb0 * bw.x + alb1 * bw.y + alb2 * bw.z + alb3 * bw.w;

        // Deferred normal+roughness fetches: skip any layer culled to 0 weight by height-contrast
        vec3 nAccum = vec3(0.0);
        if (bw.x > 0.0 && topIdx.x >= 0) {
            float sc = u_LayerTilingScales[topIdx.x];
            vec4 nr = textureGrad(u_NormalRoughnessArray, vec3(worldXZ * sc, float(topIdx.x)), dX_world * sc, dY_world * sc);
            nAccum += decodeTangentNormal(nr.rgb) * bw.x;
            blendedGloss += (nr.a * u_LayerGlossiness[topIdx.x]) * bw.x;
        }
        if (bw.y > 0.0 && topIdx.y >= 0) {
            float sc = u_LayerTilingScales[topIdx.y];
            vec4 nr = textureGrad(u_NormalRoughnessArray, vec3(worldXZ * sc, float(topIdx.y)), dX_world * sc, dY_world * sc);
            nAccum += decodeTangentNormal(nr.rgb) * bw.y;
            blendedGloss += (nr.a * u_LayerGlossiness[topIdx.y]) * bw.y;
        }
        if (bw.z > 0.0 && topIdx.z >= 0) {
            float sc = u_LayerTilingScales[topIdx.z];
            vec4 nr = textureGrad(u_NormalRoughnessArray, vec3(worldXZ * sc, float(topIdx.z)), dX_world * sc, dY_world * sc);
            nAccum += decodeTangentNormal(nr.rgb) * bw.z;
            blendedGloss += (nr.a * u_LayerGlossiness[topIdx.z]) * bw.z;
        }
        if (bw.w > 0.0 && topIdx.w >= 0) {
            float sc = u_LayerTilingScales[topIdx.w];
            vec4 nr = textureGrad(u_NormalRoughnessArray, vec3(worldXZ * sc, float(topIdx.w)), dX_world * sc, dY_world * sc);
            nAccum += decodeTangentNormal(nr.rgb) * bw.w;
            blendedGloss += (nr.a * u_LayerGlossiness[topIdx.w]) * bw.w;
        }

        float nLen = length(nAccum);
        blendedNormal = (nLen > 1e-4) ? (nAccum / nLen) : vec3(0.0, 1.0, 0.0);

        float dominant = max(max(bw.x, bw.y), max(bw.z, bw.w));
        float transitionMask = smoothstep(0.04, 0.42, 1.0 - dominant);
        finalAlbedo *= (1.0 - u_EdgeDarkening * transitionMask);
    }

    vec3 finalColor = finalAlbedo;

    // Apply 2.5D Directional Shadows + Cool Indigo Sky Fill + PointLights & Specular
    if (u_LightingEnabled == 1) {
        vec3 camDiff = u_CameraPos - v_WorldPos;
        float camDistSq = dot(camDiff, camDiff);
        vec3 viewDir = camDistSq > 1e-6 ? camDiff * inversesqrt(camDistSq) : vec3(0.0, 1.0, 0.0);

        float shadowVis = computeShadowVisibility(v_LightSpacePos);

        float sunLenSq = dot(u_SunDirIntensity.xyz, u_SunDirIntensity.xyz);
        vec3 toSun = sunLenSq > 1e-6 ? (-u_SunDirIntensity.xyz) * inversesqrt(sunLenSq) : vec3(0.0, 1.0, 0.0);

        float sunSlope = clamp(dot(blendedNormal, toSun) / max(toSun.y, 0.25), 0.45, 1.35);
        vec3 sunAndAmbient = u_AmbientColorIntensity.xyz * u_AmbientColorIntensity.w +
                             u_SunColorShadowTexel.xyz * (u_SunDirIntensity.w * shadowVis * sunSlope);

        vec3 ptDiffuse = vec3(0.0);
        vec3 ptSpecular = vec3(0.0);
        evaluatePointLights(v_WorldPos, blendedNormal, viewDir, blendedGloss, ptDiffuse, ptSpecular);

        finalColor = finalColor * (sunAndAmbient + ptDiffuse) + ptSpecular;
    }

    // Live 3D ground brush cursor ring stays unlit on top for clear visibility at night
    if (u_BrushEnabled == 1) {
        float dist = length(worldXZ - u_BrushCenterXZ);
        float aaWidth = max(fwidth(dist) * 1.6, 0.02);

        float outerRing = 1.0 - smoothstep(0.0, aaWidth, abs(dist - u_BrushRadius));
        float innerRadius = u_BrushRadius * clamp(1.0 - u_BrushFalloff, 0.05, 0.98);
        float innerRing = (1.0 - smoothstep(0.0, aaWidth, abs(dist - innerRadius))) * 0.42;
        float insideTint = (1.0 - smoothstep(u_BrushRadius - aaWidth, u_BrushRadius + aaWidth, dist)) * 0.07;

        vec3 ringColor = vec3(0.98, 0.86, 0.36);
        float overlayAlpha = clamp(outerRing * 0.85 + innerRing + insideTint, 0.0, 0.9);
        finalColor = mix(finalColor, ringColor, overlayAlpha);
    }

    o_Color = vec4(finalColor, 1.0);
}
