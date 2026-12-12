#include "Engine/Renderer/Textures/Texture2DArray.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>

#include <algorithm>
#include <cstring>
#include <utility>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

namespace Engine {

namespace {

bool HasActiveGLArrayContext() noexcept {
    return glad_glGenTextures != nullptr &&
           glad_glBindTexture != nullptr &&
           glad_glTexImage3D != nullptr &&
           glad_glTexSubImage3D != nullptr;
}

bool SupportsAnisotropyExtension() noexcept {
    static bool s_Queried = false;
    static bool s_Supported = false;
    if (!s_Queried) {
        if (glad_glGetIntegerv == nullptr || glad_glGetStringi == nullptr) {
            return false;
        }
        GLint numExtensions = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
        for (GLint i = 0; i < numExtensions; ++i) {
            const char* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
            if (!ext) {
                continue;
            }
            if (std::strcmp(ext, "GL_EXT_texture_filter_anisotropic") == 0 ||
                std::strcmp(ext, "GL_ARB_texture_filter_anisotropic") == 0) {
                s_Supported = true;
                break;
            }
        }
        s_Queried = true;
        ENGINE_CORE_DEBUG("Texture2DArray: Anisotropy extension {}", s_Supported ? "supported" : "not supported");
    }
    return s_Supported;
}

uint32_t CompressedBlockSizeBytes(uint32_t glFormat) noexcept {
    switch (glFormat) {
        case 0x83F0: // GL_COMPRESSED_RGB_S3TC_DXT1_EXT
        case 0x83F1: // GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
        case 0x8C4D: // GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT
        case 0x8DBB: // GL_COMPRESSED_RED_RGTC1
        case 0x8DBC: // GL_COMPRESSED_SIGNED_RED_RGTC1
            return 8u;
        default:
            return 16u;
    }
}

} // namespace

Texture2DArray::Texture2DArray(uint32_t width,
                               uint32_t height,
                               uint32_t layers,
                               bool linearFilter,
                               bool repeatWrap)
    : m_Width(std::max(1u, width)),
      m_Height(std::max(1u, height)),
      m_Layers(std::max(1u, layers)),
      m_LinearFilter(linearFilter),
      m_RepeatWrap(repeatWrap),
      m_UploadedLayers(m_Layers, 0u) {
    ENGINE_CORE_TRACE_FUNC();
    if (!HasActiveGLArrayContext()) {
        ENGINE_CORE_DEBUG("Texture2DArray ({}x{}x{}) created in headless mode (no GL context)",
                          m_Width, m_Height, m_Layers);
        return;
    }

    glGenTextures(1, &m_RendererID);
    Renderer::BindTexture2DArray(m_RendererID);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER,
                    m_LinearFilter ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER,
                    m_LinearFilter ? GL_LINEAR : GL_NEAREST);

    const GLint wrapMode = m_RepeatWrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, wrapMode);

    if (m_LinearFilter && SupportsAnisotropyExtension()) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        m_AppliedAnisotropy = std::clamp(maxAniso, 1.0f, 8.0f);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, m_AppliedAnisotropy);
    }

    {
        ScopedUnpackAlignment unpackAlign(1);
        glTexImage3D(GL_TEXTURE_2D_ARRAY,
                     0,
                     GL_RGBA8,
                     static_cast<GLsizei>(m_Width),
                     static_cast<GLsizei>(m_Height),
                     static_cast<GLsizei>(m_Layers),
                     0,
                     GL_RGBA,
                     GL_UNSIGNED_BYTE,
                     nullptr);
    }
    Renderer::BindTexture2DArray(0);

    ENGINE_CORE_INFO("Texture2DArray allocated: ID={}, {}x{} x {} layers (Anisotropy={:.1f}x)",
                     m_RendererID, m_Width, m_Height, m_Layers, m_AppliedAnisotropy);
}

Texture2DArray::Texture2DArray(uint32_t width,
                               uint32_t height,
                               uint32_t layers,
                               uint32_t compressedGLFormat,
                               uint32_t mipCount,
                               bool linearFilter,
                               bool repeatWrap)
    : m_Width(std::max(1u, width)),
      m_Height(std::max(1u, height)),
      m_Layers(std::max(1u, layers)),
      m_LinearFilter(linearFilter),
      m_RepeatWrap(repeatWrap),
      m_CompressedGLFormat(compressedGLFormat),
      m_MipCount(std::max(1u, mipCount)),
      m_UploadedLayers(m_Layers, 0u) {
    ENGINE_CORE_TRACE_FUNC();
    if (!HasActiveGLArrayContext() || glad_glCompressedTexImage3D == nullptr) {
        ENGINE_CORE_DEBUG("Compressed Texture2DArray ({}x{}x{}, format=0x{:X}, mips={}) created in headless mode",
                          m_Width, m_Height, m_Layers, m_CompressedGLFormat, m_MipCount);
        return;
    }

    glGenTextures(1, &m_RendererID);
    Renderer::BindTexture2DArray(m_RendererID);

    const bool hasMipmaps = (m_MipCount > 1u);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER,
                    m_LinearFilter ? (hasMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR) : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER,
                    m_LinearFilter ? GL_LINEAR : GL_NEAREST);

    const GLint wrapMode = m_RepeatWrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, wrapMode);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, wrapMode);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(m_MipCount - 1u));

    if (m_LinearFilter && SupportsAnisotropyExtension()) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        m_AppliedAnisotropy = std::clamp(maxAniso, 1.0f, 8.0f);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, m_AppliedAnisotropy);
    }

    const uint32_t blockBytes = CompressedBlockSizeBytes(m_CompressedGLFormat);
    uint32_t curW = m_Width;
    uint32_t curH = m_Height;
    for (uint32_t level = 0; level < m_MipCount; ++level) {
        const uint64_t blocksX = static_cast<uint64_t>((curW + 3u) / 4u);
        const uint64_t blocksY = static_cast<uint64_t>((curH + 3u) / 4u);
        const uint64_t levelBytes = blocksX * blocksY * static_cast<uint64_t>(blockBytes) * static_cast<uint64_t>(m_Layers);
        glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY,
                               static_cast<GLint>(level),
                               static_cast<GLenum>(m_CompressedGLFormat),
                               static_cast<GLsizei>(curW),
                               static_cast<GLsizei>(curH),
                               static_cast<GLsizei>(m_Layers),
                               0,
                               static_cast<GLsizei>(levelBytes),
                               nullptr);
        curW = std::max(1u, curW / 2u);
        curH = std::max(1u, curH / 2u);
    }

    Renderer::BindTexture2DArray(0);
    ENGINE_CORE_INFO("Compressed Texture2DArray allocated: ID={}, {}x{} x {} layers (format=0x{:X}, mips={}, Aniso={:.1f}x)",
                     m_RendererID, m_Width, m_Height, m_Layers, m_CompressedGLFormat, m_MipCount, m_AppliedAnisotropy);
}

Texture2DArray::~Texture2DArray() {
    if (m_RendererID != 0 && glad_glDeleteTextures != nullptr) {
        ENGINE_CORE_DEBUG("Texture2DArray destroyed with ID: {}", m_RendererID);
        Renderer::InvalidateCachedTexture(m_RendererID);
        glDeleteTextures(1, &m_RendererID);
        m_RendererID = 0;
    }
}

Texture2DArray::Texture2DArray(Texture2DArray&& other) noexcept
    : m_RendererID(std::exchange(other.m_RendererID, 0)),
      m_Width(std::exchange(other.m_Width, 0)),
      m_Height(std::exchange(other.m_Height, 0)),
      m_Layers(std::exchange(other.m_Layers, 0)),
      m_LinearFilter(other.m_LinearFilter),
      m_RepeatWrap(other.m_RepeatWrap),
      m_AppliedAnisotropy(std::exchange(other.m_AppliedAnisotropy, 0.0f)),
      m_CompressedGLFormat(std::exchange(other.m_CompressedGLFormat, 0u)),
      m_MipCount(std::exchange(other.m_MipCount, 1u)),
      m_UploadedLayers(std::move(other.m_UploadedLayers)) {
}

Texture2DArray& Texture2DArray::operator=(Texture2DArray&& other) noexcept {
    if (this != &other) {
        if (m_RendererID != 0 && glad_glDeleteTextures != nullptr) {
            Renderer::InvalidateCachedTexture(m_RendererID);
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = std::exchange(other.m_RendererID, 0);
        m_Width = std::exchange(other.m_Width, 0);
        m_Height = std::exchange(other.m_Height, 0);
        m_Layers = std::exchange(other.m_Layers, 0);
        m_LinearFilter = other.m_LinearFilter;
        m_RepeatWrap = other.m_RepeatWrap;
        m_AppliedAnisotropy = std::exchange(other.m_AppliedAnisotropy, 0.0f);
        m_CompressedGLFormat = std::exchange(other.m_CompressedGLFormat, 0u);
        m_MipCount = std::exchange(other.m_MipCount, 1u);
        m_UploadedLayers = std::move(other.m_UploadedLayers);
    }
    return *this;
}

void Texture2DArray::Bind(uint32_t slot) const {
    if (m_RendererID == 0 || !HasActiveGLArrayContext()) {
        return;
    }
    Renderer::BindTexture2DArray(slot, m_RendererID);
}

void Texture2DArray::Unbind() const {
    if (HasActiveGLArrayContext()) {
        Renderer::BindTexture2DArray(0);
    }
}

void Texture2DArray::SetLayerData(uint32_t layerIndex, const void* rgba8Data, bool generateMips) {
    ENGINE_CORE_TRACE_FUNC();
    if (layerIndex >= m_Layers || layerIndex >= m_UploadedLayers.size() || !rgba8Data) {
        ENGINE_CORE_WARN("Texture2DArray::SetLayerData ignored invalid arguments (layer={}/{}, data={})",
                         layerIndex, m_Layers, rgba8Data ? "valid" : "null");
        return;
    }
    m_UploadedLayers[layerIndex] = 1u;
    if (m_RendererID == 0 || !HasActiveGLArrayContext()) {
        ENGINE_CORE_DEBUG("Texture2DArray::SetLayerData marked CPU layer {} without GL upload (id={})",
                          layerIndex, m_RendererID);
        return;
    }

    Renderer::BindTexture2DArray(m_RendererID);
    {
        ScopedUnpackAlignment unpackAlign(1);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,
                        0,
                        0,
                        0,
                        static_cast<GLint>(layerIndex),
                        static_cast<GLsizei>(m_Width),
                        static_cast<GLsizei>(m_Height),
                        1,
                        GL_RGBA,
                        GL_UNSIGNED_BYTE,
                        rgba8Data);
    }
    if (generateMips && m_LinearFilter) {
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }
    Renderer::BindTexture2DArray(0);
    ENGINE_CORE_TRACE("Texture2DArray ID {}: Uploaded RGBA8 layer {} ({}x{}, generateMips={})",
                      m_RendererID, layerIndex, m_Width, m_Height, generateMips);
}

void Texture2DArray::SetCompressedLayerData(uint32_t layerIndex,
                                            uint32_t mipLevel,
                                            uint32_t mipWidth,
                                            uint32_t mipHeight,
                                            uint32_t sizeBytes,
                                            const void* compressedData) {
    ENGINE_CORE_TRACE_FUNC();
    if (layerIndex >= m_Layers || layerIndex >= m_UploadedLayers.size() ||
        mipLevel >= m_MipCount || !compressedData || sizeBytes == 0 || m_CompressedGLFormat == 0u) {
        ENGINE_CORE_WARN("Texture2DArray::SetCompressedLayerData ignored invalid args (layer={}/{}, mip={}/{}, size={}, fmt=0x{:X})",
                         layerIndex, m_Layers, mipLevel, m_MipCount, sizeBytes, m_CompressedGLFormat);
        return;
    }
    m_UploadedLayers[layerIndex] = 1u;
    if (m_RendererID == 0 || !HasActiveGLArrayContext() || glad_glCompressedTexSubImage3D == nullptr) {
        if (mipLevel == 0u) {
            ENGINE_CORE_DEBUG("Texture2DArray::SetCompressedLayerData marked CPU layer {} without GL upload (id={})",
                              layerIndex, m_RendererID);
        }
        return;
    }

    Renderer::BindTexture2DArray(m_RendererID);
    glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY,
                              static_cast<GLint>(mipLevel),
                              0,
                              0,
                              static_cast<GLint>(layerIndex),
                              static_cast<GLsizei>(mipWidth),
                              static_cast<GLsizei>(mipHeight),
                              1,
                              static_cast<GLenum>(m_CompressedGLFormat),
                              static_cast<GLsizei>(sizeBytes),
                              compressedData);
    Renderer::BindTexture2DArray(0);
}

void Texture2DArray::GenerateMipmaps() {
    ENGINE_CORE_TRACE_FUNC();
    if (m_RendererID == 0 || !m_LinearFilter || m_CompressedGLFormat != 0u || !HasActiveGLArrayContext()) {
        return;
    }
    Renderer::BindTexture2DArray(m_RendererID);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    Renderer::BindTexture2DArray(0);
    ENGINE_CORE_DEBUG("Texture2DArray ID {}: Generated mipmaps", m_RendererID);
}

void Texture2DArray::ResizeRGBA8Bilinear(const uint8_t* src,
                                         uint32_t srcW,
                                         uint32_t srcH,
                                         uint32_t dstW,
                                         uint32_t dstH,
                                         std::vector<uint8_t>& outRgba8) {
    TerrainTexturePacker::ResizeRGBA8Bilinear(src, srcW, srcH, dstW, dstH, outRgba8);
}

void Texture2DArray::ResizeR8Bilinear(const uint8_t* src,
                                      uint32_t srcW,
                                      uint32_t srcH,
                                      uint32_t dstW,
                                      uint32_t dstH,
                                      std::vector<uint8_t>& outR8) {
    TerrainTexturePacker::ResizeR8Bilinear(src, srcW, srcH, dstW, dstH, outR8);
}

bool Texture2DArray::PackAlbedoHeightRGBA8(const uint8_t* diffusePixels,
                                           int diffuseChannels,
                                           uint32_t diffuseW,
                                           uint32_t diffuseH,
                                           const uint8_t* heightPixels,
                                           int heightChannels,
                                           uint32_t heightW,
                                           uint32_t heightH,
                                           uint32_t targetW,
                                           uint32_t targetH,
                                           std::vector<uint8_t>& outRgba8,
                                           int fallbackHeight) {
    return TerrainTexturePacker::PackAlbedoHeightRGBA8(diffusePixels, diffuseChannels, diffuseW, diffuseH,
                                                       heightPixels, heightChannels, heightW, heightH,
                                                       targetW, targetH, outRgba8, fallbackHeight);
}

bool Texture2DArray::PackNormalGlossRGBA8(const uint8_t* normalPixels,
                                          int normalChannels,
                                          uint32_t normalW,
                                          uint32_t normalH,
                                          float defaultGlossiness,
                                          const uint8_t* glossPixels,
                                          int glossChannels,
                                          uint32_t glossW,
                                          uint32_t glossH,
                                          uint32_t targetW,
                                          uint32_t targetH,
                                          std::vector<uint8_t>& outRgba8) {
    return TerrainTexturePacker::PackNormalGlossRGBA8(normalPixels, normalChannels, normalW, normalH,
                                                      defaultGlossiness, glossPixels, glossChannels, glossW, glossH,
                                                      targetW, targetH, outRgba8);
}

ResolvedTerrainMaps Texture2DArray::ResolveTerrainMapCompanions(const std::string& diffusePath,
                                                                const std::string& explicitHeightPath,
                                                                const std::string& explicitNormalPath) {
    return TerrainTexturePacker::ResolveTerrainMapCompanions(diffusePath, explicitHeightPath, explicitNormalPath);
}

bool Texture2DArray::BuildAlbedoHeightSliceFromFiles(const std::string& diffusePath,
                                                     const std::string& heightPath,
                                                     uint32_t targetW,
                                                     uint32_t targetH,
                                                     const glm::u8vec4& fallbackRgba,
                                                     std::vector<uint8_t>& outRgba8) {
    return TerrainTexturePacker::BuildAlbedoHeightSliceFromFiles(diffusePath, heightPath, targetW, targetH,
                                                                 fallbackRgba, outRgba8);
}

bool Texture2DArray::BuildNormalGlossSliceFromFiles(const std::string& normalPath,
                                                    float glossiness,
                                                    uint32_t targetW,
                                                    uint32_t targetH,
                                                    std::vector<uint8_t>& outRgba8) {
    return TerrainTexturePacker::BuildNormalGlossSliceFromFiles(normalPath, glossiness, targetW, targetH, outRgba8);
}

uint32_t Texture2DArray::GetWidth() const noexcept {
    return m_Width;
}

uint32_t Texture2DArray::GetHeight() const noexcept {
    return m_Height;
}

uint32_t Texture2DArray::GetLayers() const noexcept {
    return m_Layers;
}

uint32_t Texture2DArray::GetRendererID() const noexcept {
    return m_RendererID;
}

float Texture2DArray::GetAppliedAnisotropy() const noexcept {
    return m_AppliedAnisotropy;
}

bool Texture2DArray::IsCompressed() const noexcept {
    return m_CompressedGLFormat != 0u;
}

uint32_t Texture2DArray::GetCompressedGLFormat() const noexcept {
    return m_CompressedGLFormat;
}

uint32_t Texture2DArray::GetMipCount() const noexcept {
    return m_MipCount;
}

bool Texture2DArray::HasUploadedLayer(uint32_t layerIndex) const noexcept {
    return layerIndex < m_UploadedLayers.size() && m_UploadedLayers[layerIndex];
}

} // namespace Engine
