#pragma once
#include "Prototype.h"
#include <array>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

// Single owner of the mutable world. Main only sends inputs and leases immutable frames.
class SimulationHost
{
public:

    explicit SimulationHost(Renderer::RecorderConfig config);
    ~SimulationHost();
    SimulationHost(const SimulationHost&) = delete;
    SimulationHost& operator=(const SimulationHost&) = delete;
    void Start();
    void Stop();
    void SetRunHeld(bool held);
    void Configure(int width,
                   int height,
                   bool hidden,
                   int fps,
                   const PostProcessSettings& post,
                   bool postAvailable,
                   const Renderer::AssetList& failedModels);
    void Key(unsigned char key, bool down);
    void Click(float x, float y, int width, int height);
    void Escape();
    // The returned frame stays read-only and alive until the next Acquire or destruction.
    const Renderer::Snapshot* Acquire(Prototype::FrameInfo& info);
    bool ExitRequested() const;
    std::string Error() const;

private:

    using Clock = std::chrono::steady_clock;
    enum class State
    {
        Free,
        Writing,
        Ready,
        Reading
    };

    struct Slot
    {
        State state = State::Free;
        Renderer::Snapshot render;
        Prototype::FrameInfo info;
        Clock::time_point capturedAt{};
    };

    struct Controls
    {
        int width = 1;
        int height = 1;
        int fps = 120;
        bool hidden = false;
        bool runHeld = false;
        bool postAvailable = false;
        PostProcessSettings post;
        Renderer::AssetList failedModels;
    };

    struct Input
    {
        enum class Kind
        {
            Key,
            Click,
            Escape
        } kind = Kind::Key;
        unsigned char key = 0;
        bool down = false;
        bool runHeld = false;
        float x = 0;
        float y = 0;
        int width = 0;
        int height = 0;
    };

    void Enqueue(Input input);
    void ApplyInputs(Prototype& game, const Controls& controls, const std::vector<Input>& inputs);
    void Run();
    Renderer::RecorderConfig m_Config;
    mutable std::mutex m_Mutex;
    std::condition_variable m_Wake;
    std::array<Slot, 3> m_Slots;
    Controls m_Controls;
    std::vector<Input> m_Inputs;
    std::thread m_Worker;
    std::atomic<bool> m_Stop{false};
    std::atomic<bool> m_Exit{false};
    int m_Reading = -1;
    std::uint64_t m_Sequence = 0;
    std::uint64_t m_Replaced = 0;
    std::uint64_t m_Repeated = 0;
    std::string m_Error;
};
