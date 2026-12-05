#include "render.h"

#include <imgui.h>

#include <algorithm>
#include <vector>

namespace Render
{
    namespace
    {
        SDL_Texture* s_font;
        std::vector<float> s_xy;
        std::vector<SDL_FColor> s_colors;
    }

    SDL_Texture* CreateTexture(SDL_Renderer* renderer, int width, int height, const void* rgba)
    {
        SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
        if (texture == nullptr)
            return nullptr;
        SDL_UpdateTexture(texture, nullptr, rgba, width * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        return texture;
    }

    bool CreateFontTexture(SDL_Renderer* renderer)
    {
        DestroyFontTexture();
        ImGuiIO& io = ImGui::GetIO();
        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        s_font = CreateTexture(renderer, width, height, pixels);
        io.Fonts->SetTexID(ImTextureID(s_font));
        return s_font != nullptr;
    }

    void DestroyFontTexture()
    {
        if (s_font != nullptr)
            SDL_DestroyTexture(s_font);
        s_font = nullptr;
        ImGui::GetIO().Fonts->SetTexID(ImTextureID(nullptr));
    }

    void Draw(SDL_Renderer* renderer, ImDrawData* data)
    {
        // imgui works in window coordinates; the renderer in pixels (more of them on a high
        // density display).
        const ImVec2 scale = data->FramebufferScale;
        const ImVec2 origin = data->DisplayPos;
        for (const ImDrawList* list : data->CmdLists)
        {
            const ImDrawVert* vertices = list->VtxBuffer.Data;
            s_xy.resize(size_t(list->VtxBuffer.Size) * 2);
            s_colors.resize(size_t(list->VtxBuffer.Size));
            for (int i = 0; i < list->VtxBuffer.Size; i++)
            {
                s_xy[i * 2 + 0] = (vertices[i].pos.x - origin.x) * scale.x;
                s_xy[i * 2 + 1] = (vertices[i].pos.y - origin.y) * scale.y;
                const ImU32 color = vertices[i].col;
                s_colors[i] = SDL_FColor{ float((color >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f,
                    float((color >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f, float((color >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f,
                    float((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f };
            }

            for (const ImDrawCmd& command : list->CmdBuffer)
            {
                if (command.UserCallback != nullptr)
                {
                    if (command.UserCallback != ImDrawCallback_ResetRenderState)
                        command.UserCallback(list, &command);
                    continue;
                }
                const float left = std::max(0.0f, (command.ClipRect.x - origin.x) * scale.x);
                const float top = std::max(0.0f, (command.ClipRect.y - origin.y) * scale.y);
                const float right = (command.ClipRect.z - origin.x) * scale.x;
                const float bottom = (command.ClipRect.w - origin.y) * scale.y;
                if (right <= left || bottom <= top)
                    continue;
                const SDL_Rect clip{ int(left), int(top), int(right - left), int(bottom - top) };
                SDL_SetRenderClipRect(renderer, &clip);

                const ImDrawVert* first = vertices + command.VtxOffset;
                SDL_RenderGeometryRaw(renderer, static_cast<SDL_Texture*>(command.GetTexID()),
                    s_xy.data() + size_t(command.VtxOffset) * 2, sizeof(float) * 2,
                    s_colors.data() + command.VtxOffset, sizeof(SDL_FColor),
                    &first->uv.x, sizeof(ImDrawVert),
                    list->VtxBuffer.Size - int(command.VtxOffset),
                    list->IdxBuffer.Data + command.IdxOffset, int(command.ElemCount), sizeof(ImDrawIdx));
            }
        }
        SDL_SetRenderClipRect(renderer, nullptr);
    }
}
