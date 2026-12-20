// Case-insensitive guest path resolution (plan Review Focus item 1).
#include "mini_test.h"
#include "guest_path.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

// Builds <tmp>/nfsmw_case_<pid>/ with a lower-case tree: global/cars/car.bin and global/tracks/.
// The guest asks for upper/mixed case, as the Windows original does.
struct Fixture {
    fs::path root;
    Fixture() {
        root = fs::temp_directory_path() / ("nfsmw_case_" + std::to_string(::getpid()));
        fs::remove_all(root);
        fs::create_directories(root / "global" / "cars");
        fs::create_directories(root / "global" / "tracks");
        std::ofstream(root / "global" / "cars" / "car.bin") << "x";
    }
    ~Fixture() { std::error_code ec; fs::remove_all(root, ec); }
};

}  // namespace

MINI_TEST(CaseResolve, FindsMixedCaseFile) {
    Fixture f;
    auto p = resolve_guest_path(f.root.string(), "GLOBAL\\Cars\\CAR.BIN");
    ASSERT_TRUE(p.has_value());
    EXPECT_TRUE(fs::exists(*p));
    EXPECT_TRUE(p->find("car.bin") != std::string::npos);
}

MINI_TEST(CaseResolve, ExactCaseStillWorks) {
    Fixture f;
    auto p = resolve_guest_path(f.root.string(), "global/cars/car.bin");
    ASSERT_TRUE(p.has_value());
    EXPECT_TRUE(fs::exists(*p));
}

MINI_TEST(CaseResolve, MissingFileReturnsNullopt) {
    Fixture f;
    EXPECT_FALSE(resolve_guest_path(f.root.string(), "NOPE\\x.bin").has_value());
    EXPECT_FALSE(resolve_guest_path(f.root.string(), "GLOBAL\\Cars\\MISSING.BIN").has_value());
}

MINI_TEST(CaseResolve, DirectoryIsResolvedToo) {
    Fixture f;
    auto p = resolve_guest_path(f.root.string(), "GLOBAL\\TRACKS");
    ASSERT_TRUE(p.has_value());
    EXPECT_TRUE(fs::is_directory(*p));
}

MINI_TEST(CaseResolve, DriveLetterIsIgnored) {
    Fixture f;
    auto p = resolve_guest_path(f.root.string(), "C:\\GLOBAL\\Cars\\CAR.BIN");
    EXPECT_TRUE(p.has_value());
}

MINI_TEST(CaseResolve, ParentTraversalIsRejected) {
    Fixture f;
    EXPECT_FALSE(resolve_guest_path(f.root.string(), "..\\..\\etc\\passwd").has_value());
    EXPECT_FALSE(resolve_guest_path(f.root.string(), "global/../../x").has_value());
}

MINI_TEST(CaseResolve, MissingRootReturnsNullopt) {
    EXPECT_FALSE(resolve_guest_path("/nonexistent/nfsmw/root", "GLOBAL\\x").has_value());
}

MINI_TEST_MAIN()
