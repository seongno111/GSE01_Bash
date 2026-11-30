#include "stdafx.h"
#include "SimulationHost.h"
#include <Windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
    // A high-resolution wait avoids reducing a nominal 120 Hz worker to the
    // default Windows timer granularity. Stop waits at most one 20 Hz hidden tick.
    class WorkerTimer
    {
    public:

        WorkerTimer()
        {
            m_Timer = CreateWaitableTimerExW(nullptr,
                                             nullptr,
                                             CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                             TIMER_MODIFY_STATE | SYNCHRONIZE);
            if (!m_Timer)
            {
                m_Period = timeBeginPeriod(1) == TIMERR_NOERROR;
            }
        }

        ~WorkerTimer()
        {
            if (m_Timer)
            {
                CloseHandle(m_Timer);
            }
            if (m_Period)
            {
                timeEndPeriod(1);
            }
        }

        bool Wait(std::chrono::steady_clock::time_point deadline)
        {
            if (!m_Timer)
            {
                return false;
            }
            const auto remaining = deadline - std::chrono::steady_clock::now();
            if (remaining <= std::chrono::steady_clock::duration::zero())
            {
                return true;
            }
            using Ticks = std::chrono::duration<LONGLONG, std::ratio<1, 10000000>>;
            LARGE_INTEGER due{};
            due.QuadPart = -std::chrono::ceil<Ticks>(remaining).count();
            if (SetWaitableTimer(m_Timer, &due, 0, nullptr, nullptr, FALSE)
                && WaitForSingleObject(m_Timer, INFINITE) == WAIT_OBJECT_0)
            {
                return true;
            }
            CloseHandle(m_Timer);
            m_Timer = nullptr;
            m_Period = timeBeginPeriod(1) == TIMERR_NOERROR;
            std::cerr
                << "[Pipeline] High-resolution simulation wait unavailable; using 1ms timer.\n";
            return false;
        }

    private:

        HANDLE m_Timer = nullptr;
        bool m_Period = false;
    };

    double Milliseconds(std::chrono::steady_clock::duration duration)
    {
        return std::chrono::duration<double, std::milli>(duration).count();
    }
} // namespace

SimulationHost::SimulationHost(Renderer::RecorderConfig config)
    : m_Config(std::move(config))
{
    m_Controls.width = m_Config.width;
    m_Controls.height = m_Config.height;
    m_Controls.post = m_Config.post;
    m_Controls.postAvailable = m_Config.postAvailable;
    m_Inputs.reserve(256);
}

SimulationHost::~SimulationHost()
{
    Stop();
}

void SimulationHost::Start()
{
    if (m_Worker.joinable())
    {
        throw std::logic_error("Simulation worker already started");
    }
    m_Worker = std::thread(&SimulationHost::Run, this);
}

void SimulationHost::Stop()
{
    m_Stop.store(true);
    m_Wake.notify_all();
    if (m_Worker.joinable())
    {
        m_Worker.join();
    }
}

bool SimulationHost::ExitRequested() const
{
    return m_Exit.load();
}

std::string SimulationHost::Error() const
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    return m_Error;
}

void SimulationHost::SetRunHeld(bool held)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Controls.runHeld = held;
}

void SimulationHost::Configure(int width,
                               int height,
                               bool hidden,
                               int fps,
                               const PostProcessSettings& post,
                               bool available,
                               const Renderer::AssetList& failedModels)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    // Minimized Win32 windows may report a zero framebuffer. Keep world/UI extents.
    if (width > 0 && height > 0)
    {
        m_Controls.width = width;
        m_Controls.height = height;
    }
    m_Controls.hidden = hidden;
    m_Controls.fps = fps == 60 ? 60 : 120;
    m_Controls.post = post;
    m_Controls.postAvailable = available;
    m_Controls.failedModels = failedModels;
}

void SimulationHost::Enqueue(Input input)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_Inputs.size() >= 4096)
    {
        // Preserve key-up semantics: fail visibly instead of silently losing an input.
        m_Error = "Simulation input queue exceeded 4096 events";
        m_Stop.store(true);
        m_Exit.store(true);
        m_Wake.notify_all();
        return;
    }
    input.runHeld = m_Controls.runHeld;
    m_Inputs.push_back(input);
}

void SimulationHost::Key(unsigned char key, bool down)
{
    Input input;
    input.key = key;
    input.down = down;
    Enqueue(input);
}

void SimulationHost::Click(float x, float y, int width, int height)
{
    Input input;
    input.kind = Input::Kind::Click;
    input.x = x;
    input.y = y;
    input.width = width;
    input.height = height;
    Enqueue(input);
}

void SimulationHost::Escape()
{
    Input input;
    input.kind = Input::Kind::Escape;
    Enqueue(input);
}

void SimulationHost::ApplyInputs(Prototype& game,
                                 const Controls& controls,
                                 const std::vector<Input>& inputs)
{
    game.SetViewport(controls.width, controls.height);
    for (const auto& input : inputs)
    {
        game.SetRunHeld(input.runHeld);
        switch (input.kind)
        {
        case Input::Kind::Key:
            game.Key(input.key, input.down);
            break;
        case Input::Kind::Click:
            if (input.width == controls.width && input.height == controls.height)
            {
                game.Click(input.x, input.y);
            }
            break;
        case Input::Kind::Escape:
            if (!game.CloseWorldMap() && !game.CloseWeaponShop() && !game.CloseQuestBoard())
            {
                m_Exit.store(true);
            }
            break;
        }
    }
    game.SetRunHeld(controls.runHeld);
}

const Renderer::Snapshot* SimulationHost::Acquire(Prototype::FrameInfo& info)
{
    const auto start = Clock::now();
    const Renderer::Snapshot* result = nullptr;
    Clock::time_point capturedAt;
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        int latest = -1;
        for (int i = 0; i < int(m_Slots.size()); ++i)
        {
            if (m_Slots[i].state == State::Ready
                && (latest < 0 || m_Slots[i].info.sequence > m_Slots[latest].info.sequence))
            {
                latest = i;
            }
        }
        if (latest >= 0)
        {
            if (m_Reading >= 0)
            {
                m_Slots[m_Reading].state = State::Free;
            }
            for (int i = 0; i < int(m_Slots.size()); ++i)
            {
                if (i != latest && m_Slots[i].state == State::Ready)
                {
                    m_Slots[i].state = State::Free;
                    ++m_Replaced;
                }
            }
            m_Reading = latest;
            m_Slots[latest].state = State::Reading;
        }
        else if (m_Reading >= 0)
        {
            ++m_Repeated;
        }
        if (m_Reading >= 0)
        {
            const auto& slot = m_Slots[m_Reading];
            info = slot.info;
            info.replaced = m_Replaced;
            info.repeated = m_Repeated;
            capturedAt = slot.capturedAt;
            result = &slot.render;
        }
    }
    info.acquireMs = Milliseconds(Clock::now() - start);
    info.ageMs = result ? Milliseconds(Clock::now() - capturedAt) : 0;
    return result;
}

void SimulationHost::Run()
{
    std::unique_ptr<Prototype> game;
    try
    {
        WorkerTimer timer;
        Renderer recorder(m_Config);
        game = std::make_unique<Prototype>();
        game->SetViewport(m_Config.width, m_Config.height);
        game->Update(0);
        auto last = Clock::now();
        auto deadline = last;
        auto captureDeadline = last;
        bool wasHidden = false;
        int previousFps = 120;
        std::vector<Input> inputs;
        inputs.reserve(256);
        std::cout << "[Pipeline] simulation=worker target=120Hz hidden=20Hz "
                     "OpenGL=main slots=3 inputCapacity=4096\n";
        while (!m_Stop.load() && !m_Exit.load())
        {
            const bool waited = timer.Wait(deadline);
            Controls controls;
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                if (!waited)
                {
                    m_Wake.wait_until(lock,
                                      deadline,
                                      [this]()
                                      {
                                          return m_Stop.load();
                                      });
                }
                if (m_Stop.load())
                {
                    break;
                }
                controls = m_Controls;
                inputs.clear();
                inputs.swap(m_Inputs);
            }
            const auto workStart = Clock::now();
            recorder.RecorderPresentation(controls.width,
                                          controls.height,
                                          controls.post,
                                          controls.postAvailable,
                                          controls.failedModels);
            ApplyInputs(*game, controls, inputs);
            if (m_Exit.load())
            {
                break;
            }
            const auto tickStart = Clock::now();
            const double interval = Milliseconds(tickStart - last);
            last = tickStart;
            game->Update((std::min)(.05f, float(interval / 1000)));
            const auto updated = Clock::now();
            if (controls.hidden != wasHidden || controls.fps != previousFps)
            {
                captureDeadline = updated;
                wasHidden = controls.hidden;
                previousFps = controls.fps;
            }
            if (!controls.hidden && updated >= captureDeadline)
            {
                int writing = -1;
                {
                    std::lock_guard<std::mutex> lock(m_Mutex);
                    for (int i = 0; i < int(m_Slots.size()); ++i)
                    {
                        if (m_Slots[i].state == State::Free)
                        {
                            writing = i;
                            break;
                        }
                        if (m_Slots[i].state == State::Ready
                            && (writing < 0
                                || m_Slots[i].info.sequence < m_Slots[writing].info.sequence))
                        {
                            writing = i;
                        }
                    }
                    if (writing < 0)
                    {
                        throw std::logic_error("No writable snapshot slot");
                    }
                    if (m_Slots[writing].state == State::Ready)
                    {
                        ++m_Replaced;
                    }
                    m_Slots[writing].state = State::Writing;
                }
                auto& slot = m_Slots[writing];
                recorder.StartSnapshot(slot.render);
                game->Draw(recorder);
                recorder.FinishSnapshot();
                slot.info = game->FrameInformation();
                slot.info.sequence = ++m_Sequence;
                slot.info.simulationMs = Milliseconds(updated - workStart);
                slot.info.simulationIntervalMs = interval;
                slot.info.commands = slot.render.commands.size();
                slot.info.snapshotBytes = slot.render.OwnedBytes();
                slot.info.preparationMs = Milliseconds(Clock::now() - updated);
                slot.capturedAt = updated;
                const auto publishStart = Clock::now();
                {
                    std::lock_guard<std::mutex> lock(m_Mutex);
                    slot.info.publishMs = Milliseconds(Clock::now() - publishStart);
                    slot.state = State::Ready;
                }
                captureDeadline += std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>(1.0 / controls.fps));
                if (captureDeadline < Clock::now())
                {
                    captureDeadline = Clock::now();
                }
            }
            deadline += std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(1.0 / (controls.hidden ? 20 : controls.fps)));
            if (deadline < Clock::now())
            {
                deadline = Clock::now();
            }
        }
        Controls finalControls;
        bool drain = false;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            drain = m_Error.empty();
            finalControls = m_Controls;
            inputs.clear();
            inputs.swap(m_Inputs);
        }
        if (drain)
        {
            // Apply commands already accepted before the window closed, then save on this owner.
            ApplyInputs(*game, finalControls, inputs);
        }
        game->SaveOnExit();
        game.reset();
    }
    catch (const std::exception& error)
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Error = error.what();
        }
        m_Exit.store(true);
        // A failed publication must not let an exception escape std::thread.
        if (game)
        {
            try
            {
                game->SaveOnExit();
            }
            catch (...)
            {
            }
            game.reset();
        }
    }
    catch (...)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Error = "Unknown simulation worker failure";
        m_Exit.store(true);
    }
}
