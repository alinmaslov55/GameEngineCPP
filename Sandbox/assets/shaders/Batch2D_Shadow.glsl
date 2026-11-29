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
flat in vec4 v_CutoutFX;

out vec4 color;

uniform sampler2D u_Textures[13];
uniform sampler2D u_DissolveNoise;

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

    float alphaMask = (v_Emissive < -1.5) ? texSample.a : (v_Color.a * texSample.a);
    if (v_AlphaCutoff > 0.0 && alphaMask < v_AlphaCutoff) {
        discard;
    }

    if (v_CutoutFX.x > 0.001) {
        float dissolveNoise = texture(u_DissolveNoise, v_WorldPos.xz * 1.4 + vec2(0.0, v_WorldPos.y * 1.4)).r;
        if (dissolveNoise < v_CutoutFX.x) {
            discard;
        }
    }

    color = vec4(1.0);
}
