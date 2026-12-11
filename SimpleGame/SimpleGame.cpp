/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "Renderer.h"
#include "Prototype.h"
#include "FrameProfiler.h"
#include "SimulationHost.h"
#define GLFW_INCLUDE_NONE
#define GLFW_DLL
#include "Dependencies/GLFW/include/GLFW/glfw3.h"
#include <Windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <exception>

// Hybrid graphics drivers look for these exports in the game executable.
extern "C"
{
    __declspec(dllexport) DWORD NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace
{
    using FrameClock = std::chrono::steady_clock;
    int frameLimit = 120;

    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<SimulationHost> simulation;
    FrameProfiler profiler;

    void GlfwError(int code, const char* message)
    {
        std::cerr << "GLFW error " << code << " - " << message << '\n';
    }

    void KeyChanged(GLFWwindow* window, int key, int, int action, int)
    {
        if (!simulation)
        {
            return;
        }
        if (action == GLFW_REPEAT)
        {
            return;
        }

        const bool pressed = action == GLFW_PRESS;
        // Skill callbacks run during event polling, before the next movement update.
        simulation->SetRunHeld(glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS
                               || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        if (pressed)
        {
            auto& post = renderer->Post().settings;
            switch (key)
            {
            case GLFW_KEY_F8:
                frameLimit = frameLimit == 120 ? 60 : 120;
                profiler.RecordFrameLimit(frameLimit);
                return;
            case GLFW_KEY_ESCAPE:
                simulation->Escape();
                return;
            case GLFW_KEY_P:
                post.enabled = !post.enabled;
                return;
            case GLFW_KEY_B:
                post.bloom = !post.bloom;
                return;
            case GLFW_KEY_V:
                post.vignette = !post.vignette;
                return;
            case GLFW_KEY_N:
                post.edgeBlur = !post.edgeBlur;
                return;
            case GLFW_KEY_LEFT_BRACKET:
                post.exposure = (std::max)(0.25f, post.exposure - 0.1f);
                return;
            case GLFW_KEY_RIGHT_BRACKET:
                post.exposure = (std::min)(3.0f, post.exposure + 0.1f);
                return;
            case GLFW_KEY_0:
            case GLFW_KEY_KP_0:
                post = PostProcessSettings{};
                return;
            }
        }

        // GLFW emits release events for held keys when the window loses focus.
        if (key == GLFW_KEY_KP_ADD)
        {
            simulation->Key('+', pressed);
            return;
        }
        if (key == GLFW_KEY_KP_SUBTRACT || key == GLFW_KEY_MINUS)
        {
            const bool zoomOutHeld = glfwGetKey(window, GLFW_KEY_KP_SUBTRACT) == GLFW_PRESS
                                     || glfwGetKey(window, GLFW_KEY_MINUS) == GLFW_PRESS;
            simulation->Key('-', zoomOutHeld);
            return;
        }
        if (key >= GLFW_KEY_SPACE && key <= GLFW_KEY_GRAVE_ACCENT)
        {
            simulation->Key(static_cast<unsigned char>(key), pressed);
        }
    }

    void MouseButton(GLFWwindow* window, int button, int action, int)
    {
        if (!simulation || button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS)
        {
            return;
        }
        double x;
        double y;
        int width;
        int height;
        int pixelsX;
        int pixelsY;
        glfwGetCursorPos(window, &x, &y);
        glfwGetWindowSize(window, &width, &height);
        glfwGetFramebufferSize(window, &pixelsX, &pixelsY);
        if (width > 0 && height > 0 && pixelsX == renderer->Width() && pixelsY == renderer->Height())
        {
            simulation->Click(float(x * pixelsX / width),
                              float(y * pixelsY / height),
                              pixelsX,
                              pixelsY);
        }
    }

    void WaitForFrame(HANDLE& timer, bool& preciseTimer, FrameClock::duration remaining)
    {
        if (timer)
        {
            using TimerTicks = std::chrono::duration<LONGLONG, std::ratio<1, 10000000>>;
            LARGE_INTEGER due{};
            due.QuadPart = -std::chrono::ceil<TimerTicks>(remaining).count();
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)
                && MsgWaitForMultipleObjectsEx(1,
                                               &timer,
                                               INFINITE,
                                               QS_ALLINPUT,
                                               MWMO_INPUTAVAILABLE)
                       != WAIT_FAILED)
            {
                glfwPollEvents();
                return;
            }
            CloseHandle(timer);
            timer = nullptr;
            preciseTimer = timeBeginPeriod(1) == TIMERR_NOERROR;
            std::cerr << "[Profile] High-resolution wait failed, using GLFW event wait.\n";
        }

        // GLFW truncates the Win32 timeout to milliseconds.
        const auto delay = std::chrono::ceil<std::chrono::milliseconds>(remaining);
        glfwWaitEventsTimeout((delay.count() + 0.5) / 1000.0);
    }

    void RunFrames(GLFWwindow* window, int width, int height)
    {
        HANDLE timer = CreateWaitableTimerExW(nullptr,
                                              nullptr,
                                              CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                              TIMER_MODIFY_STATE | SYNCHRONIZE);
        bool preciseTimer = !timer && timeBeginPeriod(1) == TIMERR_NOERROR;

        struct TimerScope
        {
            HANDLE& timer;
            bool& precise;

            ~TimerScope()
            {
                if (timer)
                {
                    CloseHandle(timer);
                }
                if (precise)
                {
                    timeEndPeriod(1);
                }
            }
        } timerScope{timer, preciseTimer};
        auto lastFrame = FrameClock::now();
        auto nextFrame = lastFrame;
        int scheduledLimit = 0;
        FrameClock::duration framePeriod{};
        bool background = false;
        std::uint64_t previousSnapshot = 0;

        while (!glfwWindowShouldClose(window))
        {
            glfwPollEvents();
            if (simulation->ExitRequested())
            {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
            if (glfwWindowShouldClose(window))
            {
                break;
            }
            int pixelWidth;
            int pixelHeight;
            glfwGetFramebufferSize(window, &pixelWidth, &pixelHeight);
            const bool hidden =
                pixelWidth <= 0 || pixelHeight <= 0 || glfwGetWindowAttrib(window, GLFW_ICONIFIED);
            if (hidden != background)
            {
                background = hidden;
                std::cout << (background
                                  ? "[GameLoop] minimized: simulation-worker=20Hz, rendering=off, "
                                    "monitoring/saves=active\n"
                                  : "[GameLoop] restored: rendering=on\n");
            }
            simulation->SetRunHeld(glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS
                                   || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            simulation->Configure(pixelWidth,
                                  pixelHeight,
                                  hidden,
                                  frameLimit,
                                  renderer->Post().settings,
                                  renderer->Post().Available(),
                                  renderer->FailedModelAssets());
            const int updateLimit = hidden ? 20 : frameLimit;
            const auto now = FrameClock::now();
            if (scheduledLimit != updateLimit)
            {
                scheduledLimit = updateLimit;
                framePeriod = std::chrono::duration_cast<FrameClock::duration>(
                    std::chrono::duration<double>(1.0 / scheduledLimit));
                nextFrame = lastFrame + framePeriod;
            }
            if (now < nextFrame)
            {
                WaitForFrame(timer, preciseTimer, nextFrame - now);
                continue;
            }

            if (!hidden && (pixelWidth != width || pixelHeight != height))
            {
                width = pixelWidth;
                height = pixelHeight;
                renderer->Resize(width, height);
            }

            const auto frameStart = FrameClock::now();
            lastFrame = frameStart;

            // Skip missed render slots after an overrun.
            nextFrame += framePeriod;
            if (nextFrame <= frameStart)
            {
                nextFrame = frameStart + framePeriod;
            }

            if (hidden)
            {
                // Keep AI, monitor export and autosave alive without submitting GPU work.
                continue;
            }
            Prototype::FrameInfo frame;
            const auto* snapshot = simulation->Acquire(frame);
            if (!snapshot || snapshot->width != width || snapshot->height != height)
            {
                renderer->Begin(Color(.025f, .03f, .04f));
                renderer->BeginUI();
                renderer->Text(30, 35, "세계를 불러오는 중...", Color(.9f, .8f, .6f), 1.5f);
                renderer->EndFrame();
                glfwSwapBuffers(window);
                continue;
            }
            if (frame.sequence != previousSnapshot)
            {
                profiler.RecordUpdate(frame.simulationMs, frame);
                previousSnapshot = frame.sequence;
            }

            profiler.BeginFrame();
            renderer->Replay(*snapshot);
            profiler.RenderFinished();
            glfwSwapBuffers(window);
            profiler.EndFrame(*renderer, frame);
        }

    }
} // namespace

int main()
{
    glfwSetErrorCallback(GlfwError);
    if (!glfwInit())
    {
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window =
        glfwCreateWindow(1280, 800, "The Last Ember - 2.5D Prototype", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }

    glfwSetWindowPos(window, 70, 45);
    glfwMakeContextCurrent(window);
    // The frame loop owns pacing. Avoid a second limit at buffer swap.
    glfwSwapInterval(0);

    glewExperimental = GL_TRUE;
    const GLenum result = glewInit();
    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 is required. GLEW: " << glewGetErrorString(result) << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    int width;
    int height;
    glfwGetFramebufferSize(window, &width, &height);
    renderer = std::make_unique<Renderer>(width, height);
    if (!renderer->IsInitialized())
    {
        std::cerr << "Renderer initialization failed. See shader diagnostics above.\n";
        renderer.reset();
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    profiler.Initialize(*renderer);
    profiler.RecordFrameLimit(frameLimit);

    std::cout << "The Last Ember / rendering prototype\n"
              << "WASD move | Hold Shift run | Hold Space auto aim | F auto fire | U upgrade | Q "
                 "potion | T "
                 "cleansing stone\n"
              << "E village quests/blacksmith/sanctuary | Z weapon skill | R relic | K demo death\n"
              << "NPC: C select | I inspector | J PK | Y trade | O blessing | L AI log\n"
              << "M map / click to travel | H help | G chunk grid | +/- zoom | F8 60/120 FPS\n"
              << "Esc close map/shop or exit\n"
              << "P post FX | B bloom | V vignette | N edge blur | [/] exposure | 0 reset FX\n"
              << "Progress: automatic save every 120 seconds and on normal exit.\n"
              << "Mesh files: MeshCache/ | Performance captures: Profiling/\n"
              << "[Profile] Logs every second: FPS and glDraw calls per frame "
                 "(scene + UI + post processing; last/avg/min/max).\n";
    glfwSetKeyCallback(window, KeyChanged);
    glfwSetMouseButtonCallback(window, MouseButton);
    std::string simulationError;
    try
    {
        simulation = std::make_unique<SimulationHost>(renderer->CreateRecorderConfig());
        simulation->Start();
        RunFrames(window, width, height);
    }
    catch (const std::exception& error)
    {
        simulationError = error.what();
    }
    if (simulation)
    {
        simulation->Stop();
        if (simulationError.empty())
        {
            simulationError = simulation->Error();
        }
    }
    if (!simulationError.empty())
    {
        std::cerr << "[Pipeline] simulation failed: " << simulationError << '\n';
    }
    simulation.reset();

    // Release GPU resources while their context is current.
    renderer.reset();
    glfwDestroyWindow(window);
    glfwTerminate();
    return simulationError.empty() ? 0 : 1;
}
