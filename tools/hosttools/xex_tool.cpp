// Build-time helper that reads the player's default.xex (runs on the build machine).
//
//   xex_tool aes-key <default.xex> <output file>   writes the 32-byte RPF archive key
//   xex_tool shaders <default.xex> <output dir>    writes every Xbox 360 shader container
//                                                  embedded in the executable (D3D's and the
//                                                  game's built-in shaders, which are not in the
//                                                  .fxc files) to <guest address>.xsh
//   xex_tool image <default.xex> <output file>     writes the loaded image (base address in the
//                                                  log), for reverse engineering
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include <image.h>
#include <kernel/xex_aes_key.h>

static uint32_t LoadBE32(const uint8_t* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

static int WriteShaders(const Image& image, const std::filesystem::path& outputDir)
{
    std::filesystem::create_directories(outputDir);
    const uint8_t* data = image.data.get();
    uint32_t written = 0;

    for (uint32_t i = 0; i + 0x24 <= image.size; i++)
    {
        const uint32_t flags = LoadBE32(data + i);
        if ((flags & 0xFFFFFF00) != 0x102A1100 || (flags & 0xFF) > 1)
            continue;

        const uint32_t size = LoadBE32(data + i + 4) + LoadBE32(data + i + 8);
        const uint32_t constantTableOffset = LoadBE32(data + i + 0x0C);
        if (size < 0x24 || size > 0x10000 || i + size > image.size || LoadBE32(data + i + 0x1C) != 0 ||
            LoadBE32(data + i + 0x20) != 0 || constantTableOffset == 0 || constantTableOffset >= size)
            continue;

        char name[64];
        snprintf(name, sizeof(name), "%08zX.xsh", image.base + i);
        std::ofstream out(outputDir / name, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data + i), size);
        written++;
        i += size - 1;
    }

    printf("xex_tool: %u shader containers written to %s\n", written, outputDir.string().c_str());
    return 0;
}

static int WriteAesKey(const Image& image, const std::filesystem::path& outputFile)
{
    const auto key = XexAesKey::Find(image.data.get(), image.size);
    if (!key)
    {
        fprintf(stderr, "xex_tool: RPF key not found (is this GTA IV's default.xex?)\n");
        return 1;
    }
    std::filesystem::create_directories(outputFile.parent_path());
    std::ofstream out(outputFile, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(key->data()), key->size());
    printf("xex_tool: RPF key written to %s\n", outputFile.string().c_str());
    return 0;
}

static int WriteImage(const Image& image, const std::filesystem::path& outputFile)
{
    std::ofstream out(outputFile, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(image.data.get()), image.size);
    printf("xex_tool: image 0x%08zX, %zu bytes, written to %s\n", size_t(image.base), size_t(image.size), outputFile.string().c_str());
    return 0;
}

int main(int argc, char** argv)
{
    if (argc < 4 || (strcmp(argv[1], "aes-key") != 0 && strcmp(argv[1], "shaders") != 0 && strcmp(argv[1], "image") != 0))
    {
        fprintf(stderr, "Usage: xex_tool aes-key <default.xex> <output file>\n"
                        "       xex_tool shaders <default.xex> <output dir>\n"
                        "       xex_tool image <default.xex> <output file>\n");
        return 1;
    }

    std::ifstream in(argv[2], std::ios::binary);
    std::vector<uint8_t> xex((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const Image image = Image::ParseImage(xex.data(), xex.size());
    if (image.data == nullptr)
    {
        fprintf(stderr, "xex_tool: failed to load %s\n", argv[2]);
        return 1;
    }

    if (strcmp(argv[1], "image") == 0)
        return WriteImage(image, argv[3]);
    return strcmp(argv[1], "aes-key") == 0 ? WriteAesKey(image, argv[3]) : WriteShaders(image, argv[3]);
}
