#include "Engine/Renderer/RHI/Shader.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <vector>
#include <utility>

namespace Engine {

size_t Shader::StringHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

bool Shader::IsValid() const noexcept {
    return m_RendererID != 0;
}

const std::string& Shader::GetName() const noexcept {
    return m_Name;
}

const std::string& Shader::GetFilePath() const noexcept {
    return m_FilePath;
}

uint32_t Shader::GetRendererID() const noexcept {
    return m_RendererID;
}

bool Shader::HasUniform(std::string_view name) const {
    return GetUniformLocation(name) != -1;
}

std::string Shader::ReadFile(const std::string& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    std::string result;
    std::ifstream in(filepath, std::ios::in | std::ios::binary);
    if (in) {
        in.seekg(0, std::ios::end);
        std::streamoff size = in.tellg();
        if (size > 0) {
            result.resize(static_cast<size_t>(size));
            in.seekg(0, std::ios::beg);
            in.read(&result[0], size);
            ENGINE_CORE_DEBUG("Shader::ReadFile: Loaded {} bytes from '{}'", size, filepath);
        } else {
            ENGINE_CORE_ERROR("Could not read from file '{}'", filepath);
        }
    } else {
        ENGINE_CORE_ERROR("Could not open shader file '{}'", filepath);
    }
    return result;
}

std::unordered_map<uint32_t, std::string> Shader::PreProcess(const std::string& source) {
    ENGINE_CORE_TRACE_FUNC();
    std::unordered_map<uint32_t, std::string> shaderSources;

    const char* typeToken = "#type";
    size_t typeTokenLength = strlen(typeToken);
    size_t pos = source.find(typeToken, 0);

    while (pos != std::string::npos) {
        size_t eol = source.find_first_of("\r\n", pos);
        if (eol == std::string::npos) {
            ENGINE_CORE_ERROR("Shader Syntax error: missing newline after #type in '{}'", m_FilePath);
            break;
        }

        size_t begin = pos + typeTokenLength;
        std::string type = (begin < eol) ? source.substr(begin, eol - begin) : std::string{};
        const size_t first = type.find_first_not_of(" \t");
        if (first == std::string::npos) {
            type.clear();
        } else {
            const size_t last = type.find_last_not_of(" \t\r\n");
            type = type.substr(first, last - first + 1);
        }

        uint32_t glType = 0;
        if (type == "vertex") {
            glType = GL_VERTEX_SHADER;
        } else if (type == "fragment" || type == "pixel") {
            glType = GL_FRAGMENT_SHADER;
        } else {
            ENGINE_CORE_ERROR("Unknown shader type '{}' in '{}'", type, m_FilePath);
        }

        size_t nextLinePos = source.find_first_not_of("\r\n", eol);
        if (nextLinePos == std::string::npos) {
            ENGINE_CORE_ERROR("Shader Syntax error: no code following #type in '{}'", m_FilePath);
            break;
        }

        pos = source.find(typeToken, nextLinePos);
        if (glType != 0) {
            shaderSources[glType] = (pos == std::string::npos)
                ? source.substr(nextLinePos)
                : source.substr(nextLinePos, pos - nextLinePos);
        }
    }

    if (shaderSources.empty()) {
        ENGINE_CORE_WARN("Shader::PreProcess: No valid #type stages extracted from '{}'",
                         m_FilePath.empty() ? "<memory>" : m_FilePath);
    } else {
        ENGINE_CORE_DEBUG("Shader::PreProcess: Extracted {} stage(s) from '{}'",
                          shaderSources.size(), m_FilePath.empty() ? "<memory>" : m_FilePath);
    }
    return shaderSources;
}

bool Shader::Compile(const std::unordered_map<uint32_t, std::string>& shaderSources) {
    ENGINE_CORE_TRACE_FUNC();
    if (shaderSources.empty()) {
        ENGINE_CORE_ERROR("Shader::Compile failed: No valid shader stages provided");
        return false;
    }

    if (glad_glCreateProgram == nullptr || glad_glCreateShader == nullptr) {
        ENGINE_CORE_WARN("Shader::Compile skipped for '{}': no active OpenGL context",
                         m_Name.empty() ? "unnamed" : m_Name);
        return false;
    }

    uint32_t program = glCreateProgram();
    if (program == 0) {
        ENGINE_CORE_ERROR("Shader::Compile failed ({}): glCreateProgram returned 0",
                          m_Name.empty() ? "unnamed" : m_Name);
        return false;
    }
    std::vector<uint32_t> glShaderIDs;
    glShaderIDs.reserve(shaderSources.size());

    for (const auto& [stage, sourceStr] : shaderSources) {
        uint32_t shader = glCreateShader(stage);
        if (shader == 0) {
            for (uint32_t id : glShaderIDs) {
                glDetachShader(program, id);
                glDeleteShader(id);
            }
            glDeleteProgram(program);
            ENGINE_CORE_ERROR("Shader::Compile failed ({}): glCreateShader(0x{:X}) returned 0",
                              m_Name.empty() ? "unnamed" : m_Name, stage);
            return false;
        }
        const char* sourceCStr = sourceStr.c_str();
        glShaderSource(shader, 1, &sourceCStr, nullptr);
        glCompileShader(shader);

        GLint isCompiled = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &isCompiled);
        if (isCompiled == GL_FALSE) {
            GLint maxLength = 0;
            glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &maxLength);
            std::string infoStr = "No info log available";
            if (maxLength > 0) {
                std::vector<GLchar> infoLog(static_cast<size_t>(maxLength), '\0');
                glGetShaderInfoLog(shader, maxLength, &maxLength, infoLog.data());
                infoStr.assign(infoLog.data());
            }
            glDeleteShader(shader);

            for (uint32_t id : glShaderIDs) {
                glDetachShader(program, id);
                glDeleteShader(id);
            }
            glDeleteProgram(program);

            ENGINE_CORE_ERROR("Shader compilation failed ({}, stage 0x{:X}): {}",
                              m_Name.empty() ? "unnamed" : m_Name, stage, infoStr);
            return false;
        }

        glAttachShader(program, shader);
        glShaderIDs.push_back(shader);
    }

    glLinkProgram(program);

    GLint isLinked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked == GL_FALSE) {
        GLint maxLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &maxLength);
        std::string infoStr = "No info log available";
        if (maxLength > 0) {
            std::vector<GLchar> infoLog(static_cast<size_t>(maxLength), '\0');
            glGetProgramInfoLog(program, maxLength, &maxLength, infoLog.data());
            infoStr.assign(infoLog.data());
        }

        for (uint32_t id : glShaderIDs) {
            glDetachShader(program, id);
            glDeleteShader(id);
        }
        glDeleteProgram(program);

        ENGINE_CORE_ERROR("Shader link failed ({}): {}",
                          m_Name.empty() ? "unnamed" : m_Name, infoStr);
        return false;
    }

    for (uint32_t id : glShaderIDs) {
        glDetachShader(program, id);
        glDeleteShader(id);
    }

    if (m_RendererID != 0 && glad_glDeleteProgram != nullptr) {
        Renderer::InvalidateCachedProgram(m_RendererID);
        glDeleteProgram(m_RendererID);
    }
    m_RendererID = program;
    m_UniformLocationCache.clear();
    ApplyUniformBlockBindings();

    ENGINE_CORE_INFO("Shader program '{}' created successfully with ID: {}",
                     m_Name.empty() ? "unnamed" : m_Name, m_RendererID);
    return true;
}

Shader::Shader(const std::string& filepath)
    : m_FilePath(filepath) {
    ENGINE_CORE_TRACE_FUNC();
    m_Name = std::filesystem::path(filepath).stem().string();
    std::string source = ReadFile(filepath);
    if (!source.empty()) {
        auto shaderSources = PreProcess(source);
        Compile(shaderSources);
    }
}

Shader::Shader(const std::string& vertexSrc, const std::string& fragmentSrc)
    : m_Name("InMemoryShader") {
    ENGINE_CORE_TRACE_FUNC();
    std::unordered_map<uint32_t, std::string> sources;
    sources[GL_VERTEX_SHADER] = vertexSrc;
    sources[GL_FRAGMENT_SHADER] = fragmentSrc;
    Compile(sources);
}

Shader::Shader(const std::string& name, const std::string& vertexSrc, const std::string& fragmentSrc)
    : m_Name(name) {
    ENGINE_CORE_TRACE_FUNC();
    std::unordered_map<uint32_t, std::string> sources;
    sources[GL_VERTEX_SHADER] = vertexSrc;
    sources[GL_FRAGMENT_SHADER] = fragmentSrc;
    Compile(sources);
}

Shader::~Shader() {
    if (m_RendererID != 0 && glad_glDeleteProgram != nullptr) {
        ENGINE_CORE_DEBUG("Shader program destroyed with ID: {}", m_RendererID);
        Renderer::InvalidateCachedProgram(m_RendererID);
        glDeleteProgram(m_RendererID);
        m_RendererID = 0;
    }
}

Shader::Shader(Shader&& other) noexcept
    : m_RendererID(std::exchange(other.m_RendererID, 0)),
      m_FilePath(std::move(other.m_FilePath)),
      m_Name(std::move(other.m_Name)),
      m_UniformLocationCache(std::move(other.m_UniformLocationCache)),
      m_UniformBlockBindings(std::move(other.m_UniformBlockBindings)) {
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        if (m_RendererID != 0 && glad_glDeleteProgram != nullptr) {
            Renderer::InvalidateCachedProgram(m_RendererID);
            glDeleteProgram(m_RendererID);
        }
        m_RendererID = std::exchange(other.m_RendererID, 0);
        m_FilePath = std::move(other.m_FilePath);
        m_Name = std::move(other.m_Name);
        m_UniformLocationCache = std::move(other.m_UniformLocationCache);
        m_UniformBlockBindings = std::move(other.m_UniformBlockBindings);
    }
    return *this;
}

bool Shader::Reload() {
    ENGINE_CORE_TRACE_FUNC();
    if (m_FilePath.empty()) {
        ENGINE_CORE_WARN("Shader '{}' cannot be reloaded: no file path specified", m_Name);
        return false;
    }
    ENGINE_CORE_INFO("Reloading shader '{}' from '{}'...", m_Name, m_FilePath);
    std::string source = ReadFile(m_FilePath);
    if (source.empty()) {
        ENGINE_CORE_ERROR("Failed to reload shader '{}': file is empty or missing", m_Name);
        return false;
    }
    auto shaderSources = PreProcess(source);
    return Compile(shaderSources);
}

void Shader::Bind() const {
    if (m_RendererID == 0 || glad_glUseProgram == nullptr) {
        return;
    }
    Renderer::UseProgram(m_RendererID);
}

void Shader::Unbind() const {
    if (glad_glUseProgram == nullptr) {
        return;
    }
    Renderer::UseProgram(0);
}

int Shader::GetUniformLocation(std::string_view name) const {
    if (m_RendererID == 0 || glad_glGetUniformLocation == nullptr) {
        return -1;
    }

    auto it = m_UniformLocationCache.find(name);
    if (it != m_UniformLocationCache.end()) {
        return it->second;
    }

    std::string nameStr(name);
    int location = glGetUniformLocation(m_RendererID, nameStr.c_str());
    if (location == -1 && !name.ends_with(']')) {
        std::string arrayName = nameStr + "[0]";
        location = glGetUniformLocation(m_RendererID, arrayName.c_str());
    }
    if (location == -1) {
        ENGINE_CORE_WARN("Shader ID {}: Uniform '{}' not found or unused", m_RendererID, name);
    }
    m_UniformLocationCache.emplace(std::move(nameStr), location);
    return location;
}

void Shader::SetInt(std::string_view name, int value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform1i(location, value);
    }
}

void Shader::SetUInt(std::string_view name, uint32_t value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform1ui(location, value);
    }
}

void Shader::SetIntArray(std::string_view name, const int* values, uint32_t count) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform1iv(location, static_cast<GLsizei>(count), values);
    }
}

void Shader::SetIntArray(std::string_view name, std::span<const int> values) const {
    SetIntArray(name, values.data(), static_cast<uint32_t>(values.size()));
}

void Shader::SetFloat(std::string_view name, float value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform1f(location, value);
    }
}

void Shader::SetFloatArray(std::string_view name, const float* values, uint32_t count) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform1fv(location, static_cast<GLsizei>(count), values);
    }
}

void Shader::SetFloatArray(std::string_view name, std::span<const float> values) const {
    SetFloatArray(name, values.data(), static_cast<uint32_t>(values.size()));
}

void Shader::SetFloat2(std::string_view name, const glm::vec2& value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform2f(location, value.x, value.y);
    }
}

void Shader::SetFloat3(std::string_view name, const glm::vec3& value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform3f(location, value.x, value.y, value.z);
    }
}

void Shader::SetFloat4(std::string_view name, const glm::vec4& value) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniform4f(location, value.x, value.y, value.z, value.w);
    }
}

void Shader::SetMat4(std::string_view name, const glm::mat4& matrix) const {
    const int location = GetUniformLocation(name);
    if (location != -1) {
        glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(matrix));
    }
}

void Shader::ApplyUniformBlockBindings() const {
    ENGINE_CORE_TRACE_FUNC();
    if (m_RendererID == 0 || glad_glGetUniformBlockIndex == nullptr || glad_glUniformBlockBinding == nullptr) {
        return;
    }
    for (const auto& [blockName, bindingPoint] : m_UniformBlockBindings) {
        const GLuint blockIndex = glGetUniformBlockIndex(m_RendererID, blockName.c_str());
        if (blockIndex != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_RendererID, blockIndex, bindingPoint);
        } else {
            ENGINE_CORE_WARN("Shader ID {}: Uniform block '{}' not found during binding reapply", m_RendererID, blockName);
        }
    }
}

void Shader::BindUniformBlock(std::string_view blockName, uint32_t bindingPoint) const {
    ENGINE_CORE_TRACE_FUNC();
    if (blockName.empty()) {
        ENGINE_CORE_WARN("Shader::BindUniformBlock: Ignored empty block name");
        return;
    }
    auto it = m_UniformBlockBindings.find(blockName);
    if (it != m_UniformBlockBindings.end()) {
        it->second = bindingPoint;
    } else {
        m_UniformBlockBindings.emplace(std::string(blockName), bindingPoint);
    }

    if (m_RendererID != 0 && glad_glGetUniformBlockIndex != nullptr && glad_glUniformBlockBinding != nullptr) {
        std::string nameStr(blockName);
        const GLuint blockIndex = glGetUniformBlockIndex(m_RendererID, nameStr.c_str());
        if (blockIndex != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_RendererID, blockIndex, bindingPoint);
            ENGINE_CORE_DEBUG("Shader ID {}: Bound uniform block '{}' to binding {}", m_RendererID, blockName, bindingPoint);
        } else {
            ENGINE_CORE_WARN("Shader ID {}: Uniform block '{}' not found or unused", m_RendererID, blockName);
        }
    }
}

bool Shader::HasUniformBlock(std::string_view blockName) const {
    if (m_RendererID == 0 || blockName.empty() || glad_glGetUniformBlockIndex == nullptr) {
        return false;
    }
    std::string nameStr(blockName);
    return glGetUniformBlockIndex(m_RendererID, nameStr.c_str()) != GL_INVALID_INDEX;
}

} // namespace Engine
