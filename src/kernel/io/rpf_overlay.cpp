#include "rpf_overlay.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <openssl/evp.h>
#include <stb_image.h>
#include <kernel/memory.h>
#include <kernel/xex_aes_key.h>
#include <os/logger.h>

#ifndef _WIN32
#include <sys/utsname.h>
#endif

extern uint32_t g_executableImageBase;
extern uint32_t g_executableImageSize;

namespace
{
    constexpr const char* kExitLabel = "RL_EXIT";

    uint32_t Load32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; } // little endian (RPF, GXT)
    void Store32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }

    // RAGE's string hash (Jenkins one-at-a-time over the lower-cased key), used for GXT keys.
    uint32_t AtStringHash(const char* text)
    {
        uint32_t hash = 0;
        for (const char* c = text; *c != 0; c++)
        {
            hash += uint8_t(std::tolower(uint8_t(*c)));
            hash += hash << 10;
            hash ^= hash >> 6;
        }
        hash += hash << 3;
        hash ^= hash >> 11;
        hash += hash << 15;
        return hash;
    }

    std::optional<std::array<uint8_t, 32>> RpfKey()
    {
        const auto* image = static_cast<const uint8_t*>(g_memory.Translate(g_executableImageBase));
        return XexAesKey::Find(image, g_executableImageSize);
    }

    // AES-256-ECB applied 16 times to the whole 16-byte blocks (the RPF table of contents).
    bool Aes16(const std::array<uint8_t, 32>& key, std::vector<uint8_t>& data, bool encrypt)
    {
        const int length = int(data.size() & ~size_t(15));
        EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
        bool ok = ctx != nullptr && EVP_CipherInit_ex(ctx, EVP_aes_256_ecb(), nullptr, key.data(), nullptr, encrypt ? 1 : 0) == 1 &&
            EVP_CIPHER_CTX_set_padding(ctx, 0) == 1;
        std::vector<uint8_t> out(length);
        for (int i = 0; ok && i < 16; i++)
        {
            int outLength = 0;
            ok = EVP_CipherInit_ex(ctx, nullptr, nullptr, nullptr, nullptr, encrypt ? 1 : 0) == 1 &&
                EVP_CipherUpdate(ctx, out.data(), &outLength, data.data(), length) == 1 && outLength == length;
            if (ok)
                memcpy(data.data(), out.data(), length);
        }
        EVP_CIPHER_CTX_free(ctx);
        return ok;
    }

    std::optional<RpfOverlay::MenuScreens> g_menuScreens;

    // Game menu: an "Exit to <platform>" option. The console build ignores MENUOPT_QUIT, so the
    // option jumps to SCR_NETWORK_GAME instead and the host watches for that (kernel/xam.cpp).
    bool PatchMenus(std::string& xml)
    {
        const size_t screen = xml.find("enum=\"SCR_GAME\"");
        const size_t end = screen == std::string::npos ? std::string::npos : xml.find("END_OF_MENU_OPTIONS", screen);
        const size_t list = xml.find("<sMenuScreen>");
        if (end == std::string::npos || list == std::string::npos)
            return false;

        // Screen indices: the order of the <menu> / <menu360> entries the 360 build parses.
        int32_t index = 0, game = -1, exit = -1;
        for (size_t at = xml.find('<', list + 1); at != std::string::npos && at < xml.find("</sMenuScreen>", list); at = xml.find('<', at + 1))
        {
            const bool menu = xml.compare(at, 6, "<menu ") == 0 || xml.compare(at, 9, "<menu360 ") == 0;
            if (!menu)
                continue;
            const size_t tagEnd = xml.find('>', at);
            const std::string tag = xml.substr(at, tagEnd - at);
            if (tag.find("enum=\"SCR_GAME\"") != std::string::npos)
                game = index;
            else if (tag.find("enum=\"SCR_NETWORK_GAME\"") != std::string::npos)
                exit = index;
            index++;
        }
        if (game < 0 || exit < 0)
            return false;

        const size_t lineStart = xml.rfind('\n', end) + 1;
        xml.insert(lineStart, fmt::format("\t\t\t<options action=\"MENUOPT_JUMP_NEXT_MENU\" label=\"{}\" value=\"SCR_NETWORK_GAME\" scaler=\"0\" displayValue=\"MENU_DISPLAY_NONE\"/>\r\n\r\n", kExitLabel));
        g_menuScreens = RpfOverlay::MenuScreens{ game, exit };
        return true;
    }

    // GXT (version 4, 8-bit text): adds key RL_EXIT to the MAIN table. Layout: header, "TABL" +
    // size + {name[8], file offset}, then each table: "TKEY" + size + {data offset, hash},
    // "TDAT" + size + strings (non-MAIN tables start with their name). Tables are 4-byte aligned.
    bool PatchText(std::vector<uint8_t>& gxt, const std::string& text)
    {
        if (gxt.size() < 12 || memcmp(gxt.data() + 4, "TABL", 4) != 0)
            return false;
        const uint32_t tablSize = Load32(gxt.data() + 8);
        const uint32_t tableCount = tablSize / 12;
        if (tableCount == 0 || 12 + tablSize > gxt.size() || memcmp(gxt.data() + 12, "MAIN", 4) != 0)
            return false;
        const uint32_t mainOffset = Load32(gxt.data() + 12 + 8);
        if (mainOffset + 8 > gxt.size() || memcmp(gxt.data() + mainOffset, "TKEY", 4) != 0)
            return false;
        const uint32_t keySize = Load32(gxt.data() + mainOffset + 4);
        const uint32_t datOffset = mainOffset + 8 + keySize;
        if (datOffset + 8 > gxt.size() || memcmp(gxt.data() + datOffset, "TDAT", 4) != 0)
            return false;
        const uint32_t datSize = Load32(gxt.data() + datOffset + 4);
        const uint32_t mainEnd = datOffset + 8 + datSize;
        const uint32_t nextTable = tableCount > 1 ? Load32(gxt.data() + 12 + 12 + 8) : uint32_t(gxt.size());
        if (mainEnd > nextTable || nextTable > gxt.size())
            return false;

        std::vector<uint8_t> out(gxt.begin(), gxt.begin() + mainOffset);
        auto put32 = [&](uint32_t v) { const size_t at = out.size(); out.resize(at + 4); Store32(out.data() + at, v); };
        out.insert(out.end(), { 'T', 'K', 'E', 'Y' });
        put32(keySize + 8);
        out.insert(out.end(), gxt.begin() + mainOffset + 8, gxt.begin() + datOffset);
        put32(datSize);                       // the new string starts after the existing ones
        put32(AtStringHash(kExitLabel));
        out.insert(out.end(), { 'T', 'D', 'A', 'T' });
        put32(datSize + uint32_t(text.size()) + 1);
        out.insert(out.end(), gxt.begin() + datOffset + 8, gxt.begin() + mainEnd);
        out.insert(out.end(), text.begin(), text.end());
        out.push_back(0);
        while (out.size() % 4 != 0)
            out.push_back(0);

        // The other tables move by the same amount.
        const int64_t shift = int64_t(out.size()) - int64_t(nextTable);
        out.insert(out.end(), gxt.begin() + nextTable, gxt.end());
        for (uint32_t i = 1; i < tableCount; i++)
        {
            uint8_t* entry = out.data() + 12 + i * 12 + 8;
            Store32(entry, uint32_t(int64_t(Load32(entry)) + shift));
        }
        gxt = std::move(out);
        return true;
    }

    std::unique_ptr<RpfOverlay::Overlay> BuildCommon(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        uint8_t header[20];
        if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) || memcmp(header, "RPF2", 4) != 0)
            return nullptr;
        const uint32_t tocSize = Load32(header + 4), entryCount = Load32(header + 8), encrypted = Load32(header + 16);
        const auto key = RpfKey();
        if (!key)
            return nullptr;

        auto overlay = std::make_unique<RpfOverlay::Overlay>();
        std::error_code ec;
        overlay->originalSize = std::filesystem::file_size(path, ec);
        std::vector<uint8_t> toc(tocSize);
        file.seekg(0x800);
        if (!file.read(reinterpret_cast<char*>(toc.data()), tocSize) || entryCount * 16 > tocSize)
            return nullptr;
        if (encrypted != 0 && !Aes16(*key, toc, false))
            return nullptr;

        // Full paths of the file entries (directories: word 2 = 0x80000000 | first child, word 3 = count).
        const char* names = reinterpret_cast<const char*>(toc.data() + entryCount * 16);
        const size_t namesSize = tocSize - entryCount * 16;
        std::map<std::string, uint32_t> files;
        std::function<void(uint32_t, const std::string&)> walk = [&](uint32_t index, const std::string& parent)
        {
            const uint8_t* e = toc.data() + index * 16;
            const uint32_t nameOffset = Load32(e);
            std::string name = index == 0 || nameOffset >= namesSize ? "" : std::string(names + nameOffset, strnlen(names + nameOffset, namesSize - nameOffset));
            const std::string full = parent.empty() ? name : parent + "/" + name;
            if (Load32(e + 8) & 0x80000000)
            {
                const uint32_t first = Load32(e + 8) & 0x7FFFFFFF, count = Load32(e + 12);
                for (uint32_t child = first; child < first + count && child < entryCount; child++)
                    walk(child, full);
            }
            else
                files[full] = index;
        };
        walk(0, "");

        auto readEntry = [&](uint32_t index) -> std::optional<std::vector<uint8_t>>
        {
            const uint8_t* e = toc.data() + index * 16;
            const uint32_t size = Load32(e + 4), offset = Load32(e + 8), stored = Load32(e + 12);
            if ((stored & 0xC0000000) == 0xC0000000) // resource
                return std::nullopt;
            std::vector<uint8_t> raw(stored & 0x3FFFFFFF);
            file.clear();
            file.seekg(offset);
            if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size()))
                return std::nullopt;
            if (!(stored & 0x40000000))
                return raw;
            std::vector<uint8_t> data(size);
            const int n = stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(data.data()), int(size),
                reinterpret_cast<const char*>(raw.data()), int(raw.size()));
            if (n != int(size))
                return std::nullopt;
            return data;
        };

        // Where each file's slot ends: the next entry's data (or the table of contents' end).
        auto slotEnd = [&](uint32_t index)
        {
            const uint32_t offset = Load32(toc.data() + index * 16 + 8);
            uint64_t end = overlay->originalSize;
            for (uint32_t i = 0; i < entryCount; i++)
            {
                const uint8_t* e = toc.data() + i * 16;
                const uint32_t w2 = Load32(e + 8), w3 = Load32(e + 12);
                if (w2 & 0x80000000)
                    continue;
                const uint32_t other = (w3 & 0xC0000000) == 0xC0000000 ? (w2 & 0x7FFFFF00) : w2;
                if (other > offset && other < end)
                    end = other;
            }
            return end;
        };
        uint64_t appendAt = (overlay->originalSize + 0x7FF) & ~uint64_t(0x7FF);
        auto replace = [&](uint32_t index, const std::vector<uint8_t>& data)
        {
            uint8_t* e = toc.data() + index * 16;
            uint64_t at = Load32(e + 8);
            if (at + data.size() > slotEnd(index))
            {
                at = appendAt;
                appendAt = (appendAt + data.size() + 0x7FF) & ~uint64_t(0x7FF);
            }
            Store32(e + 4, uint32_t(data.size()));
            Store32(e + 8, uint32_t(at));
            Store32(e + 12, uint32_t(data.size())); // stored uncompressed
            overlay->regions.emplace_back(at, data);
        };

        uint32_t changed = 0;
        if (auto it = files.find("data/frontend_menus.xml"); it != files.end())
        {
            if (auto data = readEntry(it->second))
            {
                std::string xml(data->begin(), data->end());
                if (PatchMenus(xml))
                {
                    replace(it->second, std::vector<uint8_t>(xml.begin(), xml.end()));
                    changed++;
                }
            }
        }
        const std::string label = std::string("Exit to ") + RpfOverlay::PlatformName();
        for (auto& [name, index] : files)
        {
            if (name.rfind("text/", 0) != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".gxt") != 0)
                continue;
            if (auto data = readEntry(index); data && PatchText(*data, label))
            {
                replace(index, *data);
                changed++;
            }
            else
                LOGF_WARNING("RpfOverlay: could not add the menu label to {}", name);
        }
        if (changed == 0)
            return nullptr;

        if (encrypted != 0 && !Aes16(*key, toc, true))
            return nullptr;
        overlay->regions.emplace_back(0x800, std::move(toc));
        LOGF_UTILITY("RpfOverlay: {} file(s) changed in {} (\"{}\" in the Game menu), {} bytes added", changed,
            path.filename().string(), label, overlay->Size() - overlay->originalSize);
        return overlay;
    }
}

std::optional<RpfOverlay::MenuScreens> RpfOverlay::MenuExitScreens()
{
    return g_menuScreens;
}

const char* RpfOverlay::PlatformName()
{
#ifdef _WIN32
    return "Windows";
#else
    static const std::string s_name = []
    {
        utsname info{};
        return uname(&info) == 0 && info.sysname[0] != 0 ? std::string(info.sysname) : std::string("Linux");
    }();
    return s_name.c_str();
#endif
}

const RpfOverlay::Overlay* RpfOverlay::Get(const std::filesystem::path& archive)
{
    static std::mutex s_mutex;
    static std::map<std::filesystem::path, std::unique_ptr<Overlay>> s_overlays;

    std::error_code ec;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(archive, ec);
    std::lock_guard lock(s_mutex);
    auto it = s_overlays.find(canonical);
    if (it == s_overlays.end())
    {
        std::string name = canonical.filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        it = s_overlays.emplace(canonical, name == "common.rpf" ? BuildCommon(canonical) : nullptr).first;
    }
    return it->second.get();
}

uint32_t RpfOverlay::ApplyToRead(const Overlay& overlay, uint64_t offset, uint8_t* buffer, uint32_t length, uint32_t bytesRead)
{
    const uint64_t end = offset + length;
    const uint64_t size = overlay.Size();
    // Past the end of the real file: zeros unless a region covers it.
    if (end > overlay.originalSize && size > overlay.originalSize)
    {
        const uint64_t from = std::max(offset, overlay.originalSize), to = std::min(end, size);
        if (to > from)
            memset(buffer + (from - offset), 0, to - from);
    }
    for (const auto& [at, data] : overlay.regions)
    {
        const uint64_t from = std::max(offset, at), to = std::min(end, at + data.size());
        if (to > from)
            memcpy(buffer + (from - offset), data.data() + (from - at), to - from);
    }
    const uint64_t validEnd = std::min(end, size);
    return validEnd > offset ? std::max<uint32_t>(bytesRead, uint32_t(validEnd - offset)) : bytesRead;
}
