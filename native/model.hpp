#pragma once
// glTF loading and an offscreen SDL_GPU (Vulkan) renderer for the chat's 3D viewer.
#include "pictures.hpp"
#include <array>
#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define CGLTF_IMPLEMENTATION
#include "../vendor/cgltf/cgltf.h"
#pragma GCC diagnostic pop

struct Vec {
    float x = 0, y = 0, z = 0;
    Vec operator+(Vec o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec operator-(Vec o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(Vec o) const { return x * o.x + y * o.y + z * o.z; }
    Vec cross(Vec o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    Vec unit() const {
        float l = length();
        return l > 1e-20f ? *this * (1 / l) : Vec{0, 1, 0};
    }
};
struct Mat { // Column major
    float m[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Mat operator*(const Mat &o) const {
        Mat r;
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < 4; ++i)
                r.m[c * 4 + i] = m[i] * o.m[c * 4] + m[4 + i] * o.m[c * 4 + 1] + m[8 + i] * o.m[c * 4 + 2] +
                                 m[12 + i] * o.m[c * 4 + 3];
        return r;
    }
    Vec point(Vec p) const { return turn(p) + Vec{m[12], m[13], m[14]}; }
    Vec turn(Vec p) const {
        return {m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z,
                m[2] * p.x + m[6] * p.y + m[10] * p.z};
    }
    Vec column(int c) const { return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]}; }
    float determinant() const { return column(0).dot(column(1).cross(column(2))); }
    Mat normals() const { // Cofactor matrix: right for non-uniform scale, sign handled by the shader's unit().
        Vec a = column(1).cross(column(2)), b = column(2).cross(column(0)), c = column(0).cross(column(1));
        float k = determinant() < 0 ? -1.f : 1.f;
        Mat r;
        Vec v[] = {a * k, b * k, c * k};
        for (int i = 0; i < 3; ++i)
            r.m[i * 4] = v[i].x, r.m[i * 4 + 1] = v[i].y, r.m[i * 4 + 2] = v[i].z;
        return r;
    }
    static Mat trs(const float *t, const float *q, const float *s) {
        float x = q[0], y = q[1], z = q[2], w = q[3];
        Mat r;
        float k[] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                     2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                     2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1};
        for (int i = 0; i < 16; ++i)
            r.m[i] = i < 12 ? k[i] * s[i / 4] : k[i];
        return r;
    }
};
struct Vertex {
    Vec position, normal;
    float uv[2];
    Uint8 color[4];
};
struct Model {
    struct Node {
        int parent = -1;
        float t[3]{}, r[4]{0, 0, 0, 1}, s[3]{1, 1, 1};
        bool fixed = false;
        Mat matrix, world;
    };
    struct Material {
        float base[4]{1, 1, 1, 1}, emissive[3]{}, cutoff = .5f, metal = 1, rough = 1, normal = 1, occlusion = 1;
        float axes[4]{1, 0, 0, 1}, offset[2]{};
        int maps[5]{-1, -1, -1, -1, -1}, mode = 0;
        bool both = false, unlit = false;
    };
    struct Part {
        int node, skin, material;
        Uint32 first, count, index, indices;
        Vec center;
    };
    struct Skin {
        std::vector<int> joints;
        std::vector<Mat> inverse;
    };
    struct Channel {
        int node, path; // 0 move, 1 rotate, 2 scale
        int mode;       // 0 linear, 1 step, 2 cubic
        std::vector<float> times, values;
    };
    struct Weights {
        Uint16 joint[4];
        float weight[4];
    };
    std::vector<Node> nodes;
    std::vector<int> order;
    std::vector<Material> materials;
    std::vector<Part> parts;
    std::vector<Skin> skins;
    std::vector<Channel> channels;
    std::vector<Vertex> vertices, posed;
    std::vector<Weights> weights; // Parallel to vertices; empty without skins.
    std::vector<Uint32> indices;
    std::vector<SDL_Surface *> images;
    float duration = 0;
    Vec center;
    float radius = 1;
    bool compressed = false; // Needs Blender to unpack.

    Model() = default;
    Model(const Model &) = delete;
    ~Model() {
        for (auto s : images)
            SDL_DestroySurface(s);
    }
    [[noreturn]] static void fail(const char *why) { throw std::runtime_error(why); }

    void pose(float time) {
        for (auto &c : channels) {
            auto &n = nodes[c.node];
            const int width = c.path == 1 ? 4 : 3, stride = width * (c.mode == 2 ? 3 : 1), last = c.times.size() - 1;
            int hi = std::upper_bound(c.times.begin(), c.times.end(), time) - c.times.begin();
            int a = std::clamp(hi - 1, 0, last), b = std::min(a + 1, last);
            float span = c.times[b] - c.times[a], u = span > 0 ? std::clamp((time - c.times[a]) / span, 0.f, 1.f) : 0;
            const int mid = c.mode == 2 ? width : 0;
            const float *p = &c.values[a * stride + mid], *q = &c.values[b * stride + mid];
            float out[4], sign = 1;
            if (c.path == 1 && c.mode == 0 && p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0)
                sign = -1;
            for (int i = 0; i < width; ++i) {
                if (c.mode == 1)
                    out[i] = p[i];
                else if (c.mode == 0)
                    out[i] = p[i] * (1 - u) + q[i] * sign * u;
                else {
                    float u2 = u * u, u3 = u2 * u;
                    out[i] = (2 * u3 - 3 * u2 + 1) * p[i] + (u3 - 2 * u2 + u) * span * p[i + width] +
                             (3 * u2 - 2 * u3) * q[i] + (u3 - u2) * span * q[i - width];
                }
            }
            if (c.path == 1) {
                float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
                for (int i = 0; i < 4; ++i)
                    n.r[i] = l > 0 ? out[i] / l : i == 3;
            } else
                std::copy(out, out + 3, c.path ? n.s : n.t);
        }
        for (int i : order) {
            auto &n = nodes[i];
            Mat local = n.fixed ? n.matrix : Mat::trs(n.t, n.r, n.s);
            n.world = n.parent < 0 ? local : nodes[n.parent].world * local;
        }
        if (weights.empty())
            return;
        if (posed.empty())
            posed = vertices;
        std::vector<Mat> joints;
        for (auto &part : parts) {
            if (part.skin < 0)
                continue;
            auto &skin = skins[part.skin];
            joints.resize(skin.joints.size());
            for (size_t i = 0; i < joints.size(); ++i)
                joints[i] = nodes[skin.joints[i]].world * skin.inverse[i];
            for (Uint32 v = part.first; v < part.first + part.count; ++v) {
                Vec p, n;
                for (int k = 0; k < 4; ++k)
                    if (float w = weights[v].weight[k]; w > 0) {
                        auto &j = joints[weights[v].joint[k]];
                        p = p + j.point(vertices[v].position) * w;
                        n = n + j.turn(vertices[v].normal) * w;
                    }
                posed[v].position = p;
                posed[v].normal = n.unit();
            }
        }
    }
    bool skinned() const { return !weights.empty(); }
    void measure() {
        Vec lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        auto &source = skinned() ? posed : vertices;
        for (auto &part : parts) {
            Vec a{1e30f, 1e30f, 1e30f}, b{-1e30f, -1e30f, -1e30f};
            for (Uint32 v = part.first; v < part.first + part.count; ++v) {
                Vec p = part.skin < 0 ? nodes[part.node].world.point(source[v].position) : source[v].position;
                if (!std::isfinite(p.x + p.y + p.z))
                    fail("The model has invalid coordinates.");
                a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)};
                b = {std::max(b.x, p.x), std::max(b.y, p.y), std::max(b.z, p.z)};
            }
            part.center = (a + b) * .5f;
            lo = {std::min(a.x, lo.x), std::min(a.y, lo.y), std::min(a.z, lo.z)};
            hi = {std::max(b.x, hi.x), std::max(b.y, hi.y), std::max(b.z, hi.z)};
        }
        center = (lo + hi) * .5f;
        radius = std::max(1e-6f, (hi - lo).length() * .5f);
    }

    static std::unique_ptr<Model> load(const std::string &path) {
        namespace fs = std::filesystem;
        static thread_local fs::path root;
        root = fs::weakly_canonical(fs::path(path)).parent_path();
        cgltf_options options{};
        // External buffers and images may only come from the model's own folder.
        options.file.read = [](const cgltf_memory_options *, const cgltf_file_options *, const char *name,
                               cgltf_size *size, void **data) {
            auto real = fs::weakly_canonical(name);
            auto rel = real.lexically_relative(root).string();
            if (rel.empty() || rel.starts_with(".."))
                return cgltf_result_file_not_found;
            size_t n = 0;
            auto bytes = SDL_LoadFile(real.c_str(), &n);
            if (!bytes || (size && *size > n)) {
                SDL_free(bytes);
                return cgltf_result_file_not_found;
            }
            *data = bytes;
            if (size && !*size)
                *size = n;
            return cgltf_result_success;
        };
        options.file.release = [](const cgltf_memory_options *, const cgltf_file_options *, void *data) {
            SDL_free(data);
        };
        cgltf_data *raw = nullptr;
        if (cgltf_parse_file(&options, path.c_str(), &raw) != cgltf_result_success)
            fail("This is not a readable glTF model.");
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
        auto model = std::make_unique<Model>();
        for (size_t i = 0; i < raw->extensions_required_count; ++i) {
            std::string e = raw->extensions_required[i];
            if (e == "KHR_draco_mesh_compression" || e == "EXT_meshopt_compression" || e == "KHR_texture_basisu") {
                model->compressed = true;
                return model;
            }
        }
        if (cgltf_load_buffers(&options, raw, path.c_str()) != cgltf_result_success ||
            cgltf_validate(raw) != cgltf_result_success)
            fail("The model file is damaged or refers to missing files.");
        model->read(raw, root);
        return model;
    }

  private:
    void read(cgltf_data *d, const std::filesystem::path &root) {
        // Reject by declared size before allocating anything for it.
        size_t vertexTotal = 0, indexTotal = 0;
        for (size_t i = 0; i < d->nodes_count; ++i)
            if (auto mesh = d->nodes[i].mesh)
                for (size_t k = 0; k < mesh->primitives_count; ++k) {
                    auto &p = mesh->primitives[k];
                    size_t n = p.attributes_count ? p.attributes[0].data->count : 0;
                    vertexTotal += n;
                    indexTotal += p.indices ? p.indices->count : n;
                }
        if (vertexTotal > 6000000 || indexTotal > 24000000)
            fail("This model is too heavy for the chat viewer.");

        std::map<const cgltf_image *, int> known;
        auto image = [&](const cgltf_texture_view &view) {
            if (!view.texture)
                return -1;
            auto source = view.texture->image ? view.texture->image
                          : view.texture->has_webp ? view.texture->webp_image : nullptr;
            if (!source)
                return -1;
            if (auto it = known.find(source); it != known.end())
                return it->second;
            SDL_Surface *s = nullptr;
            if (source->buffer_view) {
                if (auto bytes = cgltf_buffer_view_data(source->buffer_view))
                    s = decodePicture(bytes, source->buffer_view->size);
            } else if (source->uri && !strncmp(source->uri, "data:", 5)) {
                if (auto comma = strchr(source->uri, ',')) {
                    size_t n = strlen(comma + 1), size = n / 4 * 3;
                    while (n && comma[n] == '=')
                        --n, --size;
                    cgltf_options o{};
                    void *bytes = nullptr;
                    if (cgltf_load_buffer_base64(&o, size, comma + 1, &bytes) == cgltf_result_success) {
                        s = decodePicture(static_cast<Uint8 *>(bytes), size);
                        free(bytes);
                    }
                }
            } else if (source->uri && !strstr(source->uri, "://")) {
                std::string uri = source->uri;
                uri.resize(cgltf_decode_uri(uri.data()));
                auto file = std::filesystem::weakly_canonical(root / uri);
                auto rel = file.lexically_relative(root).string();
                if (!rel.empty() && !rel.starts_with(".."))
                    s = decode(file.string());
            }
            if (s && std::max(s->w, s->h) > 2048) {
                float k = 2048.f / std::max(s->w, s->h);
                if (auto small = shrink(s, std::max(1, int(s->w * k)), std::max(1, int(s->h * k)))) {
                    SDL_DestroySurface(s);
                    s = small;
                }
            }
            int id = -1;
            if (s) {
                id = images.size();
                images.push_back(s);
            }
            return known[source] = id;
        };
        for (size_t i = 0; i < d->materials_count; ++i) {
            auto &m = d->materials[i];
            Material out;
            auto &pbr = m.pbr_metallic_roughness;
            if (m.has_pbr_metallic_roughness) {
                std::copy(pbr.base_color_factor, pbr.base_color_factor + 4, out.base);
                out.metal = pbr.metallic_factor;
                out.rough = pbr.roughness_factor;
                out.maps[0] = image(pbr.base_color_texture);
                out.maps[1] = image(pbr.metallic_roughness_texture);
                if (pbr.base_color_texture.has_transform) {
                    auto &t = pbr.base_color_texture.transform;
                    float c = std::cos(t.rotation), s = std::sin(t.rotation);
                    float axes[] = {c * t.scale[0], -s * t.scale[0], s * t.scale[1], c * t.scale[1]};
                    std::copy(axes, axes + 4, out.axes);
                    std::copy(t.offset, t.offset + 2, out.offset);
                }
            } else
                out.metal = 0;
            out.maps[2] = image(m.normal_texture);
            out.maps[3] = image(m.occlusion_texture);
            out.maps[4] = image(m.emissive_texture);
            out.normal = m.normal_texture.texture ? m.normal_texture.scale : 1;
            out.occlusion = m.occlusion_texture.texture ? m.occlusion_texture.scale : 0;
            float k = m.has_emissive_strength ? m.emissive_strength.emissive_strength : 1;
            for (int c = 0; c < 3; ++c)
                out.emissive[c] = m.emissive_factor[c] * k;
            out.cutoff = m.alpha_cutoff;
            out.mode = m.alpha_mode == cgltf_alpha_mode_mask ? 1 : m.alpha_mode == cgltf_alpha_mode_blend ? 2 : 0;
            out.both = m.double_sided;
            out.unlit = m.unlit;
            materials.push_back(out);
        }
        Material plain;
        plain.metal = 0;
        plain.rough = .7f;
        plain.base[0] = plain.base[1] = plain.base[2] = .72f;
        plain.both = true;
        materials.push_back(plain);

        nodes.resize(d->nodes_count);
        for (size_t i = 0; i < d->nodes_count; ++i) {
            auto &n = d->nodes[i];
            auto &o = nodes[i];
            o.parent = n.parent ? int(n.parent - d->nodes) : -1;
            if (n.has_matrix) {
                o.fixed = true;
                std::copy(n.matrix, n.matrix + 16, o.matrix.m);
            }
            if (n.has_translation) std::copy(n.translation, n.translation + 3, o.t);
            if (n.has_rotation) std::copy(n.rotation, n.rotation + 4, o.r);
            if (n.has_scale) std::copy(n.scale, n.scale + 3, o.s);
        }
        for (size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].parent < 0)
                order.push_back(i);
        for (size_t at = 0; at < order.size(); ++at) // Parents before children.
            for (size_t k = 0; k < d->nodes[order[at]].children_count; ++k)
                order.push_back(d->nodes[order[at]].children[k] - d->nodes);

        for (size_t i = 0; i < d->skins_count; ++i) {
            auto &s = d->skins[i];
            Skin out;
            for (size_t k = 0; k < s.joints_count; ++k) {
                out.joints.push_back(s.joints[k] - d->nodes);
                Mat m;
                if (s.inverse_bind_matrices && k < s.inverse_bind_matrices->count)
                    cgltf_accessor_read_float(s.inverse_bind_matrices, k, m.m, 16);
                out.inverse.push_back(m);
            }
            skins.push_back(std::move(out));
        }
        std::vector<bool> shown(nodes.size(), !d->scene);
        if (d->scene)
            for (int i : order) {
                bool root = false;
                for (size_t k = 0; k < d->scene->nodes_count; ++k)
                    root |= d->scene->nodes[k] == &d->nodes[i];
                shown[i] = root || (nodes[i].parent >= 0 && shown[nodes[i].parent]);
            }
        for (int i : order)
            if (auto mesh = d->nodes[i].mesh; mesh && shown[i])
                for (size_t k = 0; k < mesh->primitives_count; ++k)
                    primitive(d, mesh->primitives[k], i);
        if (parts.empty())
            fail("There is nothing to show in this model.");

        if (d->animations_count) {
            auto &a = d->animations[0];
            for (size_t i = 0; i < a.channels_count; ++i) {
                auto &c = a.channels[i];
                int path = c.target_path == cgltf_animation_path_type_translation ? 0
                           : c.target_path == cgltf_animation_path_type_rotation  ? 1
                           : c.target_path == cgltf_animation_path_type_scale     ? 2 : -1;
                auto &s = *c.sampler;
                const int width = path == 1 ? 4 : 3, cubic = s.interpolation == cgltf_interpolation_type_cubic_spline;
                if (path < 0 || !c.target_node || !s.input->count || s.output->count < s.input->count * (cubic ? 3 : 1) ||
                    s.input->count > 1000000)
                    continue;
                Channel out{int(c.target_node - d->nodes), path,
                            cubic ? 2 : s.interpolation == cgltf_interpolation_type_step ? 1 : 0, {}, {}};
                nodes[out.node].fixed = false;
                out.times.resize(s.input->count);
                out.values.resize(s.output->count * width);
                for (size_t k = 0; k < out.times.size(); ++k)
                    cgltf_accessor_read_float(s.input, k, &out.times[k], 1);
                for (size_t k = 0; k < s.output->count; ++k)
                    cgltf_accessor_read_float(s.output, k, &out.values[k * width], width);
                if (!std::is_sorted(out.times.begin(), out.times.end()))
                    continue;
                duration = std::max(duration, out.times.back());
                channels.push_back(std::move(out));
            }
        }
        pose(0);
        measure();
    }
    void primitive(cgltf_data *d, const cgltf_primitive &p, int node) {
        if (p.type != cgltf_primitive_type_triangles && p.type != cgltf_primitive_type_triangle_strip &&
            p.type != cgltf_primitive_type_triangle_fan)
            return;
        const cgltf_accessor *at[6]{};
        int set = p.material ? p.material->pbr_metallic_roughness.base_color_texture.texcoord : 0;
        for (size_t i = 0; i < p.attributes_count; ++i) {
            auto &a = p.attributes[i];
            if (a.type == cgltf_attribute_type_position) at[0] = a.data;
            if (a.type == cgltf_attribute_type_normal) at[1] = a.data;
            if (a.type == cgltf_attribute_type_texcoord && a.index == set) at[2] = a.data;
            if (a.index) continue;
            if (a.type == cgltf_attribute_type_color) at[3] = a.data;
            if (a.type == cgltf_attribute_type_joints) at[4] = a.data;
            if (a.type == cgltf_attribute_type_weights) at[5] = a.data;
        }
        if (!at[0] || !at[0]->count)
            return;
        const Uint32 n = at[0]->count, first = vertices.size(), start = indices.size();
        for (auto a : at)
            if (a && a->count < n)
                return;
        auto skin = d->nodes[node].skin && at[4] && at[5] ? int(d->nodes[node].skin - d->skins) : -1;
        vertices.resize(first + n);
        for (Uint32 i = 0; i < n; ++i) {
            auto &v = vertices[first + i];
            cgltf_accessor_read_float(at[0], i, &v.position.x, 3);
            if (at[1]) cgltf_accessor_read_float(at[1], i, &v.normal.x, 3);
            v.uv[0] = v.uv[1] = 0;
            if (at[2]) cgltf_accessor_read_float(at[2], i, v.uv, 2);
            float c[4]{1, 1, 1, 1};
            if (at[3]) cgltf_accessor_read_float(at[3], i, c, cgltf_num_components(at[3]->type));
            for (int k = 0; k < 4; ++k)
                v.color[k] = Uint8(std::lround(std::clamp(c[k], 0.f, 1.f) * 255));
        }
        std::vector<Uint32> list(p.indices ? p.indices->count : n);
        for (size_t i = 0; i < list.size(); ++i)
            if ((list[i] = p.indices ? cgltf_accessor_read_index(p.indices, i) : i) >= n)
                fail("The model has invalid triangles.");
        if (p.type == cgltf_primitive_type_triangles)
            for (size_t i = 0; i + 2 < list.size(); i += 3)
                indices.insert(indices.end(), {first + list[i], first + list[i + 1], first + list[i + 2]});
        else
            for (size_t i = 2; i < list.size(); ++i) {
                bool fan = p.type == cgltf_primitive_type_triangle_fan;
                Uint32 a = fan ? list[0] : list[i - 2], b = list[i - 1], c = list[i];
                if (!fan && i % 2) std::swap(a, b);
                indices.insert(indices.end(), {first + a, first + b, first + c});
            }
        if (!at[1]) {
            for (size_t i = start; i < indices.size(); i += 3) {
                auto &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
                Vec face = (b.position - a.position).cross(c.position - a.position);
                for (auto v : {&a, &b, &c})
                    v->normal = v->normal + face;
            }
            for (Uint32 i = first; i < first + n; ++i)
                vertices[i].normal = vertices[i].normal.unit();
        }
        if (skin >= 0) {
            weights.resize(first + n);
            for (Uint32 i = 0; i < n; ++i) {
                cgltf_uint joint[4]{};
                float w[4]{}, sum = 0;
                cgltf_accessor_read_uint(at[4], i, joint, 4);
                cgltf_accessor_read_float(at[5], i, w, 4);
                for (int k = 0; k < 4; ++k) {
                    if (w[k] > 0 && joint[k] >= skins[skin].joints.size())
                        fail("The model's skeleton is damaged.");
                    sum += w[k] = std::max(0.f, w[k]);
                }
                for (int k = 0; k < 4; ++k)
                    weights[first + i].joint[k] = joint[k], weights[first + i].weight[k] = sum > 0 ? w[k] / sum : k == 0;
                if (sum <= 0)
                    weights[first + i].joint[0] = 0;
            }
        }
        if (indices.size() > start)
            parts.push_back({node, skin, p.material ? int(p.material - d->materials) : int(materials.size()) - 1, first, n,
                             start, Uint32(indices.size() - start), {}});
    }
};
struct Camera {
    float yaw = .65f, pitch = .32f, zoom = 1;
    Vec pan;
    Vec back() const {
        return {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
    }
    Vec right() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }
    Vec up() const { return back().cross(right()); }
};

// One device shared by every viewer. Frames are read back, so the interface keeps its own renderer.
class ModelGpu {
    SDL_GPUDevice *device = nullptr;
    SDL_GPUShader *vert = nullptr, *frag = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTexture *white = nullptr;
    std::map<int, SDL_GPUGraphicsPipeline *> pipelines;
    SDL_GPUTextureFormat depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_4;
    SDL_GPUTexture *color = nullptr, *resolved = nullptr, *depth = nullptr;
    SDL_GPUTransferBuffer *readback = nullptr;
    int width = 0, height = 0;
    static void need(bool ok) {
        if (!ok)
            throw std::runtime_error(std::string("3D: ") + SDL_GetError());
    }
    SDL_GPUGraphicsPipeline *pipeline(int cull, bool blend, bool wire) {
        auto &p = pipelines[cull | blend << 2 | wire << 3];
        if (p)
            return p;
        SDL_GPUVertexBufferDescription buffer{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute at[] = {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, position)},
                                       {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, normal)},
                                       {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)},
                                       {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, color)}};
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        if (blend)
            target.blend_state = {SDL_GPU_BLENDFACTOR_SRC_ALPHA, SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                  SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDFACTOR_ONE,
                                  SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_GPU_BLENDOP_ADD, 0, true, false, 0, 0};
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vert;
        info.fragment_shader = frag;
        info.vertex_input_state = {&buffer, 1, at, 4};
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = wire ? SDL_GPU_FILLMODE_LINE : SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
        info.rasterizer_state.front_face =
            cull == 2 ? SDL_GPU_FRONTFACE_CLOCKWISE : SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        info.rasterizer_state.enable_depth_clip = true;
        info.multisample_state.sample_count = samples;
        info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.enable_depth_write = !blend;
        info.target_info = {&target, 1, depthFormat, true, 0, 0, 0};
        need(p = SDL_CreateGPUGraphicsPipeline(device, &info));
        return p;
    }
    SDL_GPUTexture *upload(SDL_Surface *s, bool srgb) {
        SDL_GPUTextureCreateInfo info{};
        info.format = srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = s->w;
        info.height = s->h;
        info.layer_count_or_depth = 1;
        info.num_levels = 1 + int(std::log2(std::max(s->w, s->h)));
        auto t = SDL_CreateGPUTexture(device, &info);
        need(t);
        SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, Uint32(s->w * s->h * 4), 0};
        auto buffer = SDL_CreateGPUTransferBuffer(device, &tb);
        need(buffer);
        auto to = static_cast<Uint8 *>(SDL_MapGPUTransferBuffer(device, buffer, false));
        need(to);
        for (int y = 0; y < s->h; ++y)
            memcpy(to + y * s->w * 4, static_cast<Uint8 *>(s->pixels) + y * s->pitch, s->w * 4);
        SDL_UnmapGPUTransferBuffer(device, buffer);
        auto cmd = SDL_AcquireGPUCommandBuffer(device);
        auto pass = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo from{buffer, 0, Uint32(s->w), Uint32(s->h)};
        SDL_GPUTextureRegion region{t, 0, 0, 0, 0, 0, Uint32(s->w), Uint32(s->h), 1};
        SDL_UploadToGPUTexture(pass, &from, &region, false);
        SDL_EndGPUCopyPass(pass);
        if (info.num_levels > 1)
            SDL_GenerateMipmapsForGPUTexture(cmd, t);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device, buffer);
        return t;
    }
    void copy(SDL_GPUBuffer *to, const void *data, Uint32 size, bool cycle = false) {
        SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
        auto buffer = SDL_CreateGPUTransferBuffer(device, &tb);
        need(buffer);
        auto map = SDL_MapGPUTransferBuffer(device, buffer, false);
        need(map);
        memcpy(map, data, size);
        SDL_UnmapGPUTransferBuffer(device, buffer);
        auto cmd = SDL_AcquireGPUCommandBuffer(device);
        auto pass = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation from{buffer, 0};
        SDL_GPUBufferRegion region{to, 0, size};
        SDL_UploadToGPUBuffer(pass, &from, &region, cycle);
        SDL_EndGPUCopyPass(pass);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device, buffer);
    }
    void releaseTargets() {
        for (auto t : {&color, &resolved, &depth}) {
            if (*t)
                SDL_ReleaseGPUTexture(device, *t);
            *t = nullptr;
        }
        if (readback)
            SDL_ReleaseGPUTransferBuffer(device, readback);
        readback = nullptr;
        width = height = 0;
    }
    void targets(int w, int h) {
        if (w == width && h == height)
            return;
        releaseTargets();
        auto make = [&](SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage, SDL_GPUSampleCount count) {
            SDL_GPUTextureCreateInfo info{};
            info.format = format;
            info.usage = usage;
            info.width = w;
            info.height = h;
            info.layer_count_or_depth = info.num_levels = 1;
            info.sample_count = count;
            auto t = SDL_CreateGPUTexture(device, &info);
            need(t);
            return t;
        };
        color = make(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, samples);
        if (samples != SDL_GPU_SAMPLECOUNT_1)
            resolved = make(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, SDL_GPU_SAMPLECOUNT_1);
        depth = make(depthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, samples);
        SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(w * h * 4), 0};
        need(readback = SDL_CreateGPUTransferBuffer(device, &tb));
        width = w;
        height = h;
    }

  public:
    struct Mesh {
        SDL_GPUBuffer *vertices = nullptr, *indices = nullptr;
        std::map<std::pair<int, bool>, SDL_GPUTexture *> textures;
    };
    ModelGpu() {
        try {
            static const Uint32 vs[] = {
#include "shaders/model.vert.inc"
            };
            static const Uint32 fs[] = {
#include "shaders/model.frag.inc"
            };
            need(device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"));
            auto shader = [&](const Uint32 *code, size_t size, SDL_GPUShaderStage stage, int maps) {
                SDL_GPUShaderCreateInfo info{};
                info.code = reinterpret_cast<const Uint8 *>(code);
                info.code_size = size;
                info.entrypoint = "main";
                info.format = SDL_GPU_SHADERFORMAT_SPIRV;
                info.stage = stage;
                info.num_samplers = maps;
                info.num_uniform_buffers = 1;
                return SDL_CreateGPUShader(device, &info);
            };
            need(vert = shader(vs, sizeof vs, SDL_GPU_SHADERSTAGE_VERTEX, 0));
            need(frag = shader(fs, sizeof fs, SDL_GPU_SHADERSTAGE_FRAGMENT, 5));
            SDL_GPUSamplerCreateInfo sample{};
            sample.min_filter = sample.mag_filter = SDL_GPU_FILTER_LINEAR;
            sample.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
            sample.address_mode_u = sample.address_mode_v = sample.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
            sample.max_anisotropy = 8;
            sample.enable_anisotropy = true;
            sample.max_lod = 16;
            need(sampler = SDL_CreateGPUSampler(device, &sample));
            if (!SDL_GPUTextureSupportsFormat(device, depthFormat, SDL_GPU_TEXTURETYPE_2D,
                                              SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
                depthFormat = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
            if (!SDL_GPUTextureSupportsSampleCount(device, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, samples) ||
                !SDL_GPUTextureSupportsSampleCount(device, depthFormat, samples))
                samples = SDL_GPU_SAMPLECOUNT_1;
            auto one = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
            memset(one->pixels, 255, 4);
            white = upload(one, false);
            SDL_DestroySurface(one);
        } catch (...) {
            close();
            throw;
        }
    }
    ModelGpu(const ModelGpu &) = delete;
    ~ModelGpu() { close(); }
    void close() {
        if (!device)
            return;
        SDL_WaitForGPUIdle(device);
        releaseTargets();
        for (auto &[_, p] : pipelines)
            if (p) SDL_ReleaseGPUGraphicsPipeline(device, p);
        pipelines.clear();
        if (white) SDL_ReleaseGPUTexture(device, white);
        if (sampler) SDL_ReleaseGPUSampler(device, sampler);
        if (vert) SDL_ReleaseGPUShader(device, vert);
        if (frag) SDL_ReleaseGPUShader(device, frag);
        SDL_DestroyGPUDevice(device);
        device = nullptr;
    }
    void release(Mesh &mesh) {
        if (mesh.vertices) SDL_ReleaseGPUBuffer(device, mesh.vertices);
        if (mesh.indices) SDL_ReleaseGPUBuffer(device, mesh.indices);
        for (auto &[_, t] : mesh.textures)
            SDL_ReleaseGPUTexture(device, t);
        mesh = {};
    }
    void prepare(Model &model, Mesh &mesh) {
        auto buffer = [&](SDL_GPUBufferUsageFlags usage, const void *data, size_t size) {
            SDL_GPUBufferCreateInfo info{usage, Uint32(size), 0};
            auto b = SDL_CreateGPUBuffer(device, &info);
            need(b);
            copy(b, data, size);
            return b;
        };
        auto &v = model.skinned() ? model.posed : model.vertices;
        mesh.vertices = buffer(SDL_GPU_BUFFERUSAGE_VERTEX, v.data(), v.size() * sizeof(Vertex));
        mesh.indices = buffer(SDL_GPU_BUFFERUSAGE_INDEX, model.indices.data(), model.indices.size() * 4);
        for (auto &m : model.materials)
            for (int i = 0; i < 5; ++i)
                if (m.maps[i] >= 0) {
                    bool srgb = i == 0 || i == 4;
                    auto &t = mesh.textures[{m.maps[i], srgb}];
                    if (!t)
                        t = upload(model.images[m.maps[i]], srgb);
                }
        for (auto &s : model.images) { // The GPU has its copy now.
            SDL_DestroySurface(s);
            s = nullptr;
        }
        model.images.clear();
    }
    void repose(Model &model, Mesh &mesh) {
        if (model.skinned())
            copy(mesh.vertices, model.posed.data(), model.posed.size() * sizeof(Vertex), true);
    }
    // Returns tightly packed RGBA rows.
    std::vector<Uint8> render(const Model &model, Mesh &mesh, const Camera &cam, int w, int h, bool wire, SDL_FColor clear) {
        targets(w, h);
        const float fov = .62f, f = 1 / std::tan(fov / 2), aspect = float(w) / h;
        float distance = model.radius / std::sin(fov / 2) * std::max(1.f, 1 / aspect) * cam.zoom;
        Vec target = model.center + cam.pan, eye = target + cam.back() * distance;
        float reach = (eye - model.center).length();
        float far = reach + model.radius * 1.1f, near = std::max(reach - model.radius * 1.1f, far * .0005f);
        Mat view, projection;
        Vec x = cam.right(), y = cam.up(), z = cam.back();
        for (int i = 0; auto axis : {x, y, z}) {
            view.m[i] = axis.x, view.m[4 + i] = axis.y, view.m[8 + i] = axis.z, view.m[12 + i] = -axis.dot(eye);
            ++i;
        }
        std::fill(projection.m, projection.m + 16, 0.f);
        projection.m[0] = f / aspect;
        projection.m[5] = f;
        projection.m[10] = far / (near - far);
        projection.m[11] = -1;
        projection.m[14] = near * far / (near - far);
        const Mat vp = projection * view;

        std::vector<const Model::Part *> list;
        for (auto &p : model.parts)
            list.push_back(&p);
        auto blended = [&](const Model::Part *p) { return !wire && model.materials[p->material].mode == 2; };
        std::stable_sort(list.begin(), list.end(), [&](auto a, auto b) {
            if (blended(a) != blended(b)) return blended(b);
            return blended(a) && (a->center - eye).length() > (b->center - eye).length();
        });
        for (auto p : list) // Pipelines cannot be created inside a render pass on every driver.
            pipeline(0, blended(p), wire), pipeline(1, blended(p), wire), pipeline(2, blended(p), wire);

        auto cmd = SDL_AcquireGPUCommandBuffer(device);
        need(cmd);
        SDL_GPUColorTargetInfo out{};
        out.texture = color;
        out.clear_color = clear;
        out.load_op = SDL_GPU_LOADOP_CLEAR;
        out.store_op = resolved ? SDL_GPU_STOREOP_RESOLVE : SDL_GPU_STOREOP_STORE;
        out.resolve_texture = resolved;
        SDL_GPUDepthStencilTargetInfo ds{};
        ds.texture = depth;
        ds.clear_depth = 1;
        ds.load_op = SDL_GPU_LOADOP_CLEAR;
        ds.store_op = SDL_GPU_STOREOP_DONT_CARE;
        ds.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        ds.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, &ds);
        SDL_GPUBufferBinding vb{mesh.vertices, 0}, ib{mesh.indices, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        Vec light = (x * .45f + y * .75f + z * .6f).unit();
        for (auto p : list) {
            auto &m = model.materials[p->material];
            const Mat world = p->skin < 0 ? model.nodes[p->node].world : Mat{};
            SDL_BindGPUGraphicsPipeline(
                pass, pipeline(m.both || wire ? 0 : world.determinant() < 0 ? 2 : 1, blended(p), wire));
            Mat frame[] = {vp, world, world.normals()};
            SDL_PushGPUVertexUniformData(cmd, 0, frame, sizeof frame);
            float u[] = {m.base[0], m.base[1], m.base[2], m.base[3], m.emissive[0], m.emissive[1], m.emissive[2], m.cutoff,
                         m.metal, m.rough, m.normal, m.occlusion, eye.x, eye.y, eye.z, float(m.mode),
                         light.x, light.y, light.z, float(m.unlit), m.axes[0], m.axes[1], m.axes[2], m.axes[3],
                         m.offset[0], m.offset[1], float(m.maps[2] >= 0), float(wire)};
            SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof u);
            SDL_GPUTextureSamplerBinding maps[5];
            for (int i = 0; i < 5; ++i) {
                auto it = mesh.textures.find({m.maps[i], i == 0 || i == 4});
                maps[i] = {m.maps[i] >= 0 && it != mesh.textures.end() ? it->second : white, sampler};
            }
            SDL_BindGPUFragmentSamplers(pass, 0, maps, 5);
            SDL_DrawGPUIndexedPrimitives(pass, p->indices, 1, p->index, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
        auto copyPass = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion region{resolved ? resolved : color, 0, 0, 0, 0, 0, Uint32(w), Uint32(h), 1};
        SDL_GPUTextureTransferInfo to{readback, 0, Uint32(w), Uint32(h)};
        SDL_DownloadFromGPUTexture(copyPass, &region, &to);
        SDL_EndGPUCopyPass(copyPass);
        auto fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        need(fence);
        SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);
        auto from = static_cast<Uint8 *>(SDL_MapGPUTransferBuffer(device, readback, false));
        need(from);
        std::vector<Uint8> pixels(from, from + size_t(w) * h * 4);
        SDL_UnmapGPUTransferBuffer(device, readback);
        return pixels;
    }
};
