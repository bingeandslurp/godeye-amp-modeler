#include "state/AssetStorage.h"

#include <BinaryData.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace godeye
{
namespace
{

// Self-contained RFC 6234 SHA-256 implementation (no external crypto dependencies).
class Sha256
{
public:
    Sha256() { reset(); }

    void reset() noexcept
    {
        state = {
            0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
            0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
        };
        bitLen    = 0;
        bufferLen = 0;
    }

    void update(const std::uint8_t* data, size_t len) noexcept
    {
        for (size_t i = 0; i < len; ++i)
        {
            buffer[bufferLen++] = data[i];
            if (bufferLen == 64)
            {
                transform(buffer.data());
                bitLen += 512;
                bufferLen = 0;
            }
        }
    }

    juce::String finalizeHex()
    {
        size_t i = bufferLen;
        if (bufferLen < 56)
        {
            buffer[i++] = 0x80;
            while (i < 56)
                buffer[i++] = 0x00;
        }
        else
        {
            buffer[i++] = 0x80;
            while (i < 64)
                buffer[i++] = 0x00;
            transform(buffer.data());
            buffer.fill(0);
        }

        bitLen += static_cast<std::uint64_t>(bufferLen) * 8ULL;
        for (int b = 0; b < 8; ++b)
            buffer[static_cast<size_t>(63 - b)] = static_cast<std::uint8_t>((bitLen >> (b * 8)) & 0xffULL);
        transform(buffer.data());

        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (std::uint32_t w : state)
            oss << std::setw(8) << w;
        return juce::String(oss.str());
    }

private:
    static constexpr std::array<std::uint32_t, 64> kRoundConstants {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };

    static std::uint32_t rotr(std::uint32_t x, std::uint32_t n) noexcept
    {
        return (x >> n) | (x << (32 - n));
    }

    void transform(const std::uint8_t* block) noexcept
    {
        std::uint32_t m[64] {};
        for (int i = 0, j = 0; i < 16; ++i, j += 4)
        {
            m[i] = (static_cast<std::uint32_t>(block[j]) << 24)
                 | (static_cast<std::uint32_t>(block[j + 1]) << 16)
                 | (static_cast<std::uint32_t>(block[j + 2]) << 8)
                 | (static_cast<std::uint32_t>(block[j + 3]));
        }
        for (int i = 16; i < 64; ++i)
        {
            const std::uint32_t s0 = rotr(m[i - 15], 7) ^ rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
            const std::uint32_t s1 = rotr(m[i - 2], 17) ^ rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
            m[i] = m[i - 16] + s0 + m[i - 7] + s1;
        }

        auto [a, b, c, d, e, f, g, h] = state;
        for (int i = 0; i < 64; ++i)
        {
            const std::uint32_t S1    = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch    = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = h + S1 + ch + kRoundConstants[static_cast<size_t>(i)] + m[i];
            const std::uint32_t S0    = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj   = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    std::array<std::uint32_t, 8> state {};
    std::uint64_t                bitLen = 0;
    std::array<std::uint8_t, 64> buffer {};
    size_t                       bufferLen = 0;
};

juce::File getDefaultRootDirectory()
{
    auto appData = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return appData.getChildFile("Application Support/GodEye");
#else
    return appData.getChildFile("GodEye");
#endif
}

} // namespace

AssetStorage::AssetStorage()
    : rootDir(getDefaultRootDirectory())
{
    ensureDirectoriesExist();
}

AssetStorage::AssetStorage(const juce::File& customRootDirectory)
    : rootDir(customRootDirectory)
{
    ensureDirectoriesExist();
}

void AssetStorage::ensureDirectoriesExist() const
{
    getCapturesDirectory().createDirectory();
    getIrsDirectory().createDirectory();
    getPresetsDirectory().createDirectory();
}

juce::File AssetStorage::getRootDirectory() const { return rootDir; }
juce::File AssetStorage::getCapturesDirectory() const { return rootDir.getChildFile("Captures"); }
juce::File AssetStorage::getIrsDirectory() const { return rootDir.getChildFile("IRs"); }
juce::File AssetStorage::getPresetsDirectory() const { return rootDir.getChildFile("Presets"); }

juce::String AssetStorage::computeFileSha256(const juce::File& file)
{
    if (! file.existsAsFile())
        return {};

    std::ifstream ifs(file.getFullPathName().toStdString(), std::ios::binary);
    if (! ifs.is_open())
        return {};

    Sha256 sha;
    std::array<char, 16384> chunk {};
    while (ifs.good())
    {
        ifs.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const std::streamsize n = ifs.gcount();
        if (n > 0)
            sha.update(reinterpret_cast<const std::uint8_t*>(chunk.data()), static_cast<size_t>(n));
    }

    return sha.finalizeHex();
}

juce::String AssetStorage::computeMemorySha256(const void* data, size_t sizeBytes)
{
    if (data == nullptr || sizeBytes == 0)
        return {};

    Sha256 sha;
    sha.update(static_cast<const std::uint8_t*>(data), sizeBytes);
    return sha.finalizeHex();
}

AssetRef AssetStorage::importAsset(const juce::File& sourceFile, AssetKind kind)
{
    if (! sourceFile.existsAsFile())
        return {};

    const std::int64_t limit = (kind == AssetKind::Capture) ? kMaxCaptureBytes : kMaxIrBytes;
    const std::int64_t size  = sourceFile.getSize();
    if (size <= 0 || size > limit)
        return {};

    const juce::String hash = computeFileSha256(sourceFile);
    if (hash.isEmpty())
        return {};

    ensureDirectoriesExist();

    // Reuse existing indexed asset with matching SHA-256 if already present
    {
        const juce::ScopedLock sl(indexLock);
        const auto& map = (kind == AssetKind::Capture) ? captureHashIndex : irHashIndex;
        auto it         = map.find(hash.toStdString());
        if (it != map.end())
        {
            const auto existingFile = rootDir.getChildFile(it->second);
            if (existingFile.existsAsFile())
                return { it->second, hash, {} };
        }
    }

    const juce::File targetDir = (kind == AssetKind::Capture) ? getCapturesDirectory() : getIrsDirectory();
    const juce::String ext     = sourceFile.getFileExtension();
    const juce::String base    = juce::File::createLegalFileName(sourceFile.getFileNameWithoutExtension());

    juce::File destFile = targetDir.getChildFile(base + ext);
    if (destFile.existsAsFile())
    {
        if (computeFileSha256(destFile) != hash)
            destFile = targetDir.getChildFile(base + "_" + hash.substring(0, 8) + ext);
    }

    if (sourceFile != destFile && ! destFile.existsAsFile())
    {
        if (! sourceFile.copyFileTo(destFile))
            return {};
    }

    const juce::String relPath = destFile.getRelativePathFrom(rootDir).replaceCharacter('\\', '/');
    {
        const juce::ScopedLock sl(indexLock);
        auto& map = (kind == AssetKind::Capture) ? captureHashIndex : irHashIndex;
        map[hash.toStdString()] = relPath;
    }

    return { relPath, hash, {} };
}

void AssetStorage::refreshHashIndex()
{
    std::unordered_map<std::string, juce::String> newCaptures;
    std::unordered_map<std::string, juce::String> newIrs;

    auto scanDir = [this](const juce::File& dir,
                          const juce::String& wildcard,
                          std::unordered_map<std::string, juce::String>& outMap)
    {
        if (! dir.isDirectory())
            return;

        for (const auto& entry : juce::RangedDirectoryIterator(dir, true, wildcard, juce::File::findFiles))
        {
            const auto f    = entry.getFile();
            const auto hash = computeFileSha256(f);
            if (hash.isNotEmpty())
            {
                const auto rel = f.getRelativePathFrom(rootDir).replaceCharacter('\\', '/');
                outMap[hash.toStdString()] = rel;
            }
        }
    };

    scanDir(getCapturesDirectory(), "*.nam", newCaptures);
    scanDir(getIrsDirectory(), "*.wav", newIrs);

    const juce::ScopedLock sl(indexLock);
    captureHashIndex = std::move(newCaptures);
    irHashIndex      = std::move(newIrs);
}

juce::StringArray AssetStorage::getBundledAssetIds(AssetKind kind)
{
    if (kind == AssetKind::Capture)
        return { "bundled:godeye_clean_studio", "bundled:godeye_crunch_plexi", "bundled:godeye_rhythm_modern", "bundled:godeye_crunch_lead" };

    return { "bundled:godeye_1x12_combo", "bundled:godeye_2x12_vintage", "bundled:godeye_4x12_classic", "bundled:godeye_4x12_modern" };
}

ResolvedAsset AssetStorage::resolveBundled(const juce::String& bundledId, AssetKind kind) const
{
    ResolvedAsset res;

    if (kind == AssetKind::Capture)
    {
        if (bundledId == "bundled:godeye_clean_studio")
        {
            res.binaryData  = BinaryData::godeye_clean_studio_nam;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_clean_studio_namSize);
            res.displayName = "GodEye Clean Studio";
        }
        else if (bundledId == "bundled:godeye_crunch_plexi")
        {
            res.binaryData  = BinaryData::godeye_crunch_plexi_nam;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_crunch_plexi_namSize);
            res.displayName = "GodEye Crunch Plexi";
        }
        else if (bundledId == "bundled:godeye_rhythm_modern")
        {
            res.binaryData  = BinaryData::godeye_rhythm_modern_nam;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_rhythm_modern_namSize);
            res.displayName = "GodEye Tight Rhythm";
        }
        else if (bundledId == "bundled:godeye_crunch_lead")
        {
            res.binaryData  = BinaryData::godeye_crunch_lead_nam;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_crunch_lead_namSize);
            res.displayName = "GodEye Cathedral Lead";
        }
    }
    else
    {
        if (bundledId == "bundled:godeye_1x12_combo")
        {
            res.binaryData  = BinaryData::godeye_1x12_combo_wav;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_1x12_combo_wavSize);
            res.displayName = "1x12 Tweed Combo";
        }
        else if (bundledId == "bundled:godeye_2x12_vintage")
        {
            res.binaryData  = BinaryData::godeye_2x12_vintage_wav;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_2x12_vintage_wavSize);
            res.displayName = "2x12 Vintage Open";
        }
        else if (bundledId == "bundled:godeye_4x12_classic")
        {
            res.binaryData  = BinaryData::godeye_4x12_classic_wav;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_4x12_classic_wavSize);
            res.displayName = "4x12 Classic Green";
        }
        else if (bundledId == "bundled:godeye_4x12_modern")
        {
            res.binaryData  = BinaryData::godeye_4x12_modern_wav;
            res.binarySize  = static_cast<size_t>(BinaryData::godeye_4x12_modern_wavSize);
            res.displayName = "4x12 Modern V30";
        }
    }

    if (res.binaryData != nullptr && res.binarySize > 0)
    {
        res.found                    = true;
        res.isBundled                = true;
        res.canonicalRef.bundledId   = bundledId;
        res.canonicalRef.sha256      = computeMemorySha256(res.binaryData, res.binarySize);
    }
    return res;
}

ResolvedAsset AssetStorage::resolveAsset(const AssetRef& ref, AssetKind kind) const
{
    if (ref.bundledId.isNotEmpty())
        return resolveBundled(ref.bundledId, kind);

    if (ref.relativePath.isNotEmpty())
    {
        const juce::File candidate = rootDir.getChildFile(ref.relativePath);
        if (candidate.existsAsFile())
        {
            const juce::String actualHash = computeFileSha256(candidate);
            if (ref.sha256.isEmpty() || actualHash == ref.sha256)
            {
                ResolvedAsset res;
                res.found        = true;
                res.file         = candidate;
                res.displayName  = candidate.getFileNameWithoutExtension();
                res.canonicalRef = { ref.relativePath, actualHash, {} };
                return res;
            }
        }
    }

    if (ref.sha256.isNotEmpty())
    {
        const juce::ScopedLock sl(indexLock);
        const auto& map = (kind == AssetKind::Capture) ? captureHashIndex : irHashIndex;
        auto it         = map.find(ref.sha256.toStdString());
        if (it != map.end())
        {
            const juce::File foundFile = rootDir.getChildFile(it->second);
            if (foundFile.existsAsFile())
            {
                ResolvedAsset res;
                res.found        = true;
                res.file         = foundFile;
                res.displayName  = foundFile.getFileNameWithoutExtension();
                res.canonicalRef = { it->second, ref.sha256, {} };
                return res;
            }
        }
    }

    return {};
}

} // namespace godeye
