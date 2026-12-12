#include <Engine/Core/Application.h>
#include <Engine/Utils/CutoutProcessor.h>
#include <Engine/Utils/Logger.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

#ifdef ENGINE_BUILD_EDITOR
#include "Editor/EditorLayer.h"
#else
#include "Runtime/RuntimeLayer.h"
#endif

int main(int argc, char* argv[]) {
    // Headless 2.5D Art Pipeline CLI mode: EngineSandbox --process-cutout <input> <output.png>
    if (argc >= 2 && argv[1] && std::string_view(argv[1]) == "--process-cutout") {
        Engine::Logger::Init();
        if (argc < 4 || !argv[2] || argv[2][0] == '\0' || !argv[3] || argv[3][0] == '\0') {
            ENGINE_ERROR("CLI '--process-cutout' missing required <input> <output.png> arguments (argc={})", argc);
            std::fprintf(stderr, "Usage: EngineSandbox --process-cutout <input> <output.png>\n");
            return EXIT_FAILURE;
        }
        ENGINE_DEBUG("CLI cutout processing started: '{}' -> '{}'", argv[2], argv[3]);
        Engine::CutoutProcessSettings settings;
        const auto result = Engine::CutoutProcessor::ProcessFile(argv[2], argv[3], settings);
        if (!result.Success) {
            ENGINE_ERROR("CutoutProcessor failed: {}", result.ErrorMessage);
            std::fprintf(stderr, "CutoutProcessor failed: %s\n", result.ErrorMessage.c_str());
            return EXIT_FAILURE;
        }
        ENGINE_INFO("Processed '{}' -> '{}' ({}x{}, aspect {:.3f})",
                    argv[2], argv[3], result.OutputWidth, result.OutputHeight, result.SuggestedAspectRatio);
        std::printf("Processed '%s' -> '%s' (%ux%u, aspect %.3f)\n",
                    argv[2], argv[3], result.OutputWidth, result.OutputHeight, result.SuggestedAspectRatio);
        return EXIT_SUCCESS;
    }

    Engine::Application app;

#ifdef ENGINE_BUILD_EDITOR
    ENGINE_DEBUG("Sandbox main: pushing EditorLayer (argc={})", argc);
    app.PushLayer(std::make_unique<Sandbox::EditorLayer>());
#else
    const char* scenePath = (argc > 1 && argv[1] && argv[1][0] != '\0') ? argv[1] : "";
    ENGINE_DEBUG("Sandbox main: pushing RuntimeLayer (argc={}, scenePath='{}')", argc, scenePath);
    auto runtimeLayer = std::make_unique<Sandbox::RuntimeLayer>(scenePath);
    auto* runtimeLayerPtr = runtimeLayer.get();
    app.PushLayer(std::move(runtimeLayer));
    if (runtimeLayerPtr->HasStartupFailed()) {
        ENGINE_ERROR("RuntimeLayer startup failed for scene '{}'; aborting launch", scenePath);
        return EXIT_FAILURE;
    }
#endif

    ENGINE_DEBUG("Sandbox main: entering Application::Run()");
    app.Run();
    ENGINE_INFO("Sandbox main: Application::Run() exited cleanly");
    return EXIT_SUCCESS;
}
