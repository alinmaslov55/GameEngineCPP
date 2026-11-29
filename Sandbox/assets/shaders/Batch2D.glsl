#type vertex
#version 410 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;
layout(location = 4) in float a_AlphaCutoff;
layout(location = 5) in float a_Emissive;
layout(location = 6) in float a_ShadowOffset;
layout(location = 7) in vec3 a_WindParams;
layout(location = 8) in vec4 a_CutoutFX;

uniform mat4 u_ViewProjection;
uniform vec3 u_SwayRightAxis;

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

out vec3 v_WorldPos;
out vec4 v_Color;
out vec2 v_TexCoord;
flat out int v_TexIndex;
out float v_AlphaCutoff;
out float v_Emissive;
out float v_ShadowOffset;
flat out vec4 v_CutoutFX;

void main() {
    vec3 worldPos = a_Position;
    if (a_WindParams.x > 0.0001 || abs(a_WindParams.z) > 0.0001) {
        float sway = 0.0;
        if (u_WindParamsA.x > 0.5 && a_WindParams.x > 0.0001) {
            float windTime = u_WindParamsA.y;
            float windStrength = u_WindParamsA.z;
            float windSpeed = u_WindParamsA.w;
            float windGustiness = u_WindParamsB.x;
            float windGustFreq = u_WindParamsB.y;
            float primary = sin(windTime * windSpeed + a_WindParams.y);
            float detail  = 0.32 * sin(windTime * (windSpeed * 2.17) + a_WindParams.y * 1.73 + 1.1);
            float gustOsc = 0.55 + 0.45 * sin(windTime * windGustFreq + a_WindParams.y * 0.37);
            float gustEnv = mix(1.0, gustOsc, windGustiness);
            sway = (primary + detail) * windStrength * gustEnv * a_WindParams.x;
        }
        worldPos += u_SwayRightAxis * (sway + a_WindParams.z);
    }

    v_WorldPos = worldPos;
    v_Color = a_Color;
    v_TexCoord = a_TexCoord;
    v_TexIndex = int(a_TexIndex + 0.5);
    v_AlphaCutoff = a_AlphaCutoff;
    v_Emissive = a_Emissive;
    v_ShadowOffset = a_ShadowOffset;
    v_CutoutFX = a_CutoutFX;
    gl_Position = u_ViewProjection * vec4(worldPos, 1.0);
}

#type fragment
#version 410 core

in vec3 v_WorldPos;
in vec4 v_Color;
in vec2 v_TexCoord;
flat in int v_TexIndex;
in float v_AlphaCutoff;
in float v_Emissive;
in float v_ShadowOffset;
flat in vec4 v_CutoutFX;

out vec4 color;

uniform sampler2D u_Textures[13];
uniform sampler2DShadow u_ShadowMap;
uniform sampler2DShadow u_TorchShadowMap;
uniform sampler2D u_DissolveNoise;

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

struct PointLightStd140 {
    vec4 PosRadius;      // xyz = world pos, w = radius
    vec4 ColorIntensity; // rgb = color, a = effective intensity
    vec4 Params;         // x = falloff, y = castsShadow (0/1), z = softness, w = bias
};

layout(std140) uniform PointLightBlock {
    ivec4 u_PointLightHeader; // x = active point light count [0..32], y = primary shadow light active
    PointLightStd140 u_PointLights[32];
};

float computeShadowVisibility(vec3 worldPos, float receiverOffset) {
    if (u_ShadowParams.x < 0.5) {
        return 1.0;
    }
    vec3 samplePos = worldPos - u_SunDirIntensity.xyz * receiverOffset;
    vec4 lightClip = u_LightSpaceMatrix * vec4(samplePos, 1.0);
    vec3 projCoords = (lightClip.xyz / max(lightClip.w, 1e-5)) * 0.5 + 0.5;

    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 1.0;
    }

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

vec3 evaluatePointLights(vec3 worldPos, float receiverOffset) {
    vec3 accum = vec3(0.0);
    int count = clamp(u_PointLightHeader.x, 0, 32);
    for (int i = 0; i < count; ++i) {
        vec4 posRadius = u_PointLights[i].PosRadius;
        vec3 toLight = posRadius.xyz - worldPos;
        float distSq = dot(toLight, toLight);
        float radius = max(posRadius.w, 0.05);
        if (distSq < radius * radius) {
            float dist = sqrt(distSq);
            float x = clamp(1.0 - (dist / radius), 0.0, 1.0);
            float falloff = max(u_PointLights[i].Params.x, 0.25);
            float atten = pow(x * x * (3.0 - 2.0 * x), falloff);
            float torchVis = 1.0;
            if (i == 0 && u_ShadowParams.w > 0.5 && u_PointLightHeader.y == 1) {
                vec3 toFrag = worldPos - u_TorchShadowPosRadius.xyz;
                float horizDist = length(toFrag.xz);
                if (horizDist >= 0.45) {
                    vec3 samplePos = worldPos;
                    if (receiverOffset > 0.001) {
                        vec2 dirToTorchXZ = normalize(-toFrag.xz);
                        float nudge = min(receiverOffset * 0.5, horizDist * 0.35);
                        samplePos.x += dirToTorchXZ.x * nudge;
                        samplePos.z += dirToTorchXZ.y * nudge;
                    }
                    vec3 toSample = samplePos - u_TorchShadowPosRadius.xyz;
                    int quad = 0;
                    if (abs(toSample.x) > abs(toSample.z)) {
                        quad = (toSample.x >= 0.0) ? 1 : 3;
                    } else {
                        quad = (toSample.z >= 0.0) ? 2 : 0;
                    }
                    vec4 lightClip = u_TorchLightMatrices[quad] * vec4(samplePos, 1.0);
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
            accum += colInt.rgb * (colInt.a * atten * torchVis);
        }
    }
    return accum;
}

vec3 getFlashTargetRGB(float modeOrPacked) {
    // Negative presets (-1.0: Pure White, -2.0: Crimson, -3.0: Spectral Blue, -4.0: Divine Gold)
    // Also support legacy non-negative preset modes (0.0 .. 3.0)
    if (modeOrPacked <= -0.5) {
        int preset = int(round(-modeOrPacked));
        if (preset == 1) return vec3(1.0, 1.0, 1.0);   // Pure White
        if (preset == 2) return vec3(1.0, 0.15, 0.15); // Crimson Impact
        if (preset == 3) return vec3(0.35, 0.75, 1.5); // Spectral Blue
        if (preset == 4) return vec3(1.5, 1.2, 0.25);  // Divine Gold
        return vec3(1.0, 1.0, 1.0);
    }
    if (modeOrPacked <= 0.5) {
        return vec3(1.0, 1.0, 1.0); // Pure White
    } else if (modeOrPacked < 1.5) {
        return vec3(1.0, 0.15, 0.15); // Crimson Impact
    } else if (modeOrPacked < 2.5) {
        return vec3(0.35, 0.75, 1.5); // Spectral Blue
    } else if (modeOrPacked < 3.5) {
        return vec3(1.5, 1.2, 0.25); // Divine Gold
    }

    // Exact 24-bit RGB packed integer: fits losslessly into float32 mantissa [0, 16777215]
    int packedVal = int(round(modeOrPacked));
    float r = float((packedVal >> 16) & 0xFF) / 255.0;
    float g = float((packedVal >> 8) & 0xFF) / 255.0;
    float b = float(packedVal & 0xFF) / 255.0;
    return vec3(r, g, b);
}

void main() {
    vec4 texSample = vec4(1.0);
    switch (v_TexIndex) {
        case  0: texSample = texture(u_Textures[ 0], v_TexCoord); break;
        case  1: texSample = texture(u_Textures[ 1], v_TexCoord); break;
        case  2: texSample = texture(u_Textures[ 2], v_TexCoord); break;
        case  3: texSample = texture(u_Textures[ 3], v_TexCoord); break;
        case  4: texSample = texture(u_Textures[ 4], v_TexCoord); break;
        case  5: texSample = texture(u_Textures[ 5], v_TexCoord); break;
        case  6: texSample = texture(u_Textures[ 6], v_TexCoord); break;
        case  7: texSample = texture(u_Textures[ 7], v_TexCoord); break;
        case  8: texSample = texture(u_Textures[ 8], v_TexCoord); break;
        case  9: texSample = texture(u_Textures[ 9], v_TexCoord); break;
        case 10: texSample = texture(u_Textures[10], v_TexCoord); break;
        case 11: texSample = texture(u_Textures[11], v_TexCoord); break;
        case 12: texSample = texture(u_Textures[12], v_TexCoord); break;
    }
    vec4 texColor = v_Color * texSample;
    float alphaMask = (v_Emissive < -1.5) ? texSample.a : texColor.a;
    if (v_AlphaCutoff > 0.0 && alphaMask < v_AlphaCutoff) {
        discard;
    }

    // Early Ash Dissolve Discard
    float dissolveNoise = 0.0;
    if (v_CutoutFX.x > 0.001) {
        dissolveNoise = texture(u_DissolveNoise, v_WorldPos.xz * 1.4 + vec2(0.0, v_WorldPos.y * 1.4)).r;
        if (dissolveNoise < v_CutoutFX.x) {
            discard;
        }
    }

    vec3 finalRGB = (v_Emissive < -1.5) ? v_Color.rgb : texColor.rgb;
    if (u_LightingEnabled == 1 && v_Emissive >= 0.0) {
        float shadowVis = computeShadowVisibility(v_WorldPos, v_ShadowOffset);
        vec3 sunAndAmbient = u_AmbientColorIntensity.xyz * u_AmbientColorIntensity.w +
                             u_SunColorShadowTexel.xyz * (u_SunDirIntensity.w * shadowVis);
        vec3 pointGlow = evaluatePointLights(v_WorldPos, v_ShadowOffset);
        finalRGB = texColor.rgb * (sunAndAmbient + pointGlow + vec3(v_Emissive));
    }

    // Dissolve glowing HDR ember edge (guarded from silhouette overlay pass)
    if (v_Emissive >= -1.5 && v_CutoutFX.x > 0.001 && dissolveNoise < (v_CutoutFX.x + v_CutoutFX.w)) {
        float edgeT = clamp((dissolveNoise - v_CutoutFX.x) / max(v_CutoutFX.w, 0.001), 0.0, 1.0);
        finalRGB = mix(vec3(3.2, 0.85, 0.15), finalRGB, edgeT);
    }

    // Hit-Stun Flash (applied post-lighting so FlashAmount = 1.0 produces a crisp impact frame)
    if (v_CutoutFX.y > 0.001) {
        vec3 flashTarget = getFlashTargetRGB(v_CutoutFX.z);
        finalRGB = mix(finalRGB, flashTarget, clamp(v_CutoutFX.y, 0.0, 1.0));
    }

    color = vec4(finalRGB, texColor.a);
}

