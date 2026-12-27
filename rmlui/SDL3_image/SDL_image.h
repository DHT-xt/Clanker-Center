#pragma once
#include <SDL3/SDL.h>
// The upstream backend expects SDL_image. This demo only needs PNG files.
inline SDL_Surface *IMG_LoadTyped_IO(SDL_IOStream *stream, bool close, const char *) {
    return SDL_LoadPNG_IO(stream, close);
}
