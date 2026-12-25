#pragma once

#include <cstdint>
#include <juce_core/juce_core.h>
#include <unordered_map>

namespace godeye
{

enum class AssetKind
{
    Capture = 0,
    ImpulseResponse
};

struct AssetRef
{
    juce::String relativePath; // e.g. "Captures/cathedral_hg_v3.nam"
    juce::String sha256;       // lowercase 64-char hex digest
    juce::String bundledId;    // non-empty for built-in BinaryData assets, e.g. "bundled:godeye_clean"

    bool isEmpty() const noexcept
    {
        return relativePath.isEmpty() && sha256.isEmpty() && bundledId.isEmpty();
    }

    bool operator==(const AssetRef& other) const noexcept
    {
        return relativePath == other.relativePath
            && sha256 == other.sha256
            && bundledId == other.bundledId;
    }
};

struct ResolvedAsset
{
    bool         found       = false;
    bool         isBundled   = false;
    juce::File   file;
    const void*  binaryData  = nullptr;
    size_t       binarySize  = 0;
    juce::String displayName;
    AssetRef     canonicalRef;
};

/**
 * Manages portable asset storage under ~/Library/Application Support/GodEye/ (macOS)
 * or %APPDATA%/GodEye/ (Windows), SHA-256 content hashing, and a cached hash index.
 */
class AssetStorage
{
public:
    static constexpr std::int64_t kMaxCaptureBytes = 16LL * 1024LL * 1024LL;
    static constexpr std::int64_t kMaxIrBytes      = 32LL * 1024LL * 1024LL;

    AssetStorage();
    explicit AssetStorage(const juce::File& customRootDirectory);

    juce::File getRootDirectory() const;
    juce::File getCapturesDirectory() const;
    juce::File getIrsDirectory() const;
    juce::File getPresetsDirectory() const;

    /** Computes lowercase SHA-256 hex digest of a file (empty string on read error). */
    static juce::String computeFileSha256(const juce::File& file);
    static juce::String computeMemorySha256(const void* data, size_t sizeBytes);

    /** Copies an external .nam or .wav into Application Support/GodEye/ and indexes its SHA-256. */
    AssetRef importAsset(const juce::File& sourceFile, AssetKind kind);

    /** Rebuilds the cached SHA-256 -> relativePath index (call off UI/audio threads). */
    void refreshHashIndex();

    /** Resolves a bundled asset, relative path, or SHA-256 hash fallback. */
    ResolvedAsset resolveAsset(const AssetRef& ref, AssetKind kind) const;

    /** Lists all bundled capture/IR IDs. */
    static juce::StringArray getBundledAssetIds(AssetKind kind);

private:
    void ensureDirectoriesExist() const;
    ResolvedAsset resolveBundled(const juce::String& bundledId, AssetKind kind) const;

    juce::File rootDir;

    mutable juce::CriticalSection indexLock;
    std::unordered_map<std::string, juce::String> captureHashIndex;
    std::unordered_map<std::string, juce::String> irHashIndex;
};

} // namespace godeye
