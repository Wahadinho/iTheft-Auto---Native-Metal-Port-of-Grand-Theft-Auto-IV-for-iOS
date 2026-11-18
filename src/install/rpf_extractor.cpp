#include "rpf_extractor.h"

#include <image.h>
#include <file.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#include <windows.h>
#define popen _popen
#define pclose _pclose
#endif

namespace RpfExtractor
{
    // RPF2 magic number (little-endian "RPF2")
    constexpr uint32_t RPF2_MAGIC = 0x32465052;
    
    // TOC starts at this offset
    constexpr uint32_t TOC_OFFSET = 0x800;
    
    static std::string ExecuteCommand(const std::string& cmd, int& exitCode)
    {
        std::array<char, 128> buffer;
        std::string result;
        
#if defined(_WIN32)
        FILE* pipe = _popen(cmd.c_str(), "r");
#else
        FILE* pipe = popen(cmd.c_str(), "r");
#endif
        
        if (!pipe)
        {
            exitCode = -1;
            return "Failed to execute command";
        }
        
        while (fgets(buffer.data(), buffer.size(), pipe) != nullptr)
        {
            result += buffer.data();
        }
        
#if defined(_WIN32)
        exitCode = _pclose(pipe);
#else
        exitCode = pclose(pipe);
#endif
        
        return result;
    }
    
    bool IsRpfFile(const std::filesystem::path& path)
    {
        if (!std::filesystem::exists(path) || !std::filesystem::is_regular_file(path))
        {
            return false;
        }
        
        // Check extension
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".rpf")
        {
            return false;
        }
        
        // Validate magic
        RpfHeader header;
        return ReadHeader(path, header);
    }
    
    bool ReadHeader(const std::filesystem::path& path, RpfHeader& header)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            return false;
        }
        
        // Read header (20 bytes, little-endian on disk)
        file.read(reinterpret_cast<char*>(&header.magic), 4);
        file.read(reinterpret_cast<char*>(&header.tocSize), 4);
        file.read(reinterpret_cast<char*>(&header.entryCount), 4);
        file.read(reinterpret_cast<char*>(&header.unknown), 4);
        file.read(reinterpret_cast<char*>(&header.encrypted), 4);
        
        if (!file)
        {
            return false;
        }
        
        // Check magic - RPF2 for GTA IV
        if (header.magic != RPF2_MAGIC)
        {
            return false;
        }
        
        return true;
    }
    
    bool HasEncryptedFiles(const std::filesystem::path& path)
    {
        RpfHeader header;
        if (!ReadHeader(path, header))
        {
            return false;
        }
        return header.encrypted != 0;
    }
    
    bool LoadAesKey(const std::filesystem::path& keyPath, std::vector<uint8_t>& key)
    {
        std::ifstream file(keyPath, std::ios::binary);
        if (!file)
        {
            return false;
        }
        
        // AES-256 key is 32 bytes
        key.resize(32);
        file.read(reinterpret_cast<char*>(key.data()), 32);
        
        return file.gcount() == 32;
    }
    
    // Minimal SHA-1, only used to identify the RPF key inside the game executable.
    static std::array<uint8_t, 20> Sha1(const uint8_t* data, size_t size)
    {
        uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
        auto rol = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };

        std::vector<uint8_t> msg(data, data + size);
        msg.push_back(0x80);
        while ((msg.size() % 64) != 56)
            msg.push_back(0);
        const uint64_t bits = uint64_t(size) * 8;
        for (int i = 7; i >= 0; i--)
            msg.push_back(uint8_t(bits >> (i * 8)));

        for (size_t chunk = 0; chunk < msg.size(); chunk += 64)
        {
            uint32_t w[80];
            for (int i = 0; i < 16; i++)
            {
                const uint8_t* p = &msg[chunk + i * 4];
                w[i] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
            }
            for (int i = 16; i < 80; i++)
                w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

            uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
            for (int i = 0; i < 80; i++)
            {
                uint32_t f, k;
                if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
                else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
                else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
                else { f = b ^ c ^ d; k = 0xCA62C1D6; }
                const uint32_t t = rol(a, 5) + f + e + k + w[i];
                e = d; d = c; c = rol(b, 30); b = a; a = t;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
        }

        std::array<uint8_t, 20> digest{};
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 4; j++)
                digest[i * 4 + j] = uint8_t(h[i] >> (24 - j * 8));
        return digest;
    }

    bool ExtractAesKeyFromExecutable(
        const std::filesystem::path& exePath,
        std::vector<uint8_t>& key)
    {
        // GTA IV's RPF key is stored in the executable; it is identified by its SHA-1
        // (the same approach SparkIV/OpenIV use), so no offsets are hardcoded.
        static constexpr std::array<uint8_t, 20> KeySha1 =
        {
            0xDE, 0xA3, 0x75, 0xEF, 0x1E, 0x6E, 0xF2, 0x22, 0x3A, 0x12,
            0x21, 0xC2, 0xC5, 0x75, 0xC4, 0x7B, 0xF1, 0x7E, 0xFA, 0x5E
        };

        std::vector<uint8_t> file = LoadFile(exePath);
        if (file.size() < 32)
            return false;

        // default.xex is encrypted/compressed; decode it to the loaded image first.
        const uint8_t* data = file.data();
        size_t size = file.size();
        size_t step = 1;
        Image image{};
        if (memcmp(file.data(), "XEX2", 4) == 0)
        {
            image = Image::ParseImage(file.data(), file.size());
            if (image.data == nullptr || image.size < 32)
                return false;
            data = image.data.get();
            size = image.size;
            step = 4; // PowerPC data is word aligned
        }

        for (size_t offset = 0; offset + 32 <= size; offset += step)
        {
            if (Sha1(data + offset, 32) == KeySha1)
            {
                key.assign(data + offset, data + offset + 32);
                return true;
            }
        }
        return false;
    }

    bool ObtainAesKey(
        const std::filesystem::path& keyPath,
        const std::filesystem::path& exePath,
        std::vector<uint8_t>& key)
    {
        std::error_code ec;
        if (std::filesystem::exists(keyPath, ec) && LoadAesKey(keyPath, key))
            return true;

        if (!ExtractAesKeyFromExecutable(exePath, key))
            return false;

        std::filesystem::create_directories(keyPath.parent_path(), ec);
        std::ofstream out(keyPath, std::ios::binary | std::ios::trunc);
        if (out)
            out.write(reinterpret_cast<const char*>(key.data()), key.size());
        return true;
    }
    
    std::vector<RpfFileEntry> ListEntries(
        const std::filesystem::path& rpfPath,
        const std::vector<uint8_t>& aesKey)
    {
        std::vector<RpfFileEntry> entries;
        
        RpfHeader header;
        if (!ReadHeader(rpfPath, header))
        {
            return entries;
        }
        
        std::ifstream file(rpfPath, std::ios::binary);
        if (!file)
        {
            return entries;
        }
        
        // Seek to TOC
        file.seekg(TOC_OFFSET);
        if (!file)
        {
            return entries;
        }
        
        // Read TOC entries
        // Each entry is 16 bytes
        // Format depends on whether it's a directory or file entry
        for (uint32_t i = 0; i < header.entryCount; i++)
        {
            uint32_t nameOffset, field1, field2, field3;
            file.read(reinterpret_cast<char*>(&nameOffset), 4);
            file.read(reinterpret_cast<char*>(&field1), 4);
            file.read(reinterpret_cast<char*>(&field2), 4);
            file.read(reinterpret_cast<char*>(&field3), 4);
            
            if (!file)
            {
                break;
            }
            
            RpfFileEntry entry;
            
            // Determine if directory or file based on flags
            // High bit of field1 typically indicates directory
            entry.isDirectory = (field1 & 0x80000000) != 0;
            
            if (entry.isDirectory)
            {
                entry.offset = 0;
                entry.size = 0;
                entry.compressedSize = 0;
                entry.resourceType = 0;
                entry.isCompressed = false;
                entry.isEncrypted = false;
            }
            else
            {
                entry.size = field1;
                // Offset is 3 bytes + resource type is 1 byte
                entry.offset = field2 & 0x00FFFFFF;
                entry.resourceType = (field2 >> 24) & 0xFF;
                // Flags in field3
                entry.isCompressed = (field3 & 0x01) != 0;
                entry.isEncrypted = (field3 & 0x02) != 0;
                entry.compressedSize = entry.isCompressed ? (field3 >> 8) : entry.size;
            }
            
            entries.push_back(entry);
        }
        
        // Read name table and populate entry names
        // Names are stored after the TOC entries
        size_t nameTableOffset = TOC_OFFSET + (header.entryCount * 16);
        for (auto& entry : entries)
        {
            // This is simplified - actual implementation needs proper name offset handling
            entry.name = "entry_" + std::to_string(&entry - entries.data());
        }
        
        return entries;
    }
    
    ExtractionResult Extract(
        const std::filesystem::path& rpfPath,
        const std::filesystem::path& outputDir,
        const std::vector<uint8_t>& aesKey,
        const std::function<void(float)>& progressCallback)
    {
        ExtractionResult result;
        
        // For complex RPF extraction, fall back to SparkCLI
        if (IsSparkCliAvailable())
        {
            return ExtractWithSparkCli(rpfPath, outputDir, {}, progressCallback);
        }
        
        result.errorMessage = "Native RPF extraction not fully implemented. Please use SparkCLI or pre-extract RPF files.";
        return result;
    }
    
    ExtractionResult ExtractShaders(
        const std::filesystem::path& rpfPath,
        const std::filesystem::path& outputDir,
        const std::vector<uint8_t>& aesKey,
        const std::function<void(float)>& progressCallback)
    {
        // Use full extraction and then filter for shaders
        return Extract(rpfPath, outputDir, aesKey, progressCallback);
    }
    
    ShaderScanResult ScanAndExtractShaders(
        const std::filesystem::path& gameDir,
        const std::filesystem::path& outputDir,
        const std::vector<uint8_t>& aesKey,
        const std::function<void(float)>& progressCallback)
    {
        ShaderScanResult result;
        
        std::error_code ec;
        std::filesystem::create_directories(outputDir, ec);
        
        // First, look for already-extracted .fxc files
        for (const auto& entry : std::filesystem::recursive_directory_iterator(gameDir, ec))
        {
            if (!entry.is_regular_file())
            {
                continue;
            }
            
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            
            if (ext == ".fxc")
            {
                result.fxcFiles.push_back(entry.path());
                result.totalShaderBytes += entry.file_size();
            }
        }
        
        // If we found shaders directly, we're done
        if (!result.fxcFiles.empty())
        {
            return result;
        }
        
        // Otherwise, look for RPF files and try to extract
        std::vector<std::filesystem::path> rpfFiles;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(gameDir, ec))
        {
            if (!entry.is_regular_file())
            {
                continue;
            }
            
            if (IsRpfFile(entry.path()))
            {
                rpfFiles.push_back(entry.path());
            }
        }
        
        // Extract each RPF
        float progressPerRpf = rpfFiles.empty() ? 1.0f : 1.0f / rpfFiles.size();
        for (size_t i = 0; i < rpfFiles.size(); i++)
        {
            if (progressCallback)
            {
                progressCallback(static_cast<float>(i) * progressPerRpf);
            }
            
            auto rpfOutput = outputDir / rpfFiles[i].stem();
            auto extractResult = ExtractShaders(rpfFiles[i], rpfOutput, aesKey, nullptr);
            
            if (extractResult.success)
            {
                // Scan extracted directory for .fxc files
                for (const auto& entry : std::filesystem::recursive_directory_iterator(rpfOutput, ec))
                {
                    if (!entry.is_regular_file())
                    {
                        continue;
                    }
                    
                    std::string ext = entry.path().extension().string();
                    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                    
                    if (ext == ".fxc")
                    {
                        result.fxcFiles.push_back(entry.path());
                        result.totalShaderBytes += entry.file_size();
                    }
                }
            }
        }
        
        if (progressCallback)
        {
            progressCallback(1.0f);
        }
        
        return result;
    }
    
    bool IsSparkCliAvailable()
    {
#if defined(_WIN32)
        // Check for SparkCLI.exe in common locations
        std::vector<std::filesystem::path> paths = {
            "SparkCLI.exe",
            "tools/SparkCLI.exe",
            "../SparkIV-master/SRC/SparkCLI/bin/Release/SparkCLI.exe",
        };
#else
        // Check for mono and SparkCLI
        int exitCode = 0;
        std::string monoPath = ExecuteCommand("which mono 2>/dev/null", exitCode);
        if (exitCode != 0 || monoPath.empty())
        {
            return false;
        }
        
        std::vector<std::filesystem::path> paths = {
            "SparkCLI.exe",
            "tools/SparkCLI.exe",
            "../SparkIV-master/SRC/SparkCLI/bin/Release/SparkCLI.exe",
        };
#endif
        
        for (const auto& p : paths)
        {
            if (std::filesystem::exists(p))
            {
                return true;
            }
        }
        
        return false;
    }
    
    ExtractionResult ExtractWithSparkCli(
        const std::filesystem::path& rpfPath,
        const std::filesystem::path& outputDir,
        const std::filesystem::path& keyPath,
        const std::function<void(float)>& progressCallback)
    {
        ExtractionResult result;
        
        // Find SparkCLI
        std::filesystem::path sparkCliPath;
        std::vector<std::filesystem::path> searchPaths = {
            "SparkCLI.exe",
            "tools/SparkCLI.exe",
            "../SparkIV-master/SRC/SparkCLI/bin/Release/SparkCLI.exe",
        };
        
        for (const auto& p : searchPaths)
        {
            if (std::filesystem::exists(p))
            {
                sparkCliPath = p;
                break;
            }
        }
        
        if (sparkCliPath.empty())
        {
            result.errorMessage = "SparkCLI not found";
            return result;
        }
        
        // Build command
        std::ostringstream cmd;
        
#if defined(_WIN32)
        cmd << "\"" << sparkCliPath.string() << "\" ";
#else
        cmd << "mono \"" << sparkCliPath.string() << "\" ";
#endif
        
        cmd << "extract \"" << rpfPath.string() << "\" \"" << outputDir.string() << "\"";
        
        if (!keyPath.empty())
        {
            cmd << " --key \"" << keyPath.string() << "\"";
        }
        
        cmd << " 2>&1";
        
        if (progressCallback)
        {
            progressCallback(0.0f);
        }
        
        // Create output directory
        std::error_code ec;
        std::filesystem::create_directories(outputDir, ec);
        
        // Execute
        int exitCode = 0;
        std::string output = ExecuteCommand(cmd.str(), exitCode);
        
        if (progressCallback)
        {
            progressCallback(1.0f);
        }
        
        if (exitCode != 0)
        {
            result.errorMessage = "SparkCLI failed: " + output;
            return result;
        }
        
        // Count extracted files
        uint64_t fileCount = 0;
        uint64_t byteCount = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(outputDir, ec))
        {
            if (entry.is_regular_file())
            {
                fileCount++;
                byteCount += entry.file_size();
            }
        }
        
        result.success = true;
        result.extractedPath = outputDir;
        result.filesExtracted = fileCount;
        result.bytesExtracted = byteCount;
        
        return result;
    }
}
