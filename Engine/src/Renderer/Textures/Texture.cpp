#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/DDSLoader.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"
#include <glad/glad.h>
#include <SDL3/SDL.h>
#include <stb_image.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <utility>

namespace Engine {

namespace {
bool HasActiveGLContext() {
    return SDL_GL_GetCurrentContext() != nullptr && glad_glGenTextures != nullptr && glad_glBindTexture != nullptr;
}

void ConfigureAndUploadTexture2D(uint32_t& rendererID,
                                 int width,
                                 int height,
                                 const void* rgbaData,
                                 bool linearFilter,
                                 bool hasMipmaps,
                                 bool repeatWrap,
                                 float& outAnisotropy) {
    if (rendererID == 0) {
        glGenTextures(1, &rendererID);
    }

    Renderer::BindTexture2D(rendererID);

    const GLint minFilter = linearFilter
        ? (hasMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR)
        : GL_NEAREST;
    const GLint magFilter = linearFilter ? GL_LINEAR : GL_NEAREST;
    const GLint wrap = repeatWrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);

    {
        ScopedUnpackAlignment unpackAlign(1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaData);
    }
    if (hasMipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
        const float maxSupported = Texture::GetMaxSupportedAnisotropy();
        const float targetAniso = std::min(8.0f, maxSupported);
        if (targetAniso > 1.0f && glad_glTexParameterf != nullptr) {
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, targetAniso);
            outAnisotropy = targetAniso;
        } else {
            outAnisotropy = 1.0f;
        }
    } else {
        outAnisotropy = 1.0f;
    }
    Renderer::BindTexture2D(0);
}

void ConfigureAndUploadCompressedTexture2D(uint32_t& rendererID,
                                          int width,
                                          int height,
                                          uint32_t glFormat,
                                          const std::vector<CompressedMipLevel>& mips,
                                          bool repeatWrap,
                                          float& outAnisotropy) {
    (void)width;
    (void)height;
    if (rendererID == 0) {
        glGenTextures(1, &rendererID);
    }

    Renderer::BindTexture2D(rendererID);

    const bool hasMipmaps = (mips.size() > 1);
    const GLint minFilter = hasMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
    const GLint magFilter = GL_LINEAR;
    const GLint wrap = repeatWrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    if (!mips.empty() && glad_glTexParameteri != nullptr) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(mips.size() - 1));
    }

    for (size_t i = 0; i < mips.size(); ++i) {
        if (glad_glCompressedTexImage2D != nullptr) {
            glCompressedTexImage2D(GL_TEXTURE_2D,
                                   static_cast<GLint>(i),
                                   static_cast<GLenum>(glFormat),
                                   mips[i].Width,
                                   mips[i].Height,
                                   0,
                                   static_cast<GLsizei>(mips[i].SizeBytes),
                                   mips[i].Data);
        }
    }

    if (hasMipmaps) {
        const float maxSupported = Texture::GetMaxSupportedAnisotropy();
        const float targetAniso = std::min(8.0f, maxSupported);
        if (targetAniso > 1.0f && glad_glTexParameterf != nullptr) {
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, targetAniso);
            outAnisotropy = targetAniso;
        } else {
            outAnisotropy = 1.0f;
        }
    } else {
        outAnisotropy = 1.0f;
    }

    Renderer::BindTexture2D(0);
}
} // namespace

bool Texture::IsDDS(const std::string& filepath) noexcept {
    return DDSLoader::IsDDS(filepath);
}

bool Texture::IsDDS(const void* data, size_t sizeBytes) noexcept {
    return DDSLoader::IsDDS(data, sizeBytes);
}

DDSInfo Texture::ParseDDS(const void* data, size_t sizeBytes) {
    return DDSLoader::ParseDDS(data, sizeBytes);
}

float Texture::GetMaxSupportedAnisotropy() noexcept {
    static float s_MaxAnisotropy = 1.0f;
    static bool s_Queried = false;
    if (!s_Queried && HasActiveGLContext()) {
        float maxAniso = 1.0f;
        const bool hasAnisoExt = SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
                                 SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic");
        if (hasAnisoExt && glad_glGetFloatv != nullptr) {
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
        }
        s_MaxAnisotropy = std::max(1.0f, maxAniso);
        s_Queried = true;
        ENGINE_CORE_DEBUG("Texture: Queried max supported anisotropy = {:.1f}x", s_MaxAnisotropy);
    }
    return s_MaxAnisotropy;
}

Texture::Texture(const std::string& path)
    : m_RendererID(0),
      m_Filepath(path),
      m_Width(0),
      m_Height(0),
      m_BPP(0),
      m_LinearFilter(true),
      m_HasMipmaps(false),
      m_RepeatWrap(false),
      m_IsLoaded(false),
      m_Anisotropy(1.0f),
      m_IsCompressed(false),
      m_MipCount(1),
      m_CompressedGLFormat(0) {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Loading texture from: '{}'", path);

    if (IsDDS(path)) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) {
            ENGINE_CORE_ERROR("Failed to open DDS file: '{}'", path);
            return;
        }
        std::streamsize fileSize = file.tellg();
        if (fileSize < 128) {
            ENGINE_CORE_ERROR("DDS file too small: '{}' ({} bytes)", path, fileSize);
            return;
        }
        file.seekg(0, std::ios::beg);
        std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
        if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize)) {
            ENGINE_CORE_ERROR("Failed to read DDS file: '{}'", path);
            return;
        }

        DDSInfo dds = ParseDDS(buffer.data(), buffer.size());
        if (!dds.Valid) {
            ENGINE_CORE_ERROR("Failed to parse DDS file: '{}'", path);
            return;
        }

        PopulateFromCompressedData(dds.Width, dds.Height, dds.GLFormat, dds.Mips);
        ENGINE_CORE_INFO("Texture (DDS) loaded successfully: '{}' (ID: {}, {}x{}, mips: {}, format: 0x{:X})",
                         path, m_RendererID, m_Width, m_Height, m_MipCount, m_CompressedGLFormat);
        return;
    }

    stbi_set_flip_vertically_on_load_thread(1);

    unsigned char* localBuffer = stbi_load(path.c_str(), &m_Width, &m_Height, &m_BPP, 4);

    if (!localBuffer) {
        ENGINE_CORE_ERROR("Failed to load texture: '{}'", path);
        return;
    }

    m_LinearFilter = (m_Width >= 64 && m_Height >= 64);
    m_HasMipmaps = m_LinearFilter;
    m_RepeatWrap = false;
    m_IsLoaded = true;

    if (!HasActiveGLContext()) {
        stbi_image_free(localBuffer);
        ENGINE_CORE_DEBUG("Texture '{}': Loaded metadata ({}x{}) in headless mode (no GL context)", path, m_Width, m_Height);
        return;
    }

    // Keep small pixel-art atlases (< 64px, e.g. font_atlas.png) crisp with GL_NEAREST,
    // and use GL_LINEAR for high-resolution illustrated 2.5D diorama sprites & ground tiles.
    ConfigureAndUploadTexture2D(m_RendererID, m_Width, m_Height, localBuffer, m_LinearFilter, m_HasMipmaps, m_RepeatWrap, m_Anisotropy);

    stbi_image_free(localBuffer);

    ENGINE_CORE_INFO("Texture loaded successfully: '{}' (ID: {}, {}x{}, BPP: {}, Aniso: {:.1f})",
                     path, m_RendererID, m_Width, m_Height, m_BPP, m_Anisotropy);
}

Texture::Texture(uint32_t width,
                 uint32_t height,
                 const void* rgbaData,
                 bool linearFilter,
                 bool repeatWrap,
                 bool hasMipmaps)
    : m_RendererID(0),
      m_Filepath(""),
      m_Width(static_cast<int>(width)),
      m_Height(static_cast<int>(height)),
      m_BPP(4),
      m_LinearFilter(linearFilter),
      m_HasMipmaps(hasMipmaps),
      m_RepeatWrap(repeatWrap),
      m_IsLoaded(false),
      m_Anisotropy(1.0f),
      m_IsCompressed(false),
      m_MipCount(1),
      m_CompressedGLFormat(0) {
    ENGINE_CORE_TRACE_FUNC();
    if (width == 0 || height == 0) {
        ENGINE_CORE_WARN("Texture: Created with zero dimension ({}x{})", width, height);
        return;
    }
    if (!HasActiveGLContext()) {
        ENGINE_CORE_DEBUG("Texture: Created {}x{} in headless mode (no GL context)", width, height);
        return;
    }

    ConfigureAndUploadTexture2D(m_RendererID, m_Width, m_Height, rgbaData, linearFilter, hasMipmaps, repeatWrap, m_Anisotropy);
    m_IsLoaded = true;
    ENGINE_CORE_DEBUG("Texture created from memory: ID={}, {}x{}, linear={}, repeat={}, mips={}",
                      m_RendererID, width, height, linearFilter, repeatWrap, hasMipmaps);
}

Texture::~Texture() {
    if (m_RendererID != 0) {
        ENGINE_CORE_DEBUG("Texture destroyed with ID: {}", m_RendererID);
        Renderer::InvalidateCachedTexture(m_RendererID);
        if (glad_glDeleteTextures != nullptr) {
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = 0;
    }
}

Texture::Texture(Texture&& other) noexcept
    : m_RendererID(std::exchange(other.m_RendererID, 0)),
      m_Filepath(std::move(other.m_Filepath)),
      m_Width(std::exchange(other.m_Width, 0)),
      m_Height(std::exchange(other.m_Height, 0)),
      m_BPP(std::exchange(other.m_BPP, 4)),
      m_LinearFilter(other.m_LinearFilter),
      m_HasMipmaps(other.m_HasMipmaps),
      m_RepeatWrap(other.m_RepeatWrap),
      m_IsLoaded(std::exchange(other.m_IsLoaded, false)),
      m_Anisotropy(other.m_Anisotropy),
      m_IsCompressed(std::exchange(other.m_IsCompressed, false)),
      m_MipCount(std::exchange(other.m_MipCount, 1)),
      m_CompressedGLFormat(std::exchange(other.m_CompressedGLFormat, 0)) {
}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        if (m_RendererID != 0 && glad_glDeleteTextures != nullptr) {
            Renderer::InvalidateCachedTexture(m_RendererID);
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = std::exchange(other.m_RendererID, 0);
        m_Filepath = std::move(other.m_Filepath);
        m_Width = std::exchange(other.m_Width, 0);
        m_Height = std::exchange(other.m_Height, 0);
        m_BPP = std::exchange(other.m_BPP, 4);
        m_LinearFilter = other.m_LinearFilter;
        m_HasMipmaps = other.m_HasMipmaps;
        m_RepeatWrap = other.m_RepeatWrap;
        m_IsLoaded = std::exchange(other.m_IsLoaded, false);
        m_Anisotropy = other.m_Anisotropy;
        m_IsCompressed = std::exchange(other.m_IsCompressed, false);
        m_MipCount = std::exchange(other.m_MipCount, 1);
        m_CompressedGLFormat = std::exchange(other.m_CompressedGLFormat, 0);
    }
    return *this;
}

void Texture::SetFilterLinear(bool linear) {
    ENGINE_CORE_TRACE_FUNC();
    m_LinearFilter = linear;
    if (m_RendererID == 0 || !HasActiveGLContext()) {
        return;
    }
    Renderer::BindTexture2D(m_RendererID);
    const GLint minFilter = linear
        ? (m_HasMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR)
        : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    if (m_HasMipmaps) {
        const bool anisoSupported =
            SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
            SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic");
        const float maxSupported = anisoSupported ? GetMaxSupportedAnisotropy() : 1.0f;
        const float targetAniso = linear ? std::min(8.0f, maxSupported) : 1.0f;
        if (anisoSupported && glad_glTexParameterf != nullptr) {
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, targetAniso);
        }
        m_Anisotropy = targetAniso;
    }
    Renderer::BindTexture2D(0);
}

void Texture::SetAnisotropy(float aniso) {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_HasMipmaps) {
        m_Anisotropy = 1.0f;
        return;
    }
    const bool anisoSupported =
        HasActiveGLContext() &&
        (SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
         SDL_GL_ExtensionSupported("GL_ARB_texture_filter_anisotropic"));
    const float maxSupported = anisoSupported ? GetMaxSupportedAnisotropy() : 1.0f;
    m_Anisotropy = std::clamp(std::isfinite(aniso) ? aniso : 1.0f, 1.0f, maxSupported);
    if (m_RendererID != 0 && anisoSupported && glad_glTexParameterf != nullptr) {
        Renderer::BindTexture2D(m_RendererID);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, m_Anisotropy);
        Renderer::BindTexture2D(0);
    }
    ENGINE_CORE_DEBUG("Texture ID {}: SetAnisotropy = {:.1f}x", m_RendererID, m_Anisotropy);
}

void Texture::SetWrapRepeat(bool repeat) {
    ENGINE_CORE_TRACE_FUNC();
    m_RepeatWrap = repeat;
    if (m_RendererID == 0 || !HasActiveGLContext()) {
        return;
    }
    const GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    Renderer::BindTexture2D(m_RendererID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    Renderer::BindTexture2D(0);
    ENGINE_CORE_DEBUG("Texture ID {}: SetWrapRepeat = {}", m_RendererID, repeat);
}

void Texture::SetData(const void* rgbaData, uint32_t sizeBytes) {
    if (m_IsCompressed) {
        ENGINE_CORE_ERROR("Texture::SetData failed: cannot modify compressed texture '{}'", m_Filepath);
        return;
    }
    if (m_Width <= 0 || m_Height <= 0) {
        ENGINE_CORE_ERROR("Texture::SetData failed: invalid dimensions ({}x{})", m_Width, m_Height);
        return;
    }
    const uint64_t expectedBytes = static_cast<uint64_t>(m_Width) * static_cast<uint64_t>(m_Height) * 4ull;
    if (!rgbaData || static_cast<uint64_t>(sizeBytes) < expectedBytes) {
        ENGINE_CORE_ERROR("Texture::SetData size mismatch (got {} bytes, expected {} bytes)", sizeBytes, expectedBytes);
        return;
    }
    if (m_RendererID == 0 || !HasActiveGLContext()) {
        return;
    }

    const uint32_t prevActive = Renderer::GetActiveTexture();
    const uint32_t prevBound = Renderer::GetBoundTexture2D(prevActive);

    Renderer::BindTexture2D(prevActive, m_RendererID);
    {
        ScopedUnpackAlignment unpackAlign(1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, rgbaData);
    }
    if (m_HasMipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    Renderer::BindTexture2D(prevActive, prevBound);
}

void Texture::SetSubData(uint32_t xOffset,
                         uint32_t yOffset,
                         uint32_t width,
                         uint32_t height,
                         const void* rgbaSubData) {
    if (m_IsCompressed) {
        ENGINE_CORE_ERROR("Texture::SetSubData failed: cannot modify compressed texture '{}'", m_Filepath);
        return;
    }
    if (!rgbaSubData || width == 0 || height == 0 || m_Width <= 0 || m_Height <= 0) {
        ENGINE_CORE_WARN("Texture::SetSubData ignored invalid arguments (data={}, region={}x{}, tex={}x{})",
                         rgbaSubData ? "valid" : "null", width, height, m_Width, m_Height);
        return;
    }
    if (static_cast<uint64_t>(xOffset) + static_cast<uint64_t>(width) > static_cast<uint64_t>(m_Width) ||
        static_cast<uint64_t>(yOffset) + static_cast<uint64_t>(height) > static_cast<uint64_t>(m_Height)) {
        ENGINE_CORE_ERROR("Texture::SetSubData region ({}, {}, {}x{}) exceeds texture bounds ({}x{})",
                          xOffset, yOffset, width, height, m_Width, m_Height);
        return;
    }
    if (m_RendererID == 0 || !HasActiveGLContext()) {
        return;
    }

    const uint32_t prevActive = Renderer::GetActiveTexture();
    const uint32_t prevBound = Renderer::GetBoundTexture2D(prevActive);

    Renderer::BindTexture2D(prevActive, m_RendererID);
    {
        ScopedUnpackAlignment unpackAlign(1);
        glTexSubImage2D(GL_TEXTURE_2D,
                        0,
                        static_cast<GLint>(xOffset),
                        static_cast<GLint>(yOffset),
                        static_cast<GLsizei>(width),
                        static_cast<GLsizei>(height),
                        GL_RGBA,
                        GL_UNSIGNED_BYTE,
                        rgbaSubData);
    }
    if (m_HasMipmaps) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    Renderer::BindTexture2D(prevActive, prevBound);
}

void Texture::Bind(uint32_t slot) const {
    if (m_RendererID == 0 || !HasActiveGLContext()) {
        return;
    }
    Renderer::BindTexture2D(slot, m_RendererID);
}

void Texture::Unbind() const {
    if (!HasActiveGLContext()) {
        return;
    }
    Renderer::BindTexture2D(0);
}

bool Texture::ReloadFromDisk() {
    ENGINE_CORE_TRACE_FUNC();
    if (m_Filepath.empty()) {
        ENGINE_CORE_WARN("Texture::ReloadFromDisk skipped: empty filepath");
        return false;
    }

    if (IsDDS(m_Filepath)) {
        std::ifstream file(m_Filepath, std::ios::binary | std::ios::ate);
        if (!file) {
            ENGINE_CORE_ERROR("Texture::ReloadFromDisk failed to open DDS '{}'", m_Filepath);
            return false;
        }
        std::streamsize fileSize = file.tellg();
        if (fileSize < 128) {
            ENGINE_CORE_ERROR("Texture::ReloadFromDisk DDS file too small: '{}'", m_Filepath);
            return false;
        }
        file.seekg(0, std::ios::beg);
        std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
        if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize)) {
            ENGINE_CORE_ERROR("Texture::ReloadFromDisk failed to read DDS '{}'", m_Filepath);
            return false;
        }
        DDSInfo dds = ParseDDS(buffer.data(), buffer.size());
        if (!dds.Valid) {
            ENGINE_CORE_ERROR("Texture::ReloadFromDisk failed to parse DDS '{}'", m_Filepath);
            return false;
        }
        PopulateFromCompressedData(dds.Width, dds.Height, dds.GLFormat, dds.Mips);
        return true;
    }

    stbi_set_flip_vertically_on_load_thread(1);
    int newW = 0, newH = 0, newBPP = 0;
    unsigned char* localBuffer = stbi_load(m_Filepath.c_str(), &newW, &newH, &newBPP, 4);
    if (!localBuffer) {
        ENGINE_CORE_ERROR("Texture::ReloadFromDisk failed to load '{}'", m_Filepath);
        return false;
    }

    m_Width = newW;
    m_Height = newH;
    m_BPP = newBPP;
    m_LinearFilter = (m_Width >= 64 && m_Height >= 64);
    m_HasMipmaps = m_LinearFilter;
    m_IsLoaded = true;

    if (!HasActiveGLContext()) {
        stbi_image_free(localBuffer);
        return true;
    }

    ConfigureAndUploadTexture2D(m_RendererID, m_Width, m_Height, localBuffer, m_LinearFilter, m_HasMipmaps, m_RepeatWrap, m_Anisotropy);

    stbi_image_free(localBuffer);
    ENGINE_CORE_INFO("Texture reloaded in-place: '{}' (ID: {}, {}x{}, Aniso: {:.1f})", m_Filepath, m_RendererID, m_Width, m_Height, m_Anisotropy);
    return true;
}

void Texture::PopulateFromCompressedData(int width,
                                        int height,
                                        uint32_t glFormat,
                                        const std::vector<CompressedMipLevel>& mips) {
    ENGINE_CORE_TRACE_FUNC();
    if (mips.empty() || width <= 0 || height <= 0) {
        ENGINE_CORE_ERROR("Texture::PopulateFromCompressedData: Invalid parameters ({}x{}, {} mips) for '{}'",
                          width, height, mips.size(), m_Filepath);
        return;
    }

    m_Width = width;
    m_Height = height;
    m_BPP = 4;
    m_MipCount = static_cast<uint32_t>(mips.size());
    m_HasMipmaps = (m_MipCount > 1);
    m_LinearFilter = true;
    m_IsCompressed = true;
    m_CompressedGLFormat = glFormat;
    m_IsLoaded = true;

    if (!HasActiveGLContext()) {
        ENGINE_CORE_DEBUG("Texture '{}': Populated compressed metadata ({}x{}, mips: {}) in headless mode",
                          m_Filepath, m_Width, m_Height, m_MipCount);
        return;
    }

    ConfigureAndUploadCompressedTexture2D(m_RendererID, m_Width, m_Height, glFormat, mips, m_RepeatWrap, m_Anisotropy);
    ENGINE_CORE_INFO("Texture compressed upload complete: '{}' (ID: {}, {}x{}, mips: {}, format: 0x{:X})",
                     m_Filepath, m_RendererID, m_Width, m_Height, m_MipCount, glFormat);
}

void Texture::PopulateFromData(int width, int height, int bpp, const void* rgbaData) {
    ENGINE_CORE_TRACE_FUNC();
    if (!rgbaData || width <= 0 || height <= 0) {
        ENGINE_CORE_ERROR("Texture::PopulateFromData: Invalid parameters (data={}, {}x{}) for '{}'",
                          rgbaData ? "valid" : "null", width, height, m_Filepath);
        return;
    }

    m_Width = width;
    m_Height = height;
    m_BPP = bpp;
    m_LinearFilter = (m_Width >= 64 && m_Height >= 64);
    m_HasMipmaps = m_LinearFilter;

    if (!HasActiveGLContext()) {
        m_IsLoaded = true;
        ENGINE_CORE_DEBUG("Texture '{}': Populated metadata ({}x{}) in headless mode", m_Filepath, m_Width, m_Height);
        return;
    }

    ConfigureAndUploadTexture2D(m_RendererID, m_Width, m_Height, rgbaData, m_LinearFilter, m_HasMipmaps, m_RepeatWrap, m_Anisotropy);

    m_IsLoaded = true;
    ENGINE_CORE_INFO("Texture async upload complete: '{}' (ID: {}, {}x{}, BPP: {})",
                     m_Filepath, m_RendererID, m_Width, m_Height, m_BPP);
}

std::shared_ptr<Texture> Texture::CreatePlaceholder(const std::string& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    static const uint32_t whitePixel = 0xFFFFFFFF;
    auto tex = std::make_shared<Texture>(1u, 1u, &whitePixel, true, false);
    tex->m_Filepath = filepath;
    tex->m_IsLoaded = false;
    ENGINE_CORE_DEBUG("Texture: Created 1x1 async placeholder for '{}'", filepath);
    return tex;
}

bool Texture::IsLoaded() const noexcept {
    return m_IsLoaded;
}

bool Texture::HasMipmaps() const noexcept {
    return m_HasMipmaps;
}

float Texture::GetAnisotropy() const noexcept {
    return m_Anisotropy;
}

bool Texture::IsCompressed() const noexcept {
    return m_IsCompressed;
}

uint32_t Texture::GetMipCount() const noexcept {
    return m_MipCount;
}

uint32_t Texture::GetCompressedFormat() const noexcept {
    return m_CompressedGLFormat;
}

int Texture::GetWidth() const noexcept {
    return m_Width;
}

int Texture::GetHeight() const noexcept {
    return m_Height;
}

bool Texture::IsWrapRepeat() const noexcept {
    return m_RepeatWrap;
}

uint32_t Texture::GetRendererID() const noexcept {
    return m_RendererID;
}

const std::string& Texture::GetFilepath() const noexcept {
    return m_Filepath;
}

} // namespace Engine
