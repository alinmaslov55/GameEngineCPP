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
    vec4 PosRadius;
    vec4 ColorIntensity;
    vec4 Params;
};

layout(std140) uniform PointLightBlock {
    ivec4 u_PointLightHeader;
    PointLightStd140 u_PointLights[32];
};

out vec4 v_Color;
out vec2 v_TexCoord;
flat out int v_TexIndex;

void main() {
    vec3 finalRGB = a_Color.rgb;
    if (u_LightingEnabled == 1 && a_Emissive >= 0.0) {
        vec3 sunAndAmbient = u_AmbientColorIntensity.xyz * u_AmbientColorIntensity.w +
                             u_SunColorShadowTexel.xyz * u_SunDirIntensity.w;
        vec3 pointGlow = vec3(0.0);
        int count = clamp(u_PointLightHeader.x, 0, 32);
        for (int i = 0; i < count; ++i) {
            vec4 posRadius = u_PointLights[i].PosRadius;
            vec3 toLight = posRadius.xyz - a_Position;
            float distSq = dot(toLight, toLight);
            float radius = max(posRadius.w, 0.05);
            if (distSq < radius * radius) {
                float dist = sqrt(distSq);
                float x = clamp(1.0 - (dist / radius), 0.0, 1.0);
                float falloff = max(u_PointLights[i].Params.x, 0.25);
                float atten = pow(x * x * (3.0 - 2.0 * x), falloff);
                vec4 colInt = u_PointLights[i].ColorIntensity;
                pointGlow += colInt.rgb * (colInt.a * atten);
            }
        }
        finalRGB *= (sunAndAmbient + pointGlow + vec3(a_Emissive));
    }

    v_Color = vec4(finalRGB, a_Color.a);
    v_TexCoord = a_TexCoord;
    v_TexIndex = int(a_TexIndex + 0.5);
    gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}

#type fragment
#version 410 core

in vec4 v_Color;
in vec2 v_TexCoord;
flat in int v_TexIndex;

out vec4 color;

uniform sampler2D u_Textures[13];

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
    color = v_Color * texSample;
}
