#include "platform/Filesystem.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <system_error>
#include <utility>
#include <limits>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string normalizePathString(std::string value)
{
#ifdef _WIN32
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    std::replace(value.begin(), value.end(), '\\', '/');
#endif
    return value;
}

bool hasProtectedPrefix(const std::string& path, const std::string& protectedPath)
{
    if (path == protectedPath)
        return true;
    if (path.size() <= protectedPath.size())
        return false;
    return path.rfind(protectedPath + "/", 0) == 0;
}

bool isReparsePoint(const fs::path& path)
{
#ifdef _WIN32
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    (void)path;
    return false;
#endif
}

bool hasForeignDevice(const fs::path& root, const fs::path& candidate)
{
#ifdef _WIN32
    (void)root;
    (void)candidate;
    return false;
#else
    struct stat rootStat{};
    struct stat candidateStat{};
    if (::stat(root.c_str(), &rootStat) != 0 || ::stat(candidate.c_str(), &candidateStat) != 0)
        return false;
    return rootStat.st_dev != candidateStat.st_dev;
#endif
}

bool pathInside(const fs::path& child, const fs::path& parent)
{
    auto childIt = child.begin();
    auto parentIt = parent.begin();
    for (; parentIt != parent.end(); ++parentIt, ++childIt)
    {
        if (childIt == child.end())
            return false;
        std::string lhs = childIt->generic_string();
        std::string rhs = parentIt->generic_string();
#ifdef _WIN32
        std::transform(lhs.begin(), lhs.end(), lhs.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        std::transform(rhs.begin(), rhs.end(), rhs.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
#endif
        if (lhs != rhs)
            return false;
    }
    return true;
}

uint64_t saturatingAdd(uint64_t lhs, uint64_t rhs)
{
    return rhs > std::numeric_limits<uint64_t>::max() - lhs
        ? std::numeric_limits<uint64_t>::max()
        : lhs + rhs;
}

void fillIdentity(const fs::path& path, uint64_t& first, uint64_t& second)
{
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return;
    BY_HANDLE_FILE_INFORMATION information{};
    if (GetFileInformationByHandle(handle, &information))
    {
        first = information.dwVolumeSerialNumber;
        second = (static_cast<uint64_t>(information.nFileIndexHigh) << 32) | information.nFileIndexLow;
    }
    CloseHandle(handle);
#else
    struct stat information{};
    if (::stat(path.c_str(), &information) == 0)
    {
        first = static_cast<uint64_t>(information.st_dev);
        second = static_cast<uint64_t>(information.st_ino);
    }
#endif
}

} // namespace

bool Filesystem::exists(const fs::path& path)
{
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

Filesystem::DirectorySummary Filesystem::inspectDirectory(const fs::path& path)
{
    DirectorySummary summary;
    summary.exists = exists(path);
    if (!summary.exists)
        return summary;

    std::error_code ec;
    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
         it != end;
         it.increment(ec))
    {
        if (ec)
        {
            summary.success = false;
            summary.error = ec.message();
            break;
        }

        const auto& entry = *it;
        summary.entriesVisited = saturatingAdd(summary.entriesVisited, 1);
        std::error_code entryEc;
        if (entry.is_symlink(entryEc) && !entryEc)
        {
            std::error_code targetEc;
            const auto targetStatus = fs::status(entry.path(), targetEc);
            if (targetEc || !fs::exists(targetStatus))
            {
                summary.brokenSymlinks = saturatingAdd(summary.brokenSymlinks, 1);
            }
            continue;
        }

        if (entry.is_directory(entryEc) && !entryEc)
        {
            summary.directories = saturatingAdd(summary.directories, 1);
            Filesystem::EntryMetadata metadata;
            metadata.relativePath = fs::relative(entry.path(), path, entryEc).generic_string();
            metadata.directory = true;
            metadata.modifiedTicks = static_cast<uint64_t>(entry.last_write_time(entryEc).time_since_epoch().count());
            fillIdentity(entry.path(), metadata.identityA, metadata.identityB);
            if (!entryEc) summary.entries.push_back(std::move(metadata));
        }
        else if (entry.exists(entryEc) && !entryEc)
        {
            summary.files = saturatingAdd(summary.files, 1);
            std::error_code sizeEc;
            const auto size = entry.file_size(sizeEc);
            if (!sizeEc)
            {
                summary.bytes = saturatingAdd(summary.bytes, size);
                const auto extension = entry.path().extension().string();
                auto& typeBytes = summary.fileTypeBytes[extension.empty() ? "<no extension>" : extension];
                typeBytes = saturatingAdd(typeBytes, size);
                Filesystem::EntryMetadata metadata;
                metadata.relativePath = fs::relative(entry.path(), path, entryEc).generic_string();
                metadata.bytes = size;
                metadata.modifiedTicks = static_cast<uint64_t>(entry.last_write_time(entryEc).time_since_epoch().count());
                fillIdentity(entry.path(), metadata.identityA, metadata.identityB);
                if (!entryEc) summary.entries.push_back(std::move(metadata));
            }
        }
        if (entryEc)
        {
            summary.filesystemErrors = saturatingAdd(summary.filesystemErrors, 1);
            summary.success = false;
            if (summary.error.empty()) summary.error = entryEc.message();
        }
    }

    if (!summary.success && summary.error.empty())
        summary.error = "unreadable directory";

    return summary;
}

uint64_t Filesystem::directorySize(const fs::path& dir)
{
    return inspectDirectory(dir).bytes;
}

bool Filesystem::removeDirectory(const fs::path& path, std::string* error)
{
    std::error_code ec;
    if (path.empty())
    {
        if (error != nullptr)
            *error = "empty path";
        return false;
    }

    if (isProtectedPath(path))
    {
        if (error != nullptr)
            *error = "refusing to delete protected directory";
        return false;
    }

    if (!validateCleanupPath(path, path, error))
        return false;

    if (!exists(path))
        return true;

    const auto removed = fs::remove_all(path, ec);
    if (ec && error != nullptr)
        *error = ec.message();
    return !ec && removed > 0;
}

bool Filesystem::validateCleanupPath(const fs::path& path,
                                     const fs::path& authorizedRoot,
                                     std::string* error)
{
    auto reject = [&](std::string message) {
        if (error != nullptr)
            *error = std::move(message);
        return false;
    };

    if (path.empty() || authorizedRoot.empty())
        return reject("cleanup path or authorized boundary is empty");

    std::error_code ec;
    const auto normalizedPath = weaklyCanonical(path);
    const auto normalizedRoot = weaklyCanonical(authorizedRoot);
    if (normalizedPath.empty() || normalizedRoot.empty())
        return reject("unable to normalize cleanup path");
    if (!pathInside(normalizedPath, normalizedRoot))
        return reject("cleanup path is outside its authorized cache boundary");
    if (isProtectedPath(normalizedPath))
        return reject("refusing to clean a protected filesystem location");
    if (normalizedPath == normalizedPath.root_path())
        return reject("refusing to clean a filesystem root");
    if (!fs::exists(normalizedPath, ec) || ec)
        return reject(ec ? ec.message() : "cleanup path does not exist");

    const auto rootStatus = fs::symlink_status(normalizedRoot, ec);
    if (ec || fs::is_symlink(rootStatus) || isReparsePoint(normalizedRoot))
        return reject("authorized cache boundary is a symlink or reparse point");
    const auto pathStatus = fs::symlink_status(normalizedPath, ec);
    if (ec || fs::is_symlink(pathStatus) || isReparsePoint(normalizedPath))
        return reject("refusing to clean a symlink or reparse point");

    for (fs::recursive_directory_iterator it(normalizedPath,
             fs::directory_options::skip_permission_denied, ec), end;
         it != end;
         it.increment(ec))
    {
        if (ec)
            return reject("unable to inspect cleanup tree: " + ec.message());
        const auto current = it->path();
        std::error_code entryEc;
        const auto status = fs::symlink_status(current, entryEc);
        if (entryEc)
            return reject("unable to inspect cleanup entry: " + entryEc.message());
        if (fs::is_symlink(status) || isReparsePoint(current))
            return reject("cleanup tree contains a symlink or reparse point: " + current.string());
        if (hasForeignDevice(normalizedRoot, current))
            return reject("cleanup tree crosses a filesystem boundary: " + current.string());
    }
    return true;
}

fs::file_time_type Filesystem::lastModified(const fs::path& path)
{
    std::error_code ec;
    if (!exists(path))
        return {};
    return fs::last_write_time(path, ec);
}

uint64_t Filesystem::fileCount(const fs::path& path)
{
    uint64_t count = 0;
    if (!exists(path))
        return 0;

    std::error_code ec;
    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
         it != end;
         it.increment(ec))
    {
        if (ec)
            break;

        const auto& entry = *it;
        std::error_code entryEc;
        if (entry.exists(entryEc) && !entryEc)
            ++count;
    }

    return count;
}

uint64_t Filesystem::directoryCount(const fs::path& path)
{
    uint64_t count = 0;
    if (!exists(path))
        return 0;

    std::error_code ec;
    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end;
         it != end;
         it.increment(ec))
    {
        if (ec)
            break;

        const auto& entry = *it;
        std::error_code entryEc;
        if (entry.is_directory(entryEc) && !entryEc)
            ++count;
    }

    return count;
}

fs::path Filesystem::weaklyCanonical(const fs::path& path)
{
    std::error_code ec;
    const fs::path normalized = fs::weakly_canonical(path, ec);
    return ec ? path.lexically_normal() : normalized;
}

bool Filesystem::isProtectedPath(const fs::path& path)
{
    if (path.empty())
        return true;

    const fs::path canonical = weaklyCanonical(path);
    const std::string normalized = normalizePathString(canonical.string());

    if (normalized.empty())
        return true;

#ifdef _WIN32
    static const std::set<std::string> staticProtected = {
        "c:/",
        "c:",
        "c:/windows",
        "c:/program files",
        "c:/program files (x86)"
    };
    if (staticProtected.find(normalized) != staticProtected.end())
        return true;
    if (normalized.size() <= 3 && normalized.size() >= 2 && std::isalpha(static_cast<unsigned char>(normalized[0])) && normalized[1] == ':')
        return true;
#else
    if (normalized == "/")
        return true;
    static const std::set<std::string> staticProtected = {
        "/bin",
        "/boot",
        "/dev",
        "/etc",
        "/home",
        "/lib",
        "/lib64",
        "/opt",
        "/proc",
        "/root",
        "/sbin",
        "/srv",
        "/sys",
        "/usr",
        "/var"
    };
    if (staticProtected.find(normalized) != staticProtected.end())
        return true;
#endif

    const char* home = std::getenv("HOME");
    if (home != nullptr)
    {
        const std::string homePath = normalizePathString(weaklyCanonical(home).string());
        if (!homePath.empty() && hasProtectedPrefix(normalized, homePath))
            return normalized == homePath;
    }

#ifdef _WIN32
    const char* userProfile = std::getenv("USERPROFILE");
    if (userProfile != nullptr)
    {
        const std::string profilePath = normalizePathString(weaklyCanonical(userProfile).string());
        if (!profilePath.empty() && hasProtectedPrefix(normalized, profilePath))
            return normalized == profilePath;
    }
#endif

    return false;
}

bool Filesystem::isConservativeFilesystem(const fs::path& path)
{
    const std::string normalized = normalizePathString(weaklyCanonical(path).string());
#ifdef _WIN32
    (void)normalized;
    return false;
#else
    return normalized == "/net" || normalized.rfind("/net/", 0) == 0 ||
           normalized == "/media" || normalized.rfind("/media/", 0) == 0 ||
           normalized == "/mnt" || normalized.rfind("/mnt/", 0) == 0;
#endif
}
