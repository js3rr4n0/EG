// Graphics presets and settings.json persistence.
#include "ember/Renderer.h"
#include "ember/Core.h"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace ember {

using json = nlohmann::json;

GraphicsSettings GraphicsSettings::Preset(int p) {
    GraphicsSettings s;   // defaults = High
    s.preset = p;
    switch (p) {
        case 0:  // Low: ~1 GB RAM laptops / integrated GPUs
            s.renderScale = 0.67f; s.upscaler = 1; s.sharpness = 0.6f; s.taa = false; s.fxaa = true;
            s.ssao = false; s.aoQuality = 0; s.dof = false; s.dofQuality = 0; s.bloom = false; s.godRays = false; s.ssr = false;
            s.shadowResolution = 1024; s.shadowCascades = 2; s.softShadows = false; s.shadowDistance = 0.6f;
            s.grassDensity = 0.35f; s.grassDistance = 30.0f; s.drawDistance = 180.0f; s.lodBias = 0.6f;
            s.particleDensity = 0.5f; s.anisotropy = 2; s.volumetricFog = false; s.textureQuality = 1; s.viewDistance = 1000.0f;
            s.cloudQuality = 1; s.dynamicResolution = true; s.dynamicTarget = 30; break;
        case 1:  // Medium
            s.renderScale = 0.75f; s.upscaler = 1; s.sharpness = 0.5f; s.ssao = false; s.aoQuality = 0; s.ssr = false;
            s.dofQuality = 0; s.shadowResolution = 1024; s.shadowCascades = 3; s.shadowDistance = 0.8f;
            s.grassDensity = 0.6f; s.grassDistance = 45.0f; s.drawDistance = 280.0f; s.lodBias = 0.8f;
            s.particleDensity = 0.75f; s.anisotropy = 4; s.volumetricFog = false; s.viewDistance = 2000.0f; s.cloudQuality = 2; break;
        case 3:  // Ultra: everything on, still tuned to hold 60+ fps on mid-range cards (RTX 3050 class)
            s.renderScale = 1.0f; s.shadowResolution = 2048; s.shadowCascades = 4; s.aoQuality = 2; s.dofQuality = 2;
            s.ssrSurfaces = true; s.contactShadows = true; s.ssgi = true; s.grassDensity = 1.4f; s.grassDistance = 80.0f;
            s.drawDistance = 600.0f; s.lodBias = 1.3f; s.anisotropy = 16; s.viewDistance = 8000.0f; s.cloudQuality = 4; break;
        default: // High
            break;
    }
    return s;
}

GraphicsSettings GraphicsSettings::Phone(int screenHeight) {
    GraphicsSettings s = Preset(1);
    s.preset = 4;
    s.renderScale = std::clamp(800.0f / (float)std::max(screenHeight, 1), 0.4f, 1.0f);
    s.taa = false; s.fxaa = true; s.upscaler = 1; s.sharpness = 0.6f;
    s.dof = false; s.motionBlur = false; s.cloudQuality = 1; s.anisotropy = 4;
    s.fpsLimit = 60; s.dynamicResolution = true; s.dynamicTarget = 50;
    return s;
}

#define EMBER_SETTINGS_FIELDS(X) \
    X(preset) X(displayMode) X(resolutionW) X(resolutionH) X(refreshRate) X(vsync) X(fpsLimit) X(fov) \
    X(renderScale) X(upscaler) X(sharpness) X(taa) X(fxaa) X(shadows) X(shadowResolution) X(shadowCascades) \
    X(softShadows) X(shadowDistance) X(shadowCache) X(ssao) X(aoQuality) X(ssr) X(ssrSurfaces) X(ssgi) \
    X(contactShadows) X(ptBounces) X(ptMaxSamples) X(bloom) X(bloomIntensity) X(godRays) \
    X(godRaysIntensity) X(dof) X(dofQuality) X(motionBlur) X(motionBlurStrength) X(filmGrain) \
    X(chromaticAberration) X(vignette) X(brightness) X(contrast) X(saturation) X(grassDensity) X(grassDistance) \
    X(drawDistance) X(viewDistance) X(lodBias) X(particleDensity) X(foliageTranslucency) X(anisotropy) X(volumetricFog) X(textureQuality) X(cloudQuality) X(dynamicResolution) X(dynamicTarget) X(lensEffects) X(artStyle) X(language) X(masterVolume) X(musicVolume) X(effectsVolume) X(ambienceVolume) X(mouseSpeed) X(invertMouseY) X(gamepad) X(padLookSpeed) X(padInvertY) X(padKeys)

bool LoadUserSettings(GraphicsSettings& s, const std::string& path) {
    std::string text;
    if (!ReadTextFile(path, text)) return false;
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    GraphicsSettings d = GraphicsSettings::Preset(j.value("preset", 2));
    s = d;
    if (j.value("version", 0) < 22 && s.preset < 4) {
        // files from older versions: keep the chosen preset but take its new (faster) values
        s.vsync = j.value("vsync", s.vsync);
        s.fpsLimit = j.value("fpsLimit", s.fpsLimit);
    } else {
#define X(f) if (j.contains(#f)) { try { j.at(#f).get_to(s.f); } catch (...) {} }
        EMBER_SETTINGS_FIELDS(X)
#undef X
    }
    if (j.value("fullscreen", false) && !j.contains("displayMode")) s.displayMode = 1;   // 2.x files
    return true;
}

bool ApplySetting(GraphicsSettings& s, const std::string& key, const std::string& value) {
    json v = json::parse(value, nullptr, false);
    if (v.is_discarded()) return false;
    bool ok = false;
#define X(f) if (key == #f) { try { v.get_to(s.f); ok = true; } catch (...) {} }
    EMBER_SETTINGS_FIELDS(X)
#undef X
    return ok;
}

bool SaveUserSettings(const GraphicsSettings& s, const std::string& path) {
    json j;
    j["version"] = 22;
#define X(f) j[#f] = s.f;
    EMBER_SETTINGS_FIELDS(X)
#undef X
    return WriteTextFile(path, j.dump(2));
}

const char* RenderStats::PassName(int i) {
    static const char* names[GP_Count] = {"Shadows", "Opaque", "Grass", "GI / reflections (SS)", "Ambient occlusion", "Decals + water",
                                          "Particles / sprites", "Path tracing", "TAA", "Depth of field", "Motion blur",
                                          "Bloom + light shafts", "Composite", "Volumetric clouds", "Global illumination"};
    return i >= 0 && i < GP_Count ? names[i] : "";
}

} // namespace ember
