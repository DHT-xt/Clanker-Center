#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <turbojpeg.h>
#include <webp/decode.h>
#include <string>

// Area average in premultiplied alpha. Bilinear minification drops pixels and looks jagged.
inline SDL_Surface *shrink(SDL_Surface *src, int w, int h) {
    auto out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!out)
        return nullptr;
    const double sx = double(src->w) / w, sy = double(src->h) / h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double x0 = x * sx, x1 = x0 + sx, y0 = y * sy, y1 = y0 + sy, sum[4]{}, area = 0;
            for (int v = int(y0); v < std::min<double>(src->h, y1); ++v)
                for (int u = int(x0); u < std::min<double>(src->w, x1); ++u) {
                    double k = (std::min(u + 1., x1) - std::max<double>(u, x0)) *
                               (std::min(v + 1., y1) - std::max<double>(v, y0));
                    auto p = static_cast<Uint8 *>(src->pixels) + v * src->pitch + u * 4;
                    for (int c = 0; c < 3; ++c)
                        sum[c] += k * p[c] * p[3];
                    sum[3] += k * p[3];
                    area += k;
                }
            auto q = static_cast<Uint8 *>(out->pixels) + y * out->pitch + x * 4;
            for (int c = 0; c < 3; ++c)
                q[c] = sum[3] > 0 ? Uint8(std::lround(std::min(255., sum[c] / sum[3]))) : 0;
            q[3] = area > 0 ? Uint8(std::lround(sum[3] / area)) : 0;
        }
    return out;
}
// Decode by content, not by the name or type a message claims.
inline SDL_Surface *decodePicture(const Uint8 *data, size_t size) {
    auto sane = [](int w, int h) { return w > 0 && h > 0 && w <= 16384 && h <= 16384 && Sint64(w) * h <= 50000000; };
    SDL_Surface *out = nullptr;
    int w = 0, h = 0;
    if (size > 16 && !memcmp(data, "CLKRAW1", 8)) { // Lossless frames from app_view.
        Uint32 dim[2];
        memcpy(dim, data + 8, 8);
        if (dim[0] <= 16384 && dim[1] <= 16384 && sane(int(dim[0]), int(dim[1])) && size == 16 + size_t(dim[0]) * dim[1] * 4)
            if (auto raw = SDL_CreateSurfaceFrom(int(dim[0]), int(dim[1]), SDL_PIXELFORMAT_BGRX32, const_cast<Uint8 *>(data) + 16, int(dim[0]) * 4)) {
                out = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
                SDL_DestroySurface(raw);
            }
        return out;
    }
    if (size > 24 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8)) {
        auto be = [&](int at) { return int(data[at] << 24 | data[at + 1] << 16 | data[at + 2] << 8 | data[at + 3]); };
        if (sane(be(16), be(20)))
            if (auto raw = SDL_LoadPNG_IO(SDL_IOFromConstMem(data, size), true)) {
                out = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
                SDL_DestroySurface(raw);
            }
    } else if (size > 3 && data[0] == 0xff && data[1] == 0xd8) {
        auto jpeg = tjInitDecompress();
        int sub, space;
        if (jpeg && !tjDecompressHeader3(jpeg, data, size, &w, &h, &sub, &space) && sane(w, h) &&
            (out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32)) &&
            tjDecompress2(jpeg, data, size, static_cast<Uint8 *>(out->pixels), w, out->pitch, h, TJPF_RGBA, 0) &&
            tjGetErrorCode(jpeg) == TJERR_FATAL) {
            SDL_DestroySurface(out);
            out = nullptr;
        }
        if (jpeg)
            tjDestroy(jpeg);
    } else if (WebPGetInfo(data, size, &w, &h) && sane(w, h)) {
        out = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (out && !WebPDecodeRGBAInto(data, size, static_cast<Uint8 *>(out->pixels), size_t(out->pitch) * h, out->pitch)) {
            SDL_DestroySurface(out);
            out = nullptr;
        }
    }
    return out;
}
inline SDL_Surface *decode(const std::string &path) {
    size_t size = 0;
    auto data = static_cast<Uint8 *>(SDL_LoadFile(path.c_str(), &size));
    auto out = data ? decodePicture(data, size) : nullptr;
    SDL_free(data);
    return out;
}
