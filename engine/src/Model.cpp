#include "ember/Model.h"
#include "ember/Core.h"
#include "ember/Procedural.h"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <ufbx.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>

namespace fs = std::filesystem;

namespace ember {

// ============================================================ animation =====
int Model::FindClip(const std::string& name) const {
    for (size_t i = 0; i < clips.size(); ++i) if (clips[i].name == name) return (int)i;
    // case-insensitive "contains" fallback (Mixamo names clips "mixamo.com", "Armature|Walk"...)
    auto lower = [](std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; };
    std::string n = lower(name);
    for (size_t i = 0; i < clips.size(); ++i) if (!n.empty() && lower(clips[i].name).find(n) != std::string::npos) return (int)i;
    return -1;
}

int Model::FindClip(const std::string& name, const std::vector<std::pair<std::string, std::string>>& renames) const {
    for (auto& [from, to] : renames) {
        if (to.empty() || from.size() != name.size()) continue;
        bool same = true;
        for (size_t i = 0; i < name.size() && same; ++i) same = std::tolower((unsigned char)from[i]) == std::tolower((unsigned char)name[i]);
        if (!same) continue;
        for (size_t i = 0; i < clips.size(); ++i) if (clips[i].name == to) return (int)i;
        int c = FindClip(to);
        if (c >= 0) return c;
    }
    return FindClip(name);
}

const std::vector<Model::StillPart>& Model::Still(const std::vector<std::string>& hidden, const std::string& only) {
    std::string key = only.empty() ? "" : "=" + only;
    for (auto& h : hidden) key += h + "|";
    auto it = m_still.find(key);
    if (it != m_still.end()) return it->second;
    struct Joined { std::vector<Vertex> v; std::vector<uint32_t> i; };
    std::map<int, Joined> by;
    Pose pose;
    BindPose(pose);
    std::vector<glm::mat4> globals, skin;
    NodeGlobals(pose, globals);
    for (auto& sm : meshes) {
        if (sm.node >= 0 && sm.node < (int)nodes.size() && std::find(hidden.begin(), hidden.end(), nodes[sm.node].name) != hidden.end()) continue;
        if (!only.empty() && (sm.node < 0 || sm.node >= (int)nodes.size() || nodes[sm.node].name != only)) continue;
        std::vector<Vertex> v;
        std::vector<uint32_t> idx;
        std::vector<glm::u16vec4> joints;
        std::vector<glm::vec4> weights;
        if (!sm.mesh->ReadBack(v, idx, &joints, &weights)) continue;
        if (sm.mesh->Skinned() && joints.size() == v.size()) {
            SkinMatrices(sm, globals, skin);
            for (size_t k = 0; k < v.size(); ++k) {
                glm::mat4 m(0.0f);
                for (int b = 0; b < 4; ++b) if (weights[k][b] > 0.0f && joints[k][b] < skin.size()) m += skin[joints[k][b]] * weights[k][b];
                v[k].position = glm::vec3(m * glm::vec4(v[k].position, 1.0f));
                glm::vec3 n = glm::mat3(m) * v[k].normal;
                v[k].normal = glm::length(n) > 1e-6f ? glm::normalize(n) : v[k].normal;
            }
        }
        auto& j = by[sm.material];
        uint32_t base = (uint32_t)j.v.size();
        j.v.insert(j.v.end(), v.begin(), v.end());
        for (uint32_t q : idx) j.i.push_back(base + q);
    }
    if (!only.empty())   // a picture put on a part covers it flat, seen from its front (v from the top, as models do)
        for (auto& [mat, j] : by) {
            glm::vec3 lo(1e9f), hi(-1e9f), n(0.0f);
            for (auto& v : j.v) { lo = glm::min(lo, v.position); hi = glm::max(hi, v.position); n += v.normal; }
            glm::vec3 d = glm::max(hi - lo, glm::vec3(1e-5f));
            if (glm::length(n) < 0.05f * j.v.size()) n = (lo + hi) * 0.5f - (boundsMin + boundsMax) * 0.5f;   // a closed pane: its front is the side away from the middle of the model
            for (auto& v : j.v) {
                glm::vec3 k = (v.position - lo) / d;
                if (d.z <= d.x && d.z <= d.y) v.uv = {n.z < 0 ? 1.0f - k.x : k.x, 1.0f - k.y};
                else if (d.y <= d.x) v.uv = {k.x, k.z};
                else v.uv = {n.x < 0 ? k.z : 1.0f - k.z, 1.0f - k.y};
            }
        }
    auto& out = m_still[key];
    for (auto& [mat, j] : by) if (!j.i.empty()) out.push_back({std::make_unique<Mesh>(j.v, j.i), mat});
    return out;
}

void Model::BindPose(Pose& out) const {
    out.t.resize(nodes.size()); out.r.resize(nodes.size()); out.s.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) { out.t[i] = nodes[i].t; out.r[i] = nodes[i].r; out.s[i] = nodes[i].s; }
}

void Model::Sample(int clipIndex, float time, bool loop, Pose& out, const Pose* rest) const {
    if (rest && rest->t.size() == nodes.size()) out = *rest; else BindPose(out);
    if (clipIndex < 0 || clipIndex >= (int)clips.size()) return;
    const auto& clip = clips[clipIndex];
    if (clip.duration > 0.0f) time = loop ? std::fmod(std::max(time, 0.0f), clip.duration) : std::min(time, clip.duration);
    for (const auto& ch : clip.channels) {
        if (ch.times.empty() || ch.node < 0 || ch.node >= (int)nodes.size()) continue;
        size_t n = ch.times.size();
        glm::vec4 v;
        if (time <= ch.times[0] || n == 1) v = ch.values[0];
        else if (time >= ch.times[n - 1]) v = ch.values[n - 1];
        else {
            size_t k = std::upper_bound(ch.times.begin(), ch.times.end(), time) - ch.times.begin() - 1;
            float t0 = ch.times[k], t1 = ch.times[k + 1];
            float f = ch.step ? 0.0f : (time - t0) / std::max(t1 - t0, 1e-6f);
            if (ch.path == 1) {
                glm::quat a(ch.values[k].w, ch.values[k].x, ch.values[k].y, ch.values[k].z);
                glm::quat b(ch.values[k + 1].w, ch.values[k + 1].x, ch.values[k + 1].y, ch.values[k + 1].z);
                glm::quat q = glm::slerp(a, b, f);
                v = {q.x, q.y, q.z, q.w};
            } else {
                v = glm::mix(ch.values[k], ch.values[k + 1], f);
            }
        }
        if (ch.path == 0) out.t[ch.node] = glm::vec3(v);
        else if (ch.path == 1) out.r[ch.node] = glm::normalize(glm::quat(v.w, v.x, v.y, v.z));
        else out.s[ch.node] = glm::vec3(v);
    }
}

void Model::Blend(const Pose& a, const Pose& b, float t, Pose& out) {
    size_t n = a.t.size();
    out.t.resize(n); out.r.resize(n); out.s.resize(n);
    for (size_t i = 0; i < n; ++i) {
        out.t[i] = glm::mix(a.t[i], b.t[i], t);
        out.r[i] = glm::slerp(a.r[i], b.r[i], t);
        out.s[i] = glm::mix(a.s[i], b.s[i], t);
    }
}

void Model::NodeGlobals(const Pose& pose, std::vector<glm::mat4>& out) const {
    out.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        glm::mat4 local = glm::translate(glm::mat4(1.0f), pose.t[i]) * glm::toMat4(pose.r[i]) * glm::scale(glm::mat4(1.0f), pose.s[i]);
        out[i] = nodes[i].parent >= 0 ? out[nodes[i].parent] * local : local;
    }
}

void Model::SkinMatrices(const SubMesh& sm, const std::vector<glm::mat4>& globals, std::vector<glm::mat4>& out) const {
    out.resize(sm.joints.size());
    for (size_t j = 0; j < sm.joints.size(); ++j) out[j] = globals[sm.joints[j]] * sm.inverseBind[j];
}

// Reorders nodes so parents always come first; returns old->new index map.
static std::vector<int> SortNodes(std::vector<ModelNode>& nodes) {
    std::vector<int> order, newIndex(nodes.size(), -1);
    std::function<void(int)> visit = [&](int i) {
        if (newIndex[i] >= 0) return;
        if (nodes[i].parent >= 0) visit(nodes[i].parent);
        newIndex[i] = (int)order.size();
        order.push_back(i);
    };
    for (size_t i = 0; i < nodes.size(); ++i) visit((int)i);
    std::vector<ModelNode> sorted;
    for (int o : order) {
        ModelNode n = nodes[o];
        if (n.parent >= 0) n.parent = newIndex[n.parent];
        sorted.push_back(n);
    }
    nodes.swap(sorted);
    return newIndex;
}

static void ComputeBounds(Model& m) {
    bool first = true;
    for (auto& sm : m.meshes) {
        if (!sm.mesh) continue;
        if (first) { m.boundsMin = sm.mesh->boundsMin; m.boundsMax = sm.mesh->boundsMax; first = false; }
        else { m.boundsMin = glm::min(m.boundsMin, sm.mesh->boundsMin); m.boundsMax = glm::max(m.boundsMax, sm.mesh->boundsMax); }
    }
}

static std::shared_ptr<Texture> LoadImageFile(const fs::path& p, bool flip, bool normalMap = false) {
    if (!flip) return Texture::LoadShared(p.string(), normalMap);   // one copy for every model that uses it
    std::ifstream f(p, std::ios::binary);
    if (!f) { EMBER_WARN("Missing texture '%s'", p.string().c_str()); return nullptr; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (flip) return Texture::Load(p.string());
    return Texture::LoadFromMemory(bytes.data(), bytes.size(), p.string());
}

// ================================================================= glTF =====
static std::shared_ptr<Texture> GltfTexture(const cgltf_texture_view& view, const fs::path& dir,
                                            std::map<const cgltf_image*, std::shared_ptr<Texture>>& cache, bool normalMap = false) {
    if (!view.texture || !view.texture->image) return nullptr;
    const cgltf_image* img = view.texture->image;
    auto it = cache.find(img);
    if (it != cache.end()) return it->second;
    std::shared_ptr<Texture> tex;
    if (img->buffer_view) {
        const uint8_t* data = (const uint8_t*)img->buffer_view->buffer->data + img->buffer_view->offset;
        tex = Texture::LoadFromMemory(data, img->buffer_view->size, img->name ? img->name : "embedded");
    } else if (img->uri && std::strncmp(img->uri, "data:", 5) != 0) {
        std::string uri = img->uri;
        cgltf_decode_uri(uri.data());
        uri = uri.c_str();
        tex = LoadImageFile(dir / fs::u8path(uri), false, normalMap);
    }
    cache[img] = tex;
    return tex;
}

static std::unique_ptr<Model> LoadGltf(const std::string& path) {
    cgltf_options opts{};
    cgltf_data* data = nullptr;
    std::string full = AssetPath(path);
    if (cgltf_parse_file(&opts, full.c_str(), &data) != cgltf_result_success) { EMBER_ERROR("Could not parse '%s'", path.c_str()); return nullptr; }
    if (cgltf_load_buffers(&opts, data, full.c_str()) != cgltf_result_success) {
        EMBER_ERROR("Could not load buffers of '%s'", path.c_str());
        cgltf_free(data);
        return nullptr;
    }
    auto model = std::make_unique<Model>();
    model->path = path;
    fs::path dir = fs::path(full).parent_path();

    // Nodes
    for (size_t i = 0; i < data->nodes_count; ++i) {
        const cgltf_node& n = data->nodes[i];
        ModelNode mn;
        mn.name = n.name ? n.name : "node" + std::to_string(i);
        mn.parent = n.parent ? (int)(n.parent - data->nodes) : -1;
        if (n.has_matrix) {
            glm::mat4 m = glm::make_mat4(n.matrix);
            glm::vec3 skew; glm::vec4 persp;
            glm::decompose(m, mn.s, mn.r, mn.t, skew, persp);
        } else {
            if (n.has_translation) mn.t = glm::make_vec3(n.translation);
            if (n.has_rotation) mn.r = glm::quat(n.rotation[3], n.rotation[0], n.rotation[1], n.rotation[2]);
            if (n.has_scale) mn.s = glm::make_vec3(n.scale);
        }
        model->nodes.push_back(mn);
    }
    std::vector<int> remap = SortNodes(model->nodes);
    Pose bind;
    model->BindPose(bind);
    std::vector<glm::mat4> globals;
    model->NodeGlobals(bind, globals);

    // Materials
    std::map<const cgltf_image*, std::shared_ptr<Texture>> texCache;
    std::map<const cgltf_material*, int> matIndex;
    auto getMaterial = [&](const cgltf_material* cm) -> int {
        auto it = matIndex.find(cm);
        if (it != matIndex.end()) return it->second;
        ModelMaterial mm;
        if (cm) {
            mm.name = cm->name ? cm->name : "";
            if (cm->has_pbr_metallic_roughness) {
                auto& pbr = cm->pbr_metallic_roughness;
                mm.material.color = glm::make_vec4(pbr.base_color_factor);
                mm.material.metallic = pbr.metallic_factor;
                mm.material.roughness = pbr.roughness_factor;
                mm.albedo = GltfTexture(pbr.base_color_texture, dir, texCache);
                mm.orm = GltfTexture(pbr.metallic_roughness_texture, dir, texCache);
                if (mm.orm) { mm.material.metallic = pbr.metallic_factor; mm.material.roughness = pbr.roughness_factor; }
            }
            mm.normal = GltfTexture(cm->normal_texture, dir, texCache, true);
            mm.material.emissive = glm::make_vec3(cm->emissive_factor);
            mm.emissive = GltfTexture(cm->emissive_texture, dir, texCache);
            if (cm->alpha_mode == cgltf_alpha_mode_mask) mm.material.alphaCutoff = cm->alpha_cutoff;
            if (cm->alpha_mode == cgltf_alpha_mode_blend) { mm.material.blend = true; mm.material.alphaCutoff = 0.004f; }
            mm.material.doubleSided = cm->double_sided;
        }
        mm.material.albedo = mm.albedo.get();
        mm.material.normal = mm.normal.get();
        mm.material.orm = mm.orm.get();
        mm.material.emissiveMap = mm.emissive.get();
        model->materials.push_back(mm);
        return matIndex[cm] = (int)model->materials.size() - 1;
    };

    // Meshes
    for (size_t ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node& node = data->nodes[ni];
        if (!node.mesh) continue;
        int nodeIdx = remap[ni];
        bool skinned = node.skin != nullptr;
        for (size_t pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv = nullptr, *jnt = nullptr, *wgt = nullptr;
            for (size_t a = 0; a < prim.attributes_count; ++a) {
                const auto& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                else if (at.type == cgltf_attribute_type_joints && at.index == 0) jnt = at.data;
                else if (at.type == cgltf_attribute_type_weights && at.index == 0) wgt = at.data;
            }
            if (!pos) continue;
            std::vector<Vertex> verts(pos->count);
            std::vector<glm::u16vec4> joints;
            std::vector<glm::vec4> weights;
            for (size_t v = 0; v < pos->count; ++v) {
                cgltf_accessor_read_float(pos, v, glm::value_ptr(verts[v].position), 3);
                if (nrm) cgltf_accessor_read_float(nrm, v, glm::value_ptr(verts[v].normal), 3);
                if (uv) cgltf_accessor_read_float(uv, v, glm::value_ptr(verts[v].uv), 2);
            }
            bool useSkin = skinned && jnt && wgt;
            // 4.0: a mesh hanging from a bone of an animated rig (a sword in a hand slot, a hat on a head) moves with that bone
            bool rigid = !useSkin && data->skins_count > 0 && data->animations_count > 0 && node.parent != nullptr;
            if (useSkin) {
                joints.resize(pos->count);
                weights.resize(pos->count);
                for (size_t v = 0; v < pos->count; ++v) {
                    cgltf_uint j[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(jnt, v, j, 4);
                    joints[v] = glm::u16vec4(j[0], j[1], j[2], j[3]);
                    cgltf_accessor_read_float(wgt, v, glm::value_ptr(weights[v]), 4);
                    float sum = weights[v].x + weights[v].y + weights[v].z + weights[v].w;
                    weights[v] = sum > 0 ? weights[v] / sum : glm::vec4(1, 0, 0, 0);
                }
            } else {
                glm::mat4 g = globals[nodeIdx];
                glm::mat3 gn = glm::transpose(glm::inverse(glm::mat3(g)));
                for (auto& v : verts) {
                    v.position = glm::vec3(g * glm::vec4(v.position, 1.0f));
                    v.normal = gn * v.normal;
                }
            }
            std::vector<uint32_t> idx;
            if (prim.indices) {
                idx.resize(prim.indices->count);
                for (size_t k = 0; k < idx.size(); ++k) idx[k] = (uint32_t)cgltf_accessor_read_index(prim.indices, k);
            } else {
                idx.resize(pos->count);
                for (size_t k = 0; k < idx.size(); ++k) idx[k] = (uint32_t)k;
            }
            if (!nrm) {
                proc::MeshData md{verts, idx};
                md.RecalculateNormals();
                verts = md.vertices;
            }
            for (auto& v : verts) v.normal = glm::length(v.normal) > 0 ? glm::normalize(v.normal) : glm::vec3(0, 1, 0);
            SubMesh sm;
            sm.node = nodeIdx;
            sm.material = getMaterial(prim.material);
            if (rigid) {   // skinned to its own node, all weight on it
                joints.assign(verts.size(), glm::u16vec4(0));
                weights.assign(verts.size(), glm::vec4(1, 0, 0, 0));
                sm.joints.push_back(nodeIdx);
                sm.inverseBind.push_back(glm::inverse(globals[nodeIdx]));
                sm.mesh = std::make_unique<Mesh>(verts, idx, &joints, &weights);
                model->meshes.push_back(std::move(sm));
                continue;
            }
            sm.mesh = std::make_unique<Mesh>(verts, idx, useSkin ? &joints : nullptr, useSkin ? &weights : nullptr);
            if (useSkin) {
                const cgltf_skin* skin = node.skin;
                for (size_t j = 0; j < skin->joints_count; ++j) {
                    sm.joints.push_back(remap[skin->joints[j] - data->nodes]);
                    glm::mat4 ib(1.0f);
                    if (skin->inverse_bind_matrices) cgltf_accessor_read_float(skin->inverse_bind_matrices, j, glm::value_ptr(ib), 16);
                    sm.inverseBind.push_back(ib);
                }
                model->skinned = true;
                if (model->rootMotionNode < 0 && !sm.joints.empty()) model->rootMotionNode = sm.joints[0];
            }
            model->meshes.push_back(std::move(sm));
        }
    }

    // Animations
    for (size_t ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation& anim = data->animations[ai];
        AnimationClip clip;
        clip.name = anim.name ? anim.name : "Clip " + std::to_string(ai);
        for (size_t c = 0; c < anim.channels_count; ++c) {
            const auto& ch = anim.channels[c];
            if (!ch.target_node || !ch.sampler) continue;
            AnimChannel out;
            out.node = remap[ch.target_node - data->nodes];
            if (ch.target_path == cgltf_animation_path_type_translation) out.path = 0;
            else if (ch.target_path == cgltf_animation_path_type_rotation) out.path = 1;
            else if (ch.target_path == cgltf_animation_path_type_scale) out.path = 2;
            else continue;
            const auto* in = ch.sampler->input;
            const auto* val = ch.sampler->output;
            bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
            out.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
            int comps = out.path == 1 ? 4 : 3;
            for (size_t k = 0; k < in->count; ++k) {
                float t;
                cgltf_accessor_read_float(in, k, &t, 1);
                glm::vec4 v(0, 0, 0, 1);
                cgltf_accessor_read_float(val, cubic ? k * 3 + 1 : k, glm::value_ptr(v), comps);
                out.times.push_back(t);
                out.values.push_back(v);
                clip.duration = std::max(clip.duration, t);
            }
            clip.channels.push_back(std::move(out));
        }
        model->clips.push_back(std::move(clip));
    }
    cgltf_free(data);
    if (model->materials.empty()) getMaterial(nullptr);
    ComputeBounds(*model);
    return model;
}

// ================================================================== FBX =====
static glm::mat4 ToGlm(const ufbx_matrix& m) {
    glm::mat4 r(1.0f);
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 3; ++rr) r[c][rr] = (float)m.cols[c].v[rr];
    return r;
}

static std::unique_ptr<Model> LoadFbx(const std::string& path) {
    ufbx_load_opts opts{};
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0f;
    opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    opts.generate_missing_normals = true;
    ufbx_error err;
    std::string full = AssetPath(path);
    ufbx_scene* scene = ufbx_load_file(full.c_str(), &opts, &err);
    if (!scene) { EMBER_ERROR("Could not load FBX '%s': %s", path.c_str(), err.description.data); return nullptr; }
    auto model = std::make_unique<Model>();
    model->path = path;
    fs::path dir = fs::path(full).parent_path();

    for (size_t i = 0; i < scene->nodes.count; ++i) {
        const ufbx_node* n = scene->nodes.data[i];
        ModelNode mn;
        mn.name = n->name.data;
        mn.parent = n->parent ? (int)n->parent->typed_id : -1;
        mn.t = {(float)n->local_transform.translation.x, (float)n->local_transform.translation.y, (float)n->local_transform.translation.z};
        mn.r = glm::quat((float)n->local_transform.rotation.w, (float)n->local_transform.rotation.x,
                         (float)n->local_transform.rotation.y, (float)n->local_transform.rotation.z);
        mn.s = {(float)n->local_transform.scale.x, (float)n->local_transform.scale.y, (float)n->local_transform.scale.z};
        model->nodes.push_back(mn);
    }
    std::vector<int> remap = SortNodes(model->nodes);

    std::map<const ufbx_material*, int> matIndex;
    std::map<std::string, std::shared_ptr<Texture>> texCache;
    auto texOf = [&](const ufbx_texture* t) -> std::shared_ptr<Texture> {
        if (!t) return nullptr;
        std::string key = t->filename.data;
        auto it = texCache.find(key);
        if (it != texCache.end()) return it->second;
        std::shared_ptr<Texture> tex;
        if (t->content.size) tex = Texture::LoadFromMemory((const uint8_t*)t->content.data, t->content.size, key);
        if (!tex) {
            for (fs::path cand : {fs::path(t->filename.data), dir / t->relative_filename.data, dir / fs::path(t->filename.data).filename()})
                if (!cand.empty() && fs::exists(cand)) { tex = LoadImageFile(cand, true); break; }
        }
        if (tex && t->content.size) {}
        texCache[key] = tex;
        return tex;
    };
    auto getMaterial = [&](const ufbx_material* m) -> int {
        auto it = matIndex.find(m);
        if (it != matIndex.end()) return it->second;
        ModelMaterial mm;
        if (m) {
            mm.name = m->name.data;
            const auto& bc = m->pbr.base_color.has_value ? m->pbr.base_color : m->fbx.diffuse_color;
            if (bc.has_value) mm.material.color = glm::vec4((float)bc.value_vec4.x, (float)bc.value_vec4.y, (float)bc.value_vec4.z, 1.0f);
            if (m->pbr.roughness.has_value) mm.material.roughness = (float)m->pbr.roughness.value_real;
            if (m->pbr.metalness.has_value) mm.material.metallic = (float)m->pbr.metalness.value_real;
            mm.albedo = texOf(m->pbr.base_color.texture ? m->pbr.base_color.texture : m->fbx.diffuse_color.texture);
            mm.normal = texOf(m->pbr.normal_map.texture ? m->pbr.normal_map.texture : m->fbx.normal_map.texture);
            if (mm.albedo) mm.material.color = glm::vec4(1.0f);
            if (mm.albedo && mm.albedo->hasAlpha) mm.material.alphaCutoff = 0.4f;
        }
        mm.material.albedo = mm.albedo.get();
        mm.material.normal = mm.normal.get();
        model->materials.push_back(mm);
        return matIndex[m] = (int)model->materials.size() - 1;
    };

    std::vector<uint32_t> triIdx;
    for (size_t ni = 0; ni < scene->nodes.count; ++ni) {
        const ufbx_node* node = scene->nodes.data[ni];
        const ufbx_mesh* mesh = node->mesh;
        if (!mesh) continue;
        const ufbx_skin_deformer* skin = mesh->skin_deformers.count ? mesh->skin_deformers.data[0] : nullptr;
        triIdx.resize(mesh->max_face_triangles * 3);
        size_t partCount = std::max<size_t>(mesh->material_parts.count, 1);
        for (size_t p = 0; p < partCount; ++p) {
            std::vector<Vertex> verts;
            std::vector<glm::u16vec4> joints;
            std::vector<glm::vec4> weights;
            std::vector<uint32_t> idx;
            auto addFace = [&](ufbx_face face) {
                uint32_t n = ufbx_triangulate_face(triIdx.data(), triIdx.size(), mesh, face);
                for (uint32_t k = 0; k < n * 3; ++k) {
                    uint32_t ix = triIdx[k];
                    Vertex v{};
                    ufbx_vec3 pp = ufbx_get_vertex_vec3(&mesh->vertex_position, ix);
                    v.position = {(float)pp.x, (float)pp.y, (float)pp.z};
                    if (mesh->vertex_normal.exists) {
                        ufbx_vec3 nn = ufbx_get_vertex_vec3(&mesh->vertex_normal, ix);
                        v.normal = {(float)nn.x, (float)nn.y, (float)nn.z};
                    }
                    if (mesh->vertex_uv.exists) {
                        ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix);
                        v.uv = {(float)uv.x, (float)uv.y};
                    }
                    if (skin) {
                        uint32_t vert = mesh->vertex_indices.data[ix];
                        const ufbx_skin_vertex& sv = skin->vertices.data[vert];
                        glm::u16vec4 j(0);
                        glm::vec4 w(0);
                        for (uint32_t q = 0; q < std::min<uint32_t>(sv.num_weights, 4); ++q) {
                            const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + q];
                            j[q] = (uint16_t)sw.cluster_index;
                            w[q] = (float)sw.weight;
                        }
                        float sum = w.x + w.y + w.z + w.w;
                        weights.push_back(sum > 0 ? w / sum : glm::vec4(1, 0, 0, 0));
                        joints.push_back(j);
                    } else {
                        glm::mat4 g = ToGlm(node->geometry_to_world);
                        v.position = glm::vec3(g * glm::vec4(v.position, 1.0f));
                        v.normal = glm::mat3(glm::transpose(glm::inverse(glm::mat3(g)))) * v.normal;
                    }
                    v.normal = glm::length(v.normal) > 0 ? glm::normalize(v.normal) : glm::vec3(0, 1, 0);
                    idx.push_back((uint32_t)verts.size());
                    verts.push_back(v);
                }
            };
            if (mesh->material_parts.count) {
                const ufbx_mesh_part& part = mesh->material_parts.data[p];
                for (size_t f = 0; f < part.face_indices.count; ++f) addFace(mesh->faces.data[part.face_indices.data[f]]);
            } else {
                for (size_t f = 0; f < mesh->faces.count; ++f) addFace(mesh->faces.data[f]);
            }
            if (idx.empty()) continue;
            SubMesh sm;
            sm.node = remap[node->typed_id];
            const ufbx_material* mat = nullptr;
            if (mesh->material_parts.count && p < node->materials.count) mat = node->materials.data[p];
            else if (node->materials.count) mat = node->materials.data[0];
            sm.material = getMaterial(mat);
            sm.mesh = std::make_unique<Mesh>(verts, idx, skin ? &joints : nullptr, skin ? &weights : nullptr);
            if (skin) {
                for (size_t c = 0; c < skin->clusters.count; ++c) {
                    const ufbx_skin_cluster* cl = skin->clusters.data[c];
                    sm.joints.push_back(cl->bone_node ? remap[cl->bone_node->typed_id] : 0);
                    sm.inverseBind.push_back(ToGlm(cl->geometry_to_bone));
                }
                model->skinned = true;
                if (model->rootMotionNode < 0 && !sm.joints.empty()) {
                    // the hips: the top-most joint
                    int best = sm.joints[0];
                    for (int j : sm.joints) {
                        int depth = 0, d2 = 0;
                        for (int q = j; q >= 0; q = model->nodes[q].parent) ++depth;
                        for (int q = best; q >= 0; q = model->nodes[q].parent) ++d2;
                        if (depth < d2) best = j;
                    }
                    model->rootMotionNode = best;
                }
            }
            model->meshes.push_back(std::move(sm));
        }
    }

    // Animations: sample every stack at 30 fps (robust for any FBX curve setup)
    for (size_t s = 0; s < scene->anim_stacks.count; ++s) {
        const ufbx_anim_stack* stack = scene->anim_stacks.data[s];
        AnimationClip clip;
        clip.name = stack->name.data;
        double t0 = stack->time_begin, t1 = stack->time_end;
        clip.duration = (float)std::max(0.0, t1 - t0);
        int frames = std::max(2, (int)std::ceil(clip.duration * 30.0) + 1);
        for (size_t ni = 0; ni < scene->nodes.count; ++ni) {
            const ufbx_node* node = scene->nodes.data[ni];
            if (node->is_root) continue;
            AnimChannel ct, cr, cs;
            ct.node = cr.node = cs.node = remap[node->typed_id];
            ct.path = 0; cr.path = 1; cs.path = 2;
            bool moves = false;
            for (int f = 0; f < frames; ++f) {
                double t = t0 + (t1 - t0) * f / (frames - 1);
                ufbx_transform tr = ufbx_evaluate_transform(stack->anim, node, t);
                float time = (float)(t - t0);
                ct.times.push_back(time); cr.times.push_back(time); cs.times.push_back(time);
                ct.values.push_back({(float)tr.translation.x, (float)tr.translation.y, (float)tr.translation.z, 0});
                cr.values.push_back({(float)tr.rotation.x, (float)tr.rotation.y, (float)tr.rotation.z, (float)tr.rotation.w});
                cs.values.push_back({(float)tr.scale.x, (float)tr.scale.y, (float)tr.scale.z, 0});
                if (f && (ct.values[f] != ct.values[0] || cr.values[f] != cr.values[0] || cs.values[f] != cs.values[0])) moves = true;
            }
            if (!moves) continue;   // skip constant nodes to save memory
            clip.channels.push_back(std::move(ct));
            clip.channels.push_back(std::move(cr));
            clip.channels.push_back(std::move(cs));
        }
        if (!clip.channels.empty()) model->clips.push_back(std::move(clip));
    }
    ufbx_free_scene(scene);
    if (model->materials.empty()) getMaterial(nullptr);
    ComputeBounds(*model);
    return model;
}

std::unique_ptr<Model> Model::Load(const std::string& path) {
    std::string ext = fs::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    std::unique_ptr<Model> m;
    if (ext == ".gltf" || ext == ".glb") m = LoadGltf(path);
    else if (ext == ".fbx") m = LoadFbx(path);
    if (m) {
        size_t tris = 0;
        for (auto& s : m->meshes) tris += s.mesh->IndexCount() / 3;
        glm::vec3 size = m->boundsMax - m->boundsMin;
        EMBER_INFO("Imported '%s': %zu meshes, %zu triangles, %zu nodes, %zu animations%s, size %.2f x %.2f x %.2f m", path.c_str(),
                   m->meshes.size(), tris, m->nodes.size(), m->clips.size(), m->skinned ? ", skinned" : "", size.x, size.y, size.z);
    }
    return m;
}

} // namespace ember
