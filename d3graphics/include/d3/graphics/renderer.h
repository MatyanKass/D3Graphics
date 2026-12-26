// Real-time renderer v0.1: physical sky, sun with physical penumbra, window area light,
// interreflection estimate, PBR, auto exposure, AgX. One scene, fixed passes.
#pragma once

#include <array>
#include <functional>
#include <future>
#include <string>
#include <vector>

#include "d3/core/atmosphere.h"
#include "d3/graphics/indirect_volume.h"
#include "d3/graphics/scene.h"
#include "d3/graphics/vk_context.h"

namespace d3::gfx {

struct Camera {
    vec3 pos{2.0f, 1.6f, 0.6f};
    float yaw = 0.0f;    // radians, 0 = looking towards +Z (south)
    float pitch = 0.0f;  // radians
    float fovY = 70.0f * kDegToRad;
    vec3 up{0.0f, 1.0f, 0.0f};  // must not be parallel to forward()
    vec3 forward() const {
        return normalize(vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)));
    }
};

struct RenderSettings {
    // Quality
    float renderScale = 1.0f;     // fraction of the output resolution
    int shadowResolution = 2048;
    int shadowSamples = 12;       // PCF taps (<= 16)
    bool shadows = true;
    bool water = true;            // draw the scene's water and its drops
    bool compactFrame = false;    // lit frame in 4 bytes a pixel (11, 11, 10 bit float, dithered) in place of 8; not with ray tracing
    bool half = false;            // TAA, glow and parts of the opaque shader in 16 bit arithmetic, where the device can (halfAvailable())
    bool passTimes = false;       // measure every pass (FrameStats::passMs): some 20 timestamps, all between render passes
    int skySteps = 20;
    bool ao = true;               // screen-space ambient occlusion
    float aoRadius = 0.3f;       // metres
    float aoPower = 1.0f;
    int aoSamples = 10;
    bool aoFullRes = true;        // full-resolution AO (fine creases); half on weak GPUs
    bool taa = true;              // temporal anti-aliasing
    bool gi = true;               // one-bounce sunlight from a reflective shadow map
    float giRadius = 2.0f;        // gather radius, m
    int giSamples = 48;
    float giStrength = 1.0f;
    bool ssr = true;              // screen-space reflections (glossy floor, glass at night)
    bool planarReflection = true; // the room mirrored in the window glass
    int ssrSteps = 32;
    bool lampShadows = true;      // soft shadows from the ceiling lamp
    int lampShadowResolution = 1024;
    bool pileDetail = true;       // real strands on rugs near the camera
    float pileRadius = 1.0f;      // detail radius, m
    float pileDensity = 1.0f;     // strand density multiplier
    bool bloom = true;            // glow around bright lights (camera lens / eye scattering)
    float bloomStrength = 0.04f;  // fraction of the image energy scattered into the glow
    // Camera / grading
    int exposureMode = 0;         // 0 auto, 1 manual
    float manualEV100 = 10.0f;
    float evCompensation = 0.0f;
    bool autoWhiteBalance = true;     // like a phone camera: neutralise the light's colour cast
    float whiteBalanceStrength = 0.85f; // partial: evenings under a lamp stay a little warm
    float saturation = 1.0f;
    float contrast = 1.0f;
    float dither = 1.0f;
    // World
    float latitude = 55.75f;
    float dayOfYear = 300.0f;
    double timeOfDayHours = 14.0;
    float aerosol = 10.0f;        // air clarity (1 = pristine)
    int lampMode = 0;             // 0 auto (on at dusk), 1 on, 2 off
    // Compass direction the room's window faces (0 N, 90 E, 180 S, 270 W). The room's
    // +Z axis points out of the window; the sun is rotated into that frame.
    float windowFacingDeg = 90.0f;
    // Solid glass without ray tracing (used whenever ray tracing is not): it bends the picture at both
    // surfaces from a picture of its back faces. 0 flat blended glass (no bending), 1 phones, 2 high
    // (second layer, colour fringes, reflection inside the glass), 3 ultra (more steps).
    int glassQuality = 2;
    int glassProbeSize = 128;     // cube of the surroundings for rays that leave the screen, texels per side
    int glassProbeInterval = 1;   // one of its six faces is redrawn every N frames
    // Indirect light from the volume given to Renderer::setIndirectVolume, in place of the uniform
    // estimate, the window polygon and the one-bounce sun. No effect without a volume.
    bool flux = true;
    // Hardware ray tracing (an option: raster is used when it is off or the GPU lacks it).
    // Glass and water become ray traced (Snell, exact Fresnel, absorption, dispersion);
    // optionally the sun shadows too.
    bool rayTracing = false;
    bool rtShadows = true;        // RT sun shadows instead of the shadow map (PCSS)
    int rtDispersion = 1;         // 0 off, 1 differential (first-order R/B from the green path, no extra rays), 2 three paths
    int rtMaxBounces = 16;        // interfaces followed along the transmitted path; below about 12 a water tank shows wrong light
    int rtBackend = 0;            // 0 auto, 1 ray query (compute), 2 ray tracing pipeline, 3 none
};

// What the time of the graphics card goes to, in the order of the frame. A pass is charged with the time from the end of the
// one before it to its own end, so that all of them add up to the whole frame.
enum class GpuPass : int {
    RtBuild, SunShadow, OtherMaps, SkyTable, Depth, GlassFaces, GlassCube, RtShadow, Ao, Opaque, SceneCopy, Glass, RtGlass, Water, Taa,
    Exposure, Bloom, Post, ImageWait, Rest, Count
};
constexpr int kGpuPasses = int(GpuPass::Count);

struct FrameStats {
    float ev100 = 0;
    vec3 sunDir;
    float sunElevationDeg = 0;
    float interiorIndirectLux = 0;
    bool lampOn = false;
    // GPU time of a recent frame (timestamp queries; 0 when unsupported), ms
    float gpuMs = 0;  // without the wait for the image of the screen (GpuPass::ImageWait)
    float passMs[kGpuPasses] = {};  // its parts, only with RenderSettings::passTimes
    float rtMs = 0;               // part of gpuMs spent in RT work (AS builds + RT passes)
    float rtAsMs = 0, rtShadowMs = 0, rtTransMs = 0;  // its parts: AS builds, shadow pass, glass/water pass
    // Screen-space glass: its back faces, its surroundings cube, the glass and water layers with their copies
    float glassFacesMs = 0, glassProbeMs = 0, glassDrawMs = 0;
    bool fluxActive = false;      // indirect light came from the volume
    float fluxCpuMs = 0;          // CPU time of its update and upload
    bool rtActive = false;        // RT was used in the frame being recorded
};

class Renderer {
public:
    static constexpr int kFramesInFlight = 2;

    bool init(Context& ctx, const Scene& scene, VkFormat outputFormat, VkImageLayout outputFinalLayout);
    void shutdown();

    // Logical (unrotated) output size; internal targets follow renderScale.
    void resize(uint32_t width, uint32_t height, float renderScale, bool aoFullRes = true);
    // Output images (swapchain or offscreen). physW/physH are the image sizes;
    // transform 0..3 = rotation applied for Android pre-rotation.
    // hidden: index of the one that is never presented (Swapchain::setHidden), -1: none.
    void setOutputs(const std::vector<VkImageView>& views, uint32_t physW, uint32_t physH, int transform, int hidden = -1);

    VkRenderPass finalRenderPass() const { return finalPass_; }

    // Records the whole frame. `ui` is called inside the final render pass.
    void record(VkCommandBuffer cmd, uint32_t frameSlot, uint32_t outputIndex, const Camera& cam,
                const RenderSettings& s, float dt, const std::function<void(VkCommandBuffer)>& ui);

    const FrameStats& stats() const { return stats_; }
    // Reads back the exposure state written by the GPU in earlier frames (for the HUD).
    float lastEV100() const;
    // After a cut of the camera: nothing is taken over from the frames before.
    // The last pass, which alone touches the output, goes into this command buffer instead of the one given to record():
    // submitted on its own, only it has to wait for the image of the screen. Null (the default): all in one.
    void setOutputCommands(VkCommandBuffer cmd) { outputCmd_ = cmd; }
    void resetHistory() { historyValid_ = probeValid_ = false; }
    // Scene::draws may change between frames without a call: moved (`model`), removed, or added from geometry and materials
    // that the renderer already has. With ray tracing on, the frames after that are drawn without it until this call.
    // Call it after a change of vertices, indices or materials: the next record() waits for the GPU, uploads them whole and
    // rebuilds what depends on them, so expect a hitch. Textures, piles and water bodies are only read by init().
    void sceneChanged() { sceneDirty_ = true; }
    // On: record() waits for the special pipelines, so that every run draws the same frame with the same ones.
    void setWaitForPipelines(bool on) { waitForPipelines_ = on; }
    bool waitsForPipelines() const { return waitForPipelines_; }
    // For measuring tools. Set before setOutputs(): depth pictures can then be copied out after record():
    // 32-bit floats, reverse-Z (0 = none), renderWidth() * renderHeight(); first the opaque scene, then the nearest solid
    // glass (0 everywhere when no glass was drawn).
    void setDepthCapture(bool on) { depthCapture_ = on; }
    void captureDepth(VkCommandBuffer cmd, VkBuffer dst);
    uint32_t renderWidth() const { return renderW_; }
    uint32_t renderHeight() const { return renderH_; }
    // Water surface heights for Scene::waters[0]: nx * nz depths above the bottom, m.
    void updateWater(const float* depth, size_t count);
    // Droplets in flight: count * (x, y, z, radius) in the water body's local space.
    static constexpr size_t kMaxDroplets = 3000;
    void updateDroplets(const float* xyzr, size_t count);

    // Source of indirect light, null: none. It must outlive its use here. `update` is called while recording.
    void setIndirectVolume(IndirectVolume* v);

    // Ray tracing: available when the device has it and the RT resources were created.
    bool rtAvailable() const { return rtReady_; }
    bool halfAvailable() const;
    // Backend used by the last recorded frame: "query", "pipeline" or "off".
    const char* rtBackendName() const;
    // Why RT is unavailable (empty when available).
    const char* rtUnavailableReason() const { return rtReason_.c_str(); }

private:
    bool sceneDirty_ = false;
    bool depthCapture_ = false, glassShown_ = false;  // glassShown_: solid glass was drawn in the last frame
    VkRect2D glassCleared_{};                         // the part of the glass pictures that holds this frame
    Context* ctx_ = nullptr;
    const Scene* scene_ = nullptr;
    VkFormat outFormat_ = VK_FORMAT_B8G8R8A8_UNORM;
    VkImageLayout outFinalLayout_ = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkFormat depthFormat_ = VK_FORMAT_D32_SFLOAT;
    VkFormat hdrFormat_ = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkFormat sceneFormat_ = VK_FORMAT_R16G16B16A16_SFLOAT;  // of the lit frame, its copy and the glow
    bool compactOk_ = false, compactMips_ = false;  // supported; also for frosted glass, which needs smaller copies
    VkRenderPass otherPasses_[4] = {};  // for the format that is not in use, see swapScenePipelines()
    VkPipeline otherPipes_[20] = {};
    // The opaque shader compiled for what a frame has at all (sun shadow, reflections, lamp ...). Made on a thread; until
    // one is ready the general pipeline draws the same picture.
    struct OpaqueSet {
        uint32_t key = 0;
        VkPipeline pipe[2] = {};  // one-sided, two-sided
    };
    std::vector<OpaqueSet> opaqueSets_;
    std::future<OpaqueSet> opaqueComing_;
    bool waitForPipelines_ = false;
    OpaqueSet makeOpaque(uint32_t key, VkRenderPass pass) const;
    const VkPipeline* opaqueFor(uint32_t key);  // null: not ready
    void createScenePipelines();
    void swapScenePipelines();
    bool sizeDirty_ = false;

    // Geometry and materials
    Buffer vbo_, ibo_, materials_;
    // Per frame
    std::array<Buffer, kFramesInFlight> ubo_{};
    std::array<VkDescriptorSet, kFramesInFlight> globalSet_{};
    VkDescriptorSet hdrSet_ = VK_NULL_HANDLE;
    Buffer exposure_;

    // Images
    Image shadow_, skyLut_, multiScatter_, hdr_, depth_, ao_;
    uint32_t aoW_ = 0, aoH_ = 0;
    bool aoFull_ = true;
    VkRenderPass prepass_ = VK_NULL_HANDLE, aoPass_ = VK_NULL_HANDLE;
    VkFramebuffer prepassFb_ = VK_NULL_HANDLE, aoFb_ = VK_NULL_HANDLE;
    VkPipeline prepassPipe_ = VK_NULL_HANDLE, aoPipe_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout screenLayout_ = VK_NULL_HANDLE;
    VkDescriptorSet screenSet_ = VK_NULL_HANDLE, screenSetB_ = VK_NULL_HANDLE;  // prev colour = taa_[0] / taa_[1]
    // Reflective shadow map + one-bounce gather
    static constexpr uint32_t kRsmRes = 512;
    Image rsmFlux_, rsmNormal_, rsmDepth_, gi_, giRaw_;
    VkFramebuffer giRawFb_ = VK_NULL_HANDLE;
    VkDescriptorSet giBlurSet_ = VK_NULL_HANDLE;
    VkPipeline giBlurPipe_ = VK_NULL_HANDLE;
    uint32_t giW_ = 0, giH_ = 0;
    VkRenderPass rsmPass_ = VK_NULL_HANDLE, giPass_ = VK_NULL_HANDLE;
    VkFramebuffer rsmFb_ = VK_NULL_HANDLE, giFb_ = VK_NULL_HANDLE;
    VkPipeline rsmPipe_ = VK_NULL_HANDLE, giPipe_ = VK_NULL_HANDLE;
    // TAA
    Image taa_[2];
    VkRenderPass taaPass_ = VK_NULL_HANDLE;
    VkFramebuffer taaFb_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkPipeline taaPipe_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout taaLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout taaPipeLayout_ = VK_NULL_HANDLE;
    VkDescriptorSet taaSets_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDescriptorSet postSets_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    int taaCur_ = 0;
    // Procedural texture arrays (albedo+roughness sRGB, normal) and their sampler
    VkImage texArr_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkImageView texView_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VmaAllocation texAlloc_[2] = {nullptr, nullptr};
    VkSampler texSampler_ = VK_NULL_HANDLE;
    VkPipeline opaque2Pipe_ = VK_NULL_HANDLE, prepass2Pipe_ = VK_NULL_HANDLE;
    VkPipeline strandPrepassPipe_ = VK_NULL_HANDLE, strandPipe_ = VK_NULL_HANDLE;
    Image lampShadow_;
    VkFramebuffer lampShadowFb_ = VK_NULL_HANDLE;
    VkPipeline lampShadowPipe_ = VK_NULL_HANDLE;
    VkPipeline prepassMaskedPipe_ = VK_NULL_HANDLE, shadowMaskedPipe_ = VK_NULL_HANDLE;
    Image refl_, reflDepth_;
    VkRenderPass reflPass_ = VK_NULL_HANDLE;
    VkFramebuffer reflFb_ = VK_NULL_HANDLE;
    VkPipeline reflPipe_ = VK_NULL_HANDLE;
    uint32_t reflW_ = 0, reflH_ = 0;
    // Bloom mip chain (level 0 = half resolution)
    static constexpr int kBloomLevels = 5;
    Image bloom_[kBloomLevels];
    VkFramebuffer bloomFb_[kBloomLevels] = {};
    VkDescriptorSet bloomSets_[kBloomLevels] = {};
    uint32_t bloomW_[kBloomLevels] = {}, bloomH_[kBloomLevels] = {};
    VkRenderPass bloomDownPass_ = VK_NULL_HANDLE, bloomUpPass_ = VK_NULL_HANDLE;
    VkPipeline bloomDownPipe_ = VK_NULL_HANDLE, bloomUpPipe_ = VK_NULL_HANDLE;
    // Water: height field in a per-frame buffer, its grid mesh, and a copy of the lit
    // opaque scene that the water (refraction) reads.
    std::array<Buffer, kFramesInFlight> waterBuf_{};
    std::vector<float> waterDepth_;
    Buffer waterVbo_, waterIbo_;
    uint32_t waterIndexCount_ = 0;
    std::vector<float> droplets_;
    Buffer dropVbo_, dropIbo_;
    uint32_t dropIndexCount_ = 0;
    VkPipeline dropPipe_ = VK_NULL_HANDLE;
    VkCommandBuffer outputCmd_ = VK_NULL_HANDLE;
    bool giZeroed_ = false;
    bool hdrStorage_ = false;  // the lit frame can be written by the ray traced pass
    bool aoOnes_ = false;  // AO is off and its target holds ones
    Image sceneColor_;
    VkRenderPass transPass_ = VK_NULL_HANDLE;
    VkPipeline taaHalfPipe_ = VK_NULL_HANDLE, bloomDownHalfPipe_ = VK_NULL_HANDLE, bloomUpHalfPipe_ = VK_NULL_HANDLE;
    VkPipeline waterPipe_ = VK_NULL_HANDLE, waterCubePipe_ = VK_NULL_HANDLE, glassOuterPipe_ = VK_NULL_HANDLE;
    // ---- Volume of indirect light (shaders/flux.glsl) ----
    IndirectVolume* volume_ = nullptr;
    Image fluxTex_;
    std::array<Buffer, kFramesInFlight> fluxStaging_{};
    IndirectVolume::Info fluxShown_;      // what the texture holds
    uint32_t fluxVersion_[5] = {};
    int fluxNext_ = 0;                    // level that is looked at first in the next frame
    bool fluxFilled_ = false;
    VkDescriptorSet fluxSets_[2] = {};    // the screen sets with the volume at binding 2
    VkPipeline opaqueFluxPipe_ = VK_NULL_HANDLE, opaque2FluxPipe_ = VK_NULL_HANDLE, strandFluxPipe_ = VK_NULL_HANDLE,
               reflFluxPipe_ = VK_NULL_HANDLE, probeFluxPipe_ = VK_NULL_HANDLE;
    void createFluxTexture(const IndirectVolume::Info& info);
    void destroyFluxTexture();
    void writeFluxSets();
    vec3 skyZenith_, skyHorizon_, skyGround_;  // cd/m^2
    void uploadFlux(VkCommandBuffer cmd, uint32_t frameSlot);  // never waits: at most one level per frame after the first

    // ---- Solid glass in screen space (shaders/glass_refract.frag) ----
    struct GlassDraw {               // one per Scene::draws, made on first use
        vec3 mn{1, 1, 1}, mx{-1, -1, -1};  // local bounds (empty: opaque or invalid)
        bool solid = false, thin = false;
        DrawItem of;                 // what it was made from; `model` is not looked at
        bool known = false;
    };
    std::vector<GlassDraw> glassDraws_;
    static bool sameThing(const DrawItem& a, const DrawItem& b) {
        return a.firstIndex == b.firstIndex && a.indexCount == b.indexCount && a.vertexOffset == b.vertexOffset && a.material == b.material && a.kind == b.kind;
    }
    std::vector<DrawItem> rtDraws_;  // the draws that the ray tracing structures were made for
    void uploadScene();              // vertices, indices, materials
    void rebuildScene();             // see sceneChanged()
    bool glassRough_ = false;            // some glass is frosted: the scene copy needs mips
    int glassLayers_ = 0;                // render targets made for so many layers
    Image glassFrontD_, glassBackN_[2], glassBackD_[2];
    VkFramebuffer glassFrontFb_ = VK_NULL_HANDLE, glassBackFb_[2] = {};
    VkRenderPass glassBackPass_ = VK_NULL_HANDLE, probePass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout glassLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout glassPipeLayout_ = VK_NULL_HANDLE;
    VkDescriptorSet glassSets_[2][2][2] = {};  // [cube shown][layer][previous colour]
    VkPipeline glassFrontPipe_ = VK_NULL_HANDLE, glassBackPipe_ = VK_NULL_HANDLE, glassFarPipe_ = VK_NULL_HANDLE,
               glassRefractPipe_[4] = {}, probePipe_ = VK_NULL_HANDLE, probeSkyPipe_ = VK_NULL_HANDLE;
    VkSampler trilinearClamp_ = VK_NULL_HANDLE;
    // Two cubes: one is shown, the other is drawn face by face about a centre that stays put, then takes over by a blend.
    // (Faces of one cube drawn at different places make every glass flash while one of them moves.)
    Image probe_[2], probeDepth_;
    VkImageView probeFaceView_[2][6] = {};
    VkFramebuffer probeFb_[2][6] = {};
    vec3 probeCenter_[2];
    static constexpr int kProbeFadeFrames = 8;
    int probeShown_ = 0, probeNext_ = 0;  // probeNext_: next face of the hidden cube, 6: it is full
    int probeFade_ = 0;                   // frames until the old cube has left the picture
    bool probeValid_ = false;
    int probeDraw_ = -1;  // the glass it stands in
    uint32_t probeTick_ = 0;
    void classifyGlass();
    void ensureGlass(int quality, int probeSize);  // pipelines and targets, made when first needed
    void destroyGlassTargets();
    void destroyProbe();
    void writeGlassSets();
    void createGlassPipelines();
    int lampShadowRes_ = 0;
    void createLampShadow(int res);
    std::array<Buffer, kFramesInFlight> pileBuf_{};
    void createTextureArrays();
    bool historyValid_ = false;
    uint32_t frameIndex_ = 0;
    mat4 prevViewProj_ = mat4::identity();
    int shadowRes_ = 0;
    // What the sun's shadow map and the table of the sky were drawn from: drawn again only when it changes.
    uint64_t shadowKey_ = 0, skyKey_ = 0;  // 0: not drawn yet
    uint32_t logicalW_ = 0, logicalH_ = 0, renderW_ = 0, renderH_ = 0;
    uint32_t physW_ = 0, physH_ = 0;
    int transform_ = 0;

    // Passes and pipelines
    VkRenderPass shadowPass_ = VK_NULL_HANDLE, skyLutPass_ = VK_NULL_HANDLE, mainPass_ = VK_NULL_HANDLE,
                 finalPass_ = VK_NULL_HANDLE, hiddenPass_ = VK_NULL_HANDLE;  // the last: for the output that is not presented
    int hiddenOutput_ = -1;
    VkFramebuffer shadowFb_ = VK_NULL_HANDLE, skyLutFb_ = VK_NULL_HANDLE, mainFb_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> finalFbs_;
    VkDescriptorSetLayout globalLayout_ = VK_NULL_HANDLE, hdrLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout meshLayout_ = VK_NULL_HANDLE, postLayout_ = VK_NULL_HANDLE;
    VkPipeline shadowPipe_ = VK_NULL_HANDLE, opaquePipe_ = VK_NULL_HANDLE, glassPipe_ = VK_NULL_HANDLE,
               skyPipe_ = VK_NULL_HANDLE, skyLutPipe_ = VK_NULL_HANDLE, exposurePipe_ = VK_NULL_HANDLE,
               postPipe_ = VK_NULL_HANDLE;
    VkDescriptorPool descPool_ = VK_NULL_HANDLE;
    VkSampler linearClamp_ = VK_NULL_HANDLE, nearestClamp_ = VK_NULL_HANDLE;

    // Atmosphere state (CPU side)
    AtmosphereParams atmo_;
    MultiScatterLUT* msLut_ = nullptr;
    float msAerosol_ = -1;
    vec3 cachedSun_{0, -1, 0};
    float cachedAerosol_ = -1;
    vec4 ambientCube_[6];
    vec3 windowRadiance_, sunGround_;
    float skyVerticalOnWindow_ = 0;  // lux on the window plane from sky + ground
    vec3 skyVerticalRgb_;
    FrameStats stats_;

    // ---- Ray tracing (docs/specs/2026-12-02-raytracing-design.md) ----
    struct Accel {
        VkAccelerationStructureKHR as = VK_NULL_HANDLE;
        Buffer buf;
        VkDeviceAddress addr = 0;
    };
    bool rtReady_ = false;
    bool rtQueryOk_ = false, rtPipeOk_ = false;
    std::string rtReason_;
    int rtActiveBackend_ = 0;          // last frame: 0 off, 1 query, 2 pipeline
    int rtLoggedReq_ = -1, rtLoggedGot_ = -1;
    Buffer blasStore_;                 // every static BLAS, one buffer
    std::vector<VkAccelerationStructureKHR> blas_;
    std::vector<VkDeviceAddress> blasAddr_;
    std::vector<int> drawBlas_;        // per draw: BLAS index, -1 = not ray traced
    std::vector<std::pair<vec3, vec3>> rtBounds_;  // per draw: local bounds if transmissive (else empty)
    Accel waterBlas_, tlas_;
    Buffer rtScratch_;                 // water BLAS and TLAS build scratch
    VkDeviceAddress waterScratchAddr_ = 0, tlasScratchAddr_ = 0;
    std::array<Buffer, kFramesInFlight> rtWaterVbo_{}, rtInstances_{}, rtDrawInfo_{};
    Buffer rtWaterIbo_;
    uint32_t rtWaterVerts_ = 0, rtWaterTris_ = 0, rtInstanceCount_ = 0, rtMaxInstances_ = 0;
    uint32_t rtDrawCapacity_ = 0;        // RtDrawInfo entries per frame slot (draws at init + water)
    bool rtCapacityLogged_ = false;
    uint32_t waterBlasAge_ = 0;
    bool waterBlasValid_ = false;
    VkDescriptorSetLayout rtLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout rtPipeLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool rtPool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kFramesInFlight> rtSets_{};
    VkPipeline rtShadowComp_ = VK_NULL_HANDLE, rtTransComp_ = VK_NULL_HANDLE;
    VkPipeline rtShadowPipe_ = VK_NULL_HANDLE, rtTransPipe_ = VK_NULL_HANDLE;
    Buffer sbt_[2];
    VkStridedDeviceAddressRegionKHR sbtRegion_[2][4]{};  // raygen, miss, hit, callable
    Image rtShadow_;
    // GPU timestamps: per frame slot, the marks written and the pass that each one ends
    VkQueryPool queryPool_ = VK_NULL_HANDLE;
    std::array<uint32_t, kFramesInFlight> markCount_{};
    std::array<std::array<uint8_t, 48>, kFramesInFlight> markPass_{};
    void createRt();
    bool createRtResources(std::string& why);  // false: partially created, caller runs destroyRt()
    void destroyRt();
    void writeRtSizeSets();
    void fillRtWaterMesh(uint32_t slot);
    int chooseRtBackend(const RenderSettings& s);

    void createStaticResources();
    void createSizeDependent();
    void destroySizeDependent();
    void createShadowMap(int res);
    void createPipelines();
    void updateMultiScatter(float aerosol);
    void updateSkyLighting(vec3 sunDir);
    void writeGlobalSets();
};

}  // namespace d3::gfx
