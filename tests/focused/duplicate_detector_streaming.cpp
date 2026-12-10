#include "engine/DuplicateDetector.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main()
{
    const auto root = fs::temp_directory_path() / "devclean-phase3-duplicates";
    fs::remove_all(root);
    fs::create_directories(root / "a");
    fs::create_directories(root / "b");
    std::ofstream(root / "a" / "one.bin") << "identical artifact";
    std::ofstream(root / "b" / "two.bin") << "identical artifact";
    std::ofstream(root / "b" / "different.bin") << "different artifact";
    std::error_code linkError;
    fs::create_hard_link(root / "a" / "one.bin", root / "b" / "hard-link.bin", linkError);

    DuplicateScanOptions options;
    options.hashStrategy = DuplicateHashStrategy::full;
    const auto report = findDuplicateCandidates({root}, options);
    assert(!report.modifiesFilesystem);
    assert(report.filesConsidered >= 4);
    assert(report.bytesInspected > 0);
    assert(report.groups.size() == 1);
    assert(report.groups.front().files.size() == 2);
    assert(report.groups.front().hashVerified);
    assert(report.groups.front().reclaimableBytes == report.groups.front().size);
    assert(report.hardLinkedFilesExcluded == (linkError ? 0U : 1U));

    const auto noHash = findDuplicateCandidates({root}, DuplicateScanOptions{DuplicateHashStrategy::none, 2, 64});
    assert(!noHash.groups.empty());
    assert(noHash.bytesInspected == 0);
    fs::remove_all(root);
    return 0;
}
