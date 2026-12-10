#pragma once
// Shapes: editable, parametric models (buildings, stairs, walls, roads, cars, fences, lamps...).
//
// An object with a ShapeComponent shows sliders in the editor ("3 floors", "brick", "pitched roof"...);
// changing them rebuilds the model and its collision on the fly. The model is available to the
// renderer like any other mesh under a name that encodes the parameters:
//
//   "shape:Building?floors=4&width=12&wallColor.r=0.8..."
//
// Programmers add new shapes with a parameter list (same builder as behaviours) and a function that
// returns coloured parts plus collision boxes:
//
//   EMBER_SHAPE(Pillar, ember::BehaviourInfo("Pillar", "Architecture", "A round column.")
//                           .Float("height", "Height", 4, 0.5f, 30),
//               [](const ember::ShapeArgs& a) { ember::ShapeResult r; ...; return r; })
#include "ember/Props.h"
#include "ember/Script.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ember {

struct LocalBox {                      // collision box in the object's local space
    glm::vec3 center{0.0f};
    glm::vec3 half{0.5f};
    glm::vec3 rotation{0.0f};          // degrees
};

struct ShapeResult {
    std::vector<proc::PropPart> parts;
    std::vector<LocalBox> colliders;
    int mapKind = 0;                   // how the world map draws it: 0 nothing, 1 building, 2 road
};

// Parameter access for shape builders (values from the editor, falling back to the defaults).
struct ShapeArgs {
    const BehaviourInfo* info = nullptr;
    const BehaviourParams* params = nullptr;
    float F(const std::string& key) const;
    int I(const std::string& key) const { return (int)std::lround(F(key)); }
    bool B(const std::string& key) const { return F(key) > 0.5f; }
    glm::vec4 C(const std::string& key) const;
    glm::vec3 V(const std::string& key) const;
};

class ShapeRegistry {
public:
    using Builder = std::function<ShapeResult(const ShapeArgs&)>;
    struct Entry { BehaviourInfo info; Builder build; };
    static std::map<std::string, Entry>& All();
    static bool Register(const std::string& id, BehaviourInfo info, Builder build);
    static const BehaviourInfo* Info(const std::string& id);

    // Model name <-> type + parameters. Only values that differ from the defaults are written.
    static std::string Key(const std::string& type, const BehaviourParams& params);
    static bool Parse(const std::string& key, std::string& type, BehaviourParams& params);
    static bool IsShape(const std::string& name) { return name.rfind("shape:", 0) == 0; }

    // Builds the parts (main thread: materials use textures). Also fills the collision cache.
    static ShapeResult Build(const std::string& key);
    struct Physics { std::vector<LocalBox> colliders; int mapKind = 0; glm::vec3 bmin{0.0f}, bmax{0.0f}; };
    static const Physics& PhysicsOf(const std::string& key);          // cached collision + map info
};

#define EMBER_SHAPE(Name, InfoExpr, BuildFn) \
    static const bool Name##_shape_registered = ::ember::ShapeRegistry::Register(#Name, InfoExpr, BuildFn);

} // namespace ember
