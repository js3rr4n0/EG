#include "ember/Assets.h"
#include "ember/Core.h"
#include "ember/Procedural.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include "ember/Props.h"
#include "ember/Shapes.h"
#include "ember/ModelBuilder.h"
#include <tuple>
#include <unordered_map>

namespace ember {

static std::unordered_map<std::string, std::unique_ptr<Model>> g_models;
static std::unordered_map<std::string, std::shared_ptr<Texture>> g_textures;
static std::vector<std::shared_ptr<Texture>> g_retired;
static std::vector<std::unique_ptr<Model>> g_retiredModels;
static std::unique_ptr<Texture> g_white, g_flatNormal;
static std::vector<std::string> g_names = {
    "Cube", "Sphere", "Plane", "Quad", "Cylinder", "Arch", "Stairs",
    "Tree 1", "Tree 2", "Tree 3", "Tree 4", "Tree 5", "Tree 6", "Pine 1", "Pine 2", "Pine 3", "Pine 4", "Pine 5", "Pine 6",
    "Bush 1", "Bush 2", "Bush 3", "Rock 1", "Rock 2", "Rock 3", "Rock 4", "Rock 5", "Rock 6",
    "Fern 1", "Fern 2", "Fern 3", "Vines 1", "Vines 2", "Vines 3",
    "Car 1", "Car 2", "Car 3", "Car 4", "Car 5", "Car 6", "Glider", "Sword", "Shield", "Bow", "Staff", "Barrel", "Explosive Barrel",
    "Lamp Post", "Flag Pole", "Building 1", "Building 2", "Building 3", "Building 4", "Building 5", "Building 6", "Building 7",
    "Building 8", "Building 9", "Building 10", "Building 11", "Building 12", "Fence", "Crate", "Tent", "Campfire", "Fish", "Seaweed", "Lily Pads", "Portal", "Bed", "Fridge", "Stove", "Sofa", "TV", "Table", "Chair", "Shower",
    "Toilet", "Desk", "Bookshelf", "Plant pot", "Counter"};

static Texture* Tex(const char* path) { auto t = Assets::GetTexture(path); return t.get(); }

Material Assets::BarkMaterial() {
    Material m;
    m.albedo = Tex("textures/nature/bark_albedo.png");
    m.normal = Tex("textures/nature/bark_normal.png");
    m.roughness = 0.9f;
    m.tiling = {1.0f, 1.0f};
    m.moss = 0.35f;
    return m;
}
Material Assets::NeedlesMaterial() {
    Material m;
    m.albedo = Tex("textures/nature/needles.png");
    m.alphaCutoff = 0.3f;   // the sprigs have solid cores: far away (small mips) a card stays a dark green mass
    m.doubleSided = true;
    m.roughness = 0.7f;
    m.translucency = 0.35f;
    m.wind = 0.35f;
    return m;
}

Material Assets::LeavesMaterial() {
    Material m;
    m.albedo = Tex("textures/nature/leaves.png");
    m.alphaCutoff = 0.45f;
    m.doubleSided = true;
    m.roughness = 0.6f;
    m.translucency = 0.55f;
    m.wind = 0.6f;
    return m;
}
Material Assets::RockMaterial() {
    Material m;
    m.albedo = Tex("textures/nature/rock_albedo.png");
    m.normal = Tex("textures/nature/rock_normal.png");
    m.triplanar = true;
    m.triplanarScale = 0.35f;
    m.roughness = 0.85f;
    m.moss = 0.6f;
    return m;
}
Material Assets::FernMaterial() {
    Material m;
    m.albedo = Tex("textures/nature/fern.png");
    m.alphaCutoff = 0.4f;
    m.doubleSided = true;
    m.roughness = 0.55f;
    m.translucency = 0.6f;
    m.wind = 1.0f;
    return m;
}
Material Assets::VinesMaterial() {
    Material m = FernMaterial();
    m.albedo = Tex("textures/nature/vines.png");
    m.wind = 0.5f;
    return m;
}

static void AddSub(Model& m, const proc::MeshData& d, const Material& mat) {
    if (d.indices.empty()) return;
    ModelMaterial mm;
    mm.material = mat;
    m.materials.push_back(mm);
    SubMesh sm;
    sm.mesh = std::make_unique<Mesh>(d.vertices, d.indices);
    sm.material = (int)m.materials.size() - 1;
    m.meshes.push_back(std::move(sm));
}

static void Finish(Model& m) {
    if (m.meshes.empty()) return;
    m.boundsMin = m.meshes[0].mesh->boundsMin;
    m.boundsMax = m.meshes[0].mesh->boundsMax;
    for (auto& s : m.meshes) { m.boundsMin = glm::min(m.boundsMin, s.mesh->boundsMin); m.boundsMax = glm::max(m.boundsMax, s.mesh->boundsMax); }
}

static std::unique_ptr<Model> Single(const proc::MeshData& d, const Material& mat = Material()) {
    auto m = std::make_unique<Model>();
    AddSub(*m, d, mat);
    Finish(*m);
    return m;
}

// Minimal Wavefront OBJ loader.
static std::unique_ptr<Model> LoadObj(const std::string& path) {
    std::ifstream f(AssetPath(path));
    if (!f) { EMBER_WARN("Could not open mesh '%s'", path.c_str()); return nullptr; }
    std::vector<glm::vec3> P, N;
    std::vector<glm::vec2> T;
    proc::MeshData md;
    std::map<std::tuple<int, int, int>, uint32_t> cache;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "v") { glm::vec3 p; ss >> p.x >> p.y >> p.z; P.push_back(p); }
        else if (tag == "vn") { glm::vec3 n; ss >> n.x >> n.y >> n.z; N.push_back(n); }
        else if (tag == "vt") { glm::vec2 t; ss >> t.x >> t.y; T.push_back(t); }
        else if (tag == "f") {
            std::vector<uint32_t> face;
            std::string tok;
            while (ss >> tok) {
                int pi = 0, ti = 0, ni = 0;
                if (tok.find("//") != std::string::npos) std::sscanf(tok.c_str(), "%d//%d", &pi, &ni);
                else std::sscanf(tok.c_str(), "%d/%d/%d", &pi, &ti, &ni);
                auto key = std::make_tuple(pi, ti, ni);
                auto it = cache.find(key);
                if (it == cache.end()) {
                    Vertex vx{};
                    if (pi > 0 && pi <= (int)P.size()) vx.position = P[pi - 1];
                    if (ti > 0 && ti <= (int)T.size()) vx.uv = T[ti - 1];
                    if (ni > 0 && ni <= (int)N.size()) vx.normal = N[ni - 1];
                    it = cache.emplace(key, (uint32_t)md.vertices.size()).first;
                    md.vertices.push_back(vx);
                }
                face.push_back(it->second);
            }
            for (size_t k = 2; k < face.size(); ++k) md.indices.insert(md.indices.end(), {face[0], face[k - 1], face[k]});
        }
    }
    if (N.empty()) md.RecalculateNormals();
    return Single(md);
}

static std::unique_ptr<Model> FromParts(const std::vector<proc::PropPart>& parts) {
    auto m = std::make_unique<Model>();
    for (auto& p : parts) AddSub(*m, p.mesh, p.material);
    Finish(*m);
    return m;
}

static std::unique_ptr<Model> Build(const std::string& name) {
    auto num = [&](const std::string& prefix) { return (uint32_t)std::atoi(name.c_str() + prefix.size()); };
    if (ShapeRegistry::IsShape(name)) {
        auto parts = ShapeRegistry::Build(name).parts;
        if (parts.empty()) return nullptr;
        return FromParts(parts);
    }
    if (name.size() > 11 && name.compare(name.size() - 11, 11, ".model.json") == 0) {   // made in the Modeler
        ModelDesc desc;
        if (!LoadModelDesc(name, desc)) return nullptr;
        auto built = BuildModel(desc);
        if (built.parts.empty()) return nullptr;
        return FromParts(built.parts);
    }
    if (name.rfind("Car ", 0) == 0) return FromParts(proc::Car((int)num("Car ") - 1));
    if (name.rfind("Building ", 0) == 0) return FromParts(proc::Building((int)num("Building ") - 1));
    if (name == "Glider") return FromParts(proc::Glider());
    if (name == "Sword") return FromParts(proc::Sword());
    if (name == "Shield") return FromParts(proc::Shield());
    if (name == "Bow") return FromParts(proc::Bow());
    if (name == "Staff") return FromParts(proc::Staff());
    if (name == "Barrel") return FromParts(proc::Barrel(false));
    if (name == "Explosive Barrel") return FromParts(proc::Barrel(true));
    if (name == "Lamp Post") return FromParts(proc::LampPost());
    if (name == "Flag Pole") return FromParts(proc::FlagPole());
    if (name == "Fence") return FromParts(proc::Fence());
    if (name == "Crate") return FromParts(proc::Crate());
    if (name == "Tent") return FromParts(proc::Tent());
    if (name == "Campfire") return FromParts(proc::Campfire());
    if (name == "Fish") return FromParts(proc::Fish());
    if (name == "Seaweed") return FromParts(proc::Seaweed());
    if (name == "Lily Pads") return FromParts(proc::LilyPads());
    if (name == "Portal") return FromParts(proc::PortalRing());
    for (const char* f : {"Bed", "Fridge", "Stove", "Sofa", "TV", "Table", "Chair", "Shower", "Toilet", "Desk", "Bookshelf", "Plant pot", "Counter"})
        if (name == f) return FromParts(proc::Furniture(name));
    if (name.rfind("Crop ", 0) == 0) {   // "Crop Turnip 2"
        static const char* kinds[] = {"Turnip", "Potato", "Tomato", "Corn", "Pumpkin"};
        for (int k = 0; k < 5; ++k)
            for (int st = 0; st < 4; ++st)
                if (name == std::string("Crop ") + kinds[k] + " " + std::to_string(st)) return FromParts(proc::Crop(k, st));
    }
    if (name == "Cube") return Single(proc::Cube());
    if (name == "Sphere") return Single(proc::Sphere());
    if (name == "Plane") return Single(proc::Plane(1));
    if (name == "Quad") return Single(proc::Quad());
    if (name == "Cylinder") return Single(proc::Cylinder());
    if (name == "Arch") return Single(proc::Arch());
    if (name == "Stairs") return Single(proc::Stairs());
    if (name.rfind("Rock ", 0) == 0) return Single(proc::Rock(num("Rock ")), Assets::RockMaterial());
    if (name.rfind("Fern ", 0) == 0) return Single(proc::Fern(num("Fern ")), Assets::FernMaterial());
    if (name.rfind("Vines ", 0) == 0) return Single(proc::Vines(num("Vines ")), Assets::VinesMaterial());
    if (name.rfind("Bush ", 0) == 0) {
        auto t = proc::Bush(num("Bush "));
        return Single(t.leaves, Assets::LeavesMaterial());
    }
    if (name.rfind("Pine ", 0) == 0) {   // "Pine 3" or "Pine 3 LOD1"
        uint32_t seed = num("Pine ");
        int lod = 0;
        auto p = name.find("LOD");
        if (p != std::string::npos) lod = std::atoi(name.c_str() + p + 3);
        auto t = proc::Pine(seed, lod);
        auto m = std::make_unique<Model>();
        AddSub(*m, t.trunk, Assets::BarkMaterial());
        AddSub(*m, t.leaves, Assets::NeedlesMaterial());
        Finish(*m);
        return m;
    }
    if (name.rfind("Tree ", 0) == 0) {
        // "Tree 3" (lod0) or "Tree 3 LOD1"
        uint32_t seed = num("Tree ");
        int lod = 0;
        auto p = name.find("LOD");
        if (p != std::string::npos) lod = std::atoi(name.c_str() + p + 3);
        auto t = proc::Tree(seed, lod);
        auto m = std::make_unique<Model>();
        AddSub(*m, t.trunk, Assets::BarkMaterial());
        AddSub(*m, t.leaves, Assets::LeavesMaterial());
        Finish(*m);
        return m;
    }
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    auto ends = [&](const char* e) { size_t n = std::strlen(e); return lower.size() > n && lower.compare(lower.size() - n, n, e) == 0; };
    if (ends(".obj")) return LoadObj(name);
    if (ends(".gltf") || ends(".glb") || ends(".fbx")) return Model::Load(name);
    return nullptr;
}

void Assets::Init() {
    uint8_t white[4] = {255, 255, 255, 255};
    g_white = std::make_unique<Texture>(1, 1, white, true);
    uint8_t flat[4] = {128, 128, 255, 255};
    g_flatNormal = std::make_unique<Texture>(1, 1, flat, true);
}

void Assets::Shutdown() { g_models.clear(); g_retiredModels.clear(); g_textures.clear(); g_retired.clear(); g_white.reset(); g_flatNormal.reset(); }

Model* Assets::GetModel(const std::string& name) {
    if (!GpuReady()) return nullptr;
    auto it = g_models.find(name);
    if (it != g_models.end()) return it->second.get();
    auto m = Build(name);
    Model* raw = m.get();
    if (raw) {
        raw->path = name;
        if (!ShapeRegistry::IsShape(name) && name.rfind("__", 0) != 0 && std::find(g_names.begin(), g_names.end(), name) == g_names.end())
            g_names.push_back(name);
    }
    g_models[name] = std::move(m);   // cache failures too
    if (raw && (name.rfind("Tree ", 0) == 0 || name.rfind("Pine ", 0) == 0) && name.find("LOD") == std::string::npos) {
        raw->lods = {raw, GetModel(name + " LOD1"), GetModel(name + " LOD2")};
        raw->lodDistances = {45.0f, 110.0f};
    }
    if (!raw && name != "Cube") return GetModel("Cube");
    return raw;
}

void Assets::ReloadModel(const std::string& name) {
    auto it = g_models.find(name);
    if (it == g_models.end()) return;
    if (it->second) g_retiredModels.push_back(std::move(it->second));   // may still be in this frame's draw lists
    g_models.erase(it);
}

void Assets::SetModelParts(const std::string& name, const std::vector<proc::PropPart>& parts) {
    ReloadModel(name);
    if (!GpuReady() || parts.empty()) return;
    auto m = FromParts(parts);
    m->path = name;
    g_models[name] = std::move(m);
    if (g_retiredModels.size() > 64) g_retiredModels.erase(g_retiredModels.begin(), g_retiredModels.begin() + 32);
}

void Assets::PurgeShapes(const std::unordered_set<std::string>& keep) {
    for (auto it = g_models.begin(); it != g_models.end();) {
        if (ShapeRegistry::IsShape(it->first) && !keep.count(it->first)) it = g_models.erase(it);
        else ++it;
    }
}

Mesh* Assets::GetMesh(const std::string& name) {
    Model* m = GetModel(name);
    return m && !m->meshes.empty() ? m->meshes[0].mesh.get() : nullptr;
}

const std::vector<std::string>& Assets::MeshNames() { return g_names; }

std::shared_ptr<Texture> Assets::GetTexture(const std::string& path, bool pixelArt) {
    if (path.empty() || !GpuReady()) return nullptr;
    std::string key = path + (pixelArt ? "#px" : "");
    auto it = g_textures.find(key);
    if (it != g_textures.end()) return it->second;
    auto t = Texture::Load(path, pixelArt);
    g_textures[key] = t;
    return t;
}

void Assets::SetTexture(const std::string& name, std::shared_ptr<Texture> t) { g_textures[name] = std::move(t); }

void Assets::ReloadTexture(const std::string& path) {
    for (const std::string& key : {path, path + "#px"}) {
        auto it = g_textures.find(key);
        if (it == g_textures.end()) continue;
        if (it->second) g_retired.push_back(it->second);   // may still be drawn this frame
        g_textures.erase(it);
    }
}

Texture* Assets::White() { return g_white.get(); }
Texture* Assets::FlatNormal() { return g_flatNormal.get(); }

} // namespace ember
