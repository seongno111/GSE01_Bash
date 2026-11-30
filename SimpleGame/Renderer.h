#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <unordered_map>
#include <cstdint>
#include <cstddef>
#include <array>
#include <filesystem>
#include "Dependencies/glew.h"
#include "PostProcessing.h"
#include "UnitAnimation.h"
#include "ModelLibrary.h"
#include "FireVfx.h"

struct Point
{
    float x;
    float y;
};

struct ModelGroundMask
{
    std::array<std::uint32_t, 2> hidden{};
    Point offset{0, 0};
};

struct Color
{
    float r;
    float g;
    float b;
    float a;
    float intensity = 1;

    Color(float red = 1, float green = 1, float blue = 1, float alpha = 1)
        : r(red),
          g(green),
          b(blue),
          a(alpha)
    {
    }

    Color Shade(float factor) const
    {
        return Color(r * factor, g * factor, b * factor, a);
    }

    // RGB is authored in sRGB; intensity multiplies it after linearization.
    Color Radiance(float value) const
    {
        Color result = *this;
        result.intensity = value;
        return result;
    }
};

// Pixel coordinates, top-left origin. Submission order defines painter ordering.
class Renderer
{
public:

    Renderer(int width, int height);
    struct RecorderConfig;
    struct Snapshot;
    explicit Renderer(const RecorderConfig& config);
    RecorderConfig CreateRecorderConfig();
    void StartSnapshot(Snapshot& snapshot);
    void FinishSnapshot();
    void Replay(const Snapshot& snapshot);
    using AssetList = std::vector<std::shared_ptr<const Models::Asset>>;
    void RecorderPresentation(int width,
                              int height,
                              const PostProcessSettings& post,
                              bool available,
                              const AssetList& failedModels);

    const AssetList& FailedModelAssets() const
    {
        return m_FailedModelAssets;
    }
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return m_Recording
               || (m_Program && m_VBO && m_VAO && m_Atlas && m_InstanceBuffer && m_InstanceTexture
                   && m_MaxInstances > 0 && m_AtlasCapacity > 0);
    }

    void Resize(int width, int height);
    void Begin(Color background);
    // Submit queued instances in painter order. BeginUI flushes automatically
    // before post processing; EndFrame flushes UI and closes the GPU sample.
    void Flush();
    void BeginUI();
    void EndFrame();

    std::uint64_t DrawCalls() const
    {
        return m_DrawCalls + m_Post.DrawCalls();
    }

    struct FrameStats
    {
        std::uint64_t batches = 0;
        std::uint64_t instances = 0;
        std::uint64_t triangles = 0;
        std::uint64_t meshBuilds = 0;
        std::uint64_t modelDraws = 0;
        std::uint64_t modelUploads = 0;
        std::uint64_t modelPoseBytes = 0;
        std::uint64_t vfxInstances = 0;
        std::uint64_t vfxDraws = 0;
        std::uint64_t vfxDropped = 0;
        std::uint64_t diskLoads = 0;
        std::uint64_t geometryBytes = 0;
        std::uint64_t instanceBytes = 0;
        std::uint64_t capacityFlushes = 0;
        std::uint64_t atlasRepacks = 0;
        std::uint64_t cacheEvictions = 0;
        std::uint64_t diskRejects = 0;
        std::uint64_t diskWrites = 0;
        std::uint64_t diskWriteSkips = 0;
        std::uint64_t worldDraws = 0;
        std::uint64_t uiDraws = 0;
        std::uint64_t bufferOrphans = 0;
        std::uint64_t streamCapacityBytes = 0;
        std::uint64_t gpuSampleAge = 0;
        double gpuWorldMs = -1;
        double gpuPostMs = -1;
        double gpuUiMs = -1;
        double diskReadMs = 0;
        double diskWriteMs = 0;
        double meshBuildMs = 0;
        double geometryUploadMs = 0;
        double batchSubmitMs = 0;
    };

    bool GpuTimingAvailable() const
    {
        return m_GpuTimingAvailable;
    }

    const FrameStats& Stats() const
    {
        return m_Stats;
    }

    size_t CachedMeshBytes() const
    {
        return m_CacheBytes;
    }

    // Translates a logical screen-space actor, including cached glyph meshes.
    class ScopedTranslation
    {
    public:

        ScopedTranslation(Renderer& renderer, Point offset);
        ~ScopedTranslation();
        ScopedTranslation(const ScopedTranslation&) = delete;
        ScopedTranslation& operator=(const ScopedTranslation&) = delete;

    private:

        Renderer& m_Renderer;
        Point m_Previous;
    };

    // The builder only submits geometry in the supplied coordinates and runs
    // only on both memory and disk cache misses. Nested builders become part
    // of their parent's mesh. GPU geometry is shared by all queued instances.
    // Position/scale/tint are instance properties and must not be part of the key.
    // Include every baked shape/color/state variant in the key; do not animate
    // or mutate game state inside a builder. Invalidate after changing geometry.
    void DrawCachedMesh(const std::string& key,
                        Point position,
                        float scale,
                        const std::function<void()>& builder,
                        Color tint = Color());
    void InvalidateMesh(const std::string& key);
    // Atlas cells are indexed left-to-right, then top-to-bottom. The visible
    // alpha bounds determine the aspect ratio; feet is the bottom-center anchor.
    // Returns false when unavailable so callers can retain procedural fallbacks.
    bool DrawSprite(unsigned sprite, Point feet, float height, Color tint = Color());
    // Unit rigs keep one body scale and a grounded pivot across all poses.
    // Facing changes only the shared quad transform, never geometry or pixels.
    bool DrawUnitSprite(unsigned sprite,
                        Point feet,
                        float height,
                        const UnitSpritePose& pose,
                        Color tint = Color());
    size_t CachedMeshCount() const;
    size_t MeshCacheHits() const;
    size_t MeshCacheMisses() const;
    bool DrawModel(const Models::ModelInstance& model,
                   const Models::Pose* pose,
                   Point feet,
                   float scale,
                   float yaw = 0,
                   bool character = true,
                   Color tint = Color(),
                   const ModelGroundMask* groundMask = nullptr);

    PostProcessing& Post()
    {
        return m_Post;
    }

    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float width, float height, Color color);
    void Line(Point a, Point b, float width, Color color);
    void Ellipse(Point center, float rx, float ry, Color color, int segments = 24);
    void Glow(Point center, float rx, float ry, Color color);
    void DrawFireVfx(const std::vector<FireVfxInstance>& instances, std::uint64_t dropped);
    void Text(float x, float y, const std::string& text, Color color, float scale = 2);
    float TextWidth(const std::string& text, float scale = 2);

    int Width() const
    {
        return m_Width;
    }

    int Height() const
    {
        return m_Height;
    }

private:

    struct FontCache;
    std::unique_ptr<FontCache> m_Font;
    struct ModelState;
    std::shared_ptr<ModelState> m_Models;
    void InitializeModelRenderer();
    struct FireVfxState;
    std::shared_ptr<FireVfxState> m_FireVfx;
    void InitializeFireVfx();

    struct Vertex
    {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
        float intensity;
        float padding = 0;
    };

    void VertexAt(Point p, Color c);
    const std::vector<Point>& UnitCircle(int segments);
    void TrimMeshCache();

    struct CachedMesh
    {
        std::string key;
        std::uint64_t revision = 0;
        std::vector<Vertex> vertices;
        GLuint first = 0;
    };

    struct Transform
    {
        Point xAxis{1, 0};
        Point yAxis{0, 1};
        Point position{0, 0};
    };

    struct Instance
    {
        float axes[4];
        float placement[4];
        float tint[4];
        float uv[4];
        float emission[4];
    };

    struct SpriteRegion
    {
        std::array<float, 4> uv{};
        std::array<float, 4> emission{};
        float aspect = 0;
        float heightScale = 1;
        Point anchor{0.5f, 1};
        unsigned index = 0;
    };

    enum class RigPartId : size_t
    {
        Chest,
        Pelvis,
        FarArm,
        FarThigh,
        FarShin,
        NearThigh,
        NearShin,
        NearArm,
        Count
    };

    struct RigPart
    {
        SpriteRegion region;
        // Joint locations in the cropped region's normalized coordinates.
        Point start{0.5f, 0};
        Point end{0.5f, 1};
        float boneLength = 0;
    };

    struct UnitRig
    {
        std::array<RigPart, static_cast<size_t>(RigPartId::Count)> parts{};
        bool ready = false;
    };

    struct TriangleInstance
    {
        GLuint first;
        GLuint instance;
    };

    std::shared_ptr<CachedMesh> GetMesh(const std::string& key,
                                        Point position,
                                        float scale,
                                        const std::function<void()>& builder,
                                        const CachedMesh* imported = nullptr);
    void Submit(const CachedMesh& mesh,
                const Transform& transform,
                Color tint,
                const SpriteRegion* sprite = nullptr);
    void DrawPrimitive(const std::string& key,
                       const Transform& transform,
                       Color tint,
                       const std::function<void()>& builder);
    void InitializeMeshCache();
    void InitializeSpriteAtlas();
    bool
    DrawUnitRig(unsigned sprite, Point feet, float height, const UnitSpritePose& pose, Color tint);
    bool DrawSpriteRegion(const SpriteRegion& region,
                          Point feet,
                          float height,
                          bool facingLeft,
                          Color tint);
    bool LoadMeshFile(const std::string& key, std::vector<Vertex>& vertices);
    void SaveMeshFile(const std::string& key, const std::vector<Vertex>& vertices);
    void UploadMesh(CachedMesh& mesh);
    void RepackAtlas();
    std::filesystem::path MeshPath(const std::string& key) const;

    struct CacheEntry
    {
        std::shared_ptr<CachedMesh> mesh;
        std::uint64_t lastUsed = 0;
    };

    std::unordered_map<std::string, CacheEntry> m_MeshCache;
    std::unordered_map<int, std::vector<Point>> m_CircleCache;
    std::vector<Instance> m_Instances;
    std::vector<TriangleInstance> m_Triangles;
    std::vector<Vertex> m_CapturedVertices;
    bool m_Capturing = false;
    Point m_Translation{0, 0};
    std::uint64_t m_CacheFrame = 0;
    size_t m_CacheBytes = 0;
    size_t m_DiskBytes = 0;
    size_t m_CacheHits = 0;
    size_t m_CacheMisses = 0;
    std::uint64_t m_DrawCalls = 0;
    FrameStats m_Stats;
    std::filesystem::path m_CacheDirectory;
    bool m_DiskCacheEnabled = false;
    bool m_DiskWarning = false;
    GLuint m_Atlas = 0;
    GLuint m_SpriteAtlas = 0;
    std::array<SpriteRegion, 16> m_SpriteRegions{};
    std::array<UnitRig, 10> m_UnitRigs{};
    size_t m_AtlasUsed = 0;
    size_t m_AtlasCapacity = 0;
    int m_AtlasSide = 0;

    struct GpuSample
    {
        std::array<GLuint, 4> queries{};
        std::uint64_t frame = 0;
        bool pending = false;
    };

    void BeginGpuSample();
    std::array<GpuSample, 4> m_GpuSamples{};
    bool m_GpuTimingAvailable = false;
    int m_ActiveGpuSample = -1;
    size_t m_InstanceCapacity = 0;
    size_t m_TriangleCapacity = 0;
    GLuint m_InstanceBuffer = 0;
    GLuint m_InstanceTexture = 0;
    size_t m_MaxInstances = 0;
    PostProcessing m_Post;
    bool m_LinearScene = false;
    bool m_DrawingUI = false;
    GLuint m_Program = 0;
    GLuint m_VBO = 0;
    GLuint m_VAO = 0;
    GLint m_Viewport = -1;
    GLint m_ColorSpace = -1;
    int m_Width = 1;
    int m_Height = 1;
    bool m_Recording = false;
    bool m_RecordingSprites = false;
    bool m_RecordingModels = false;
    bool m_ReplayingSnapshot = false;
    Snapshot* m_Snapshot = nullptr;
    std::uint64_t m_LastSnapshot = 0;
    FrameStats m_RecordTotals;
    FrameStats m_LastPreparation;
    AssetList m_FailedModelAssets;
    bool RecordModel(const Models::ModelInstance& model,
                     const Models::Pose* pose,
                     Point feet,
                     float scale,
                     float yaw,
                     bool character,
                     Color tint,
                     const ModelGroundMask* groundMask);
};

// Plain CPU metadata copied before starting the simulation. No GL handles cross ownership.
struct Renderer::RecorderConfig
{
    int width = 1;
    int height = 1;
    size_t atlasCapacity = 0;
    std::filesystem::path cacheDirectory;
    size_t diskBytes = 0;
    bool diskCache = false;
    bool sprites = false;
    bool models = false;
    bool postAvailable = false;
    PostProcessSettings post;
    std::array<SpriteRegion, 16> regions{};
    std::array<UnitRig, 10> rigs{};
};

// Owned frame data. Builders run immediately on the simulation thread; no callbacks,
// Actor pointers, AnimationPlayer references or GPU resources are stored in this packet.
struct Renderer::Snapshot
{
    enum class Kind
    {
        Mesh,
        Model,
        FireVfx,
        BeginUI,
        Flush
    };

    struct Command
    {
        Kind kind;
        size_t index = 0;
    };

    struct MeshDraw
    {
        std::shared_ptr<const CachedMesh> mesh;
        Transform transform;
        Color tint;
        SpriteRegion sprite;
        bool hasSprite = false;
    };

    struct ModelDraw
    {
        Models::ModelInstance model;
        Models::Pose pose;
        Point feet{};
        float scale = 1;
        float yaw = 0;
        Color tint;
        ModelGroundMask mask;
        bool hasPose = false;
        bool hasMask = false;
        bool character = true;
    };

    Color background;
    int width = 1;
    int height = 1;
    std::uint64_t generation = 0;
    std::vector<Command> commands;
    std::vector<MeshDraw> meshes;
    // Retain pose vector capacity across reuse of each mailbox slot.
    std::vector<ModelDraw> models;
    size_t modelCount = 0;
    std::vector<FireVfxInstance> vfx;
    std::uint64_t vfxDropped = 0;
    FrameStats preparation;
    void Add(Kind kind, size_t index = 0);
    size_t OwnedBytes() const;
};
