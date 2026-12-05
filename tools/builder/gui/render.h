#pragma once

// Draws Dear ImGui with SDL_Renderer (any backend SDL picks: Direct3D, OpenGL, Vulkan, software),
// so the builder runs without the GPU features the game needs. imgui's own SDL_Renderer backend
// (1.91.0) predates SDL 3.2's API.

#include <SDL3/SDL.h>

struct ImDrawData;

namespace Render
{
    // Uploads imgui's font atlas (again after the fonts changed). Returns false on failure.
    bool CreateFontTexture(SDL_Renderer* renderer);
    void DestroyFontTexture();

    void Draw(SDL_Renderer* renderer, ImDrawData* data);

    // An RGBA image as a texture imgui can draw (ImTextureID is the SDL_Texture*).
    SDL_Texture* CreateTexture(SDL_Renderer* renderer, int width, int height, const void* rgba);
}
